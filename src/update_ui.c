/* Updates as the user meets them. See update_ui.h; the fetching and checking is update.c. */
#include <windows.h>
#include <shellapi.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include "update.h"
#include "update_ui.h"
#include "crash_report.h" /* NOTED_VERSION_TEXT */
#include "i18n.h"

enum { MODE_UNASKED, MODE_AUTOMATIC, MODE_TELL, MODE_OFF };
enum { LINE_NOTHING, LINE_AVAILABLE, LINE_DOWNLOADING, LINE_READY, LINE_FAILED };

#define A_DAY (24ULL * 60 * 60 * 10000000ULL) /* in FILETIME units */
#define RELEASES_PAGE L"https://github.com/Apofisy/Noted/releases/latest"

typedef struct {
    HWND manager;
    BOOL check, download, asked_by_hand;
    UpdateInfo info; /* in: what to download. out: what was found */
    WCHAR folder[MAX_PATH];
    UpdateResult checked, downloaded;
    BOOL has_download;
} Job;

static WCHAR g_folder[MAX_PATH], g_settings[MAX_PATH];
static HWND g_manager, g_line, g_status, g_mode_box;
static HINSTANCE g_instance;
static UpdateInfo g_found;
static int g_shows = LINE_NOTHING;
static BOOL g_busy, g_downloading, g_install_requested, g_user_exit, g_asking;
static const WCHAR *g_status_text = L""; /* English; a format with one %ls for the version */

static void SetPaths(const WCHAR *data_folder)
{
    _snwprintf_s(g_folder, _countof(g_folder), _TRUNCATE, L"%ls\\Update", data_folder);
    _snwprintf_s(g_settings, _countof(g_settings), _TRUNCATE, L"%ls\\settings.ini", data_folder);
}

/* Only the installed copy installs by itself: a portable copy (perhaps on a USB stick)
 * or one run from elsewhere is only told. */
static BOOL InstalledCopy(void)
{
#ifdef NOTED_PORTABLE
    return FALSE;
#else
    WCHAR self[MAX_PATH], installed[MAX_PATH], base[MAX_PATH];
    DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    if (!length || length >= MAX_PATH || !GetModuleFileNameW(NULL, self, MAX_PATH)) return FALSE;
    _snwprintf_s(installed, _countof(installed), _TRUNCATE, L"%ls\\Programs\\Noted\\Noted.exe", base);
    return _wcsicmp(self, installed) == 0;
#endif
}

static int Mode(void)
{
    int mode = (int)GetPrivateProfileIntW(L"Update", L"Mode", MODE_UNASKED, g_settings);
    if (mode < MODE_UNASKED || mode > MODE_OFF) mode = MODE_UNASKED;
    if (mode == MODE_AUTOMATIC && !InstalledCopy()) mode = MODE_TELL;
    return mode;
}

static void SaveNumber(const WCHAR *key, unsigned long long value)
{
    WCHAR text[32];
    _snwprintf_s(text, _countof(text), _TRUNCATE, L"%llu", value);
    WritePrivateProfileStringW(L"Update", key, text, g_settings);
}

static unsigned long long Now(void)
{
    FILETIME time;
    GetSystemTimeAsFileTime(&time);
    return ((unsigned long long)time.dwHighDateTime << 32) | time.dwLowDateTime;
}

static BOOL Newer(const wchar_t *version)
{
    BOOL ok = FALSE;
    int order = UpdateCompareVersions(version, NOTED_VERSION_TEXT, &ok);
    return ok && order > 0;
}

/* ---- The downloaded installer ------------------------------------------------ */

static void StagedPaths(const WCHAR *folder, WCHAR *installer, WCHAR *manifest)
{
    _snwprintf_s(installer, MAX_PATH, _TRUNCATE, L"%ls\\Noted-Setup.exe", folder);
    _snwprintf_s(manifest, MAX_PATH, _TRUNCATE, L"%ls\\update.txt", folder);
}

static BOOL SaveManifest(const WCHAR *path, const UpdateInfo *info)
{
    char text[512];
    int length = sprintf_s(text, sizeof(text), "noted-update 1\nversion %ls\nsize %llu\nsha256 ",
                           info->version, info->size);
    for (int i = 0; i < UPDATE_HASH_BYTES; ++i) {
        length += sprintf_s(text + length, sizeof(text) - length, "%02x", info->hash[i]);
    }
    length += sprintf_s(text + length, sizeof(text) - length, "\nsignature ");
    for (int i = 0; i < UPDATE_SIGNATURE_BYTES; ++i) {
        length += sprintf_s(text + length, sizeof(text) - length, "%02x", info->signature[i]);
    }
    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    DWORD written = 0;
    BOOL ok = WriteFile(file, text, (DWORD)length, &written, NULL) && written == (DWORD)length;
    CloseHandle(file);
    return ok;
}

/* The installer waiting in the folder, if it is signed, whole and newer than this Noted.
 * With held, the file stays open so that nothing can change it before it is started. */
static BOOL Staged(UpdateInfo *info, HANDLE *held)
{
    WCHAR installer[MAX_PATH], manifest[MAX_PATH];
    StagedPaths(g_folder, installer, manifest);
    HANDLE file = CreateFileW(manifest, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    char text[1024];
    DWORD got = 0;
    BOOL ok = ReadFile(file, text, sizeof(text) - 1, &got, NULL) && UpdateParseManifest(text, got, info) &&
              UpdateTrusts(info) && Newer(info->version);
    CloseHandle(file);
    if (!ok) return FALSE;
    file = CreateFileW(installer, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    ok = UpdateFileMatches(file, info);
    if (ok && held) *held = file;
    else CloseHandle(file);
    return ok;
}

static void ForgetStaged(void)
{
    WCHAR installer[MAX_PATH], manifest[MAX_PATH];
    StagedPaths(g_folder, installer, manifest);
    DeleteFileW(installer);
    DeleteFileW(manifest);
    RemoveDirectoryW(g_folder);
}

static BOOL RunInstaller(BOOL relaunch, BOOL background)
{
    UpdateInfo info;
    HANDLE held = INVALID_HANDLE_VALUE;
    if (!InstalledCopy() || !Staged(&info, &held)) return FALSE;
    WCHAR installer[MAX_PATH], manifest[MAX_PATH], command[MAX_PATH + 64];
    StagedPaths(g_folder, installer, manifest);
    _snwprintf_s(command, _countof(command), _TRUNCATE, L"\"%ls\" /update%ls%ls", installer,
                 relaunch ? L" /relaunch" : L"", background ? L" /background" : L"");
    STARTUPINFOW startup = { sizeof(startup) };
    PROCESS_INFORMATION process;
    BOOL ok = CreateProcessW(installer, command, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &process);
    if (ok) {
        AllowSetForegroundWindow(process.dwProcessId);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    CloseHandle(held);
    return ok;
}

BOOL UpdateUiInstallAtStart(const WCHAR *data_folder, BOOL background)
{
    SetPaths(data_folder);
    UpdateInfo info;
    if (!Staged(&info, NULL)) {
        ForgetStaged(); /* already installed, or not to be trusted */
        return FALSE;
    }
    if (Mode() != MODE_AUTOMATIC) return FALSE;
    /* Once by itself for each version: if the installer fails, Noted still opens. */
    WCHAR tried[24];
    GetPrivateProfileStringW(L"Update", L"Tried", L"", tried, _countof(tried), g_settings);
    if (wcscmp(tried, info.version) == 0) return FALSE;
    WritePrivateProfileStringW(L"Update", L"Tried", info.version, g_settings);
    return RunInstaller(TRUE, background);
}

/* ---- What the line and the Settings page say --------------------------------- */

static void Formatted(WCHAR *out, size_t capacity, const WCHAR *english)
{
    _snwprintf_s(out, capacity, _TRUNCATE, Tr(english), g_found.version);
}

static void ShowStatus(const WCHAR *english)
{
    g_status_text = english;
    if (g_status && IsWindow(g_status)) {
        WCHAR text[200];
        Formatted(text, _countof(text), english);
        SetWindowTextW(g_status, text);
    }
}

static void ShowLine(int what)
{
    g_shows = Mode() == MODE_OFF ? LINE_NOTHING : what;
    if (!g_line) return;
    const WCHAR *english = g_shows == LINE_AVAILABLE ? (InstalledCopy() ? L"Update %ls is available  \u00B7  Install"
                                                        : L"Update %ls is available  \u00B7  Download page")
                         : g_shows == LINE_DOWNLOADING ? L"Downloading update %ls\u2026"
                         : g_shows == LINE_READY ? L"Update %ls is ready  \u00B7  Restart now"
                         : g_shows == LINE_FAILED ? L"Update %ls could not be downloaded  \u00B7  Try again"
                         : L"";
    WCHAR text[200];
    Formatted(text, _countof(text), english);
    SetWindowTextW(g_line, text);
    /* the manager lays itself out again, making room for the line */
    if (IsIconic(g_manager)) return; /* restoring it lays it out */
    RECT client;
    GetClientRect(g_manager, &client);
    SendMessageW(g_manager, WM_SIZE, SIZE_RESTORED, MAKELPARAM(client.right, client.bottom));
}

/* ---- The worker -------------------------------------------------------------- */

static unsigned __stdcall Work(void *parameter)
{
    Job *job = (Job *)parameter;
    if (job->check) job->checked = UpdateCheck(NOTED_VERSION_TEXT, &job->info);
    else job->checked = UPDATE_AVAILABLE;
    if (job->download && job->checked == UPDATE_AVAILABLE) {
        WCHAR installer[MAX_PATH], manifest[MAX_PATH];
        StagedPaths(job->folder, installer, manifest);
        CreateDirectoryW(job->folder, NULL);
        job->downloaded = UpdateDownload(&job->info, installer);
        job->has_download = job->downloaded == UPDATE_AVAILABLE && SaveManifest(manifest, &job->info);
    }
    if (!PostMessageW(job->manager, WM_NOTED_UPDATE, 0, (LPARAM)job)) free(job);
    return 0;
}

static void Begin(BOOL check, BOOL download, BOOL by_hand)
{
    if (g_busy || !g_manager) return;
    Job *job = (Job *)calloc(1, sizeof(*job));
    if (!job) return;
    job->manager = g_manager;
    job->check = check;
    job->download = download;
    job->asked_by_hand = by_hand;
    job->info = g_found;
    wcscpy_s(job->folder, _countof(job->folder), g_folder);
    HANDLE thread = (HANDLE)_beginthreadex(NULL, 0, Work, job, 0, NULL);
    if (!thread) {
        free(job);
        return;
    }
    CloseHandle(thread);
    g_busy = TRUE;
    g_downloading = download;
}

void UpdateUiMessage(LPARAM lparam)
{
    Job *job = (Job *)lparam;
    g_busy = g_downloading = FALSE;
    if (job->check) {
        if (job->checked == UPDATE_NONE || job->checked == UPDATE_AVAILABLE) SaveNumber(L"LastCheck", Now());
        /* Without internet nothing is said, unless the person pressed Check now. */
        if (job->checked == UPDATE_UNREACHABLE) {
            if (job->asked_by_hand) ShowStatus(L"Noted could not check. Are you connected to the internet?");
            free(job);
            return;
        }
        if (job->checked == UPDATE_REFUSED) {
            if (job->asked_by_hand) ShowStatus(L"The answer was not signed by Noted\u2019s key, so it was ignored.");
            free(job);
            return;
        }
        if (job->checked == UPDATE_NONE) {
            if (job->asked_by_hand) ShowStatus(L"You have the newest version.");
            ShowLine(LINE_NOTHING);
            free(job);
            return;
        }
        g_found = job->info;
        ShowStatus(L"Version %ls is available.");
        UpdateInfo staged;
        if (Staged(&staged, NULL) && wcscmp(staged.version, g_found.version) == 0) ShowLine(LINE_READY);
        else {
            ShowLine(LINE_AVAILABLE);
            if (Mode() == MODE_AUTOMATIC) Begin(FALSE, TRUE, FALSE);
        }
    } else if (job->has_download) {
        ShowLine(LINE_READY);
        if (g_install_requested) {
            g_user_exit = FALSE;
            PostMessageW(g_manager, WM_APP + 2 /* WM_NOTED_EXIT: save and close */, 0, 0);
        }
    } else {
        /* quiet when it was Noted's own idea; said when the person asked for it */
        ShowLine(g_install_requested ? LINE_FAILED : LINE_AVAILABLE);
        g_install_requested = FALSE;
    }
    free(job);
}

void UpdateUiClicked(void)
{
    if (g_shows == LINE_NOTHING || g_shows == LINE_DOWNLOADING) return;
    if (!InstalledCopy()) {
        ShellExecuteW(g_manager, L"open", RELEASES_PAGE, NULL, NULL, SW_SHOWNORMAL);
        return;
    }
    if (g_shows == LINE_READY) {
        g_install_requested = TRUE;
        PostMessageW(g_manager, WM_APP + 2 /* WM_NOTED_EXIT */, 0, 0);
    } else {
        /* a check may be running: the line stays as it is, to be clicked again */
        if (g_busy && !g_downloading) return;
        g_install_requested = TRUE;
        ShowLine(LINE_DOWNLOADING);
        if (!g_downloading) Begin(FALSE, TRUE, TRUE); /* an automatic download may already be on its way */
    }
}

/* The question asked once, before anything is contacted. Closing it asks again next time. */
static void AskFirst(void)
{
    g_asking = TRUE;
    int chosen = UpdateAsk(g_manager, g_instance, InstalledCopy());
    g_asking = FALSE;
    if (chosen) SaveNumber(L"Mode", (unsigned long long)chosen);
}

void UpdateUiTimer(void)
{
    if (!UpdateHasKey() || g_asking) return;
    if (Mode() == MODE_UNASKED) {
        /* only when the person is there to see the question */
        if (!IsWindowVisible(g_manager) || IsIconic(g_manager) || !IsWindowEnabled(g_manager)) return;
        AskFirst();
        if (!g_manager) return; /* Noted was closed while the question was open */
        if (Mode() == MODE_UNASKED) {
            KillTimer(g_manager, ID_UPDATE_TIMER); /* not now: the next start asks again */
            return;
        }
    }
    /* first a short timer, then every hour: a check that found no internet is tried again */
    SetTimer(g_manager, ID_UPDATE_TIMER, 60u * 60 * 1000, NULL);
    if (Mode() == MODE_OFF) return;
    WCHAR text[32];
    GetPrivateProfileStringW(L"Update", L"LastCheck", L"0", text, _countof(text), g_settings);
    unsigned long long last = _wcstoui64(text, NULL, 10), now = Now();
    static BOOL checked_once;
    /* The line does not survive a restart, so each start looks once, then once a day. */
    if (checked_once && now >= last && now - last < A_DAY) return;
    checked_once = TRUE;
    Begin(TRUE, FALSE, FALSE);
}

void UpdateUiStart(HWND manager, HINSTANCE instance, HFONT font)
{
    g_manager = manager;
    g_instance = instance;
    g_line = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | SS_NOTIFY | SS_RIGHT | SS_NOPREFIX, 0, 0, 10, 10,
                             manager, (HMENU)(INT_PTR)ID_UPDATE_LINE, instance, NULL);
    if (g_line && font) SendMessageW(g_line, WM_SETFONT, (WPARAM)font, TRUE);
    if (UpdateHasKey()) SetTimer(manager, ID_UPDATE_TIMER, 4000, NULL);
}

void UpdateUiStop(void)
{
    if (g_manager) KillTimer(g_manager, ID_UPDATE_TIMER);
    g_manager = g_line = NULL;
}

HWND UpdateUiLine(void) { return g_line; }

int UpdateUiLayout(int right, int top, int height)
{
    if (!g_line) return 0;
    if (g_shows == LINE_NOTHING) {
        ShowWindow(g_line, SW_HIDE);
        return 0;
    }
    WCHAR text[200];
    GetWindowTextW(g_line, text, _countof(text));
    HDC dc = GetDC(g_line);
    HFONT font = (HFONT)SendMessageW(g_line, WM_GETFONT, 0, 0);
    HGDIOBJ before = font ? SelectObject(dc, font) : NULL;
    SIZE size = { 0 };
    GetTextExtentPoint32W(dc, text, (int)wcslen(text), &size);
    if (before) SelectObject(dc, before);
    ReleaseDC(g_line, dc);
    int width = size.cx + 8;
    MoveWindow(g_line, right - width, top, width, height, TRUE);
    ShowWindow(g_line, SW_SHOW);
    return width + 12;
}

void UpdateUiUserExit(void) { g_user_exit = TRUE; }

void UpdateUiOnQuit(void)
{
    /* Not when something else closed Noted (the installer or the uninstaller). */
    if (g_install_requested) RunInstaller(TRUE, FALSE);
    else if (g_user_exit && Mode() == MODE_AUTOMATIC) RunInstaller(FALSE, FALSE);
}

/* ---- The Settings page ------------------------------------------------------- */

int UpdateUiCreatePage(HWND settings, HINSTANCE instance, HFONT title, HFONT text, HWND *controls)
{
    int count = 0;
    BOOL installed = InstalledCopy();
    controls[count++] = CreateWindowExW(0, L"STATIC", L"Updates", WS_CHILD, 182, 14, 400, 26, settings, NULL,
                                        instance, NULL);
    WCHAR version[64];
    _snwprintf_s(version, _countof(version), _TRUNCATE, Tr(L"This is Noted %ls."), NOTED_VERSION_TEXT);
    controls[count++] = CreateWindowExW(0, L"STATIC", version, WS_CHILD, 182, 46, 530, 20, settings, NULL,
                                        instance, NULL);
    controls[count++] = CreateWindowExW(
        0, L"STATIC",
        !UpdateHasKey() ? L"This copy was built without a release key, so it cannot check for updates."
        : installed ? L"Noted looks once a day. Without internet it stays quiet. None of your notes are sent."
                    : L"A portable copy never replaces itself. It can tell you when there is a new version.",
        WS_CHILD, 182, 76, 530, 44, settings, NULL, instance, NULL);
    g_mode_box = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_TABSTOP | CBS_DROPDOWNLIST, 182, 128, 240, 160,
                                 settings, (HMENU)(INT_PTR)ID_UPDATE_MODE, instance, NULL);
    controls[count++] = g_mode_box;
    /* each row carries the mode it stands for */
    static const struct { const WCHAR *label; int mode; } kRows[] = {
        { L"Automatic", MODE_AUTOMATIC }, { L"Tell me", MODE_TELL }, { L"Off", MODE_OFF } };
    for (int i = installed ? 0 : 1; i < 3; ++i) {
        int row = (int)SendMessageW(g_mode_box, CB_ADDSTRING, 0, (LPARAM)Tr(kRows[i].label));
        SendMessageW(g_mode_box, CB_SETITEMDATA, (WPARAM)row, (LPARAM)kRows[i].mode);
        if (Mode() == kRows[i].mode) SendMessageW(g_mode_box, CB_SETCURSEL, (WPARAM)row, 0);
    }
    HWND check = CreateWindowExW(0, L"BUTTON", L"Check now", WS_CHILD | WS_TABSTOP | BS_PUSHBUTTON, 182, 170, 140, 30,
                                 settings, (HMENU)(INT_PTR)ID_UPDATE_NOW, instance, NULL);
    controls[count++] = check;
    g_status = CreateWindowExW(0, L"STATIC", L"", WS_CHILD, 182, 212, 530, 40, settings, NULL, instance, NULL);
    controls[count++] = g_status;
    ShowStatus(g_shows == LINE_NOTHING ? L"" : L"Version %ls is available.");
    if (!UpdateHasKey()) {
        EnableWindow(g_mode_box, FALSE);
        EnableWindow(check, FALSE);
    }
    for (int i = 0; i < count; ++i) {
        HFONT font = i == 0 ? title : text;
        if (font) SendMessageW(controls[i], WM_SETFONT, (WPARAM)font, TRUE);
    }
    return count;
}

void UpdateUiSettingsCommand(int id, int notification)
{
    if (id == ID_UPDATE_MODE && notification == CBN_SELCHANGE) {
        int row = (int)SendMessageW(g_mode_box, CB_GETCURSEL, 0, 0);
        if (row < 0) return;
        SaveNumber(L"Mode", (unsigned long long)SendMessageW(g_mode_box, CB_GETITEMDATA, (WPARAM)row, 0));
        if (Mode() == MODE_OFF) {
            ShowLine(LINE_NOTHING);
        } else {
            SaveNumber(L"LastCheck", 0);
            SetTimer(g_manager, ID_UPDATE_TIMER, 1000, NULL);
        }
    } else if (id == ID_UPDATE_NOW && notification == BN_CLICKED) {
        if (g_busy) return; /* already looking */
        ShowStatus(L"Checking\u2026");
        Begin(TRUE, FALSE, TRUE);
    }
}

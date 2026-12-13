/* Noted-Setup.exe: installs Noted for the current user (no administrator
 * needed), and uninstalls it again. It carries Noted.exe inside itself.
 *
 *   Noted-Setup.exe              install
 *   Uninstall.exe  /uninstall    (the same program, copied to the install folder)
 */
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <objbase.h>
#include <stdio.h>
#include <wchar.h>
#include "noted_resources.h"
#include "gdiplus_c_shim.h"

#define APP_NAME L"Noted"
#define APP_VERSION L"1.0.1"
#define APP_AUTHOR L"Apofisy"
#define UNINSTALL_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Noted"
#define RUN_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define SETUP_CLASS L"NotedSetupWindow"

/* what can be clicked in the setup window */
#define ID_CLOSE 1
#define ID_CHK_DESKTOP 2
#define ID_CHK_STARTUP 3
#define ID_CHK_LAUNCH 4
#define ID_INSTALL 5
#define ID_CANCEL 6
#define ID_FINISH 7

static HINSTANCE g_instance;
static HWND g_window;
static WCHAR g_install_dir[MAX_PATH];
static WCHAR g_exe_path[MAX_PATH];
static BOOL g_want_desktop = TRUE;
static BOOL g_want_startup = FALSE;
static BOOL g_want_launch = TRUE;
static BOOL g_was_running; /* Noted was open when the installation started: it opens again at the end */

static void InstallDirectory(WCHAR *dir, size_t capacity)
{
    WCHAR base[MAX_PATH] = L"";
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH)) {
        SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, base);
    }
    swprintf_s(dir, capacity, L"%s\\Programs\\Noted", base);
}

/* Written beside it first and then put in its place, so a full disk or a power cut during an update
 * leaves the program that was there. */
static BOOL WriteResourceToFile(int id, const WCHAR *path)
{
    HRSRC found = FindResourceW(NULL, MAKEINTRESOURCEW(id), RT_RCDATA);
    HGLOBAL loaded = found ? LoadResource(NULL, found) : NULL;
    const void *data = loaded ? LockResource(loaded) : NULL;
    DWORD size = found ? SizeofResource(NULL, found) : 0;
    if (!data || !size) return FALSE;
    WCHAR waiting[MAX_PATH + 8];
    swprintf_s(waiting, _countof(waiting), L"%s.new", path);
    HANDLE file = CreateFileW(waiting, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    DWORD written = 0;
    BOOL ok = WriteFile(file, data, size, &written, NULL) && written == size && FlushFileBuffers(file);
    CloseHandle(file);
    ok = ok && MoveFileExW(waiting, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!ok) DeleteFileW(waiting);
    return ok;
}

static BOOL MakeShortcut(const WCHAR *link_path, const WCHAR *target, const WCHAR *args)
{
    IShellLinkW *link = NULL;
    if (FAILED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER,
                                &IID_IShellLinkW, (void **)&link)) || !link) {
        return FALSE;
    }
    WCHAR dir[MAX_PATH];
    wcscpy_s(dir, _countof(dir), target);
    WCHAR *slash = wcsrchr(dir, L'\\');
    if (slash) *slash = L'\0';
    link->lpVtbl->SetPath(link, target);
    link->lpVtbl->SetWorkingDirectory(link, dir);
    link->lpVtbl->SetIconLocation(link, target, 0);
    link->lpVtbl->SetDescription(link, L"Noted - sticky notes and notebook");
    if (args) link->lpVtbl->SetArguments(link, args);
    IPersistFile *persist = NULL;
    BOOL ok = FALSE;
    if (SUCCEEDED(link->lpVtbl->QueryInterface(link, &IID_IPersistFile, (void **)&persist)) &&
        persist) {
        ok = SUCCEEDED(persist->lpVtbl->Save(persist, link_path, TRUE));
        persist->lpVtbl->Release(persist);
    }
    link->lpVtbl->Release(link);
    return ok;
}

static void ShortcutPaths(WCHAR *start_menu, WCHAR *desktop)
{
    WCHAR folder[MAX_PATH] = L"";
    SHGetFolderPathW(NULL, CSIDL_PROGRAMS, NULL, 0, folder);
    swprintf_s(start_menu, MAX_PATH, L"%s\\Noted.lnk", folder);
    folder[0] = L'\0';
    SHGetFolderPathW(NULL, CSIDL_DESKTOPDIRECTORY, NULL, 0, folder);
    swprintf_s(desktop, MAX_PATH, L"%s\\Noted.lnk", folder);
}

static void SetRegString(HKEY key, const WCHAR *name, const WCHAR *value)
{
    RegSetValueExW(key, name, 0, REG_SZ, (const BYTE *)value,
                   (DWORD)((wcslen(value) + 1) * sizeof(WCHAR)));
}

/* ---- Closing a running Noted ----------------------------------------------------
 * Noted can only be replaced or removed when it is not running. The installed copy
 * (the Noted.exe in the install folder) is found by its manager window; it is asked to
 * save everything and exit with the same message its own Exit command uses. Only if it
 * does not answer is the user asked whether to force it. */
#define NOTED_MANAGER_CLASS L"NotedManagerWindow"
#define WM_NOTED_EXIT (WM_APP + 2)

typedef struct {
    WCHAR exe[MAX_PATH];
    HWND window;
    DWORD pid;
} RunningNoted;

static BOOL CALLBACK FindManagerWindow(HWND window, LPARAM parameter)
{
    RunningNoted *found = (RunningNoted *)parameter;
    WCHAR name[64];
    if (GetClassNameW(window, name, (int)_countof(name)) <= 0 || wcscmp(name, NOTED_MANAGER_CLASS) != 0) {
        return TRUE;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return TRUE;
    WCHAR path[MAX_PATH * 2];
    DWORD length = (DWORD)_countof(path);
    BOOL same = QueryFullProcessImageNameW(process, 0, path, &length) && _wcsicmp(path, found->exe) == 0;
    CloseHandle(process);
    if (!same) return TRUE;
    found->window = window;
    found->pid = pid;
    return FALSE;
}

static BOOL FindRunningNoted(RunningNoted *found)
{
    swprintf_s(found->exe, _countof(found->exe), L"%s\\Noted.exe", g_install_dir);
    found->window = NULL;
    found->pid = 0;
    EnumWindows(FindManagerWindow, (LPARAM)found);
    return found->window != NULL;
}

/* Returns TRUE when it is fine to go on (Noted was not running, or has been closed).
 * `action` is "install" or "uninstall" for the wording of the question. */
static BOOL CloseRunningNoted(HWND owner, const WCHAR *action)
{
    RunningNoted found;
    if (!FindRunningNoted(&found)) return TRUE;
    WCHAR question[400];
    swprintf_s(question, _countof(question),
               L"Noted is open.\n\nClose it so the %s can continue? Everything in it is saved first%s",
               action, wcscmp(action, L"install") == 0 ? L", and Noted opens again when the installation is done." : L".");
    if (MessageBoxW(owner, question, APP_NAME, MB_YESNO | MB_ICONQUESTION) != IDYES) return FALSE;
    g_was_running = TRUE;

    HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE, FALSE, found.pid);
    DWORD_PTR ignored = 0;
    SendMessageTimeoutW(found.window, WM_NOTED_EXIT, 0, 0, SMTO_ABORTIFHUNG | SMTO_NORMAL, 8000, &ignored);
    BOOL gone;
    if (process) gone = WaitForSingleObject(process, 8000) == WAIT_OBJECT_0;
    else gone = !FindRunningNoted(&found);
    if (!gone) {
        if (MessageBoxW(owner,
                        L"Noted did not close by itself (it may be waiting for an answer).\n\n"
                        L"Close it anyway? Anything that was not saved yet would be lost.",
                        APP_NAME, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES && process) {
            TerminateProcess(process, 0);
            gone = WaitForSingleObject(process, 4000) == WAIT_OBJECT_0;
        }
    }
    if (process) CloseHandle(process);
    return gone;
}

static void Progress(const WCHAR *text, int percent);

static BOOL DoInstall(void)
{
    if (SHCreateDirectoryExW(NULL, g_install_dir, NULL) != ERROR_SUCCESS &&
        GetFileAttributesW(g_install_dir) == INVALID_FILE_ATTRIBUTES) {
        MessageBoxW(g_window, L"The install folder could not be created.", APP_NAME,
                    MB_OK | MB_ICONERROR);
        return FALSE;
    }
    WCHAR exe[MAX_PATH], uninstall[MAX_PATH], self[MAX_PATH];
    swprintf_s(exe, _countof(exe), L"%s\\Noted.exe", g_install_dir);
    swprintf_s(uninstall, _countof(uninstall), L"%s\\Uninstall.exe", g_install_dir);
    GetModuleFileNameW(NULL, self, MAX_PATH);

    wcscpy_s(g_exe_path, _countof(g_exe_path), exe);
    Progress(L"Copying Noted...", 15);
    while (!WriteResourceToFile(IDR_PAYLOAD, exe)) {
        if (MessageBoxW(g_window,
                        L"Noted.exe could not be written. If Noted is running, close it "
                        L"(right-click its tray icon > Exit) and try again.",
                        APP_NAME, MB_RETRYCANCEL | MB_ICONWARNING) != IDRETRY) {
            return FALSE;
        }
    }
    Progress(L"Adding the uninstaller...", 45);
    CopyFileW(self, uninstall, FALSE);

    Progress(L"Making shortcuts...", 65);
    WCHAR start_menu[MAX_PATH], desktop[MAX_PATH];
    ShortcutPaths(start_menu, desktop);
    MakeShortcut(start_menu, exe, NULL);
    if (g_want_desktop) MakeShortcut(desktop, exe, NULL);

    Progress(L"Registering Noted with Windows...", 85);
    HKEY key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, UNINSTALL_KEY, 0, NULL, 0, KEY_WRITE, NULL, &key,
                        NULL) == ERROR_SUCCESS) {
        WCHAR command[MAX_PATH + 32];
        swprintf_s(command, _countof(command), L"\"%s\" /uninstall", uninstall);
        SetRegString(key, L"DisplayName", APP_NAME);
        SetRegString(key, L"DisplayVersion", APP_VERSION);
        SetRegString(key, L"Publisher", APP_AUTHOR);
        SetRegString(key, L"Comments", L"Made by - Apofisy -. Built with AI (Claude, Anthropic).");
        SetRegString(key, L"InstallLocation", g_install_dir);
        SetRegString(key, L"DisplayIcon", exe);
        SetRegString(key, L"UninstallString", command);
        DWORD one = 1;
        RegSetValueExW(key, L"NoModify", 0, REG_DWORD, (const BYTE *)&one, sizeof(one));
        RegSetValueExW(key, L"NoRepair", 0, REG_DWORD, (const BYTE *)&one, sizeof(one));
        WIN32_FILE_ATTRIBUTE_DATA info;
        if (GetFileAttributesExW(exe, GetFileExInfoStandard, &info)) {
            DWORD kb = (info.nFileSizeLow / 1024) * 2;
            RegSetValueExW(key, L"EstimatedSize", 0, REG_DWORD, (const BYTE *)&kb, sizeof(kb));
        }
        RegCloseKey(key);
    }
    if (g_want_startup &&
        RegCreateKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, NULL, 0, KEY_WRITE, NULL, &key,
                        NULL) == ERROR_SUCCESS) {
        WCHAR command[MAX_PATH + 32];
        swprintf_s(command, _countof(command), L"\"%s\" --background", exe);
        SetRegString(key, L"Noted", command);
        RegCloseKey(key);
    }
    Progress(L"Done", 100);
    return TRUE;
}

/* ---- The setup window --------------------------------------------------------
 * One dark window painted entirely by hand: a gradient brand panel on the left (the
 * icon, the name, who made it) and the pages on the right (welcome, installing, done).
 * Everything clickable is a rectangle remembered while painting (g_hits). */
#define WIN_W 700
#define WIN_H 460
#define LEFT_W 250
#define RIGHT_X 290
#define RIGHT_W 370

#define ARGBC(a, r, g, b) ((DWORD)(((DWORD)(a) << 24) | ((DWORD)(r) << 16) | ((DWORD)(g) << 8) | (DWORD)(b)))
#define C_BACK RGB(22, 25, 39)
#define C_TEXT RGB(234, 238, 250)
#define C_MUTED RGB(138, 148, 178)
#define C_ACCENT RGB(66, 150, 255)

typedef struct {
    int id;
    RECT area;
} Hit;

static Hit g_hits[12];
static int g_hit_count;
static int g_hot, g_press;
static int g_page; /* 0 welcome, 1 installing, 2 done */
static int g_percent;
static WCHAR g_status[96];
static int g_scale = 100;
static GpImage *g_logo;
static ULONG_PTR g_gdiplus;
static HFONT g_fonts[12];
static int g_font_px[12], g_font_weight[12];

static int S(int value) { return value * g_scale / 100; }

static HFONT Font(int px, int weight)
{
    for (int i = 0; i < 12 && g_fonts[i]; ++i) {
        if (g_font_px[i] == px && g_font_weight[i] == weight) return g_fonts[i];
    }
    for (int i = 0; i < 12; ++i) {
        if (g_fonts[i]) continue;
        g_fonts[i] = CreateFontW(-S(px), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                 DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        g_font_px[i] = px;
        g_font_weight[i] = weight;
        return g_fonts[i];
    }
    return (HFONT)GetStockObject(DEFAULT_GUI_FONT);
}

static GpImage *LoadLogo(void)
{
    HRSRC found = FindResourceW(NULL, MAKEINTRESOURCEW(IDR_APP_PNG), RT_RCDATA);
    HGLOBAL loaded = found ? LoadResource(NULL, found) : NULL;
    const void *data = loaded ? LockResource(loaded) : NULL;
    DWORD size = found ? SizeofResource(NULL, found) : 0;
    if (!data || !size) return NULL;
    HGLOBAL copy = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!copy) return NULL;
    void *target = GlobalLock(copy);
    if (!target) {
        GlobalFree(copy);
        return NULL;
    }
    memcpy(target, data, size);
    GlobalUnlock(copy);
    IStream *stream = NULL;
    if (CreateStreamOnHGlobal(copy, TRUE, &stream) != S_OK || !stream) {
        GlobalFree(copy);
        return NULL;
    }
    GpImage *image = NULL;
    if (GdipLoadImageFromStream(stream, &image) != Ok) return NULL; /* the stream stays open: GDI+ reads lazily */
    return image;
}

static void Progress(const WCHAR *text, int percent)
{
    wcscpy_s(g_status, _countof(g_status), text);
    g_percent = percent;
    if (g_window) {
        InvalidateRect(g_window, NULL, FALSE);
        UpdateWindow(g_window);
        Sleep(140); /* long enough to be seen */
    }
}

/* ---- little drawing helpers ---- */
static GpPath *RoundPath(int x, int y, int w, int h, int r)
{
    GpPath *path = NULL;
    if (GdipCreatePath(FillModeAlternate, &path) != Ok || !path) return NULL;
    int d = r * 2;
    if (d > w) d = w;
    if (d > h) d = h;
    GdipAddPathArcI(path, x, y, d, d, 180, 90);
    GdipAddPathArcI(path, x + w - d, y, d, d, 270, 90);
    GdipAddPathArcI(path, x + w - d, y + h - d, d, d, 0, 90);
    GdipAddPathArcI(path, x, y + h - d, d, d, 90, 90);
    GdipClosePathFigure(path);
    return path;
}

static void FillRound(GpGraphics *g, int x, int y, int w, int h, int r, DWORD color)
{
    GpPath *path = RoundPath(x, y, w, h, r);
    GpSolidFill *brush = NULL;
    if (path && GdipCreateSolidFill(color, &brush) == Ok) GdipFillPath(g, (GpBrush *)brush, path);
    if (brush) GdipDeleteBrush((GpBrush *)brush);
    if (path) GdipDeletePath(path);
}

static void StrokeRound(GpGraphics *g, int x, int y, int w, int h, int r, DWORD color, float width)
{
    GpPath *path = RoundPath(x, y, w, h, r);
    GpPen *pen = NULL;
    if (path && GdipCreatePen1(color, width, UnitPixel, &pen) == Ok) GdipDrawPath(g, pen, path);
    if (pen) GdipDeletePen(pen);
    if (path) GdipDeletePath(path);
}

static void FillGradient(GpGraphics *g, int x, int y, int w, int h, DWORD c1, DWORD c2, int mode)
{
    GpRect rect = { x, y, w, h };
    GpLineGradient *brush = NULL;
    if (GdipCreateLineBrushFromRectI(&rect, c1, c2, mode, 0, &brush) == Ok && brush) {
        GdipFillRectangleI(g, (GpBrush *)brush, x, y, w, h);
        GdipDeleteBrush((GpBrush *)brush);
    }
}

static void FillCircle(GpGraphics *g, int x, int y, int size, DWORD color)
{
    GpSolidFill *brush = NULL;
    if (GdipCreateSolidFill(color, &brush) == Ok) {
        GdipFillEllipseI(g, (GpBrush *)brush, x, y, size, size);
        GdipDeleteBrush((GpBrush *)brush);
    }
}

/* a tick mark inside the box (x, y, w, h) */
static void DrawTick(GpGraphics *g, int x, int y, int w, int h, DWORD color, float width)
{
    GpPen *pen = NULL;
    if (GdipCreatePen1(color, width, UnitPixel, &pen) != Ok) return;
    GdipSetPenStartCap(pen, 2);
    GdipSetPenEndCap(pen, 2);
    GdipSetPenLineJoin(pen, 2);
    GpPoint points[3] = { { x + w * 22 / 100, y + h * 53 / 100 }, { x + w * 42 / 100, y + h * 72 / 100 },
                          { x + w * 78 / 100, y + h * 30 / 100 } };
    GdipDrawLinesI(g, pen, points, 3);
    GdipDeletePen(pen);
}

static void Label(HDC dc, const WCHAR *text, int x, int y, int w, int h, int px, int weight,
                  COLORREF color, UINT flags)
{
    RECT r = { S(x), S(y), S(x + w), S(y + h) };
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    HGDIOBJ old = SelectObject(dc, Font(px, weight));
    DrawTextW(dc, text, -1, &r, flags | DT_NOPREFIX);
    SelectObject(dc, old);
}

static void AddHit(int id, int x, int y, int w, int h)
{
    if (g_hit_count >= (int)_countof(g_hits)) return;
    g_hits[g_hit_count].id = id;
    SetRect(&g_hits[g_hit_count].area, S(x), S(y), S(x + w), S(y + h));
    ++g_hit_count;
}

static void DrawButton(HDC dc, GpGraphics *g, int id, const WCHAR *text, int x, int y, int w, int h,
                       BOOL primary)
{
    BOOL hot = g_hot == id, down = g_press == id && hot;
    if (primary) {
        DWORD fill = down ? ARGBC(255, 38, 108, 214) : hot ? ARGBC(255, 92, 166, 255) : ARGBC(255, 62, 138, 248);
        FillRound(g, S(x), S(y), S(w), S(h), S(11), fill);
    } else {
        FillRound(g, S(x), S(y), S(w), S(h), S(11), hot ? ARGBC(255, 38, 43, 64) : ARGBC(0, 0, 0, 0));
        StrokeRound(g, S(x) + 1, S(y) + 1, S(w) - 2, S(h) - 2, S(10), ARGBC(255, 66, 74, 104), 1.4f);
    }
    Label(dc, text, x, y, w, h, 15, FW_SEMIBOLD, primary ? RGB(255, 255, 255) : RGB(206, 213, 235),
          DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    AddHit(id, x, y, w, h);
}

static void DrawCheck(HDC dc, GpGraphics *g, int id, const WCHAR *text, BOOL checked, int x, int y)
{
    BOOL hot = g_hot == id;
    int box = 22;
    if (checked) {
        FillRound(g, S(x), S(y + 2), S(box), S(box), S(7), hot ? ARGBC(255, 92, 166, 255) : ARGBC(255, 62, 138, 248));
        DrawTick(g, S(x), S(y + 2), S(box), S(box), ARGBC(255, 255, 255, 255), (float)S(2) + 0.3f);
    } else {
        FillRound(g, S(x), S(y + 2), S(box), S(box), S(7), ARGBC(255, 30, 34, 52));
        StrokeRound(g, S(x) + 1, S(y + 2) + 1, S(box) - 2, S(box) - 2, S(6),
                    hot ? ARGBC(255, 120, 134, 180) : ARGBC(255, 76, 86, 118), 1.6f);
    }
    Label(dc, text, x + box + 14, y, RIGHT_W - box - 14, 26, 15, FW_NORMAL, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    AddHit(id, x, y, RIGHT_W, 28);
}

static void PaintBrandPanel(HDC dc, GpGraphics *g)
{
    FillGradient(g, 0, 0, S(LEFT_W), S(WIN_H), ARGBC(255, 12, 36, 120), ARGBC(255, 44, 142, 246), 2);
    /* soft glows */
    FillCircle(g, S(-70), S(300), S(250), ARGBC(34, 255, 255, 255));
    FillCircle(g, S(140), S(-80), S(210), ARGBC(26, 255, 255, 255));
    FillCircle(g, S(40), S(20), S(170), ARGBC(36, 255, 255, 255));
    if (g_logo) {
        GdipSetInterpolationMode(g, InterpolationModeHighQualityBicubic);
        GdipDrawImageRectI(g, g_logo, S((LEFT_W - 108) / 2), S(46), S(108), S(108));
    }
    Label(dc, L"Noted", 0, 172, LEFT_W, 52, 42, FW_SEMIBOLD, RGB(255, 255, 255), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    Label(dc, L"Sticky notes and a notebook,\nall in one place.", 20, 230, LEFT_W - 40, 48, 14, FW_NORMAL,
          RGB(214, 230, 255), DT_CENTER | DT_WORDBREAK);
    GpPen *pen = NULL;
    if (GdipCreatePen1(ARGBC(90, 255, 255, 255), 1.0f, UnitPixel, &pen) == Ok) {
        GdipDrawLineI(g, pen, S(50), S(344), S(LEFT_W - 50), S(344));
        GdipDeletePen(pen);
    }
    Label(dc, L"Made by - " APP_AUTHOR L" -", 0, 356, LEFT_W, 24, 17, FW_SEMIBOLD, RGB(255, 255, 255),
          DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    Label(dc, L"Built with AI  ·  Claude (Anthropic)", 0, 382, LEFT_W, 20, 12, FW_NORMAL,
          RGB(205, 224, 255), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    Label(dc, L"Version " APP_VERSION, 0, 414, LEFT_W, 18, 12, FW_NORMAL, RGB(160, 190, 240),
          DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void PaintClose(GpGraphics *g)
{
    int x = WIN_W - 46, y = 10, w = 34, h = 30;
    if (g_hot == ID_CLOSE) FillRound(g, S(x), S(y), S(w), S(h), S(8), ARGBC(255, 204, 52, 64));
    GpPen *pen = NULL;
    if (GdipCreatePen1(ARGBC(255, 190, 198, 222), 1.6f, UnitPixel, &pen) == Ok) {
        int cx = S(x + w / 2), cy = S(y + h / 2), d = S(6);
        GdipDrawLineI(g, pen, cx - d, cy - d, cx + d, cy + d);
        GdipDrawLineI(g, pen, cx - d, cy + d, cx + d, cy - d);
        GdipDeletePen(pen);
    }
    AddHit(ID_CLOSE, x, y, w, h);
}

static void PaintWelcome(HDC dc, GpGraphics *g)
{
    Label(dc, L"SETUP", RIGHT_X, 46, RIGHT_W, 18, 12, FW_SEMIBOLD, C_ACCENT, DT_LEFT | DT_SINGLELINE);
    Label(dc, L"Install Noted", RIGHT_X, 64, RIGHT_W, 46, 31, FW_SEMIBOLD, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    Label(dc,
          L"Your sticky notes and your notebook, together. Noted installs for your Windows account "
          L"only, so no administrator rights are needed. Your notes stay in your own folder, even "
          L"when you update or uninstall.",
          RIGHT_X, 118, RIGHT_W, 96, 14, FW_NORMAL, C_MUTED, DT_LEFT | DT_WORDBREAK);
    Label(dc, L"INSTALL LOCATION", RIGHT_X, 228, RIGHT_W, 16, 11, FW_SEMIBOLD, C_MUTED, DT_LEFT | DT_SINGLELINE);
    FillRound(g, S(RIGHT_X), S(248), S(RIGHT_W), S(40), S(10), ARGBC(255, 31, 35, 54));
    StrokeRound(g, S(RIGHT_X) + 1, S(248) + 1, S(RIGHT_W) - 2, S(40) - 2, S(9), ARGBC(255, 52, 60, 88), 1.2f);
    Label(dc, g_install_dir, RIGHT_X + 14, 248, RIGHT_W - 28, 40, 14, FW_NORMAL, C_TEXT,
          DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS);
    DrawCheck(dc, g, ID_CHK_DESKTOP, L"Add a shortcut on the desktop", g_want_desktop, RIGHT_X, 306);
    DrawCheck(dc, g, ID_CHK_STARTUP, L"Start Noted when I sign in to Windows", g_want_startup, RIGHT_X, 340);
    DrawButton(dc, g, ID_CANCEL, L"Cancel", WIN_W - 40 - 118 - 14 - 140, 394, 118, 44, FALSE);
    DrawButton(dc, g, ID_INSTALL, L"Install", WIN_W - 40 - 140, 394, 140, 44, TRUE);
}

static void PaintInstalling(HDC dc, GpGraphics *g)
{
    Label(dc, L"SETUP", RIGHT_X, 46, RIGHT_W, 18, 12, FW_SEMIBOLD, C_ACCENT, DT_LEFT | DT_SINGLELINE);
    Label(dc, L"Installing...", RIGHT_X, 64, RIGHT_W, 46, 31, FW_SEMIBOLD, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    Label(dc, L"This only takes a moment.", RIGHT_X, 118, RIGHT_W, 24, 14, FW_NORMAL, C_MUTED, DT_LEFT | DT_SINGLELINE);
    int y = 214;
    FillRound(g, S(RIGHT_X), S(y), S(RIGHT_W), S(12), S(6), ARGBC(255, 36, 41, 62));
    int fill = RIGHT_W * g_percent / 100;
    if (fill > 12) {
        GpPath *path = RoundPath(S(RIGHT_X), S(y), S(fill), S(12), S(6));
        GpRect rect = { S(RIGHT_X), S(y), S(fill), S(12) };
        GpLineGradient *brush = NULL;
        if (path && GdipCreateLineBrushFromRectI(&rect, ARGBC(255, 40, 110, 235), ARGBC(255, 96, 176, 255), 0, 0, &brush) == Ok) {
            GdipFillPath(g, (GpBrush *)brush, path);
        }
        if (brush) GdipDeleteBrush((GpBrush *)brush);
        if (path) GdipDeletePath(path);
    }
    WCHAR percent[8];
    swprintf_s(percent, _countof(percent), L"%d%%", g_percent);
    Label(dc, g_status, RIGHT_X, y + 22, RIGHT_W - 60, 24, 14, FW_NORMAL, C_TEXT, DT_LEFT | DT_SINGLELINE);
    Label(dc, percent, RIGHT_X + RIGHT_W - 60, y + 22, 60, 24, 14, FW_SEMIBOLD, C_ACCENT, DT_RIGHT | DT_SINGLELINE);
}

static void PaintDone(HDC dc, GpGraphics *g)
{
    FillCircle(g, S(RIGHT_X), S(52), S(64), ARGBC(255, 62, 138, 248));
    FillCircle(g, S(RIGHT_X - 8), S(44), S(80), ARGBC(40, 66, 150, 255));
    DrawTick(g, S(RIGHT_X), S(52), S(64), S(64), ARGBC(255, 255, 255, 255), (float)S(4));
    Label(dc, L"Noted is ready", RIGHT_X, 136, RIGHT_W, 46, 31, FW_SEMIBOLD, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    Label(dc, g_was_running ? L"The copy that was open was closed for the installation. It opens again when you press Finish."
              : g_want_desktop ? L"You will find it in the Start menu and on your desktop."
                               : L"You will find it in the Start menu.",
          RIGHT_X, 190, RIGHT_W, 56, 14, FW_NORMAL, C_MUTED, DT_LEFT | DT_WORDBREAK);
    DrawCheck(dc, g, ID_CHK_LAUNCH, L"Open Noted now", g_want_launch, RIGHT_X, 262);
    DrawButton(dc, g, ID_FINISH, L"Finish", WIN_W - 40 - 140, 394, 140, 44, TRUE);
}

static void PaintWindow(HWND window)
{
    PAINTSTRUCT ps;
    HDC screen = BeginPaint(window, &ps);
    RECT client;
    GetClientRect(window, &client);
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, client.right, client.bottom);
    HGDIOBJ old = SelectObject(dc, bitmap);

    g_hit_count = 0;
    GpGraphics *g = NULL;
    if (GdipCreateFromHDC(dc, &g) == Ok && g) {
        GdipSetSmoothingMode(g, SmoothingModeAntiAlias);
        PaintBrandPanel(dc, g);
        /* the right side covers anything the glows spilled over */
        RECT right = { S(LEFT_W), 0, client.right, client.bottom };
        HBRUSH back = CreateSolidBrush(C_BACK);
        FillRect(dc, &right, back);
        DeleteObject(back);
        if (g_page == 0) PaintWelcome(dc, g);
        else if (g_page == 1) PaintInstalling(dc, g);
        else PaintDone(dc, g);
        if (g_page != 1) PaintClose(g);
        GdipDeleteGraphics(g);
    }
    BitBlt(screen, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    EndPaint(window, &ps);
}

static int HitAt(int x, int y)
{
    POINT pt = { x, y };
    for (int i = 0; i < g_hit_count; ++i) {
        if (PtInRect(&g_hits[i].area, pt)) return g_hits[i].id;
    }
    return 0;
}

static void Activate(HWND window, int id)
{
    switch (id) {
    case ID_CLOSE:
    case ID_CANCEL:
        if (g_page != 1) DestroyWindow(window);
        return;
    case ID_CHK_DESKTOP: g_want_desktop = !g_want_desktop; break;
    case ID_CHK_STARTUP: g_want_startup = !g_want_startup; break;
    case ID_CHK_LAUNCH: g_want_launch = !g_want_launch; break;
    case ID_INSTALL:
        if (!CloseRunningNoted(window, L"install")) {
            InvalidateRect(window, NULL, FALSE);
            return; /* the user said no (or Noted would not close): stay on the first page */
        }
        if (g_was_running) g_want_launch = TRUE; /* Noted was open: open it again at the end */
        g_page = 1;
        g_hot = g_press = 0;
        Progress(L"Starting...", 4);
        if (DoInstall()) g_page = 2;
        else g_page = 0;
        g_hot = g_press = 0;
        break;
    case ID_FINISH:
        if (g_want_launch && g_exe_path[0]) {
            ShellExecuteW(NULL, L"open", g_exe_path, NULL, g_install_dir, SW_SHOWNORMAL);
        }
        DestroyWindow(window);
        return;
    }
    InvalidateRect(window, NULL, FALSE);
}

static LRESULT CALLBACK SetupProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    switch (message) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        PaintWindow(window);
        return 0;
    case WM_NCHITTEST: {
        LRESULT result = DefWindowProcW(window, message, wparam, lparam);
        if (result != HTCLIENT) return result;
        POINT pt = { (short)LOWORD(lparam), (short)HIWORD(lparam) };
        ScreenToClient(window, &pt);
        if (HitAt(pt.x, pt.y) == ID_CLOSE) return HTCLIENT;
        /* drag the window by the brand panel or the top strip */
        if (pt.x < S(LEFT_W) || pt.y < S(44)) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE, window, 0 };
        TrackMouseEvent(&track);
        int hot = HitAt((short)LOWORD(lparam), (short)HIWORD(lparam));
        if (hot != g_hot) {
            g_hot = hot;
            InvalidateRect(window, NULL, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_hot) {
            g_hot = 0;
            InvalidateRect(window, NULL, FALSE);
        }
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lparam) == HTCLIENT && g_hot) {
            SetCursor(LoadCursorW(NULL, IDC_HAND));
            return TRUE;
        }
        break;
    case WM_LBUTTONDOWN:
        g_press = HitAt((short)LOWORD(lparam), (short)HIWORD(lparam));
        SetCapture(window);
        InvalidateRect(window, NULL, FALSE);
        return 0;
    case WM_LBUTTONUP: {
        ReleaseCapture();
        int released = HitAt((short)LOWORD(lparam), (short)HIWORD(lparam));
        int pressed = g_press;
        g_press = 0;
        if (pressed && pressed == released) Activate(window, pressed);
        else InvalidateRect(window, NULL, FALSE);
        return 0;
    }
    case WM_KEYDOWN:
        if (wparam == VK_RETURN) {
            Activate(window, g_page == 0 ? ID_INSTALL : g_page == 2 ? ID_FINISH : 0);
            return 0;
        }
        if (wparam == VK_ESCAPE) {
            Activate(window, ID_CANCEL);
            return 0;
        }
        break;
    case WM_CLOSE:
        if (g_page != 1) DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        g_window = NULL;
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

static void RunInstaller(void)
{
    InstallDirectory(g_install_dir, _countof(g_install_dir));
    SetProcessDPIAware();
    HDC screen = GetDC(NULL);
    int dpi = screen ? GetDeviceCaps(screen, LOGPIXELSX) : 96;
    if (screen) ReleaseDC(NULL, screen);
    g_scale = dpi > 0 ? dpi * 100 / 96 : 100;

    GdiplusStartupInput input = { 1, NULL, FALSE, FALSE };
    GdiplusStartup(&g_gdiplus, &input, NULL);
    g_logo = LoadLogo();

    WNDCLASSEXW cls = { sizeof(cls) };
    cls.style = CS_DROPSHADOW;
    cls.lpfnWndProc = SetupProc;
    cls.hInstance = g_instance;
    cls.hCursor = LoadCursorW(NULL, IDC_ARROW);
    cls.lpszClassName = SETUP_CLASS;
    cls.hIcon = LoadIconW(g_instance, MAKEINTRESOURCEW(IDI_APP));
    cls.hIconSm = cls.hIcon;
    RegisterClassExW(&cls);
    int width = S(WIN_W), height = S(WIN_H);
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int x = work.left + ((work.right - work.left) - width) / 2;
    int y = work.top + ((work.bottom - work.top) - height) / 2;
    g_window = CreateWindowExW(WS_EX_APPWINDOW, SETUP_CLASS, L"Noted Setup", WS_POPUP | WS_MINIMIZEBOX, x, y,
                               width, height, NULL, NULL, g_instance, NULL);
    if (!g_window) return;
    int rounded = 2; /* DWMWCP_ROUND: rounded corners on Windows 11 */
    HMODULE dwm = LoadLibraryExW(L"dwmapi.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (dwm) {
        typedef HRESULT(WINAPI * SetAttribute)(HWND, DWORD, LPCVOID, DWORD);
        SetAttribute set_attribute = (SetAttribute)GetProcAddress(dwm, "DwmSetWindowAttribute");
        if (set_attribute) set_attribute(g_window, 33, &rounded, sizeof(rounded));
        FreeLibrary(dwm);
    }
    ShowWindow(g_window, SW_SHOW);
    SetForegroundWindow(g_window);
    MSG message;
    while (GetMessageW(&message, NULL, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (g_logo) GdipDisposeImage(g_logo);
    if (g_gdiplus) GdiplusShutdown(g_gdiplus);
}

/* ---- Uninstall ------------------------------------------------------------- */
static void DeleteTree(const WCHAR *folder)
{
    WCHAR from[MAX_PATH + 2] = L"";
    wcscpy_s(from, MAX_PATH, folder);
    from[wcslen(from) + 1] = L'\0'; /* double terminated */
    SHFILEOPSTRUCTW operation = { 0 };
    operation.wFunc = FO_DELETE;
    operation.pFrom = from;
    operation.fFlags = FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
    SHFileOperationW(&operation);
}

/* Stage 2: running from a copy in the temp folder, so the install folder can go. */
static void FinishUninstall(const WCHAR *dir, BOOL delete_data)
{
    Sleep(800);
    WCHAR exe[MAX_PATH];
    swprintf_s(exe, _countof(exe), L"%s\\Noted.exe", dir);
    for (int tries = 0; tries < 10 && GetFileAttributesW(exe) != INVALID_FILE_ATTRIBUTES; ++tries) {
        if (DeleteFileW(exe)) break;
        if (tries == 0) {
            MessageBoxW(NULL, L"Noted is still running. Close it (right-click its tray icon > "
                              L"Exit); the uninstall will continue in a few seconds.",
                        APP_NAME, MB_OK | MB_ICONWARNING);
        }
        Sleep(1500);
    }
    if (GetFileAttributesW(exe) != INVALID_FILE_ATTRIBUTES) {
        MessageBoxW(NULL, L"Noted could not be removed because it is still running.", APP_NAME,
                    MB_OK | MB_ICONERROR);
        return;
    }
    WCHAR start_menu[MAX_PATH], desktop[MAX_PATH];
    ShortcutPaths(start_menu, desktop);
    DeleteFileW(start_menu);
    DeleteFileW(desktop);
    RegDeleteTreeW(HKEY_CURRENT_USER, UNINSTALL_KEY);
    RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN_KEY, L"Noted");
    DeleteTree(dir);
    if (delete_data) {
        WCHAR appdata[MAX_PATH], data[MAX_PATH];
        if (GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH)) {
            swprintf_s(data, _countof(data), L"%s\\Noted", appdata);
            DeleteTree(data);
        }
    }
    MessageBoxW(NULL, L"Noted has been removed.", APP_NAME, MB_OK | MB_ICONINFORMATION);
    /* This copy deletes itself a moment after it exits. */
    WCHAR self[MAX_PATH], command[MAX_PATH * 2];
    GetModuleFileNameW(NULL, self, MAX_PATH);
    swprintf_s(command, _countof(command),
               L"cmd.exe /c ping -n 3 127.0.0.1 >nul & del /f /q \"%s\"", self);
    STARTUPINFOW startup = { sizeof(startup) };
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION process;
    if (CreateProcessW(NULL, command, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &startup,
                       &process)) {
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
}

static void StartUninstall(void)
{
    WCHAR self[MAX_PATH];
    GetModuleFileNameW(NULL, self, MAX_PATH);
    WCHAR dir[MAX_PATH];
    wcscpy_s(dir, _countof(dir), self);
    WCHAR *slash = wcsrchr(dir, L'\\');
    if (slash) *slash = L'\0';
    if (MessageBoxW(NULL, L"Remove Noted from this computer?", APP_NAME,
                    MB_YESNO | MB_ICONQUESTION) != IDYES) {
        return;
    }
    int delete_data = MessageBoxW(
        NULL,
        L"Also delete your notes, backups and settings?\n\n"
        L"Choose No to keep them (recommended): a later install finds them again.",
        APP_NAME, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES;
    InstallDirectory(g_install_dir, _countof(g_install_dir));
    if (!CloseRunningNoted(NULL, L"uninstall")) return;
    WCHAR temp[MAX_PATH], copy[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    /* A name nobody can guess ahead of time. */
    swprintf_s(copy, _countof(copy), L"%sNotedUninstall-%08lX%08lX.exe", temp,
               (unsigned long)GetTickCount(), (unsigned long)GetCurrentProcessId());
    if (!CopyFileW(self, copy, FALSE)) {
        MessageBoxW(NULL, L"The uninstaller could not start.", APP_NAME, MB_OK | MB_ICONERROR);
        return;
    }
    WCHAR command[MAX_PATH * 2];
    swprintf_s(command, _countof(command), L"\"%s\" /uninstall2 %d \"%s\"", copy, delete_data, dir);
    STARTUPINFOW startup = { sizeof(startup) };
    PROCESS_INFORMATION process;
    if (CreateProcessW(NULL, command, NULL, NULL, FALSE, 0, NULL, temp, &startup, &process)) {
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR command_line, int show)
{
    (void)previous;
    (void)show;
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32); /* no DLLs from the download folder */
    g_instance = instance;
    CoInitialize(NULL);
    if (wcsstr(command_line, L"/uninstall2")) {
        /* /uninstall2 <delete data 0/1> "<dir>" */
        const WCHAR *p = wcsstr(command_line, L"/uninstall2") + wcslen(L"/uninstall2");
        while (*p == L' ') ++p;
        BOOL delete_data = *p == L'1';
        const WCHAR *quote = wcschr(p, L'"');
        if (quote) {
            WCHAR dir[MAX_PATH];
            wcsncpy_s(dir, _countof(dir), quote + 1, _TRUNCATE);
            WCHAR *end = wcschr(dir, L'"');
            if (end) *end = L'\0';
            /* Only ever remove the folder Noted installs itself into. */
            WCHAR expected[MAX_PATH];
            InstallDirectory(expected, _countof(expected));
            if (_wcsicmp(dir, expected) == 0) FinishUninstall(dir, delete_data);
        }
    } else if (wcsstr(command_line, L"/uninstall")) {
        StartUninstall();
    } else {
        RunInstaller();
    }
    CoUninitialize();
    return 0;
}

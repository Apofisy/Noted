/* The windows and the background work of Ask your notes. See ai_ui.h. */
#include <windows.h>
#include <commctrl.h>
#include <wincrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "ai_ask.h"
#include "ai_engine.h"
#include "ai_setup.h"
#include "ai_ui.h"
#include "ocr.h"
#include "update.h" /* UpdateHashBytes */
#include "i18n.h"

#define WM_AI_ANSWER (WM_APP + 1)
#define WM_AI_STATUS (WM_APP + 2)
#define WM_AI_TRACE (WM_APP + 3)
#define WM_AI_CONTENTS (WM_APP + 4) /* the worker asks for one note, and waits */

#define ID_QUESTION 100
#define ID_ASK IDOK
#define ID_SOURCE 110   /* + 0..2 */
#define ID_CONNECTION 120
#define ID_TRACE 121
#define ID_OPEN_SETTINGS 122
#define ID_STOP 130
#define ID_STOP_ASK 123
#define TIMER_PROGRESS 1
#define TIMER_IDLE 2

#define SOURCES 3
#define MAX_PICTURE_BYTES (12u << 20)

typedef struct {
    AiNote *notes;
    int count;
    wchar_t *question;
    /* the answer */
    wchar_t *answer;
    const wchar_t *state; /* English, for Tr */
    int sources;
    void *source_id[SOURCES];
    wchar_t *source_title[SOURCES];
    wchar_t *source_line[SOURCES];  /* what to show in that note; may be NULL */
    LONG forgets;                   /* g_forgets when the notes were collected */
} Job;

static AiHost g_host;
static wchar_t g_folder[MAX_PATH], g_settings[MAX_PATH];
static HWND g_messages;          /* hidden: timers and the worker's messages */
static HWND g_ask, g_bar;
static HWND g_page[AI_PAGE_CONTROLS];
static HANDLE g_worker;
static Job *g_job;               /* the question being worked on */
static BOOL g_enabled, g_was_downloading;
static void *g_shown_id[SOURCES];
static wchar_t *g_shown_line[SOURCES];
static wchar_t g_trace[4096];
static HFONT g_link_font;
static wchar_t (*g_seen)[80];    /* the cache files the last question used (worker only) */
static int g_seen_count, g_seen_room;
/* A lock while a question runs: its copy of the note must not be written to disk again. */
static SRWLOCK g_cache_lock = SRWLOCK_INIT;
static LONG g_forgets;
static volatile LONG g_stop;     /* the running question is to end */
static BOOL g_restart_engine;    /* when it has ended: picture reading has arrived meanwhile */

/* What the pictures of each note say, so that a later question need not copy the note again.
 * Written by the worker; read by the window only while no worker runs. */
typedef struct {
    void *id;
    unsigned long long stamp;
    BOOL vision;
    LONG forgets;
    wchar_t *text;
    wchar_t (*names)[80];        /* the cache files it came from */
    int count;
} Known;
static Known *g_known;
static int g_known_count, g_known_room;

static Known *FindKnown(void *id)
{
    for (int i = 0; i < g_known_count; ++i) {
        if (g_known[i].id == id) return &g_known[i];
    }
    return NULL;
}

static void ForgetKnown(void)
{
    for (int i = 0; i < g_known_count; ++i) {
        free(g_known[i].text);
        free(g_known[i].names);
    }
    g_known_count = 0;
}

BOOL AiUiPicturesKnown(void *id, unsigned long long stamp)
{
    if (g_worker) return FALSE;
    const Known *known = FindKnown(id);
    return known && known->stamp == stamp && known->forgets == g_forgets && known->vision == AiHasVision(g_folder);
}

/* ---- The worker ------------------------------------------------------------- */

static void Post(UINT message, const wchar_t *text)
{
    wchar_t *copy = _wcsdup(text);
    if (copy && !PostMessageW(g_messages, message, 0, (LPARAM)copy)) free(copy);
}

static void TraceLine(const char *line)
{
    wchar_t wide[256];
    if (MultiByteToWideChar(CP_UTF8, 0, line, -1, wide, 256)) Post(WM_AI_TRACE, wide);
}

static wchar_t *Chat(const char *content_json, int max_tokens)
{
    size_t need = strlen(content_json) + 256;
    char *body = (char *)malloc(need);
    if (!body) return NULL;
    sprintf_s(body, need,
              "{\"messages\":[{\"role\":\"user\",\"content\":%s}],\"temperature\":0,\"max_tokens\":%d,"
              "\"stream\":false,\"chat_template_kwargs\":{\"enable_thinking\":false}}", content_json, max_tokens);
    char *reply = NULL;
    wchar_t *answer = NULL;
    if (EngineChat(body, &reply)) answer = AskJsonString(reply, "content");
    free(reply);
    free(body);
    return answer;
}

/* ---- Pictures */

typedef struct {
    wchar_t *text;    /* what the pictures of one note say */
    int done;
    BOOL vision;      /* read by the AI's own picture model, else by Windows */
    LONG forgets;
    BOOL failed;      /* a picture could not be read: try again next time */
} Reading;

static void Seen(const wchar_t *name)
{
    if (g_seen_count == g_seen_room) {
        int room = g_seen_room ? g_seen_room * 2 : 32;
        wchar_t (*grown)[80] = (wchar_t (*)[80])realloc(g_seen, (size_t)room * sizeof(*g_seen));
        if (grown) {
            g_seen = grown;
            g_seen_room = room;
        }
    }
    if (g_seen_count < g_seen_room) wcsncpy_s(g_seen[g_seen_count++], 80, name, _TRUNCATE);
}

/* Keeps what was read from one note's pictures; its files are those seen since `first`. */
static void Remember(const AiNote *note, const Reading *reading, int first)
{
    Known *known = FindKnown(note->id);
    if (!known) {
        if (g_known_count == g_known_room) {
            int room = g_known_room ? g_known_room * 2 : 64;
            Known *grown = (Known *)realloc(g_known, (size_t)room * sizeof(Known));
            if (!grown) return;
            g_known = grown;
            g_known_room = room;
        }
        known = &g_known[g_known_count++];
        memset(known, 0, sizeof(*known));
        known->id = note->id;
    }
    free(known->text);
    free(known->names);
    known->text = reading->text ? _wcsdup(reading->text) : NULL;
    known->count = g_seen_count - first;
    known->names = known->count ? (wchar_t (*)[80])malloc((size_t)known->count * sizeof(*g_seen)) : NULL;
    if (known->names) memcpy(known->names, g_seen + first, (size_t)known->count * sizeof(*g_seen));
    BOOL whole = (!known->count || known->names) && (!reading->text || known->text);
    known->stamp = whole ? note->stamp : 0;
    known->vision = reading->vision;
    known->forgets = reading->forgets;
}

static void AddPictureText(AiNote *note, const wchar_t *text)
{
    size_t need = wcslen(note->text) + wcslen(text) + 1;
    wchar_t *joined = (wchar_t *)realloc(note->text, need * sizeof(wchar_t));
    if (joined) {
        wcscat_s(joined, need, text);
        note->text = joined;
    }
}

static wchar_t *ReadTextFile(const wchar_t *path)
{
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return NULL;
    char bytes[8192];
    DWORD got = 0;
    BOOL ok = ReadFile(file, bytes, sizeof(bytes) - 1, &got, NULL);
    CloseHandle(file);
    if (!ok) return NULL;
    bytes[got] = '\0';
    wchar_t *text = (wchar_t *)calloc((size_t)got + 1, sizeof(wchar_t));
    if (text && got) MultiByteToWideChar(CP_UTF8, 0, bytes, (int)got, text, (int)got);
    return text;
}

static void WriteTextFile(const wchar_t *path, const wchar_t *text)
{
    char bytes[8192];
    int length = WideCharToMultiByte(CP_UTF8, 0, text, -1, bytes, sizeof(bytes), NULL, NULL);
    if (length < 1) return; /* a picture without words is remembered too */
    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(file, bytes, (DWORD)length - 1, &written, NULL);
    CloseHandle(file);
}

static wchar_t *AskPicture(const BYTE *bytes, size_t length, BOOL jpeg)
{
    DWORD encoded = 0;
    if (!CryptBinaryToStringA(bytes, (DWORD)length, CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, NULL, &encoded)) {
        return NULL;
    }
    char *base64 = (char *)malloc(encoded);
    size_t need = (size_t)encoded + 512;
    char *content = (char *)malloc(need);
    wchar_t *answer = NULL;
    if (base64 && content &&
        CryptBinaryToStringA(bytes, (DWORD)length, CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, base64, &encoded)) {
        sprintf_s(content, need,
                  "[{\"type\":\"text\",\"text\":\"Write every piece of text in this picture exactly, row by row, "
                  "including tables. Then one short sentence about any drawing.\"},"
                  "{\"type\":\"image_url\",\"image_url\":{\"url\":\"data:image/%s;base64,%s\"}}]",
                  jpeg ? "jpeg" : "png", base64);
        answer = Chat(content, 400);
    }
    free(base64);
    free(content);
    return answer;
}

static void OnPicture(void *context, const BYTE *bytes, size_t length, BOOL jpeg)
{
    Reading *reading = (Reading *)context;
    BYTE hash[32];
    if (g_stop || length > MAX_PICTURE_BYTES || !UpdateHashBytes(bytes, length, hash)) return;
    wchar_t folder[MAX_PATH], path[MAX_PATH], name[65];
    swprintf(folder, MAX_PATH, L"%ls\\pictures", g_folder);
    CreateDirectoryW(folder, NULL);
    for (int i = 0; i < 32; ++i) _snwprintf_s(name + i * 2, 3, _TRUNCATE, L"%02x", hash[i]);
    const wchar_t *kind = reading->vision ? L"txt" : L"ocr2.txt";
    _snwprintf_s(path, MAX_PATH, _TRUNCATE, L"%ls\\%ls.%ls", folder, name, kind);
    wchar_t file[80];
    _snwprintf_s(file, 80, _TRUNCATE, L"%ls.%ls", name, kind);
    Seen(file);
    wchar_t *text = ReadTextFile(path);
    if (!text) {
        Post(WM_AI_STATUS, L"Reading a picture in your notes...");
        text = reading->vision ? AskPicture(bytes, length, jpeg) : OcrRead(bytes, length);
        if (text && wcslen(text) > 2500) text[2500] = L'\0'; /* fits the cache file in any language */
        if (text) {
            AcquireSRWLockExclusive(&g_cache_lock);
            if (reading->forgets == g_forgets) WriteTextFile(path, text);
            ReleaseSRWLockExclusive(&g_cache_lock);
        }
    }
    if (!text) reading->failed = TRUE;
    if (!text || !text[0]) {
        free(text);
        return;
    }
    size_t had = reading->text ? wcslen(reading->text) : 0, need = had + wcslen(text) + 32;
    wchar_t *joined = (wchar_t *)realloc(reading->text, need * sizeof(wchar_t));
    if (joined) {
        _snwprintf_s(joined + had, need - had, _TRUNCATE, L"\nText in a picture: %ls", text);
        reading->text = joined;
    }
    free(text);
}

/* A picture of a note since deleted, trashed or locked leaves no text behind. */
static void ForgetUnseen(void)
{
    wchar_t mask[MAX_PATH], path[MAX_PATH];
    swprintf(mask, MAX_PATH, L"%ls\\pictures\\*.txt", g_folder);
    WIN32_FIND_DATAW found;
    HANDLE find = FindFirstFileW(mask, &found);
    if (find == INVALID_HANDLE_VALUE) return;
    do {
        BOOL seen = FALSE;
        for (int i = 0; i < g_seen_count && !seen; ++i) seen = _wcsicmp(g_seen[i], found.cFileName) == 0;
        if (!seen) {
            _snwprintf_s(path, MAX_PATH, _TRUNCATE, L"%ls\\pictures\\%ls", g_folder, found.cFileName);
            DeleteFileW(path);
        }
    } while (FindNextFileW(find, &found));
    FindClose(find);
}

/* ---- One question */

static void AddSource(Job *job, const AskNote *note, const wchar_t *answer)
{
    for (int i = 0; i < job->sources; ++i) {
        if (job->source_id[i] == note->id) return;
    }
    if (job->sources == SOURCES) return;
    job->source_id[job->sources] = note->id;
    job->source_title[job->sources] = _wcsdup(note->title && note->title[0] ? note->title : L"(untitled)");
    job->source_line[job->sources] = AskLine(note->text, job->question, answer);
    ++job->sources;
}

/* Sends one message of plain text to the AI. */
static wchar_t *Say(const wchar_t *prompt, int max_tokens)
{
    char *escaped = prompt ? AskJsonEscape(prompt) : NULL;
    wchar_t *answer = NULL;
    if (escaped) {
        size_t need = strlen(escaped) + 3;
        char *content = (char *)malloc(need);
        if (content) {
            sprintf_s(content, need, "\"%s\"", escaped);
            answer = Chat(content, max_tokens);
            free(content);
        }
    }
    free(escaped);
    return answer;
}

static DWORD WINAPI Work(void *param)
{
    Job *job = (Job *)param;
    AskNote *notes = (AskNote *)calloc((size_t)job->count + 1, sizeof(AskNote));
    if (!notes) return 0;
    BOOL vision = AiHasVision(g_folder), pictures = vision || OcrAvailable();
    g_seen_count = 0;
    for (int i = 0; i < job->count && !g_stop; ++i) {
        AiNote *from = &job->notes[i];
        if (pictures && from->pictures) {
            SendMessageW(g_messages, WM_AI_CONTENTS, 0, (LPARAM)from);
        }
        if (pictures && from->rtf) {
            Reading reading = { 0 };
            reading.vision = vision;
            reading.forgets = job->forgets;
            int first = g_seen_count;
            AskRtfPictures(from->rtf, from->rtf_length, OnPicture, &reading);
            if (!reading.failed && !g_stop) Remember(from, &reading, first);
            if (reading.text) AddPictureText(from, reading.text);
            free(reading.text);
            free(from->rtf); /* one note's pictures in memory at a time */
            from->rtf = NULL;
        } else if (pictures) {
            const Known *known = FindKnown(from->id);
            if (known && known->stamp == from->stamp) {
                for (int n = 0; n < known->count; ++n) Seen(known->names[n]);
                if (known->text) AddPictureText(from, known->text);
            }
        }
        AskRemoveOrders(from->text);
        AskRemoveOrders(from->title);
        notes[i].id = from->id;
        notes[i].title = from->title;
        notes[i].text = from->text;
    }

    if (g_stop) { /* not every picture was looked at, so none is forgotten */
        free(notes);
        PostMessageW(g_messages, WM_AI_ANSWER, 0, (LPARAM)job);
        return 0;
    }
    if (pictures) ForgetUnseen();

    AskPart parts[ASK_PARTS];
    int found = AskSelect(notes, job->count, job->question, parts);
    if (!found) {
        job->answer = _wcsdup(Tr(L"I could not find that in your notes."));
        job->state = L"No note mentions what you asked about.";
    } else {
        Post(WM_AI_STATUS, L"Thinking...");
        wchar_t *prompt = AskPrompt(notes, parts, found, job->question);
        wchar_t *answer = prompt ? Say(prompt, AskTokens(job->question)) : NULL;
        free(prompt);
        /* Before giving up: the note may say it in other words. Search once more with the AI's. */
        if (answer && AskIsRefusal(answer)) {
            wchar_t *ask = AskWordsPrompt(job->question);
            wchar_t *words = ask ? Say(ask, 60) : NULL;
            AskPart again[ASK_PARTS];
            int more = words ? AskSelectMore(notes, job->count, job->question, words, again) : 0;
            wchar_t *second = more ? AskPrompt(notes, again, more, job->question) : NULL;
            wchar_t *better = second ? Say(second, AskTokens(job->question)) : NULL;
            if (better && !AskIsRefusal(better)) {
                AskFreeParts(parts, found);
                memcpy(parts, again, sizeof(parts));
                found = more;
                free(answer);
                answer = better;
            } else {
                AskFreeParts(again, more);
                free(better);
            }
            free(second);
            free(words);
            free(ask);
        }
        if (!answer) {
            job->answer = _wcsdup(Tr(L"The AI did not answer. Open Connection to see what happened."));
            job->state = L"";
        } else {
            int source = -1;
            AskVerdict verdict = AskCheck(notes, parts, found, job->question, answer, &source);
            job->answer = answer;
            /* The figures are in a note, but are they about what was asked? A second look can only
             * take the "From this note" away; the answer itself stays. */
            if (verdict == ASK_CONFIRMED) {
                wchar_t *ask = AskVerifyPrompt(notes[parts[source].note].title, parts[source].text,
                                               job->question, answer);
                wchar_t *reply = ask ? Say(ask, 4) : NULL;
                if (reply && AskSaysNo(reply)) verdict = ASK_UNCONFIRMED;
                free(reply);
                free(ask);
            }
            if (verdict == ASK_CONFIRMED) {
                job->state = L"From this note, please check:";
                AddSource(job, &notes[parts[source].note], answer);
            } else {
                job->state = verdict == ASK_WORKED_OUT ? L"Worked out by the AI. Please check it yourself."
                           : verdict == ASK_NOT_FOUND ? L"The closest notes:"
                           : L"Not confirmed: no note says exactly this. Please check it yourself.";
                if (verdict == ASK_NOT_FOUND) {
                    free(job->answer);
                    job->answer = _wcsdup(Tr(L"I could not find that in your notes."));
                }
                for (int i = 0; i < found; ++i) AddSource(job, &notes[parts[i].note], verdict == ASK_NOT_FOUND ? NULL : answer);
            }
        }
        AskFreeParts(parts, found);
    }
    free(notes);
    PostMessageW(g_messages, WM_AI_ANSWER, 0, (LPARAM)job);
    return 0;
}

static void FreeJob(Job *job)
{
    if (!job) return;
    for (int i = 0; i < job->count; ++i) {
        free(job->notes[i].title);
        free(job->notes[i].text);
        free(job->notes[i].rtf);
    }
    for (int i = 0; i < job->sources; ++i) {
        free(job->source_title[i]);
        free(job->source_line[i]);
    }
    free(job->notes);
    free(job->question);
    free(job->answer);
    free(job);
}

/* ---- The Ask window --------------------------------------------------------- */

static BOOL Ready(void)
{
    return g_enabled && AiInstalled(g_folder);
}

static void SetItem(int id, const wchar_t *text)
{
    SetWindowTextW(GetDlgItem(g_ask, id), text);
}

#define ID_ANSWER 101
#define ID_STATE 102

static void ShowSources(const Job *job)
{
    for (int i = 0; i < SOURCES; ++i) {
        HWND link = GetDlgItem(g_ask, ID_SOURCE + i);
        BOOL used = job && i < job->sources;
        g_shown_id[i] = used ? job->source_id[i] : NULL;
        free(g_shown_line[i]);
        g_shown_line[i] = used && job->source_line[i] ? _wcsdup(job->source_line[i]) : NULL;
        /* a note's title is the user's own words: not translated */
        SendMessageW(link, WM_SETTEXT, 0, (LPARAM)(used && job->source_title[i] ? job->source_title[i] : L""));
        ShowWindow(link, used ? SW_SHOW : SW_HIDE);
        InvalidateRect(link, NULL, TRUE);
    }
}

/* What the window says when it opens, or when Settings change under it. */
static void ShowReadiness(void)
{
    if (!g_ask) return;
    BOOL ready = Ready();
    EnableWindow(GetDlgItem(g_ask, ID_QUESTION), ready);
    EnableWindow(GetDlgItem(g_ask, ID_ASK), ready && !g_worker);
    ShowWindow(GetDlgItem(g_ask, ID_OPEN_SETTINGS), ready ? SW_HIDE : SW_SHOW);
    if (!ready) {
        SetItem(ID_ANSWER, AiInstalled(g_folder) ? L"The AI is turned off. Turn it on in Settings."
                                                 : L"The AI is not on this PC yet. Get it in Settings.");
        SetItem(ID_STATE, L"");
        ShowSources(NULL);
    } else if (!g_worker) {
        wchar_t shown[96];
        GetDlgItemTextW(g_ask, ID_STATE, shown, 96);
        if (!shown[0]) SetItem(ID_ANSWER, L"");
    }
}

static void RefreshPage(void);

static void CancelQuestion(void)
{
    if (!g_worker) return;
    InterlockedExchange(&g_stop, 1);
    EngineCancel(TRUE);
}

static void StartQuestion(void)
{
    if (g_worker || !Ready()) return;
    HWND edit = GetDlgItem(g_ask, ID_QUESTION);
    int length = GetWindowTextLengthW(edit);
    if (length <= 0 || length > 500) return;
    Job *job = (Job *)calloc(1, sizeof(Job));
    if (!job) return;
    job->question = (wchar_t *)calloc((size_t)length + 1, sizeof(wchar_t));
    if (!job->question) {
        free(job);
        return;
    }
    GetWindowTextW(edit, job->question, length + 1);
    job->forgets = g_forgets;
    InterlockedExchange(&g_stop, 0);
    EngineCancel(FALSE);
    job->count = g_host.collect(&job->notes);
    g_trace[0] = L'\0';
    SetDlgItemTextW(g_ask, ID_TRACE, L"");
    ShowSources(NULL);
    SetItem(ID_ANSWER, L"Thinking...");
    SetItem(ID_STATE, L"The first answer takes longer while the AI starts.");
    g_job = job;
    g_worker = CreateThread(NULL, 0, Work, job, 0, NULL);
    if (!g_worker) {
        g_job = NULL;
        FreeJob(job);
        SetItem(ID_ANSWER, L"");
    }
    EnableWindow(GetDlgItem(g_ask, ID_ASK), g_worker == NULL);
    ShowWindow(GetDlgItem(g_ask, ID_STOP_ASK), g_worker ? SW_SHOW : SW_HIDE);
    RefreshPage();
}

static HWND Control(HWND parent, const wchar_t *kind, const wchar_t *text, DWORD style, int x, int y, int w, int h,
                    int id, HFONT font)
{
    HWND control = CreateWindowExW(wcscmp(kind, L"EDIT") == 0 ? WS_EX_CLIENTEDGE : 0, kind, text,
                                   WS_CHILD | WS_VISIBLE | style, x, y, w, h, parent, (HMENU)(INT_PTR)id,
                                   g_host.instance, NULL);
    if (control && font) SendMessageW(control, WM_SETFONT, (WPARAM)font, TRUE);
    return control;
}

static LRESULT ColorStatic(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    LRESULT brush = g_host.color(message, (HDC)wparam);
    int id = GetDlgCtrlID((HWND)lparam);
    BOOL link = (id >= ID_SOURCE && id < ID_SOURCE + SOURCES) || id == ID_CONNECTION;
    if (link || id == ID_STATE) {
        if (!brush) {
            SetBkMode((HDC)wparam, TRANSPARENT);
            brush = (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
        }
        SetTextColor((HDC)wparam, link ? (g_host.dark() ? RGB(120, 180, 255) : RGB(0, 90, 190))
                                       : (g_host.dark() ? RGB(160, 160, 160) : RGB(100, 100, 100)));
        return brush;
    }
    return brush ? brush : DefWindowProcW(window, message, wparam, lparam);
}

static LRESULT CALLBACK AskProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    switch (message) {
    case WM_ERASEBKGND:
        if (g_host.erase(window, (HDC)wparam)) return 1;
        break;
    case WM_CTLCOLORSTATIC:
        return ColorStatic(window, message, wparam, lparam);
    case WM_CTLCOLORBTN:
    case WM_CTLCOLOREDIT: {
        LRESULT brush = g_host.color(message, (HDC)wparam);
        if (brush) return brush;
        break;
    }
    case WM_COMMAND: {
        int id = LOWORD(wparam);
        if (id == ID_ASK) StartQuestion();
        else if (id == ID_STOP_ASK) CancelQuestion();
        else if (id == IDCANCEL) DestroyWindow(window);
        else if (id >= ID_SOURCE && id < ID_SOURCE + SOURCES && HIWORD(wparam) == STN_CLICKED) {
            if (g_shown_id[id - ID_SOURCE]) g_host.open_note(g_shown_id[id - ID_SOURCE], g_shown_line[id - ID_SOURCE]);
        } else if (id == ID_CONNECTION && HIWORD(wparam) == STN_CLICKED) {
            HWND trace = GetDlgItem(window, ID_TRACE);
            ShowWindow(trace, IsWindowVisible(trace) ? SW_HIDE : SW_SHOW);
        } else if (id == ID_OPEN_SETTINGS) {
            g_host.open_settings();
            ShowReadiness();
        }
        return 0;
    }
    case WM_SETCURSOR: {
        int id = GetDlgCtrlID((HWND)wparam);
        if ((id >= ID_SOURCE && id < ID_SOURCE + SOURCES) || id == ID_CONNECTION) {
            SetCursor(LoadCursorW(NULL, IDC_HAND));
            return TRUE;
        }
        break;
    }
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        CancelQuestion();
        g_ask = NULL;
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

static BOOL Register(const wchar_t *name, WNDPROC proc)
{
    WNDCLASSEXW window_class = { sizeof(window_class) };
    window_class.lpfnWndProc = proc;
    window_class.hInstance = g_host.instance;
    window_class.hCursor = LoadCursorW(NULL, IDC_ARROW);
    window_class.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    window_class.lpszClassName = name;
    return RegisterClassExW(&window_class) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
}

void AiUiOpenAsk(void)
{
    if (g_ask) {
        ShowReadiness();
        ShowWindow(g_ask, SW_SHOWNORMAL);
        SetForegroundWindow(g_ask);
        return;
    }
    if (!Register(L"NotedAskWindow", AskProc)) return;
    RECT frame = { 0, 0, 560, 470 };
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRectEx(&frame, style, FALSE, 0);
    int width = frame.right - frame.left, height = frame.bottom - frame.top;
    RECT bounds;
    GetWindowRect(g_host.manager, &bounds);
    g_ask = CreateWindowExW(0, L"NotedAskWindow", L"Ask your notes", style,
                            bounds.left + (bounds.right - bounds.left - width) / 2,
                            bounds.top + (bounds.bottom - bounds.top - height) / 2, width, height, g_host.manager,
                            NULL, g_host.instance, NULL);
    if (!g_ask) return;
    LPARAM icon = SendMessageW(g_host.manager, WM_GETICON, ICON_SMALL, 0);
    if (!icon) icon = (LPARAM)GetClassLongPtrW(g_host.manager, GCLP_HICONSM);
    if (!icon) icon = (LPARAM)GetClassLongPtrW(g_host.manager, GCLP_HICON);
    SendMessageW(g_ask, WM_SETICON, ICON_SMALL, icon);
    HFONT font = g_host.font;
    HWND edit = Control(g_ask, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, 16, 16, 428, 28, ID_QUESTION, font);
    SendMessageW(edit, EM_SETCUEBANNER, TRUE, (LPARAM)Tr(L"Ask a question about your notes"));
    SendMessageW(edit, EM_SETLIMITTEXT, 500, 0);
    Control(g_ask, L"BUTTON", L"Ask", WS_TABSTOP | BS_DEFPUSHBUTTON, 454, 15, 90, 30, ID_ASK, font);
    Control(g_ask, L"STATIC", L"", SS_EDITCONTROL | SS_NOPREFIX, 16, 60, 528, 92, ID_ANSWER, font);
    Control(g_ask, L"STATIC", L"", SS_NOPREFIX, 16, 160, 528, 38, ID_STATE, font);
    for (int i = 0; i < SOURCES; ++i) {
        HWND link = Control(g_ask, L"STATIC", L"", SS_NOTIFY | SS_NOPREFIX | SS_ENDELLIPSIS, 28, 202 + i * 26, 500, 22,
                            ID_SOURCE + i, g_link_font);
        ShowWindow(link, SW_HIDE);
    }
    Control(g_ask, L"STATIC", L"Connection", SS_NOTIFY, 16, 290, 200, 22, ID_CONNECTION, g_link_font);
    HWND trace = Control(g_ask, L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL, 16, 318, 528,
                         104, ID_TRACE, font);
    SetWindowTextW(trace, g_trace);
    ShowWindow(trace, SW_HIDE);
    Control(g_ask, L"BUTTON", L"Open Settings", WS_TABSTOP, 16, 434, 160, 28, ID_OPEN_SETTINGS, font);
    HWND stop = Control(g_ask, L"BUTTON", L"Stop", WS_TABSTOP, 454, 286, 90, 28, ID_STOP_ASK, font);
    ShowWindow(stop, g_worker ? SW_SHOW : SW_HIDE);
    g_host.theme(g_ask);
    ShowReadiness();
    if (g_worker) SetItem(ID_ANSWER, L"Thinking...");
    ShowWindow(g_ask, SW_SHOW);
    SetFocus(edit);
}

BOOL AiUiMessage(MSG *message)
{
    return g_ask && IsDialogMessageW(g_ask, message);
}

/* ---- The download bar ------------------------------------------------------- */

static LRESULT CALLBACK BarProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    switch (message) {
    case WM_ERASEBKGND:
        if (g_host.erase(window, (HDC)wparam)) return 1;
        break;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN: {
        LRESULT brush = g_host.color(message, (HDC)wparam);
        if (brush) return brush;
        break;
    }
    case WM_COMMAND:
        if (LOWORD(wparam) == ID_STOP) {
            AiProgress progress;
            AiGetProgress(&progress);
            if (progress.active) AiStopDownload();
            else AiDismiss();
            SendMessageW(g_messages, WM_TIMER, TIMER_PROGRESS, 0);
        }
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

#define BAR_HEIGHT 112

static void UpdateBar(const AiProgress *progress)
{
    if (!g_bar) return;
    wchar_t amount[64] = L"";
    HWND title = GetDlgItem(g_bar, 1), text = GetDlgItem(g_bar, 2), meter = GetDlgItem(g_bar, 3);
    if (progress->failed) {
        SetWindowTextW(title, progress->message);
        SetWindowTextW(GetDlgItem(g_bar, ID_STOP), L"OK");
    } else {
        SetWindowTextW(title, L"Downloading the AI");
        SetWindowTextW(GetDlgItem(g_bar, ID_STOP), L"Stop");
        swprintf_s(amount, _countof(amount), L"%.1f GB / %.1f GB", progress->done / 1e9, progress->total / 1e9);
    }
    wchar_t old[64];
    GetWindowTextW(text, old, 64);
    if (wcscmp(old, amount) != 0) SendMessageW(text, WM_SETTEXT, 0, (LPARAM)amount), InvalidateRect(text, NULL, TRUE);
    ShowWindow(meter, progress->failed ? SW_HIDE : SW_SHOWNA);
    SendMessageW(meter, PBM_SETPOS, progress->total ? (WPARAM)(progress->done * 1000 / progress->total) : 0, 0);
}

int AiUiLayout(int x, int bottom, int width)
{
    AiProgress progress;
    AiGetProgress(&progress);
    if (!g_bar) return 0;
    if (!progress.active && !progress.failed) {
        ShowWindow(g_bar, SW_HIDE);
        return 0;
    }
    int height = BAR_HEIGHT;
    MoveWindow(g_bar, x, bottom - height, width, height, TRUE);
    MoveWindow(GetDlgItem(g_bar, 1), 0, 0, width, progress.failed ? 68 : 22, TRUE);
    MoveWindow(GetDlgItem(g_bar, 2), 0, 24, width, 20, TRUE);
    MoveWindow(GetDlgItem(g_bar, 3), 0, 48, width, 14, TRUE);
    MoveWindow(GetDlgItem(g_bar, ID_STOP), 0, 74, 90, 28, TRUE);
    UpdateBar(&progress);
    ShowWindow(g_bar, SW_SHOWNA);
    return height + 6;
}

/* ---- The Settings page ------------------------------------------------------ */

static void RefreshPage(void)
{
    if (!g_page[0] || !IsWindow(g_page[0])) return;
    BOOL installed = AiInstalled(g_folder), vision = AiHasVision(g_folder);
    AiProgress progress;
    AiGetProgress(&progress);
    BOOL shown = IsWindowVisible(g_page[0]);
    SendMessageW(g_page[1], BM_SETCHECK, g_enabled ? BST_CHECKED : BST_UNCHECKED, 0);
    SetWindowTextW(g_page[2], progress.active ? L"Downloading. The progress is under the list of groups."
                   : progress.failed ? progress.message
                   : !installed ? L"Answers questions from your notes. Nothing leaves this PC."
                   : vision ? L"The AI is ready, with picture reading. It runs on this PC only."
                   : L"The AI is ready. It runs on this PC only.");
    SetWindowTextW(g_page[3], !installed ? L"Get the AI (about 3.1 GB)"
                   : vision ? L"Remove picture reading" : L"Add picture reading (about 0.7 GB)");
    EnableWindow(g_page[3], !progress.active && !g_worker); /* not while a question is running */
    ShowWindow(g_page[4], shown && installed ? SW_SHOW : SW_HIDE);
    EnableWindow(g_page[4], !progress.active && !g_worker);
    InvalidateRect(GetParent(g_page[0]), NULL, TRUE);
}

int AiUiCreatePage(HWND settings, HWND *controls)
{
    g_page[0] = Control(settings, L"STATIC", L"Ask your notes", 0, 182, 14, 500, 28, 0, g_host.title_font);
    g_page[1] = Control(settings, L"BUTTON", L"Use the AI (on this PC only; locked notes are left out)",
                        WS_TABSTOP | BS_AUTOCHECKBOX, 182, 56, 530, 26, ID_AI_USE, g_host.font);
    g_page[2] = Control(settings, L"STATIC", L"", 0, 182, 92, 530, 44, 0, g_host.font);
    g_page[3] = Control(settings, L"BUTTON", L"", WS_TABSTOP, 182, 144, 320, 32, ID_AI_GET, g_host.font);
    g_page[4] = Control(settings, L"BUTTON", L"Remove the AI", WS_TABSTOP, 182, 186, 320, 32, ID_AI_REMOVE,
                        g_host.font);
    for (int i = 0; i < AI_PAGE_CONTROLS; ++i) {
        controls[i] = g_page[i];
        ShowWindow(g_page[i], SW_HIDE);
    }
    RefreshPage();
    return AI_PAGE_CONTROLS;
}

/* The page was just switched to: Remove is shown only when there is something to remove. */
void AiUiPageShown(void)
{
    RefreshPage();
}

void AiUiSettingsClosed(void)
{
    memset(g_page, 0, sizeof(g_page));
}

static void SetEnabled(BOOL enabled)
{
    g_enabled = enabled;
    WritePrivateProfileStringW(L"AI", L"Enabled", enabled ? L"1" : L"0", g_settings);
    if (!enabled) {
        CancelQuestion();
        EngineStop(); /* the AI is off: its memory is given back */
    }
}

void AiUiSettingsCommand(int id)
{
    AiProgress progress;
    AiGetProgress(&progress);
    if (id == ID_AI_USE) {
        SetEnabled(SendMessageW(g_page[1], BM_GETCHECK, 0, 0) == BST_CHECKED);
    } else if (id == ID_AI_GET && !progress.active && !g_worker) {
        if (AiInstalled(g_folder) && AiHasVision(g_folder)) {
            EngineStop();
            AiRemoveVision(g_folder);
        } else if (AiStartDownload(g_folder, AiInstalled(g_folder) ? AI_GET_VISION : AI_GET_AI)) {
            g_was_downloading = TRUE;
            SetTimer(g_messages, TIMER_PROGRESS, 500, NULL);
        }
        g_host.relayout();
    } else if (id == ID_AI_REMOVE && !progress.active && !g_worker) {
        if (MessageBoxW(GetParent(g_page[0]), L"Remove the AI from this PC? Your notes are not touched.",
                        L"Ask your notes", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES ||
            g_worker) { /* a question started while the box was open */
            return;
        }
        EngineStop();
        AiRemove(g_folder);
        SetEnabled(FALSE);
    }
    RefreshPage();
    ShowReadiness();
}

/* ---- Start, stop and the worker's messages ---------------------------------- */

static LRESULT CALLBACK MessagesProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    switch (message) {
    case WM_TIMER:
        if (wparam == TIMER_IDLE) {
            EngineIdle();
        } else if (wparam == TIMER_PROGRESS) {
            AiProgress progress;
            AiGetProgress(&progress);
            static BOOL bar_shown;
            BOOL want = progress.active || progress.failed;
            if (want != bar_shown) {
                bar_shown = want;
                g_host.relayout();
            } else {
                UpdateBar(&progress);
            }
            if (g_was_downloading && !progress.active) {
                /* finished: a whole AI switches itself on */
                g_was_downloading = FALSE;
                if (!progress.failed && progress.done >= progress.total && AiInstalled(g_folder)) {
                    if (progress.what == AI_GET_AI) {
                        EngineStop();
                        SetEnabled(TRUE); /* picture reading alone leaves the user's choice as it is */
                    } else if (g_worker) {
                        g_restart_engine = TRUE;
                    } else {
                        EngineStop();
                    }
                }
                g_host.relayout();
                RefreshPage();
                ShowReadiness();
            }
            if (!progress.active && !progress.failed) KillTimer(window, TIMER_PROGRESS);
        }
        return 0;
    case WM_AI_CONTENTS: {
        AiNote *note = (AiNote *)lparam;
        if (!g_stop && !g_host.contents(note->id, &note->rtf, &note->rtf_length)) note->rtf = NULL;
        return 0;
    }
    case WM_AI_STATUS:
        if (g_ask) SetItem(ID_STATE, (const wchar_t *)lparam);
        free((void *)lparam);
        return 0;
    case WM_AI_TRACE:
        if (wcslen(g_trace) + wcslen((const wchar_t *)lparam) + 3 < _countof(g_trace)) {
            wcscat_s(g_trace, _countof(g_trace), (const wchar_t *)lparam);
            wcscat_s(g_trace, _countof(g_trace), L"\r\n");
            if (g_ask) SendMessageW(GetDlgItem(g_ask, ID_TRACE), WM_SETTEXT, 0, (LPARAM)g_trace);
        }
        free((void *)lparam);
        return 0;
    case WM_AI_ANSWER: {
        Job *job = (Job *)lparam;
        if (g_worker) {
            WaitForSingleObject(g_worker, INFINITE);
            CloseHandle(g_worker);
            g_worker = NULL;
        }
        g_job = NULL;
        if (g_restart_engine) {
            g_restart_engine = FALSE;
            EngineStop();
        }
        if (job->forgets != g_forgets) ForgetKnown();
        /* stopped, or a note was locked since: nothing of it is shown */
        BOOL dropped = g_stop || job->forgets != g_forgets;
        RefreshPage();
        if (g_ask) {
            SendMessageW(GetDlgItem(g_ask, ID_ANSWER), WM_SETTEXT, 0,
                         (LPARAM)(!dropped && job->answer ? job->answer : L""));
            InvalidateRect(g_ask, NULL, TRUE);
            SetItem(ID_STATE, !dropped && job->state ? job->state : L"");
            ShowSources(dropped ? NULL : job);
            ShowWindow(GetDlgItem(g_ask, ID_STOP_ASK), SW_HIDE);
            EnableWindow(GetDlgItem(g_ask, ID_ASK), Ready());
        }
        FreeJob(job);
        return 0;
    }
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

void AiUiStart(const AiHost *host)
{
    g_host = *host;
    wcscpy_s(g_folder, MAX_PATH, host->folder);
    wcscpy_s(g_settings, MAX_PATH, host->settings_path);
    g_enabled = GetPrivateProfileIntW(L"AI", L"Enabled", 0, g_settings) != 0;
    INITCOMMONCONTROLSEX controls = { sizeof(controls), ICC_PROGRESS_CLASS };
    InitCommonControlsEx(&controls);
    EngineInit(g_folder, TraceLine);

    LOGFONTW link;
    if (GetObjectW(host->font, sizeof(link), &link)) {
        link.lfUnderline = TRUE;
        g_link_font = CreateFontIndirectW(&link);
    }
    if (Register(L"NotedAiMessages", MessagesProc)) {
        g_messages = CreateWindowExW(0, L"NotedAiMessages", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, host->instance,
                                     NULL);
        SetTimer(g_messages, TIMER_IDLE, 15000, NULL);
    }
    if (Register(L"NotedAiBar", BarProc)) {
        g_bar = CreateWindowExW(0, L"NotedAiBar", L"", WS_CHILD | WS_CLIPCHILDREN, 0, 0, 0, 0, host->manager, NULL,
                                host->instance, NULL);
        Control(g_bar, L"STATIC", L"", 0, 0, 0, 0, 0, 1, host->font);
        Control(g_bar, L"STATIC", L"", 0, 0, 0, 0, 0, 2, host->font);
        HWND meter = CreateWindowExW(0, PROGRESS_CLASSW, L"", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, g_bar,
                                     (HMENU)(INT_PTR)3, host->instance, NULL);
        SendMessageW(meter, PBM_SETRANGE32, 0, 1000);
        Control(g_bar, L"BUTTON", L"Stop", 0, 0, 0, 0, 0, ID_STOP, host->font);
        g_host.theme(g_bar);
    }
}

void AiUiStop(void)
{
    AiStopDownload();
    InterlockedExchange(&g_stop, 1);
    EngineShutdown();
    if (g_worker) {
        /* the worker may be waiting for a note's contents: sent messages are still answered */
        ULONGLONG until = GetTickCount64() + 15000;
        while (GetTickCount64() < until &&
               MsgWaitForMultipleObjects(1, &g_worker, FALSE, 1000, QS_SENDMESSAGE) != WAIT_OBJECT_0) {
            MSG message;
            PeekMessageW(&message, NULL, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
        }
        CloseHandle(g_worker);
        g_worker = NULL;
        g_job = NULL; /* its message will not be read any more */
    }
}

void AiUiForgetPictures(void)
{
    AcquireSRWLockExclusive(&g_cache_lock);
    ++g_forgets;
    if (g_folder[0]) AiForgetPictures(g_folder);
    ReleaseSRWLockExclusive(&g_cache_lock);
    if (!g_worker) ForgetKnown();
    if (g_ask) { /* an answer on screen may have come from the note just locked */
        SetItem(ID_ANSWER, L"");
        SetItem(ID_STATE, L"");
        ShowSources(NULL);
    }
}

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdlib.h>
#include <shellapi.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "crash_report.h"

#define REPORT_FILE L"crash-report.txt"
#define MAX_FRAMES 16
#define MAX_REPORT 3000 /* characters kept: a link to GitHub cannot be much longer than that */

static wchar_t g_file[MAX_PATH];
static BOOL g_portable;
static BOOL g_installed;
static char g_header[512];  /* "Version: ...", "Edition: ...", "Windows: ..." */
static char g_windows[96];  /* "Windows 11 (build 26300)" for the form */
static volatile LONG g_inside;

/* ---- what we know about this computer ------------------------------------ */
static void FindWindowsVersion(void)
{
    typedef LONG (WINAPI *RtlGetVersionFn)(OSVERSIONINFOW *);
    OSVERSIONINFOW info;
    memset(&info, 0, sizeof(info));
    info.dwOSVersionInfoSize = sizeof(info);
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    RtlGetVersionFn get = ntdll ? (RtlGetVersionFn)(void *)GetProcAddress(ntdll, "RtlGetVersion") : NULL;
    if (get && get(&info) == 0) {
        _snprintf_s(g_windows, sizeof(g_windows), _TRUNCATE, "Windows %s (build %lu)",
                    info.dwBuildNumber >= 22000 ? "11" : "10", (unsigned long)info.dwBuildNumber);
    } else {
        _snprintf_s(g_windows, sizeof(g_windows), _TRUNCATE, "Windows");
    }
}

static void NarrowVersion(char *out, size_t capacity)
{
    size_t i = 0;
    for (const wchar_t *v = NOTED_VERSION_TEXT; *v && i + 1 < capacity; ++v) out[i++] = (char)*v;
    out[i] = 0;
}

/* "Noted.exe+0x1a2b" for an address; system libraries by their own name. */
static void DescribeAddress(unsigned long long address, char *out, size_t capacity)
{
    HMODULE module = NULL;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCWSTR)(ULONG_PTR)address, &module) && module) {
        char name[64] = "unknown";
        if (module == GetModuleHandleW(NULL)) {
            _snprintf_s(name, sizeof(name), _TRUNCATE, "%s", g_portable ? "Noted-Portable.exe" : "Noted.exe");
        } else {
            wchar_t path[MAX_PATH];
            DWORD length = GetModuleFileNameW(module, path, MAX_PATH);
            if (length > 0 && length < MAX_PATH) {
                const wchar_t *base = wcsrchr(path, L'\\');
                base = base ? base + 1 : path;
                size_t i = 0;
                for (; base[i] && i + 1 < sizeof(name); ++i) {
                    name[i] = (base[i] < 128 && base[i] >= 32) ? (char)base[i] : '?';
                }
                name[i] = 0;
            }
        }
        _snprintf_s(out, capacity, _TRUNCATE, "%s+0x%llx", name,
                    address - (unsigned long long)(ULONG_PTR)module);
    } else {
        _snprintf_s(out, capacity, _TRUNCATE, "unknown+0x%llx", address);
    }
}

static const char *ExceptionName(unsigned long code)
{
    switch (code) {
    case 0xC0000005: return "access violation";
    case 0xC00000FD: return "stack overflow";
    case 0xC0000094: return "divide by zero";
    case 0xC0000095: return "integer overflow";
    case 0xC000001D: return "illegal instruction";
    case 0xC0000096: return "privileged instruction";
    case 0xC0000409: return "stack buffer overrun or abort";
    case 0xC0000374: return "heap corruption";
    case 0xC0000017: return "no memory";
    case 0x80000003: return "breakpoint";
    case 0xC0000008: return "invalid handle";
    default: return "error";
    }
}

/* ---- writing the report ------------------------------------------------- */
static void WriteReport(unsigned long code, const void *address, const CONTEXT *context)
{
    static char text[2400]; /* static: the error handler should not ask for memory */
    int used = 0;
    SYSTEMTIME now;
    GetSystemTime(&now);
    used += _snprintf_s(text + used, sizeof(text) - used, _TRUNCATE, "%s", g_header);
    used += _snprintf_s(text + used, sizeof(text) - used, _TRUNCATE,
                        "Error: 0x%08lX (%s)\r\n", code, ExceptionName(code));
    char where[160];
    DescribeAddress((unsigned long long)(ULONG_PTR)address, where, sizeof(where));
    used += _snprintf_s(text + used, sizeof(text) - used, _TRUNCATE, "Where: %s\r\n", where);
#if defined(_M_X64) && defined(_MSC_VER)
    if (context) {
        CONTEXT walk = *context;
        used += _snprintf_s(text + used, sizeof(text) - used, _TRUNCATE, "Steps:\r\n");
        __try {
            for (int i = 0; i < MAX_FRAMES && walk.Rip; ++i) {
                DescribeAddress(walk.Rip, where, sizeof(where));
                used += _snprintf_s(text + used, sizeof(text) - used, _TRUNCATE, "  %s\r\n", where);
                DWORD64 base = 0;
                PRUNTIME_FUNCTION entry = RtlLookupFunctionEntry(walk.Rip, &base, NULL);
                if (!entry) break;
                PVOID handler_data = NULL;
                DWORD64 frame = 0;
                RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, walk.Rip, entry, &walk, &handler_data, &frame, NULL);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
#else
    (void)context;
#endif
    used += _snprintf_s(text + used, sizeof(text) - used, _TRUNCATE,
                        "Time (UTC): %04d-%02d-%02d %02d:%02d\r\n",
                        now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute);
    if (used < 0 || used > (int)sizeof(text) - 1) used = (int)strlen(text);

    HANDLE file = CreateFileW(g_file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(file, text, (DWORD)used, &written, NULL);
        CloseHandle(file);
    }
}

static LONG WINAPI OnUnhandledError(EXCEPTION_POINTERS *info)
{
    if (InterlockedExchange(&g_inside, 1) == 0 && g_installed && info && info->ExceptionRecord) {
        WriteReport(info->ExceptionRecord->ExceptionCode, info->ExceptionRecord->ExceptionAddress,
                    info->ContextRecord);
    }
    return EXCEPTION_EXECUTE_HANDLER; /* close quietly, as it always did */
}

void CrashReportWrite(unsigned long code, const void *address)
{
    if (g_installed) WriteReport(code, address, NULL);
}

void CrashReportInstall(const wchar_t *data_folder, BOOL portable)
{
    char version[32];
    if (!data_folder || !*data_folder) return;
    g_portable = portable;
    _snwprintf_s(g_file, MAX_PATH, _TRUNCATE, L"%s\\" REPORT_FILE, data_folder);
    FindWindowsVersion();
    NarrowVersion(version, sizeof(version));
    _snprintf_s(g_header, sizeof(g_header), _TRUNCATE,
                "Noted version: %s\r\nEdition: %s\r\nWindows: %s\r\n", version,
                portable ? "Portable" : "Installed", g_windows);
    g_installed = TRUE;
    SetUnhandledExceptionFilter(OnUnhandledError);
}

BOOL CrashReportPending(void)
{
    return g_installed && GetFileAttributesW(g_file) != INVALID_FILE_ATTRIBUTES;
}

void CrashReportDiscard(void)
{
    if (g_installed) DeleteFileW(g_file);
}

/* The saved report as text, cut to MAX_REPORT characters. */
static BOOL ReadSaved(wchar_t *text, size_t capacity)
{
    HANDLE file = CreateFileW(g_file, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    char raw[MAX_REPORT + 1];
    DWORD got = 0;
    BOOL ok = ReadFile(file, raw, MAX_REPORT, &got, NULL);
    CloseHandle(file);
    if (!ok || got == 0) return FALSE;
    size_t n = 0;
    for (DWORD i = 0; i < got && n + 1 < capacity; ++i) {
        unsigned char c = (unsigned char)raw[i];
        if (c == '\r') continue;
        text[n++] = (c == '\n' || (c >= 32 && c < 127)) ? (wchar_t)c : L'?';
    }
    text[n] = 0;
    return TRUE;
}

void CrashReportText(wchar_t *text, size_t capacity, BOOL with_crash)
{
    if (!text || capacity == 0) return;
    text[0] = 0;
    if (!g_installed) return;
    if (with_crash && ReadSaved(text, capacity)) return;
    char version[32];
    NarrowVersion(version, sizeof(version));
    _snwprintf_s(text, capacity, _TRUNCATE, L"Noted version: %S\nEdition: %s\nWindows: %S\n", version,
                 g_portable ? L"Portable" : L"Installed", g_windows);
}

/* ---- the link to GitHub ------------------------------------------------- */
size_t CrashReportEncode(const wchar_t *text, char *out, size_t capacity)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t used = 0;
    if (!out || capacity == 0) return 0;
    char utf8[8];
    for (; text && *text; ++text) {
        unsigned count;
        wchar_t one[2] = { *text, 0 };
        int bytes = WideCharToMultiByte(CP_UTF8, 0, one, 1, utf8, (int)sizeof(utf8), NULL, NULL);
        if (bytes <= 0) continue;
        for (count = 0; count < (unsigned)bytes; ++count) {
            unsigned char c = (unsigned char)utf8[count];
            BOOL plain = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                         c == '-' || c == '_' || c == '.' || c == '~';
            if (used + (plain ? 1 : 3) + 1 > capacity) { out[used] = 0; return used; }
            if (plain) {
                out[used++] = (char)c;
            } else {
                out[used++] = '%';
                out[used++] = hex[c >> 4];
                out[used++] = hex[c & 15];
            }
        }
    }
    out[used] = 0;
    return used;
}

static BOOL AppendField(wchar_t *url, size_t capacity, const char *name, const wchar_t *value)
{
    static char encoded[9000];
    size_t length = wcslen(url);
    CrashReportEncode(value, encoded, sizeof(encoded));
    wchar_t piece[9100];
    _snwprintf_s(piece, _countof(piece), _TRUNCATE, L"%c%S=%S", wcschr(url, L'?') ? L'&' : L'?', name, encoded);
    if (length + wcslen(piece) + 1 > capacity) return FALSE;
    wcscat_s(url, capacity, piece);
    return TRUE;
}

BOOL CrashReportBugUrl(wchar_t *url, size_t capacity, BOOL with_crash)
{
    wchar_t windows[96], report[MAX_REPORT + 64], extra[MAX_REPORT + 128];
    if (!url || capacity < 200 || !g_installed) return FALSE;
    wcscpy_s(url, capacity, NOTED_ISSUES_URL L"?template=bug_report.yml");
    BOOL crash = with_crash && CrashReportPending();
    _snwprintf_s(windows, _countof(windows), _TRUNCATE, L"%S", g_windows);
    AppendField(url, capacity, "version", NOTED_VERSION_TEXT);
    AppendField(url, capacity, "edition",
                g_portable ? L"Portable (Noted-Portable.exe)" : L"Installed (Noted-Setup.exe)");
    AppendField(url, capacity, "windows", windows);
    if (crash && ReadSaved(report, _countof(report))) {
        AppendField(url, capacity, "title", L"Noted closed unexpectedly");
        AppendField(url, capacity, "what", L"Noted closed by itself. What I was doing just before: ");
        _snwprintf_s(extra, _countof(extra), _TRUNCATE, L"Report saved by Noted:\n```\n%s```", report);
        AppendField(url, capacity, "extra", extra);
    }
    return TRUE;
}

static BOOL OpenAddress(const wchar_t *url)
{
    return (INT_PTR)ShellExecuteW(NULL, L"open", url, NULL, NULL, SW_SHOWNORMAL) > 32;
}

BOOL CrashReportOpenBug(BOOL with_crash)
{
    static wchar_t url[8000];
    if (!CrashReportBugUrl(url, _countof(url), with_crash)) return FALSE;
    return OpenAddress(url);
}

BOOL CrashReportOpenIdea(void)
{
    return OpenAddress(NOTED_ISSUES_URL L"?template=idea.yml");
}

/* Running llama-server and talking to it. See ai_engine.h. */
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "ai_engine.h"
#include "ai_setup.h"

#define IDLE_MS (300 * 1000)
#define READY_MS (240 * 1000)
#define REPLY_MS (600 * 1000)
#define MOST_REPLY (8u << 20)
#define MOST_CORES 6 /* more are hardly faster, and the PC stays free for other work */

static CRITICAL_SECTION g_lock;
static wchar_t g_folder[MAX_PATH];
static EngineTrace g_trace;
static HANDLE g_process, g_job;
static int g_port;
static wchar_t g_key[49];
static ULONGLONG g_used;
static volatile LONG g_busy, g_closing, g_cancel;
static BOOL g_ready;          /* the running engine has answered that it is ready */
static wchar_t g_device[32];  /* what the running engine was started on */

static void Trace(const char *format, ...)
{
    char line[256];
    va_list values;
    va_start(values, format);
    _vsnprintf_s(line, sizeof(line), _TRUNCATE, format, values);
    va_end(values);
    if (g_trace) g_trace(line);
}

void EngineInit(const wchar_t *folder, EngineTrace trace)
{
    InitializeCriticalSection(&g_lock);
    wcscpy_s(g_folder, _countof(g_folder), folder);
    g_trace = trace;
}

static BOOL Running(void)
{
    return g_process && WaitForSingleObject(g_process, 0) == WAIT_TIMEOUT;
}

static void CloseEngine(void)
{
    if (g_process) {
        TerminateProcess(g_process, 0);
        WaitForSingleObject(g_process, 5000);
        CloseHandle(g_process);
        g_process = NULL;
    }
    if (g_job) {
        CloseHandle(g_job);
        g_job = NULL;
    }
}

void EngineStop(void)
{
    EnterCriticalSection(&g_lock);
    CloseEngine();
    LeaveCriticalSection(&g_lock);
}

void EngineCancel(BOOL cancel)
{
    InterlockedExchange(&g_cancel, cancel);
}

void EngineShutdown(void)
{
    InterlockedExchange(&g_closing, 1);
    EngineStop();
}

void EngineIdle(void)
{
    if (g_busy) return;
    EnterCriticalSection(&g_lock);
    if (g_process && GetTickCount64() - g_used > IDLE_MS) CloseEngine();
    LeaveCriticalSection(&g_lock);
}

static int FreePort(void)
{
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) return 0;
    int port = 0;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s != INVALID_SOCKET) {
        struct sockaddr_in address = { 0 };
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        int size = sizeof(address);
        if (bind(s, (struct sockaddr *)&address, size) == 0 &&
            getsockname(s, (struct sockaddr *)&address, &size) == 0) {
            port = ntohs(address.sin_port);
        }
        closesocket(s);
    }
    WSACleanup();
    return port;
}

static BOOL NewKey(void)
{
    BYTE bytes[24];
    if (BCryptGenRandom(NULL, bytes, sizeof(bytes), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) return FALSE;
    for (int i = 0; i < 24; ++i) swprintf(g_key + i * 2, 3, L"%02x", bytes[i]);
    return TRUE;
}

/* The graphics card to use: the name the engine gives a separate card, or "none" for the processor.
 * Graphics built into the processor are left alone. */
static void ChooseDevice(const wchar_t *program, wchar_t *device, size_t capacity)
{
    wcscpy_s(device, capacity, L"none");
    HANDLE read = NULL, write = NULL;
    SECURITY_ATTRIBUTES inherit = { sizeof(inherit), NULL, TRUE };
    if (!CreatePipe(&read, &write, &inherit, 65536)) return;
    SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0);
    wchar_t command[MAX_PATH + 32];
    swprintf(command, _countof(command), L"\"%ls\" --list-devices", program);
    STARTUPINFOW start = { sizeof(start) };
    start.dwFlags = STARTF_USESTDHANDLES;
    start.hStdOutput = write;
    start.hStdError = write;
    PROCESS_INFORMATION process = { 0 };
    char out[4096] = { 0 };
    if (CreateProcessW(program, command, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &start, &process)) {
        CloseHandle(write);
        write = NULL;
        DWORD got = 0, used = 0;
        while (used < sizeof(out) - 1 && ReadFile(read, out + used, (DWORD)(sizeof(out) - 1 - used), &got, NULL) && got) {
            used += got;
        }
        WaitForSingleObject(process.hProcess, 10000);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    if (write) CloseHandle(write);
    CloseHandle(read);
    static const char *const kSeparate[] = { "NVIDIA", "Radeon RX", "Radeon PRO", "Arc(TM) A", "Arc(TM) B" };
    char *context = NULL;
    for (char *line = strtok_s(out, "\r\n", &context); line; line = strtok_s(NULL, "\r\n", &context)) {
        char *name = strstr(line, "Vulkan"), *colon = name ? strchr(name, ':') : NULL;
        if (!colon) continue;
        for (int i = 0; i < (int)_countof(kSeparate); ++i) {
            if (strstr(colon, kSeparate[i])) {
                *colon = '\0';
                MultiByteToWideChar(CP_UTF8, 0, name, -1, device, (int)capacity);
                return;
            }
        }
    }
}

/* The cores to work on: the PC's own, up to MOST_CORES. */
static int Cores(void)
{
    DWORD length = 0;
    int cores = 0;
    GetLogicalProcessorInformation(NULL, &length);
    SYSTEM_LOGICAL_PROCESSOR_INFORMATION *all = (SYSTEM_LOGICAL_PROCESSOR_INFORMATION *)malloc(length);
    if (all && GetLogicalProcessorInformation(all, &length)) {
        for (DWORD i = 0; i < length / sizeof(*all); ++i) {
            if (all[i].Relationship == RelationProcessorCore) ++cores;
        }
    }
    free(all);
    return cores < 1 || cores > MOST_CORES ? MOST_CORES : cores;
}

static BOOL Launch(const wchar_t *program, const wchar_t *device)
{
    wchar_t model[MAX_PATH], vision[MAX_PATH], command[2048];
    swprintf(model, MAX_PATH, L"%ls\\models\\%ls", g_folder, AI_MODEL_FILE);
    swprintf(vision, MAX_PATH, L"%ls\\models\\%ls", g_folder, AI_VISION_FILE);
    g_port = FreePort();
    if (!g_port || !NewKey()) return FALSE;

    MEMORYSTATUSEX memory = { sizeof(memory) };
    GlobalMemoryStatusEx(&memory);
    swprintf(command, _countof(command),
             L"\"%ls\" -m \"%ls\" --host 127.0.0.1 --port %d -c 4096 -np 1 --cache-ram 0 --jinja --no-webui",
             program, model, g_port);
    if (AiHasVision(g_folder)) {
        wcscat_s(command, _countof(command), L" --mmproj \"");
        wcscat_s(command, _countof(command), vision);
        wcscat_s(command, _countof(command), L"\"");
    }
    /* Keeps the weights as they are in the file: saves 1.7 GB of memory, a little slower. */
    if (memory.ullTotalPhys < 24ull * 1024 * 1024 * 1024) wcscat_s(command, _countof(command), L" --no-repack");
    wchar_t threads[16];
    swprintf(threads, _countof(threads), L" -t %d", Cores());
    wcscat_s(command, _countof(command), threads);
    wcscat_s(command, _countof(command), L" --device ");
    wcscat_s(command, _countof(command), device);
    if (wcscmp(device, L"none") == 0) wcscat_s(command, _countof(command), L" -ngl 0 --no-mmproj-offload");

    g_job = CreateJobObjectW(NULL, NULL);
    if (!g_job) return FALSE;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = { 0 };
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(g_job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));

    /* The key goes in the environment, never on the command line. */
    SetEnvironmentVariableW(L"LLAMA_API_KEY", g_key);
    STARTUPINFOW start = { sizeof(start) };
    PROCESS_INFORMATION process = { 0 };
    BOOL started = CreateProcessW(program, command, NULL, NULL, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL,
                                  NULL, &start, &process);
    SetEnvironmentVariableW(L"LLAMA_API_KEY", NULL);
    if (!started) return FALSE;
    if (!AssignProcessToJobObject(g_job, process.hProcess)) {
        TerminateProcess(process.hProcess, 1);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        return FALSE;
    }
    ResumeThread(process.hThread);
    CloseHandle(process.hThread);
    g_process = process.hProcess;
    return TRUE;
}

static BOOL SendAll(SOCKET s, const char *bytes, size_t length)
{
    while (length) {
        int part = send(s, bytes, (int)(length > 65536 ? 65536 : length), 0);
        if (part <= 0) return FALSE;
        bytes += part;
        length -= (size_t)part;
    }
    return TRUE;
}

/* Reads until the engine closes the connection. The socket is looked at ten times a second, so that
 * Stop can drop it at once: the engine sees that and stops working on the answer, with the model still
 * loaded. NULL when stopped, timed out, too large or broken off. */
static char *ReadAll(SOCKET s, size_t *length)
{
    size_t used = 0, capacity = 8192;
    char *text = (char *)malloc(capacity);
    ULONGLONG from = GetTickCount64();
    while (text && !g_closing && !g_cancel && GetTickCount64() - from < REPLY_MS) {
        fd_set waiting;
        FD_ZERO(&waiting);
        FD_SET(s, &waiting);
        struct timeval tick = { 0, 100 * 1000 };
        int ready = select(0, &waiting, NULL, NULL, &tick);
        if (ready < 0) break;
        if (!ready) continue;
        if (capacity - used < 4097) {
            capacity *= 2;
            char *grown = capacity <= MOST_REPLY ? (char *)realloc(text, capacity) : NULL;
            if (!grown) break;
            text = grown;
        }
        int got = recv(s, text + used, 4096, 0);
        if (got < 0) break;
        if (!got) {
            text[used] = '\0';
            *length = used;
            return text;
        }
        used += (size_t)got;
    }
    free(text);
    return NULL;
}

/* One request to the engine. Returns the HTTP status, or 0 when nothing answered. */
static DWORD Request(const char *verb, const char *path, const char *body, char **reply)
{
    if (reply) *reply = NULL;
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) return 0;
    DWORD status = 0;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    struct sockaddr_in address = { 0 };
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons((u_short)g_port);
    DWORD patience = 30000; /* an engine that stops taking the question is given up on */
    if (s != INVALID_SOCKET) setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&patience, sizeof(patience));
    if (s != INVALID_SOCKET && connect(s, (struct sockaddr *)&address, sizeof(address)) == 0) {
        size_t length = body ? strlen(body) : 0, got = 0;
        char head[320];
        int head_length = _snprintf_s(head, sizeof(head), _TRUNCATE,
                                      "%s %s HTTP/1.1\r\nHost: 127.0.0.1\r\nAuthorization: Bearer %ls\r\n"
                                      "Content-Type: application/json\r\nContent-Length: %zu\r\n"
                                      "Connection: close\r\n\r\n", verb, path, g_key, length);
        if (head_length > 0 && SendAll(s, head, (size_t)head_length) && SendAll(s, body, length)) {
            char *text = ReadAll(s, &got);
            char *rest = text ? strstr(text, "\r\n\r\n") : NULL;
            if (rest && strncmp(text, "HTTP/1.", 7) == 0) {
                status = (DWORD)atoi(text + 9);
                rest += 4;
                if (reply) {
                    memmove(text, rest, got - (size_t)(rest - text) + 1);
                    *reply = text;
                    text = NULL;
                }
            }
            free(text);
        }
    }
    if (s != INVALID_SOCKET) closesocket(s);
    WSACleanup();
    return status;
}

static BOOL WaitReady(void)
{
    ULONGLONG from = GetTickCount64();
    while (!g_closing && !g_cancel && GetTickCount64() - from < READY_MS) {
        if (!Running()) return FALSE;
        if (Request("GET", "/health", NULL, NULL) == 200) {
            Trace("GET http://127.0.0.1:%d/health -> 200 after %.1f s", g_port,
                  (GetTickCount64() - from) / 1000.0);
            return TRUE;
        }
        Sleep(300);
    }
    return FALSE;
}

static BOOL Start(void)
{
    if (Running() && g_ready) return TRUE;
    wchar_t program[MAX_PATH];
    swprintf(program, MAX_PATH, L"%ls\\engine\\llama-server.exe", g_folder);
    if (!Running()) {
        CloseEngine();
        AiPlaceRuntime(g_folder); /* before the engine is run, also one downloaded by an earlier build */
        ChooseDevice(program, g_device, _countof(g_device));
    }
    for (;;) {
        BOOL processor = wcscmp(g_device, L"none") == 0, launched = TRUE;
        if (!Running()) { /* else it is still loading from a question that was stopped */
            Trace("Starting the engine on %s", processor ? "the processor" : "the graphics card");
            EnterCriticalSection(&g_lock);
            g_ready = FALSE;
            CloseEngine();
            launched = !g_closing && !g_cancel && Launch(program, g_device);
            LeaveCriticalSection(&g_lock);
        }
        if (launched && WaitReady()) {
            g_ready = TRUE;
            return TRUE;
        }
        if (g_cancel && !g_closing) return FALSE; /* Stop while loading: let it finish loading */
        Trace("The engine did not start");
        EngineStop();
        if (processor || g_closing) return FALSE;
        wcscpy_s(g_device, _countof(g_device), L"none"); /* the card refused: try without it */
    }
}

BOOL EngineChat(const char *body, char **reply)
{
    *reply = NULL;
    if (g_closing || g_cancel) return FALSE;
    InterlockedExchange(&g_busy, 1);
    BOOL ok = FALSE;
    if (Start()) {
        ULONGLONG from = GetTickCount64();
        DWORD status = Request("POST", "/v1/chat/completions", body, reply);
        Trace("POST /v1/chat/completions, %u bytes -> %u in %.1f s", (unsigned)strlen(body), (unsigned)status,
              (GetTickCount64() - from) / 1000.0);
        ok = status == 200 && *reply;
        /* Not stopped by anyone, and nothing came back: hung or broken. The next question starts afresh. */
        if (!status && !g_cancel && !g_closing) EngineStop();
    }
    if (!ok) {
        free(*reply);
        *reply = NULL;
    }
    g_used = GetTickCount64();
    InterlockedExchange(&g_busy, 0);
    return ok;
}

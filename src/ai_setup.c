/* Downloading, checking and removing the AI's files. See ai_setup.h. */
#include <windows.h>
#include <bcrypt.h>
#include <winhttp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "ai_setup.h"

#define MODEL_AT L"https://huggingface.co/ggml-org/Qwen3.5-4B-GGUF/resolve/8d43d974efc48399cb58957ad49c8b26bf5a109c/"

typedef struct {
    const wchar_t *folder, *name, *url;
    unsigned long long size;
    const char *sha256;
    const wchar_t *spare; /* a second address for the same bytes, or NULL */
} Part;

/* The same files kept by Noted's author, tried when the first address fails. */
#define SPARE_AT L"https://huggingface.co/Apofisy/noted-ai-files/resolve/0ffb14b09dc18d15af33c74f9c48708426a79558/"

static const Part kEngine = {
    L"", L"engine.zip",
    L"https://github.com/ggml-org/llama.cpp/releases/download/b13810/llama-b13810-bin-win-vulkan-x64.zip",
    31227762ull, "7850b6925a12084c97f459ef95c710d979319f3fa1975d5f10f797418b9eb87a",
    L"https://github.com/Apofisy/Noted/releases/download/ai-engine-b13810/llama-b13810-bin-win-vulkan-x64.zip"
};
static const Part kModel = {
    L"models\\", AI_MODEL_FILE, MODEL_AT AI_MODEL_FILE,
    3032091584ull, "217002fa8008ef4fc6d548353a3aebef055a96e6ff8e0e2c0953ef8254a89c14",
    SPARE_AT AI_MODEL_FILE
};
static const Part kVision = {
    L"models\\", AI_VISION_FILE, MODEL_AT AI_VISION_FILE,
    675569120ull, "aebc8a348f0be53d0eb7efc28fd2a42aa224c800a6c83fc9d42d5b96c7fa47c0",
    SPARE_AT AI_VISION_FILE
};

static const wchar_t *const kNoConnection = L"The download stopped. Check the internet connection and try again.";
static const wchar_t *const kBadFile = L"A downloaded file was not the expected one, so it was deleted.";
static const wchar_t *const kNoRoom = L"There is not enough free space on the disk.";
static const wchar_t *const kNoUnpack = L"The engine could not be unpacked. An antivirus may have stopped it.";

static struct {
    HANDLE thread;
    HANDLE cancel; /* set with stop, so that a wait ends at once */
    volatile LONG stop;
    AiProgress progress;
    wchar_t folder[MAX_PATH];
} g;

static unsigned long long FileSize(const wchar_t *path)
{
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &data)) return 0;
    return ((unsigned long long)data.nFileSizeHigh << 32) | data.nFileSizeLow;
}

static void PartPath(const wchar_t *folder, const Part *part, wchar_t *path)
{
    swprintf(path, MAX_PATH, L"%ls\\%ls%ls", folder, part->folder, part->name);
}

static BOOL Present(const wchar_t *folder, const Part *part)
{
    wchar_t path[MAX_PATH];
    PartPath(folder, part, path);
    return FileSize(path) == part->size;
}

static BOOL HasEngine(const wchar_t *folder)
{
    wchar_t path[MAX_PATH];
    swprintf(path, MAX_PATH, L"%ls\\engine\\llama-server.exe", folder);
    return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

BOOL AiInstalled(const wchar_t *folder)
{
    return HasEngine(folder) && Present(folder, &kModel);
}

BOOL AiHasVision(const wchar_t *folder)
{
    return Present(folder, &kVision);
}

static BOOL SameAs(const wchar_t *path, const void *data, DWORD size)
{
    if (FileSize(path) != size) return FALSE;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    void *have = malloc(size);
    DWORD got = 0;
    BOOL same = have && ReadFile(file, have, size, &got, NULL) && got == size && memcmp(have, data, size) == 0;
    free(have);
    CloseHandle(file);
    return same;
}

void AiPlaceRuntime(const wchar_t *folder)
{
    static const wchar_t *const kNames[] = { L"msvcp140.dll", L"vcruntime140.dll", L"vcruntime140_1.dll" };
    if (!HasEngine(folder)) return;
    for (int i = 0; i < 3; ++i) {
        HRSRC found = FindResourceW(NULL, MAKEINTRESOURCEW(700 + i), RT_RCDATA);
        HGLOBAL loaded = found ? LoadResource(NULL, found) : NULL;
        const void *data = loaded ? LockResource(loaded) : NULL;
        DWORD size = data ? SizeofResource(NULL, found) : 0, written = 0;
        if (!size) continue;
        wchar_t path[MAX_PATH], waiting[MAX_PATH];
        swprintf(path, MAX_PATH, L"%ls\\engine\\%ls", folder, kNames[i]);
        swprintf(waiting, MAX_PATH, L"%ls.part", path);
        if (SameAs(path, data, size)) continue;
        /* written aside: a file cut short would stop the engine just as a missing one does */
        HANDLE file = CreateFileW(waiting, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file == INVALID_HANDLE_VALUE) continue;
        BOOL whole = WriteFile(file, data, size, &written, NULL) && written == size;
        CloseHandle(file);
        if (!whole || !MoveFileExW(waiting, path, MOVEFILE_REPLACE_EXISTING)) DeleteFileW(waiting);
    }
}

/* Makes every folder of path. */
static void MakeFolders(const wchar_t *path)
{
    wchar_t copy[MAX_PATH];
    wcscpy_s(copy, MAX_PATH, path);
    for (wchar_t *p = copy + 3; *p; ++p) {
        if (*p != L'\\') continue;
        *p = L'\0';
        CreateDirectoryW(copy, NULL);
        *p = L'\\';
    }
    CreateDirectoryW(copy, NULL);
}

static BOOL FileMatches(const wchar_t *path, const Part *part)
{
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN,
                              NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    BCRYPT_ALG_HANDLE algorithm = NULL;
    BCRYPT_HASH_HANDLE hashing = NULL;
    BYTE hash[32];
    DWORD block_size = 1u << 20, got = 0;
    BYTE *block = (BYTE *)malloc(block_size);
    BOOL ok = block && BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, NULL, 0) >= 0 &&
              BCryptCreateHash(algorithm, &hashing, NULL, 0, NULL, 0, 0) >= 0;
    while (ok && !g.stop) {
        if (!ReadFile(file, block, block_size, &got, NULL)) ok = FALSE;
        else if (!got) break;
        else ok = BCryptHashData(hashing, block, got, 0) >= 0;
    }
    ok = ok && !g.stop && BCryptFinishHash(hashing, hash, sizeof(hash), 0) >= 0;
    if (ok) {
        char hex[65];
        for (int i = 0; i < 32; ++i) sprintf_s(hex + i * 2, 3, "%02x", hash[i]);
        ok = _stricmp(hex, part->sha256) == 0;
    }
    if (hashing) BCryptDestroyHash(hashing);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    free(block);
    CloseHandle(file);
    return ok;
}

/* A request in progress. WinHTTP only lets an asynchronous request be given up by closing it, so each
 * step is started and then waited for, together with the cancel event. */
typedef struct {
    HANDLE done, closed;
    DWORD result; /* the WINHTTP_CALLBACK_STATUS_ that ended the step */
    DWORD bytes;  /* of a read */
} Step;

static void CALLBACK StepDone(HINTERNET handle, DWORD_PTR context, DWORD status, LPVOID information, DWORD length)
{
    (void)handle;
    (void)information;
    Step *step = (Step *)context;
    if (!step) return;
    if (status == WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING) {
        SetEvent(step->closed);
    } else if (status == WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE ||
               status == WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE ||
               status == WINHTTP_CALLBACK_STATUS_READ_COMPLETE || status == WINHTTP_CALLBACK_STATUS_REQUEST_ERROR) {
        step->result = status;
        step->bytes = length;
        SetEvent(step->done);
    }
}

/* TRUE when the step that was started ended as `wanted`; FALSE on an error or when the download is stopped. */
static BOOL Await(Step *step, BOOL started, DWORD wanted)
{
    if (!started) return FALSE;
    HANDLE either[2] = { g.cancel, step->done };
    return WaitForMultipleObjects(2, either, FALSE, INFINITE) == WAIT_OBJECT_0 + 1 && step->result == wanted;
}

/* Fetches what is still missing of part into file, which holds *have bytes. https only: the
 * sites send the download on to another https host, which WinHTTP follows. */
static BOOL Fetch(const Part *part, const wchar_t *address, HANDLE file, unsigned long long *have, unsigned long long before)
{
    URL_COMPONENTS url = { sizeof(url) };
    wchar_t host[256], path[2048], extra[2048], object[4096];
    url.lpszHostName = host;
    url.dwHostNameLength = _countof(host);
    url.lpszUrlPath = path;
    url.dwUrlPathLength = _countof(path);
    url.lpszExtraInfo = extra;
    url.dwExtraInfoLength = _countof(extra);
    if (!WinHttpCrackUrl(address, 0, 0, &url) || url.nScheme != INTERNET_SCHEME_HTTPS) return FALSE;
    swprintf(object, _countof(object), L"%ls%ls", path, extra);

    BOOL complete = FALSE, watched = FALSE;
    HINTERNET session = WinHttpOpen(L"Noted", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, NULL, NULL, WINHTTP_FLAG_ASYNC);
    HINTERNET connection = session ? WinHttpConnect(session, host, url.nPort, 0) : NULL;
    HINTERNET request = connection ? WinHttpOpenRequest(connection, L"GET", object, NULL, NULL, NULL,
                                                        WINHTTP_FLAG_SECURE) : NULL;
    Step step = { 0 };
    step.done = CreateEventW(NULL, FALSE, FALSE, NULL);
    step.closed = CreateEventW(NULL, TRUE, FALSE, NULL);
    DWORD block_size = 1u << 16;
    BYTE *block = (BYTE *)malloc(block_size); /* kept until the request is closed: a read may be filling it */
    if (request && step.done && step.closed && block) {
        DWORD_PTR context = (DWORD_PTR)&step;
        watched = WinHttpSetOption(request, WINHTTP_OPTION_CONTEXT_VALUE, &context, sizeof(context)) &&
                  WinHttpSetStatusCallback(request, StepDone,
                                           WINHTTP_CALLBACK_FLAG_ALL_COMPLETIONS | WINHTTP_CALLBACK_FLAG_HANDLES,
                                           0) != WINHTTP_INVALID_STATUS_CALLBACK;
    }
    if (watched) {
        WinHttpSetTimeouts(request, 15000, 15000, 15000, 30000);
        wchar_t range[64] = L"";
        if (*have) swprintf(range, _countof(range), L"Range: bytes=%llu-\r\n", *have);
        DWORD code = 0, size = sizeof(code);
        if (Await(&step,
                  WinHttpSendRequest(request, *have ? range : NULL, *have ? (DWORD)-1 : 0, NULL, 0, 0,
                                     (DWORD_PTR)&step),
                  WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE) &&
            Await(&step, WinHttpReceiveResponse(request, NULL), WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE) &&
            WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &code, &size,
                                NULL) &&
            (code == 200 || code == 206)) {
            if (code == 200 && *have) { /* the whole file is coming: start again */
                LARGE_INTEGER zero = { 0 };
                SetFilePointerEx(file, zero, NULL, FILE_BEGIN);
                SetEndOfFile(file);
                *have = 0;
            }
            while (!g.stop) {
                DWORD written = 0;
                if (!Await(&step, WinHttpReadData(request, block, block_size, NULL),
                           WINHTTP_CALLBACK_STATUS_READ_COMPLETE) || !step.bytes) break;
                DWORD got = step.bytes;
                if (*have + got > part->size || !WriteFile(file, block, got, &written, NULL) || written != got) break;
                *have += got;
                g.progress.done = before + *have;
            }
            complete = *have == part->size;
        }
    }
    if (request) WinHttpCloseHandle(request);
    if (watched) WaitForSingleObject(step.closed, INFINITE); /* nothing uses step or block after this */
    if (connection) WinHttpCloseHandle(connection);
    if (session) WinHttpCloseHandle(session);
    if (step.done) CloseHandle(step.done);
    if (step.closed) CloseHandle(step.closed);
    free(block);
    return complete;
}

/* One file, resumed and retried. NULL on success, otherwise what to say. */
static const wchar_t *GetPart(const Part *part, unsigned long long before)
{
    wchar_t path[MAX_PATH], waiting[MAX_PATH];
    PartPath(g.folder, part, path);
    swprintf(waiting, MAX_PATH, L"%ls.part", path);
    if (FileSize(path) == part->size && FileMatches(path, part)) return NULL;

    HANDLE file = CreateFileW(waiting, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return kNoConnection;
    LARGE_INTEGER size = { 0 }, zero = { 0 };
    GetFileSizeEx(file, &size);
    unsigned long long have = (unsigned long long)size.QuadPart;
    if (have > part->size) {
        SetEndOfFile(file); /* the pointer is at the start: empties it */
        have = 0;
    }
    SetFilePointerEx(file, zero, NULL, FILE_END);
    g.progress.done = before + have;
    const wchar_t *problem = kNoConnection;
    const wchar_t *addresses[2] = { part->url, part->spare };
    for (int from_address = 0; from_address < 2 && addresses[from_address] && !g.stop; ++from_address) {
        int failures = 0;
        while (have < part->size && !g.stop && failures < 4) {
            unsigned long long from = have;
            if (Fetch(part, addresses[from_address], file, &have, before)) break;
            if (have == from) ++failures;
            else failures = 0;
            if (have < part->size) WaitForSingleObject(g.cancel, 3000);
        }
        /* what has arrived is kept: both addresses hold the same bytes */
        if (have < part->size) {
            problem = kNoConnection;
            continue;
        }
        CloseHandle(file);
        if (FileMatches(waiting, part)) {
            return MoveFileExW(waiting, path, MOVEFILE_REPLACE_EXISTING) ? NULL : kNoConnection;
        }
        if (g.stop) return kNoConnection;
        DeleteFileW(waiting);
        problem = kBadFile; /* the other address may still have the right one */
        file = CreateFileW(waiting, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file == INVALID_HANDLE_VALUE) return problem;
        have = 0;
        g.progress.done = before;
    }
    CloseHandle(file);
    if (problem == kBadFile) DeleteFileW(waiting); /* only the empty one made for the second try */
    return problem;
}

static void DeleteFolderFiles(const wchar_t *folder)
{
    wchar_t mask[MAX_PATH];
    swprintf(mask, MAX_PATH, L"%ls\\*", folder);
    WIN32_FIND_DATAW found;
    HANDLE find = FindFirstFileW(mask, &found);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            wchar_t path[MAX_PATH];
            swprintf(path, MAX_PATH, L"%ls\\%ls", folder, found.cFileName);
            if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileW(path);
        } while (FindNextFileW(find, &found));
        FindClose(find);
    }
    RemoveDirectoryW(folder);
}

/* Unpacks the engine with the tar that comes with Windows, into a folder that is renamed
 * only when everything is there. */
static const wchar_t *Unpack(void)
{
    wchar_t zip[MAX_PATH], fresh[MAX_PATH], engine[MAX_PATH], tar[MAX_PATH], command[1024];
    PartPath(g.folder, &kEngine, zip);
    swprintf(fresh, MAX_PATH, L"%ls\\engine.new", g.folder);
    swprintf(engine, MAX_PATH, L"%ls\\engine", g.folder);
    DeleteFolderFiles(fresh);
    CreateDirectoryW(fresh, NULL);
    GetSystemDirectoryW(tar, MAX_PATH);
    wcscat_s(tar, MAX_PATH, L"\\tar.exe");
    swprintf(command, _countof(command), L"\"%ls\" -xf \"%ls\" -C \"%ls\"", tar, zip, fresh);
    STARTUPINFOW start = { sizeof(start) };
    PROCESS_INFORMATION process = { 0 };
    DWORD code = 1;
    if (CreateProcessW(tar, command, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &start, &process)) {
        HANDLE either[2] = { process.hProcess, g.cancel };
        if (WaitForMultipleObjects(2, either, FALSE, 120000) != WAIT_OBJECT_0) {
            TerminateProcess(process.hProcess, 1); /* the tar started above */
            WaitForSingleObject(process.hProcess, 5000);
        }
        GetExitCodeProcess(process.hProcess, &code);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    DeleteFolderFiles(engine);
    if (code != 0 || !MoveFileW(fresh, engine) || !HasEngine(g.folder)) return kNoUnpack;
    DeleteFileW(zip);
    return NULL;
}

static DWORD WINAPI Download(void *unused)
{
    (void)unused;
    const Part *parts[2];
    int count = 0;
    if (g.progress.what == AI_GET_VISION) parts[count++] = &kVision;
    else {
        if (!HasEngine(g.folder)) parts[count++] = &kEngine;
        parts[count++] = &kModel;
    }
    unsigned long long total = 0, before = 0, missing = 0;
    for (int i = 0; i < count; ++i) {
        wchar_t path[MAX_PATH];
        PartPath(g.folder, parts[i], path);
        total += parts[i]->size;
        if (FileSize(path) != parts[i]->size) {
            wcscat_s(path, MAX_PATH, L".part");
            unsigned long long have = FileSize(path);
            missing += have < parts[i]->size ? parts[i]->size - have : 0;
        }
    }
    g.progress.total = total;

    wchar_t models[MAX_PATH];
    swprintf(models, MAX_PATH, L"%ls\\models", g.folder);
    MakeFolders(models);
    const wchar_t *problem = NULL;
    ULARGE_INTEGER room;
    if (GetDiskFreeSpaceExW(models, &room, NULL, NULL) && room.QuadPart < missing + (200ull << 20)) problem = kNoRoom;
    for (int i = 0; i < count && !problem && !g.stop; ++i) {
        problem = GetPart(parts[i], before);
        before += parts[i]->size;
        if (!problem) g.progress.done = before; /* also when it was there already */
        if (!problem && parts[i] == &kEngine) problem = Unpack();
    }
    if (problem && !g.stop) {
        g.progress.message = problem;
        g.progress.failed = TRUE;
    }
    g.progress.active = FALSE;
    return 0;
}

BOOL AiStartDownload(const wchar_t *folder, AiWhat what)
{
    if (g.progress.active) return FALSE;
    if (g.thread) {
        CloseHandle(g.thread);
        g.thread = NULL;
    }
    memset(&g.progress, 0, sizeof(g.progress));
    g.stop = 0;
    if (!g.cancel) g.cancel = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!g.cancel) return FALSE;
    ResetEvent(g.cancel);
    wcscpy_s(g.folder, MAX_PATH, folder);
    g.progress.what = what;
    g.progress.total = what == AI_GET_VISION ? kVision.size : kEngine.size + kModel.size;
    g.progress.active = TRUE;
    g.thread = CreateThread(NULL, 0, Download, NULL, 0, NULL);
    if (!g.thread) g.progress.active = FALSE;
    return g.thread != NULL;
}

void AiStopDownload(void)
{
    if (!g.thread) return;
    InterlockedExchange(&g.stop, 1);
    SetEvent(g.cancel);
    WaitForSingleObject(g.thread, 40000);
    CloseHandle(g.thread);
    g.thread = NULL;
    g.progress.active = FALSE;
}

void AiGetProgress(AiProgress *progress)
{
    *progress = g.progress;
}

void AiDismiss(void)
{
    g.progress.failed = FALSE;
}

void AiForgetPictures(const wchar_t *folder)
{
    wchar_t pictures[MAX_PATH];
    swprintf(pictures, MAX_PATH, L"%ls\\pictures", folder);
    DeleteFolderFiles(pictures);
}

static void DeletePart(const wchar_t *folder, const Part *part)
{
    wchar_t path[MAX_PATH];
    PartPath(folder, part, path);
    DeleteFileW(path);
    wcscat_s(path, MAX_PATH, L".part");
    DeleteFileW(path);
}

void AiRemoveVision(const wchar_t *folder)
{
    DeletePart(folder, &kVision);
    AiForgetPictures(folder);
}

void AiRemove(const wchar_t *folder)
{
    wchar_t path[MAX_PATH];
    AiRemoveVision(folder);
    DeletePart(folder, &kModel);
    DeletePart(folder, &kEngine);
    swprintf(path, MAX_PATH, L"%ls\\engine", folder);
    DeleteFolderFiles(path);
    swprintf(path, MAX_PATH, L"%ls\\engine.new", folder);
    DeleteFolderFiles(path);
    swprintf(path, MAX_PATH, L"%ls\\models", folder);
    RemoveDirectoryW(path);
    RemoveDirectoryW(folder);
}

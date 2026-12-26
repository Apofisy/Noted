/* Looking for a newer Noted, and fetching it. See update.h. */
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "update.h"

/* Where releases are. A test build can point somewhere else (see CMakeLists.txt). */
#ifndef NOTED_UPDATE_BASE
#define NOTED_UPDATE_BASE L"https://github.com/Apofisy/Noted/releases/"
#endif
#ifndef NOTED_UPDATE_KEY_FILE
#define NOTED_UPDATE_KEY_FILE "update_key.h"
#endif

static const BYTE kPublicKey[UPDATE_PUBLIC_KEY_BYTES] = {
#include NOTED_UPDATE_KEY_FILE
};

BOOL UpdateHasKey(void)
{
    for (int i = 0; i < UPDATE_PUBLIC_KEY_BYTES; ++i) {
        if (kPublicKey[i]) return TRUE;
    }
    return FALSE;
}

static BOOL ParseVersion(const wchar_t *text, unsigned long part[3])
{
    for (int i = 0; i < 3; ++i) {
        if (*text < L'0' || *text > L'9') return FALSE;
        unsigned long value = 0;
        while (*text >= L'0' && *text <= L'9') {
            value = value * 10 + (unsigned long)(*text++ - L'0');
            if (value > 100000) return FALSE;
        }
        part[i] = value;
        if (i < 2 && *text++ != L'.') return FALSE;
    }
    return *text == L'\0';
}

int UpdateCompareVersions(const wchar_t *a, const wchar_t *b, BOOL *ok)
{
    unsigned long left[3], right[3];
    BOOL good = ParseVersion(a, left) && ParseVersion(b, right);
    if (ok) *ok = good;
    if (!good) return 0;
    for (int i = 0; i < 3; ++i) {
        if (left[i] != right[i]) return left[i] < right[i] ? -1 : 1;
    }
    return 0;
}

static int HexDigit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static BOOL ParseHex(const char *text, BYTE *out, size_t bytes)
{
    if (strlen(text) != bytes * 2) return FALSE;
    for (size_t i = 0; i < bytes; ++i) {
        int high = HexDigit(text[i * 2]), low = HexDigit(text[i * 2 + 1]);
        if (high < 0 || low < 0) return FALSE;
        out[i] = (BYTE)(high * 16 + low);
    }
    return TRUE;
}

BOOL UpdateParseManifest(const char *text, size_t length, UpdateInfo *info)
{
    char copy[1024];
    if (!text || !info || length == 0 || length >= sizeof(copy)) return FALSE;
    memcpy(copy, text, length);
    copy[length] = '\0';
    memset(info, 0, sizeof(*info));
    int found = 0;
    BOOL header = FALSE;
    char *context = NULL;
    for (char *line = strtok_s(copy, "\r\n", &context); line; line = strtok_s(NULL, "\r\n", &context)) {
        if (!header) {
            if (strcmp(line, "noted-update 1") != 0) return FALSE;
            header = TRUE;
            continue;
        }
        char *value = strchr(line, ' ');
        if (!value) return FALSE;
        *value++ = '\0';
        if (strcmp(line, "version") == 0) {
            size_t n = strlen(value);
            if (n == 0 || n >= _countof(info->version)) return FALSE;
            for (size_t i = 0; i <= n; ++i) info->version[i] = (wchar_t)(unsigned char)value[i];
            unsigned long part[3];
            if (!ParseVersion(info->version, part)) return FALSE;
            found |= 1;
        } else if (strcmp(line, "size") == 0) {
            char *end = NULL;
            info->size = _strtoui64(value, &end, 10);
            if (!end || *end || info->size == 0 || info->size > UPDATE_MAX_BYTES) return FALSE;
            found |= 2;
        } else if (strcmp(line, "sha256") == 0) {
            if (!ParseHex(value, info->hash, UPDATE_HASH_BYTES)) return FALSE;
            found |= 4;
        } else if (strcmp(line, "signature") == 0) {
            if (!ParseHex(value, info->signature, UPDATE_SIGNATURE_BYTES)) return FALSE;
            found |= 8;
        }
    }
    return found == 15;
}

BOOL UpdateHashBytes(const void *data, size_t length, BYTE hash[UPDATE_HASH_BYTES])
{
    BCRYPT_ALG_HANDLE algorithm = NULL;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, NULL, 0) < 0) return FALSE;
    BOOL ok = BCryptHash(algorithm, NULL, 0, (PUCHAR)data, (ULONG)length, hash, UPDATE_HASH_BYTES) >= 0;
    BCryptCloseAlgorithmProvider(algorithm, 0);
    return ok;
}

BOOL UpdateSignedDigest(const UpdateInfo *info, BYTE digest[UPDATE_HASH_BYTES])
{
    char hex[UPDATE_HASH_BYTES * 2 + 1], version[24], message[160];
    for (int i = 0; i < UPDATE_HASH_BYTES; ++i) sprintf_s(hex + i * 2, 3, "%02x", info->hash[i]);
    size_t n = 0;
    while (n + 1 < sizeof(version) && info->version[n]) { version[n] = (char)info->version[n]; ++n; }
    version[n] = '\0';
    int length = sprintf_s(message, sizeof(message), "noted-update\n%s\n%llu\n%s\n", version, info->size, hex);
    return length > 0 && UpdateHashBytes(message, (size_t)length, digest);
}

BOOL UpdateVerify(const UpdateInfo *info, const BYTE key[UPDATE_PUBLIC_KEY_BYTES])
{
    BYTE digest[UPDATE_HASH_BYTES];
    BYTE blob[sizeof(BCRYPT_ECCKEY_BLOB) + UPDATE_PUBLIC_KEY_BYTES];
    BCRYPT_ECCKEY_BLOB head = { BCRYPT_ECDSA_PUBLIC_P256_MAGIC, 32 };
    memcpy(blob, &head, sizeof(head));
    memcpy(blob + sizeof(head), key, UPDATE_PUBLIC_KEY_BYTES);
    if (!UpdateSignedDigest(info, digest)) return FALSE;

    BCRYPT_ALG_HANDLE algorithm = NULL;
    BCRYPT_KEY_HANDLE handle = NULL;
    BOOL ok = BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_ECDSA_P256_ALGORITHM, NULL, 0) >= 0 &&
              BCryptImportKeyPair(algorithm, NULL, BCRYPT_ECCPUBLIC_BLOB, &handle, blob, sizeof(blob), 0) >= 0 &&
              BCryptVerifySignature(handle, NULL, digest, sizeof(digest), (PUCHAR)info->signature,
                                    UPDATE_SIGNATURE_BYTES, 0) >= 0;
    if (handle) BCryptDestroyKey(handle);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    return ok;
}

BOOL UpdateTrusts(const UpdateInfo *info)
{
    return UpdateHasKey() && UpdateVerify(info, kPublicKey);
}

BOOL UpdateFileMatches(HANDLE file, const UpdateInfo *info)
{
    LARGE_INTEGER size, start = { 0 };
    if (!GetFileSizeEx(file, &size) || (unsigned long long)size.QuadPart != info->size ||
        !SetFilePointerEx(file, start, NULL, FILE_BEGIN)) {
        return FALSE;
    }
    BCRYPT_ALG_HANDLE algorithm = NULL;
    BCRYPT_HASH_HANDLE hashing = NULL;
    BYTE block[16384], hash[UPDATE_HASH_BYTES];
    BOOL ok = BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, NULL, 0) >= 0 &&
              BCryptCreateHash(algorithm, &hashing, NULL, 0, NULL, 0, 0) >= 0;
    while (ok) {
        DWORD got = 0;
        if (!ReadFile(file, block, sizeof(block), &got, NULL)) ok = FALSE;
        else if (!got) break;
        else ok = BCryptHashData(hashing, block, got, 0) >= 0;
    }
    ok = ok && BCryptFinishHash(hashing, hash, sizeof(hash), 0) >= 0 &&
         memcmp(hash, info->hash, sizeof(hash)) == 0;
    if (hashing) BCryptDestroyHash(hashing);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    return ok;
}

/* ---- Fetching --------------------------------------------------------------- */

typedef BOOL (*Sink)(void *context, const BYTE *data, DWORD length);

/* GET url, handing what arrives to sink. Returns the HTTP status, or 0 when nothing answered.
 * Only https: GitHub redirects the download to another https host, which WinHTTP follows. */
static DWORD Fetch(const wchar_t *url, Sink sink, void *context)
{
    URL_COMPONENTS parts = { 0 };
    wchar_t host[256], path[1024], extra[1024], object[2100];
    parts.dwStructSize = sizeof(parts);
    parts.lpszHostName = host;
    parts.dwHostNameLength = _countof(host);
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = _countof(path);
    parts.lpszExtraInfo = extra;
    parts.dwExtraInfoLength = _countof(extra);
    if (!WinHttpCrackUrl(url, 0, 0, &parts)) return 0;
    BOOL secure = parts.nScheme == INTERNET_SCHEME_HTTPS;
#ifndef NOTED_UPDATE_TEST
    if (!secure) return 0;
#endif
    _snwprintf_s(object, _countof(object), _TRUNCATE, L"%ls%ls", path, extra);

    DWORD status = 0;
    HINTERNET session = WinHttpOpen(L"Noted", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, NULL, NULL, 0);
    HINTERNET connection = session ? WinHttpConnect(session, host, parts.nPort, 0) : NULL;
    HINTERNET request = connection ? WinHttpOpenRequest(connection, L"GET", object, NULL, NULL, NULL,
                                                        secure ? WINHTTP_FLAG_SECURE : 0) : NULL;
    if (request) {
        WinHttpSetTimeouts(request, 8000, 8000, 8000, 15000);
        DWORD code = 0, size = sizeof(code);
        if (WinHttpSendRequest(request, NULL, 0, NULL, 0, 0, 0) && WinHttpReceiveResponse(request, NULL) &&
            WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &code,
                                &size, NULL)) {
            status = code;
            if (code == 200) {
                BYTE block[16384];
                for (;;) {
                    DWORD got = 0;
                    if (!WinHttpReadData(request, block, sizeof(block), &got)) { status = 0; break; }
                    if (!got) break;
                    if (!sink(context, block, got)) { status = 0; break; }
                }
            }
        }
    }
    if (request) WinHttpCloseHandle(request);
    if (connection) WinHttpCloseHandle(connection);
    if (session) WinHttpCloseHandle(session);
    return status;
}

typedef struct {
    char text[1024];
    size_t length;
} Text;

static BOOL ToText(void *context, const BYTE *data, DWORD length)
{
    Text *text = (Text *)context;
    if (length >= sizeof(text->text) - text->length) return FALSE;
    memcpy(text->text + text->length, data, length);
    text->length += length;
    return TRUE;
}

typedef struct {
    HANDLE file;
    unsigned long long total, limit;
} File;

static BOOL ToFile(void *context, const BYTE *data, DWORD length)
{
    File *file = (File *)context;
    DWORD written = 0;
    file->total += length;
    return file->total <= file->limit && WriteFile(file->file, data, length, &written, NULL) && written == length;
}

UpdateResult UpdateCheck(const wchar_t *current, UpdateInfo *info)
{
    if (!UpdateHasKey()) return UPDATE_NONE;
    wchar_t url[512];
    _snwprintf_s(url, _countof(url), _TRUNCATE, L"%lslatest/download/update.txt", NOTED_UPDATE_BASE);
    Text text = { { 0 }, 0 };
    DWORD status = Fetch(url, ToText, &text);
    if (status == 404) return UPDATE_NONE; /* the newest release carries no update.txt */
    if (status != 200) return UPDATE_UNREACHABLE;
    if (!UpdateParseManifest(text.text, text.length, info) || !UpdateVerify(info, kPublicKey)) return UPDATE_REFUSED;
    BOOL ok = FALSE;
    int order = UpdateCompareVersions(info->version, current, &ok);
    return ok && order > 0 ? UPDATE_AVAILABLE : UPDATE_NONE;
}

UpdateResult UpdateDownload(const UpdateInfo *info, const wchar_t *path)
{
    if (!UpdateHasKey() || !UpdateVerify(info, kPublicKey)) return UPDATE_REFUSED;
    wchar_t url[512];
    _snwprintf_s(url, _countof(url), _TRUNCATE, L"%lsdownload/v%ls/Noted-Setup.exe", NOTED_UPDATE_BASE,
                 info->version);
    File file = { CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, NULL), 0, info->size };
    if (file.file == INVALID_HANDLE_VALUE) return UPDATE_UNREACHABLE;
    DWORD status = Fetch(url, ToFile, &file);
    UpdateResult result = status != 200 ? UPDATE_UNREACHABLE
                        : UpdateFileMatches(file.file, info) ? UPDATE_AVAILABLE : UPDATE_REFUSED;
    CloseHandle(file.file);
    if (result != UPDATE_AVAILABLE) DeleteFileW(path);
    return result;
}

#include "sealed_files.h"
#include "notes_file.h"

#include <bcrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define CHUNK (1u << 20)
#define LAST_CHUNK 0x80000000u
#define NONCE 12
#define TAG 16
#define REACH 16 /* as RENUMBER_REACH in main.c */

static const BYTE g_mark[4] = { 'N', 'F', 'L', '1' };

BOOL EraseFile(const WCHAR *path)
{
    DWORD attributes = GetFileAttributesW(path);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
    if (attributes & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(path, attributes & ~FILE_ATTRIBUTE_READONLY);
    /* no sharing: a file another program holds is reported, not half erased */
    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    LARGE_INTEGER size;
    static const BYTE zeros[65536];
    if (GetFileSizeEx(file, &size)) {
        for (LONGLONG left = size.QuadPart; left > 0;) {
            DWORD part = left > (LONGLONG)sizeof(zeros) ? (DWORD)sizeof(zeros) : (DWORD)left, done = 0;
            if (!WriteFile(file, zeros, part, &done, NULL) || !done) break;
            left -= done;
        }
        FlushFileBuffers(file);
    }
    CloseHandle(file);
    return DeleteFileW(path);
}

BOOL EraseAndReplace(const WCHAR *from, const WCHAR *to)
{
    WCHAR old[MAX_PATH * 2];
    if (swprintf(old, _countof(old), L"%ls.old", to) < 0) return FALSE;
    if (GetFileAttributesW(to) == INVALID_FILE_ATTRIBUTES) return NotesReplaceFile(from, to);
    if (!EraseFile(old) || !NotesReplaceFile(to, old)) return FALSE;
    if (!NotesReplaceFile(from, to)) {
        NotesReplaceFile(old, to);
        return FALSE;
    }
    return EraseFile(old);
}

BOOL EraseAndRewrite(const WCHAR *path, const void *data, size_t length)
{
    WCHAR waiting[MAX_PATH * 2];
    if (!length) return EraseFile(path);
    if (swprintf(waiting, _countof(waiting), L"%ls.new", path) < 0) return FALSE;
    FILE *file = _wfopen(waiting, L"wb");
    BOOL written = file && fwrite(data, 1, length, file) == length;
    if (file && !NotesCloseDurably(file)) written = FALSE;
    if (written && EraseAndReplace(waiting, path)) return TRUE;
    EraseFile(waiting);
    return FALSE;
}

BOOL TidyReplaced(const WCHAR *old)
{
    WCHAR real[MAX_PATH * 2];
    size_t length = wcslen(old);
    if (length <= 4 || length >= _countof(real) || _wcsicmp(old + length - 4, L".old") != 0) return FALSE;
    wcscpy_s(real, _countof(real), old);
    real[length - 4] = L'\0';
    if (GetFileAttributesW(real) == INVALID_FILE_ATTRIBUTES) return NotesReplaceFile(old, real);
    return EraseFile(old);
}

BOOL SealedNewKey(BYTE key[SEALED_KEY_BYTES])
{
    return BCRYPT_SUCCESS(BCryptGenRandom(NULL, key, SEALED_KEY_BYTES, BCRYPT_USE_SYSTEM_PREFERRED_RNG));
}

/* Each chunk is checked together with its place and whether it is the last: none can be moved, dropped
 * or cut off unnoticed. */
static BOOL Crypt(BCRYPT_KEY_HANDLE key, BOOL seal, BYTE *nonce, BYTE *tag, ULONGLONG index, DWORD length,
                  const BYTE *in, BYTE *out, DWORD bytes)
{
    BYTE extra[16];
    memcpy(extra, g_mark, 4);
    memcpy(extra + 4, &index, 8);
    memcpy(extra + 12, &length, 4);
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
    BCRYPT_INIT_AUTH_MODE_INFO(info);
    info.pbNonce = nonce;
    info.cbNonce = NONCE;
    info.pbTag = tag;
    info.cbTag = TAG;
    info.pbAuthData = extra;
    info.cbAuthData = sizeof(extra);
    ULONG done = 0;
    NTSTATUS status = seal ? BCryptEncrypt(key, (PUCHAR)in, bytes, &info, NULL, 0, out, bytes, &done, 0)
                           : BCryptDecrypt(key, (PUCHAR)in, bytes, &info, NULL, 0, out, bytes, &done, 0);
    return BCRYPT_SUCCESS(status) && done == bytes;
}

static BOOL Transform(const WCHAR *from, const WCHAR *to, const BYTE *key_bytes, BOOL seal)
{
    WCHAR part[MAX_PATH * 2];
    if (swprintf(part, _countof(part), L"%ls.part", to) < 0) return FALSE;
    HANDLE in = CreateFileW(from, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                            FILE_ATTRIBUTE_NORMAL, NULL);
    if (in == INVALID_HANDLE_VALUE) return FALSE;
    HANDLE out = CreateFileW(part, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    BYTE *clear = (BYTE *)malloc(CHUNK), *hidden = (BYTE *)malloc(CHUNK);
    BCRYPT_ALG_HANDLE algorithm = NULL;
    BCRYPT_KEY_HANDLE key = NULL;
    LARGE_INTEGER size = { 0 };
    BOOL ok = out != INVALID_HANDLE_VALUE && clear && hidden && GetFileSizeEx(in, &size) &&
              BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_AES_ALGORITHM, NULL, 0)) &&
              BCRYPT_SUCCESS(BCryptSetProperty(algorithm, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_GCM,
                                               sizeof(BCRYPT_CHAIN_MODE_GCM), 0)) &&
              BCRYPT_SUCCESS(BCryptGenerateSymmetricKey(algorithm, &key, NULL, 0, (PUCHAR)key_bytes,
                                                        SEALED_KEY_BYTES, 0));
    DWORD done = 0;
    BYTE mark[4];
    if (ok && seal) ok = WriteFile(out, g_mark, 4, &done, NULL) && done == 4;
    if (ok && !seal) ok = ReadFile(in, mark, 4, &done, NULL) && done == 4 && memcmp(mark, g_mark, 4) == 0;
    ULONGLONG index = 0, left = (ULONGLONG)size.QuadPart;
    for (BOOL last = FALSE; ok && !last; ++index) {
        DWORD length = 0, bytes;
        BYTE nonce[NONCE], tag[TAG];
        if (seal) {
            bytes = left > CHUNK ? CHUNK : (DWORD)left;
            last = left <= CHUNK;
            length = bytes | (last ? LAST_CHUNK : 0);
            ok = ReadFile(in, clear, bytes, &done, NULL) && done == bytes &&
                 BCRYPT_SUCCESS(BCryptGenRandom(NULL, nonce, NONCE, BCRYPT_USE_SYSTEM_PREFERRED_RNG)) &&
                 Crypt(key, TRUE, nonce, tag, index, length, clear, hidden, bytes) &&
                 WriteFile(out, &length, 4, &done, NULL) && WriteFile(out, nonce, NONCE, &done, NULL) &&
                 WriteFile(out, tag, TAG, &done, NULL) && WriteFile(out, hidden, bytes, &done, NULL) &&
                 done == bytes;
            left -= bytes;
        } else {
            ok = ReadFile(in, &length, 4, &done, NULL) && done == 4;
            bytes = length & ~LAST_CHUNK;
            last = (length & LAST_CHUNK) != 0;
            ok = ok && bytes <= CHUNK && ReadFile(in, nonce, NONCE, &done, NULL) && done == NONCE &&
                 ReadFile(in, tag, TAG, &done, NULL) && done == TAG && ReadFile(in, hidden, bytes, &done, NULL) &&
                 done == bytes && Crypt(key, FALSE, nonce, tag, index, length, hidden, clear, bytes) &&
                 WriteFile(out, clear, bytes, &done, NULL) && done == bytes;
        }
    }
    if (ok) ok = FlushFileBuffers(out);
    if (key) BCryptDestroyKey(key);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    if (clear) SecureZeroMemory(clear, CHUNK);
    free(clear);
    free(hidden);
    CloseHandle(in);
    if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
    if (ok) ok = MoveFileExW(part, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!ok) EraseFile(part);
    return ok;
}

BOOL SealFile(const WCHAR *from, const WCHAR *to, const BYTE key[SEALED_KEY_BYTES])
{
    return Transform(from, to, key, TRUE);
}

BOOL UnsealFile(const WCHAR *from, const WCHAR *to, const BYTE key[SEALED_KEY_BYTES])
{
    return Transform(from, to, key, FALSE);
}

static BOOL Wanted(FILETIME made, const FILETIME *created, int count)
{
    ULARGE_INTEGER then, now;
    then.LowPart = made.dwLowDateTime;
    then.HighPart = made.dwHighDateTime;
    for (int i = 0; i < count; ++i) {
        now.LowPart = created[i].dwLowDateTime;
        now.HighPart = created[i].dwHighDateTime;
        if (then.QuadPart <= now.QuadPart && now.QuadPart - then.QuadPart <= REACH) return TRUE;
    }
    return FALSE;
}

int NotesRemoveNotes(const WCHAR *path, const FILETIME *created, int count)
{
    FILE *file = _wfopen(path, L"rb");
    if (!file) return -1;
    long size = -1;
    if (fseek(file, 0, SEEK_END) == 0) size = ftell(file);
    rewind(file);
    BYTE *in = size >= (long)sizeof(FileHeader) ? (BYTE *)malloc((size_t)size) : NULL;
    BYTE *out = in ? (BYTE *)malloc((size_t)size) : NULL;
    BOOL ok = out && fread(in, 1, (size_t)size, file) == (size_t)size;
    fclose(file);
    FileHeader header = { 0 };
    if (ok) {
        memcpy(&header, in, sizeof(header));
        ok = header.magic == FILE_MAGIC && header.version >= 5 && header.version <= FILE_VERSION;
    }
    size_t pos = sizeof(header), used = sizeof(header);
    DWORD kept = 0;
    for (DWORD i = 0; ok && i < header.count; ++i) {
        size_t start = pos;
        FileNoteV4 record;
        size_t fixed = sizeof(record) + sizeof(FileNoteExtV5) + (header.version >= 7 ? sizeof(FileNoteExtV7) : 0) +
                       (header.version >= 8 ? sizeof(FileNoteExtV8) : 0);
        if (fixed > (size_t)size - pos) { ok = FALSE; break; }
        memcpy(&record, in + pos, sizeof(record));
        pos += fixed;
        if (record.note.note.content_length > (size_t)size - pos) { ok = FALSE; break; }
        pos += record.note.note.content_length;
        for (DWORD link = 0; ok && link < record.link_count; ++link) {
            FileLinkV4 entry;
            if (sizeof(entry) > (size_t)size - pos) { ok = FALSE; break; }
            memcpy(&entry, in + pos, sizeof(entry));
            pos += sizeof(entry);
            if ((unsigned long long)entry.target_length * sizeof(WCHAR) > (size_t)size - pos) { ok = FALSE; break; }
            pos += (size_t)entry.target_length * sizeof(WCHAR);
        }
        if (ok && !Wanted(record.note.created, created, count)) {
            memcpy(out + used, in + start, pos - start);
            used += pos - start;
            ++kept;
        }
    }
    int gone = ok ? (int)(header.count - kept) : -1;
    if (gone > 0) {
        header.count = kept;
        memcpy(out, &header, sizeof(header));
        WCHAR waiting[MAX_PATH * 2];
        swprintf(waiting, _countof(waiting), L"%ls.new", path);
        FILE *to = _wfopen(waiting, L"wb");
        BOOL written = to && fwrite(out, 1, used, to) == used;
        if (to && !NotesCloseDurably(to)) written = FALSE;
        if (written) written = EraseAndReplace(waiting, path);
        if (!written) {
            EraseFile(waiting);
            gone = -1;
        }
    }
    free(in);
    free(out);
    return gone;
}

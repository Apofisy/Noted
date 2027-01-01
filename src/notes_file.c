#include "notes_file.h"

#include <errno.h>
#include <io.h>
#include <share.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static BOOL Skip(FILE *file, long long *left, size_t bytes)
{
    if ((long long)bytes > *left) return FALSE;
    *left -= (long long)bytes;
    return _fseeki64(file, (long long)bytes, SEEK_CUR) == 0;
}

static BOOL Take(FILE *file, long long *left, void *data, size_t bytes)
{
    if ((long long)bytes > *left || fread(data, 1, bytes, file) != bytes) return FALSE;
    *left -= (long long)bytes;
    return TRUE;
}

static BOOL CheckNote(FILE *file, long long *left, DWORD version, int *locked)
{
    FileNoteV4 record;
    FileNoteExtV5 extension;
    FileNoteExtV7 folder;
    FileNoteExtV8 page;
    memset(&record, 0, sizeof(record));
    memset(&extension, 0, sizeof(extension));
    size_t head = version >= 4 ? sizeof(FileNoteV4) : version >= 3 ? sizeof(FileNoteV3) : sizeof(FileNote);
    if (!Take(file, left, &record, head)) return FALSE;
    if (version >= 5 && (!Take(file, left, &extension, sizeof(extension)) ||
                         !wmemchr(extension.tags, L'\0', MAX_NOTE_TAGS_CHARS))) {
        return FALSE;
    }
    if (version >= 7 && (!Take(file, left, &folder, sizeof(folder)) ||
                         !wmemchr(folder.folder, L'\0', MAX_FOLDER_CHARS))) {
        return FALSE;
    }
    if (version >= 8 && !Take(file, left, &page, sizeof(page))) return FALSE;
    const FileNote *note = &record.note.note;
    if (version >= 3 && !wmemchr(record.note.title, L'\0', MAX_NOTE_TITLE_CHARS)) return FALSE;
    if (version == 1 ? note->content_length > MAX_TEXT_CHARS
                     : note->content_length == 0 || note->content_length > MAX_RTF_BYTES) {
        return FALSE;
    }
    if (note->width < 120 || note->width > 10000 || note->height < 80 || note->height > 10000) return FALSE;
    DWORD links = version >= 4 ? record.link_count : 0;
    if (links > MAX_NOTE_LINKS) return FALSE;
    if (!Skip(file, left, version == 1 ? (size_t)note->content_length * sizeof(WCHAR) : note->content_length)) {
        return FALSE;
    }
    for (DWORD i = 0; i < links; ++i) {
        FileLinkV4 link;
        if (!Take(file, left, &link, sizeof(link)) || link.start < 0 || link.end <= link.start ||
            link.end > MAX_TEXT_CHARS || link.target_length == 0 || link.target_length > MAX_LINK_TARGET_CHARS) {
            return FALSE;
        }
        WCHAR target[MAX_LINK_TARGET_CHARS];
        if (!Take(file, left, target, (size_t)link.target_length * sizeof(WCHAR)) ||
            wmemchr(target, L'\0', link.target_length)) {
            return FALSE;
        }
    }
    if (version >= 6 && (extension.flags & NOTE_EXT_LOCKED) && locked) ++*locked;
    return TRUE;
}

NotesFileState NotesFileCheck(const WCHAR *path, int *count, int *locked)
{
    if (count) *count = 0;
    if (locked) *locked = 0;
    FILE *file = _wfsopen(path, L"rb", _SH_DENYNO);
    if (!file) return errno == ENOENT ? NOTES_MISSING : NOTES_BUSY;
    long long size = -1;
    if (_fseeki64(file, 0, SEEK_END) == 0) size = _ftelli64(file);
    rewind(file);
    FileHeader header;
    long long left = size;
    NotesFileState state = NOTES_DAMAGED;
    if (size >= 0 && Take(file, &left, &header, sizeof(header)) && header.magic == FILE_MAGIC &&
        header.version >= 1) {
        if (header.version > FILE_VERSION) {
            state = NOTES_NEWER;
        } else if (header.count <= MAX_NOTES) {
            int sealed = 0;
            DWORD i = 0;
            while (i < header.count && CheckNote(file, &left, header.version, &sealed)) ++i;
            if (i == header.count) {
                state = NOTES_OK;
                if (count) *count = (int)header.count;
                if (locked) *locked = sealed;
            }
        }
    }
    fclose(file);
    return state;
}

BOOL NotesCloseDurably(FILE *file)
{
    if (!file) return FALSE;
    BOOL ok = fflush(file) == 0 && !ferror(file) && _commit(_fileno(file)) == 0;
    if (fclose(file) != 0) ok = FALSE;
    return ok;
}

BOOL NotesReplaceFile(const WCHAR *from, const WCHAR *to)
{
    for (int attempt = 0; attempt < 8; ++attempt) {
        if (MoveFileExW(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return TRUE;
        DWORD error = GetLastError();
        if (error != ERROR_ACCESS_DENIED && error != ERROR_SHARING_VIOLATION && error != ERROR_LOCK_VIOLATION) {
            break;
        }
        Sleep(60);
    }
    return FALSE;
}

BOOL NotesCopyFile(const WCHAR *from, const WCHAR *to)
{
    WCHAR temporary[MAX_PATH * 2];
    if (swprintf_s(temporary, _countof(temporary), L"%s.copy", to) < 0) return FALSE;
    if (!CopyFileW(from, temporary, FALSE)) return FALSE;
    HANDLE handle = CreateFileW(temporary, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (handle != INVALID_HANDLE_VALUE) {
        FlushFileBuffers(handle);
        CloseHandle(handle);
    }
    if (NotesReplaceFile(temporary, to)) return TRUE;
    DeleteFileW(temporary);
    return FALSE;
}

static BOOL WrittenAt(const WCHAR *path, FILETIME *when)
{
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &data)) return FALSE;
    *when = data.ftLastWriteTime;
    return TRUE;
}

BOOL NotesFindGoodCopy(const WCHAR *data_folder, WCHAR *path, size_t capacity)
{
    WCHAR best[MAX_PATH] = L"", candidate[MAX_PATH];
    FILETIME best_time = { 0, 0 }, when;
    swprintf_s(candidate, _countof(candidate), L"%s\\notes.dat.tmp", data_folder);
    if (NotesFileCheck(candidate, NULL, NULL) == NOTES_OK && WrittenAt(candidate, &when)) {
        wcscpy_s(best, _countof(best), candidate);
        best_time = when;
    }
    WCHAR pattern[MAX_PATH];
    swprintf_s(pattern, _countof(pattern), L"%s\\Backups\\notes-*.dat", data_folder);
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW(pattern, &data);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            if (CompareFileTime(&data.ftLastWriteTime, &best_time) <= 0) continue;
            swprintf_s(candidate, _countof(candidate), L"%s\\Backups\\%s", data_folder, data.cFileName);
            if (NotesFileCheck(candidate, NULL, NULL) != NOTES_OK) continue;
            wcscpy_s(best, _countof(best), candidate);
            best_time = data.ftLastWriteTime;
        } while (FindNextFileW(find, &data));
        FindClose(find);
    }
    if (!best[0] || wcslen(best) >= capacity) return FALSE;
    wcscpy_s(path, capacity, best);
    return TRUE;
}

BOOL NotesSetAside(const WCHAR *data_folder)
{
    WCHAR folder[MAX_PATH];
    swprintf_s(folder, _countof(folder), L"%s\\Damaged", data_folder);
    if (!CreateDirectoryW(folder, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return FALSE;
    SYSTEMTIME now;
    GetLocalTime(&now);
    static const WCHAR *names[] = { L"notes.dat", L"shapes.txt" };
    static const WCHAR *kept[] = { L"dat", L"shp" };
    for (int i = 0; i < 2; ++i) {
        WCHAR from[MAX_PATH], to[MAX_PATH];
        swprintf_s(from, _countof(from), L"%s\\%s", data_folder, names[i]);
        if (GetFileAttributesW(from) == INVALID_FILE_ATTRIBUTES) continue;
        swprintf_s(to, _countof(to), L"%s\\notes-%04u%02u%02u-%02u%02u%02u-%03u.%s", folder, now.wYear,
                   now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, now.wMilliseconds, kept[i]);
        if (!CopyFileW(from, to, TRUE)) return FALSE;
    }
    return TRUE;
}

#define LOCK_SECTION_CHARS 4096

/* A whole section as "key=value" strings, each ending in zero, then one more zero. */
static BOOL ReadSection(const WCHAR *path, const WCHAR *section, WCHAR *text)
{
    DWORD got = GetPrivateProfileSectionW(section, text, LOCK_SECTION_CHARS, path);
    if (got == 0 || got >= LOCK_SECTION_CHARS - 2) return FALSE;
    WCHAR salt[80];
    GetPrivateProfileStringW(section, L"Salt", L"", salt, (DWORD)_countof(salt), path);
    return salt[0] != L'\0';
}

#define CHANGE_SECTION L"LockChange"

/* Size and time of the notes file: it is replaced whole by a save, so either says it was written. */
static BOOL NotesMark(const WCHAR *path, WCHAR *mark, size_t capacity)
{
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &data)) return FALSE;
    swprintf_s(mark, capacity, L"%08lX%08lX%08lX", (unsigned long)data.nFileSizeLow,
               (unsigned long)data.ftLastWriteTime.dwHighDateTime, (unsigned long)data.ftLastWriteTime.dwLowDateTime);
    return TRUE;
}

BOOL NotesBeginLockChange(const WCHAR *settings_path, const WCHAR *notes_path)
{
    WCHAR text[LOCK_SECTION_CHARS], mark[40];
    if (!ReadSection(settings_path, L"Lock", text) || !NotesMark(notes_path, mark, _countof(mark))) return FALSE;
    size_t at = 0;
    while (text[at]) at += wcslen(text + at) + 1;
    if (at + 64 >= LOCK_SECTION_CHARS) return FALSE;
    swprintf_s(text + at, LOCK_SECTION_CHARS - at, L"NotesMark=%s", mark);
    text[at + wcslen(text + at) + 1] = L'\0';
    return WritePrivateProfileSectionW(CHANGE_SECTION, text, settings_path);
}

void NotesEndLockChange(const WCHAR *settings_path)
{
    WritePrivateProfileStringW(CHANGE_SECTION, NULL, NULL, settings_path);
}

int NotesFinishInterruptedLockChange(const WCHAR *settings_path, const WCHAR *notes_path)
{
    WCHAR text[LOCK_SECTION_CHARS], before[40], mark[40];
    if (!ReadSection(settings_path, CHANGE_SECTION, text) || !NotesMark(notes_path, mark, _countof(mark))) return 0;
    GetPrivateProfileStringW(CHANGE_SECTION, L"NotesMark", L"", before, (DWORD)_countof(before), settings_path);
    int result = 2;
    if (wcscmp(before, mark) == 0) {
        if (!WritePrivateProfileSectionW(L"Lock", text, settings_path)) return 0; /* tried again next time */
        WritePrivateProfileStringW(L"Lock", L"NotesMark", NULL, settings_path);
        result = 1;
    }
    NotesEndLockChange(settings_path);
    return result;
}

BOOL NotesKeepLockSettings(const WCHAR *settings_path, const WCHAR *kept_path)
{
    BOOL any = FALSE, ok = TRUE;
    for (int i = 0; i <= 9; ++i) {
        WCHAR section[16] = L"Lock", text[LOCK_SECTION_CHARS];
        if (i) swprintf_s(section, _countof(section), L"LockOld%d", i);
        if (!ReadSection(settings_path, section, text)) continue;
        any = TRUE;
        ok = WritePrivateProfileSectionW(section, text, kept_path) && ok;
    }
    return any && ok;
}

static BOOL SaltKnown(const WCHAR *settings_path, const WCHAR *salt)
{
    for (int i = 0; i <= 9; ++i) {
        WCHAR section[16] = L"Lock", other[80];
        if (i) swprintf_s(section, _countof(section), L"LockOld%d", i);
        GetPrivateProfileStringW(section, L"Salt", L"", other, (DWORD)_countof(other), settings_path);
        if (_wcsicmp(other, salt) == 0) return TRUE;
    }
    return FALSE;
}

BOOL NotesAddLockSettings(const WCHAR *settings_path, const WCHAR *kept_path)
{
    /* what the file has now, read before it is written over */
    static WCHAR had[10][LOCK_SECTION_CHARS], salts[10][80];
    BOOL present[10];
    for (int i = 0; i <= 9; ++i) {
        WCHAR section[16] = L"Lock";
        if (i) swprintf_s(section, _countof(section), L"LockOld%d", i);
        present[i] = ReadSection(kept_path, section, had[i]);
        GetPrivateProfileStringW(section, L"Salt", L"", salts[i], (DWORD)_countof(salts[i]), kept_path);
    }
    if (!NotesKeepLockSettings(settings_path, kept_path)) return FALSE;
    BOOL ok = TRUE;
    for (int i = 0; i <= 9; ++i) {
        if (!present[i] || SaltKnown(kept_path, salts[i])) continue;
        for (int slot = 1; slot <= 9; ++slot) {
            WCHAR free_section[16], used[80];
            swprintf_s(free_section, _countof(free_section), L"LockOld%d", slot);
            GetPrivateProfileStringW(free_section, L"Salt", L"", used, (DWORD)_countof(used), kept_path);
            if (used[0]) continue;
            ok = WritePrivateProfileSectionW(free_section, had[i], kept_path) && ok;
            break;
        }
    }
    return ok;
}

BOOL NotesBringBackLockSettings(const WCHAR *kept_path, const WCHAR *settings_path)
{
    BOOL changed = FALSE;
    for (int i = 0; i <= 9; ++i) {
        WCHAR section[16] = L"Lock", text[LOCK_SECTION_CHARS], salt[80], current[80];
        if (i) swprintf_s(section, _countof(section), L"LockOld%d", i);
        if (!ReadSection(kept_path, section, text)) continue;
        GetPrivateProfileStringW(section, L"Salt", L"", salt, (DWORD)_countof(salt), kept_path);
        if (SaltKnown(settings_path, salt)) continue;
        GetPrivateProfileStringW(L"Lock", L"Salt", L"", current, (DWORD)_countof(current), settings_path);
        if (i == 0 && !current[0]) {
            changed = WritePrivateProfileSectionW(L"Lock", text, settings_path) || changed;
            continue;
        }
        for (int slot = 1; slot <= 9; ++slot) {
            WCHAR free_section[16], used[80];
            swprintf_s(free_section, _countof(free_section), L"LockOld%d", slot);
            GetPrivateProfileStringW(free_section, L"Salt", L"", used, (DWORD)_countof(used), settings_path);
            if (used[0]) continue;
            changed = WritePrivateProfileSectionW(free_section, text, settings_path) || changed;
            break;
        }
    }
    return changed;
}

void NotesRepairHistory(const WCHAR *path, DWORD magic, DWORD max_length)
{
    HANDLE file = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return;
    LARGE_INTEGER size;
    DWORD found = 0, got = 0;
    if (!GetFileSizeEx(file, &size)) {
        CloseHandle(file);
        return;
    }
    if (size.QuadPart < (LONGLONG)sizeof(found)) { /* not even the mark: start again */
        CloseHandle(file);
        DeleteFileW(path);
        return;
    }
    if (!ReadFile(file, &found, sizeof(found), &got, NULL) || got != sizeof(found) || found != magic) {
        CloseHandle(file); /* not ours to cut */
        return;
    }
    LONGLONG whole = sizeof(found);
    BOOL read_ok = TRUE;
    while (whole + 16 <= size.QuadPart) {
        BYTE record[16];
        LARGE_INTEGER at;
        at.QuadPart = whole;
        if (!SetFilePointerEx(file, at, NULL, FILE_BEGIN) ||
            !ReadFile(file, record, sizeof(record), &got, NULL) || got != sizeof(record)) {
            read_ok = FALSE;
            break;
        }
        DWORD length;
        memcpy(&length, record + 8, sizeof(length));
        if (length == 0 || length > max_length || whole + 16 + (LONGLONG)length > size.QuadPart) break;
        whole += 16 + (LONGLONG)length;
    }
    if (read_ok && whole < size.QuadPart) {
        LARGE_INTEGER at;
        at.QuadPart = whole;
        if (SetFilePointerEx(file, at, NULL, FILE_BEGIN)) SetEndOfFile(file);
    }
    CloseHandle(file);
}

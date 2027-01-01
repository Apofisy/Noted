#ifndef NOTED_NOTES_FILE_H
#define NOTED_NOTES_FILE_H
/* The notes file on disk: its layout, checking that one can be read before it is trusted, writing so
 * that a power cut cannot leave half a file, and finding a good copy when the file is damaged.
 * No windows here, so it can be tested on its own. */
#include <stdio.h>
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MAX_NOTES 500
#define MAX_TEXT_CHARS 500000
#define MAX_NOTE_TITLE_CHARS 128
#define MAX_NOTE_TAGS_CHARS 96
#define MAX_FOLDER_CHARS 128
#define MAX_LINK_TARGET_CHARS 8192
#define MAX_NOTE_LINKS 4096
/* The largest note the file can hold, and the largest a paste or an inserted picture may make one
 * (the difference is room for what locking adds). */
#define MAX_RTF_BYTES (64u * 1024u * 1024u)
#define MAX_NOTE_BYTES (MAX_RTF_BYTES - 4u * 1024u * 1024u)

#define FILE_MAGIC 0x4445544Eu
/* Version 6 can hold encrypted (locked) notes; older Noted builds refuse it
 * instead of mistaking the encrypted bytes for text. */
/* Version 9: a locked note's links and file keys are inside its encrypted text; builds that would lose
 * them refuse the file. */
#define FILE_VERSION 9u

#pragma pack(push, 1)
typedef struct {
    DWORD magic;
    DWORD version;
    DWORD count;
} FileHeader;

typedef struct {
    LONG x;
    LONG y;
    LONG width;
    LONG height;
    DWORD color;
    DWORD flags;
    DWORD content_length;
} FileNote;

typedef struct {
    FileNote note;
    WCHAR title[MAX_NOTE_TITLE_CHARS];
    FILETIME created;
    FILETIME modified;
} FileNoteV3;

typedef struct {
    FileNoteV3 note;
    DWORD link_count;
} FileNoteV4;

typedef struct {
    DWORD opacity;
    FILETIME alarm;
    DWORD alarm_repeat;
    DWORD flags; /* version 6: NOTE_EXT_LOCKED; always 0 before */
    WCHAR tags[MAX_NOTE_TAGS_CHARS];
} FileNoteExtV5;

#define NOTE_EXT_LOCKED 1u

/* Version 7: the branch (folder) a note is filed in. */
typedef struct {
    WCHAR folder[MAX_FOLDER_CHARS];
} FileNoteExtV7;

/* Version 8: the page's place in its branch and its sub-page level. */
typedef struct {
    LONG page_order;
    LONG page_level;
    DWORD reserved[2];
} FileNoteExtV8;

typedef struct {
    LONG start;
    LONG end;
    DWORD target_length;
} FileLinkV4;
#pragma pack(pop)

typedef enum {
    NOTES_OK,
    NOTES_MISSING,
    NOTES_BUSY,    /* it is there but cannot be opened just now */
    NOTES_DAMAGED, /* cut short or not a notes file */
    NOTES_NEWER    /* written by a later Noted */
} NotesFileState;

/* Reads a whole notes file the way loading does, without changing anything. `count` and `locked`
 * (either may be NULL) get the number of notes and of locked ones when it is NOTES_OK. */
NotesFileState NotesFileCheck(const WCHAR *path, int *count, int *locked);

/* Pushes what was written all the way to the disk, then closes. FALSE if any of it failed. */
BOOL NotesCloseDurably(FILE *file);
/* Puts `from` in the place of `to` in one step, trying again for a moment if another program
 * (antivirus, a sync tool) is holding it. */
BOOL NotesReplaceFile(const WCHAR *from, const WCHAR *to);
/* A password change writes the new password first and the notes after it. Before it starts, the lock settings
 * are put aside with a mark of the notes file as it is; if Noted stops in between, the next start puts them back. */
BOOL NotesBeginLockChange(const WCHAR *settings_path, const WCHAR *notes_path);
void NotesEndLockChange(const WCHAR *settings_path);
/* 0 nothing was left unfinished; 1 the notes were not saved, so the previous password is back; 2 the notes had
 * been saved, so the new password stays. */
int NotesFinishInterruptedLockChange(const WCHAR *settings_path, const WCHAR *notes_path);
/* Copies through a temporary file, so `to` is either the old file or the whole new one. */
BOOL NotesCopyFile(const WCHAR *from, const WCHAR *to);

/* The most recent copy that reads correctly: Backups\notes-*.dat, or notes.dat.tmp left by an
 * interrupted save. FALSE when there is none. */
BOOL NotesFindGoodCopy(const WCHAR *data_folder, WCHAR *path, size_t capacity);
/* Keeps copies of notes.dat and shapes.txt as they are now in the "Damaged" folder. */
BOOL NotesSetAside(const WCHAR *data_folder);

/* A version history is a mark followed by records of {time (8 bytes), length, reserved, data}. Cuts
 * off a record left half written (power cut, full disk), which would hide every version added after
 * it. */
void NotesRepairHistory(const WCHAR *path, DWORD magic, DWORD max_length);

/* The lock settings (without them locked notes cannot be opened, whatever the password), copied
 * into a small file kept beside each backup. TRUE if there was something to keep and it was kept. */
BOOL NotesKeepLockSettings(const WCHAR *settings_path, const WCHAR *kept_path);
/* Puts the lock settings in use into the kept file (made if it is not there). What the file already had under
 * another password stays, among its older passwords. */
BOOL NotesAddLockSettings(const WCHAR *settings_path, const WCHAR *kept_path);
/* Brings them back from such a file: as the current password if there is none, otherwise as an older
 * password (so notes locked under it can still be opened), unless it is already known. TRUE if the
 * settings were changed. */
BOOL NotesBringBackLockSettings(const WCHAR *kept_path, const WCHAR *settings_path);

#ifdef __cplusplus
}
#endif
#endif

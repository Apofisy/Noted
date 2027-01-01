#ifndef NOTED_SEALED_FILES_H
#define NOTED_SEALED_FILES_H
/* Files that belong to locked notes: erased so that they cannot simply be read back, or encrypted under
 * a random key of their own (the key is kept inside the note's encrypted text). */
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SEALED_KEY_BYTES 32

/* Writes zeros over the file, then deletes it. TRUE when it is gone (or was never there). On SSDs and
 * synced folders the old bytes may still exist somewhere Noted cannot reach. */
BOOL EraseFile(const WCHAR *path);
/* Puts `from` where `to` is, erasing what was there only once the new file is in place. TRUE when the new
 * file is in and no old bytes are left. When it cannot be put in place, `to` is as it was. */
BOOL EraseAndReplace(const WCHAR *from, const WCHAR *to);
/* `old` is what EraseAndReplace left behind ("x.old"): put back when x is missing, otherwise erased. */
BOOL TidyReplaced(const WCHAR *old);
/* Gives the file new contents, written aside first: when that fails (a full disk, the file held open) the
 * old file is left whole. The old bytes are erased. With no contents the file itself is erased. */
BOOL EraseAndRewrite(const WCHAR *path, const void *data, size_t length);
BOOL SealedNewKey(BYTE key[SEALED_KEY_BYTES]);
/* Both write through a ".part" file, so `to` is either untouched or complete. */
BOOL SealFile(const WCHAR *from, const WCHAR *to, const BYTE key[SEALED_KEY_BYTES]);
BOOL UnsealFile(const WCHAR *from, const WCHAR *to, const BYTE key[SEALED_KEY_BYTES]);

/* Rewrites a notes file without the notes made at the times given (each also matched a few ticks
 * earlier, for notes renumbered because two shared a time). Returns how many went, -1 if the file
 * could not be read or written; then it is unchanged. */
int NotesRemoveNotes(const WCHAR *path, const FILETIME *created, int count);

#ifdef __cplusplus
}
#endif
#endif

#ifndef NOTED_NOTE_LOCK_H
#define NOTED_NOTE_LOCK_H
/* Password protection for notes.
 *
 * One Noted password protects every locked note. The password itself is
 * never stored: a random salt and a PBKDF2-SHA256 verifier live in
 * settings.ini. The text of a locked note is stored encrypted with AES-256-GCM
 * under a key derived from the password, so it cannot be read from notes.dat
 * or a backup without the password.
 *
 * Recovery code: every time the password is set or changed, Noted also makes
 * a one-time recovery code and shows it once. It is a second, independent way
 * to prove who you are: the same encryption key is wrapped a second time
 * under a key derived from the code, the same way it is wrapped under the
 * password. Losing the password is then not fatal if the code was saved
 * somewhere safe - "Forgot password?" accepts it in place of the password,
 * after which a brand new password (and a brand new code) can be set.
 * A password set before this code existed has no code and cannot be
 * recovered this way; changing its password once adds one from then on.
 */
#include <windows.h>

BOOL NoteLockHasPassword(const WCHAR *settings_path);
/* True once a recovery code exists (always true after a password set with the
 * current Noted, false for one set by an older build that has not changed its
 * password since). */
BOOL NoteLockHasRecoveryCode(const WCHAR *settings_path);
/* Make a new password (new salt) and a fresh recovery code. Locked notes must
 * already be open, because the old key is replaced; the caller re-encrypts
 * them on the next save. `recovery_code` receives the new code as text to
 * show once; its capacity must be at least 32 characters. */
BOOL NoteLockSetPassword(const WCHAR *settings_path, const WCHAR *password,
                         WCHAR *recovery_code, size_t recovery_code_capacity);
/* Makes a new recovery code for the password as it is now, without changing the password. The key
 * must be open (the password just typed). Any earlier code stops working. `recovery_code` receives
 * the code to show once; its capacity must be at least 32 characters. */
BOOL NoteLockCreateRecoveryCode(const WCHAR *settings_path, WCHAR *recovery_code,
                                size_t recovery_code_capacity);
/* Check a password; on success the key stays in memory until Forget. */
BOOL NoteLockTryPassword(const WCHAR *settings_path, const WCHAR *password);
/* Check a recovery code instead of the password: the same key is unlocked
 * (typos and spacing/dashes in `code` are ignored). On success this note's
 * notes are open exactly as if the password had been typed - set a new
 * password next (NoteLockSetPassword) so the account has one again. */
BOOL NoteLockTryRecovery(const WCHAR *settings_path, const WCHAR *code);
/* True when an older password was started over but its check data is kept (sections [LockOld1]...). */
BOOL NoteLockHasOld(const WCHAR *settings_path);
/* Opens a note sealed under one of those older passwords, given that old password or its recovery
 * code. `plain` is allocated with malloc; the caller frees it. */
BOOL NoteLockOpenWithOld(const WCHAR *settings_path, const WCHAR *text, const BYTE *sealed,
                         size_t length, BYTE **plain, size_t *plain_length);
/* Removes the current password and its recovery code, and forgets the key. Only what is needed to
 * check them is kept, among the older passwords, so that a note locked under them (in a backup, say)
 * can still be opened. The caller unlocks and saves the notes first. */
BOOL NoteLockRemovePassword(const WCHAR *settings_path);
/* Keeps the present password's check data among the older ones, before a new password is set while some note
 * stays sealed under the present one. Never writes over an older one: FALSE when all places are taken.
 * `added` receives the name of the section written, empty when it was there already. */
BOOL NoteLockKeepAsOld(const WCHAR *settings_path, WCHAR *added, size_t capacity);
BOOL NoteLockCanKeepAsOld(const WCHAR *settings_path);
BOOL NoteLockIsOpen(void);
void NoteLockForget(void);
#define NOTE_LOCK_KEY_BYTES 32
/* A copy of the open key, so that old copies sealed with it can be opened after the key has changed.
 * The caller zeroes it. */
BOOL NoteLockExportKey(BYTE key[NOTE_LOCK_KEY_BYTES]);
BOOL NoteLockOpenUsing(const BYTE key[NOTE_LOCK_KEY_BYTES], const BYTE *sealed, size_t length, BYTE **plain,
                       size_t *plain_length);
/* NULL when `password` may be chosen as a new password, otherwise what is wrong with it. */
const WCHAR *NoteLockPasswordProblem(const WCHAR *password);
/* With the clipboard open and just emptied or filled: keeps what is on it out of Windows' clipboard history
 * and off other devices. */
void NoteLockKeepOffHistory(void);
/* The same, for text copied from a locked note, which is also marked as such. */
void NoteLockMarkLockedCopy(void);
/* Empties the clipboard if it still holds something copied from a locked note. FALSE if it could not. */
BOOL NoteLockEmptyLockedCopy(HWND owner);
/* Closes any password or recovery code box that is waiting for typing, as if Cancel was pressed. */
void NoteLockCancelPrompts(void);

/* Encrypted content starts with a fixed marker, so it can be told apart from
 * ordinary RTF when notes are loaded. */
BOOL NoteLockIsSealed(const BYTE *data, size_t length);
/* Both allocate the result with malloc; the caller frees it. */
BOOL NoteLockSeal(const BYTE *plain, size_t length, BYTE **sealed,
                  size_t *sealed_length);
BOOL NoteLockOpen(const BYTE *sealed, size_t length, BYTE **plain,
                  size_t *plain_length);

/* Modal password box. With confirm, asks twice and requires a match. Each
 * field has the classic eye button beside it to show the password in the
 * clear while held revealed. */
BOOL NoteLockPrompt(HWND owner, const WCHAR *title, const WCHAR *message,
                    BOOL confirm, const WCHAR *field_label, BOOL mask,
                    WCHAR *password, size_t capacity);

/* Modal recovery-code box: one square per character, in groups of 4 with a
 * dash between groups, the same shape as the code itself. Pasting the whole
 * code (with or without its dashes) into any square fills the rest. `code`
 * receives it back the same way - with dashes - ready for NoteLockTryRecovery. */
BOOL NoteLockPromptRecoveryCode(HWND owner, const WCHAR *title, const WCHAR *message,
                                WCHAR *code, size_t capacity);

/* Shows a new recovery code once, in read-only squares laid out like the entry box, with Copy,
 * "Email it to me" and Done. Returns 1 if "Email it to me" was chosen (the caller opens the mail
 * app; nothing is sent by Noted), otherwise 0. */
int NoteLockShowRecoveryCode(HWND owner, const WCHAR *title, const WCHAR *message,
                             const WCHAR *code);

/* The dialogs follow the app's dark mode: `source` says whether it is on right now. */
void NoteLockSetDarkSource(BOOL (*source)(void));
#endif

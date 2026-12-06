#ifndef NOTED_SPELL_REVIEW_H
#define NOTED_SPELL_REVIEW_H
/* Spelling review with the Windows spell checker (the same engine and
 * dictionaries as the rest of Windows). Works on any RichEdit control. */
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SPELL_LANGUAGE_CHARS 85 /* LOCALE_NAME_MAX_LENGTH */

/* Language tags Windows can check, e.g. "en-US", "it-IT". Returns the count. */
int SpellListLanguages(WCHAR (*tags)[SPELL_LANGUAGE_CHARS], int capacity);
BOOL SpellIsSupported(const WCHAR *language);
/* Pick a usable language: the wanted one, else the user's, else English. */
void SpellDefaultLanguage(const WCHAR *wanted, WCHAR *language, size_t capacity);
/* Display name in the user's language, e.g. "English (United States)". */
void SpellLanguageName(const WCHAR *language, WCHAR *name, size_t capacity);

/* Walk the misspellings in the editor with a Change / Ignore / Add dialog.
 * Returns the number of words changed, or -1 if spell checking is not
 * available for the language. */
int SpellReview(HWND owner, HWND editor, const WCHAR *language);

/* Suggestions for one word. Returns 0 when the word is spelled correctly
 * (or cannot be checked), otherwise the number of suggestions written. A
 * misspelled word with no suggestions returns 1 with an empty first entry. */
int SpellSuggest(const WCHAR *language, const WCHAR *word,
                 WCHAR (*suggestions)[64], int capacity);
void SpellIgnoreWord(const WCHAR *language, const WCHAR *word);
void SpellAddWord(const WCHAR *language, const WCHAR *word);

/* Turn red squiggles on or off in a RichEdit control (repaints it). */
void SpellSetLiveChecking(HWND editor, BOOL enabled, const WCHAR *language);

/* Misspellings in text: start and length of each (text offsets). Returns
 * how many were found, at most capacity. */
int SpellFindErrors(const WCHAR *language, const WCHAR *text, LONG *starts,
                    LONG *lengths, int capacity);

#ifdef __cplusplus
}
#endif
#endif

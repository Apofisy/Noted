/* The code window: a small dialog where the writer picks a language and types
 * or pastes code, with live syntax colours, and the code highlighter that
 * colours a stretch of an editor. It knows nothing about notes. */
#ifndef NOTED_CODE_DIALOG_H
#define NOTED_CODE_DIALOG_H

#include <windows.h>
#include "reminder_picker.h" /* ReminderColors: the same theme colours */

#ifdef __cplusplus
extern "C" {
#endif

int CodeLanguageCount(void);
const WCHAR *CodeLanguageName(int index);

/* Gives characters [start, end) of a rich edit control the code look for
 * `language`: monospace, a grey (or dark) background and coloured words.
 * `dark` picks the dark palette. */
void HighlightCode(HWND editor, LONG start, LONG end, int language, BOOL dark);

/* Shows the code window (modal). `initial` is the code to start with (may be
 * NULL); `language` is the starting language and receives the chosen one. On OK
 * returns a malloc'ed string with the code (lines end in \r, tabs are spaces);
 * the caller frees it. Returns NULL if cancelled or the box is empty. */
WCHAR *ShowCodeDialog(HWND owner, const ReminderColors *colors, BOOL dark_code,
                      const WCHAR *initial, int *language);

#ifdef __cplusplus
}
#endif

#endif

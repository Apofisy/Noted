/* The emoji picker: a small window with a grid of coloured emoji (pictures kept
 * inside the program). It knows nothing about notes: it tells the caller which
 * emoji was clicked. */
#ifndef NOTED_EMOJI_PICKER_H
#define NOTED_EMOJI_PICKER_H

#include <windows.h>
#include "reminder_picker.h" /* ReminderColors: the same theme colours */

#ifdef __cplusplus
extern "C" {
#endif

#define EMOJI_COUNT 40
#define EMOJI_PANEL (-1) /* the callback gets this for "More emoji (Win + .)" */

typedef void (*EmojiChosenFn)(void *context, int index);

const WCHAR *EmojiName(int index);

/* The PNG bytes of one emoji (inside the program). Returns FALSE if missing. */
BOOL EmojiPng(int index, const void **data, DWORD *size);

/* Shows the picker next to screen point `at`. It closes by itself when it loses
 * focus, on Esc, or after a choice; `chosen` is called after it has closed. */
void ShowEmojiPicker(HWND owner, POINT at, const ReminderColors *colors,
                     EmojiChosenFn chosen, void *context);

#ifdef __cplusplus
}
#endif

#endif

/* The reminder picker: a month calendar, a round clock for the hour and the
 * minute, and the repeat choices (once, every day, every week on chosen days,
 * every month, every year). It knows nothing about notes: it returns a date, a
 * time and a repeat choice. */
#ifndef NOTED_REMINDER_PICKER_H
#define NOTED_REMINDER_PICKER_H

#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    BOOL dark;
    COLORREF window;      /* dialog background */
    COLORREF panel;       /* cards and fields */
    COLORREF text;
    COLORREF muted;
    COLORREF accent;
    COLORREF accent_tint; /* soft accent: hover and selected backgrounds */
} ReminderColors;

#define REMINDER_ONCE 0
#define REMINDER_DAILY 1
#define REMINDER_WEEKLY 2
#define REMINDER_MONTHLY 3
#define REMINDER_YEARLY 4

typedef struct {
    SYSTEMTIME when; /* local date and time; the seconds are 0 */
    int kind;        /* REMINDER_ONCE ... REMINDER_YEARLY */
    int weekdays;    /* for weekly: bit 0 = Sunday ... bit 6 = Saturday */
} ReminderChoice;

#define REMINDER_CANCELLED 0
#define REMINDER_SET 1
#define REMINDER_CLEAR 2

/* Shows the picker (modal). choice is the starting point and receives the
 * answer. allow_clear adds a "Remove reminder" button. ui_font is the app's
 * normal font (used to find the typeface). Returns one of the REMINDER_* codes. */
int ShowReminderPicker(HWND owner, const WCHAR *note_title, const ReminderColors *colors,
                       BOOL allow_clear, ReminderChoice *choice);

#ifdef __cplusplus
}
#endif

#endif

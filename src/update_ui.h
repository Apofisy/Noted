#ifndef NOTED_UPDATE_UI_H
#define NOTED_UPDATE_UI_H
/* Updates as the user meets them: the choice (Automatic, Tell me, Off), the daily check,
 * the line at the bottom of the main window, and the page in Settings. */
#include <windows.h>

#define WM_NOTED_UPDATE (WM_APP + 20) /* to the manager: the worker has finished */
#define ID_UPDATE_TIMER 13            /* on the manager */
#define ID_UPDATE_LINE 1850
#define ID_UPDATE_MODE 4170           /* in Settings */
#define ID_UPDATE_NOW 4171
#define UPDATE_PAGE_CONTROLS 6

/* The choice, as kept in settings.ini. */
#define UPDATE_MODE_AUTOMATIC 1
#define UPDATE_MODE_TELL 2
#define UPDATE_MODE_OFF 3

/* update_ask.c: the question, asked once. Returns a mode, or 0 when closed without choosing.
 * Automatic is only offered to the installed copy. */
int UpdateAsk(HWND owner, HINSTANCE instance, BOOL installed);

/* At start, before any window: TRUE when a downloaded update is being installed and
 * Noted must quit now (the installer opens it again). */
BOOL UpdateUiInstallAtStart(const WCHAR *data_folder, BOOL background);
void UpdateUiStart(HWND manager, HINSTANCE instance, HFONT font);
void UpdateUiStop(void);
/* The line at the bottom right. Returns the width it takes (0 when there is nothing to say). */
int UpdateUiLayout(int right, int top, int height);
HWND UpdateUiLine(void);
void UpdateUiClicked(void);
void UpdateUiTimer(void);
void UpdateUiMessage(LPARAM lparam);
/* The person chose Exit: a downloaded update may be installed on the way out. */
void UpdateUiUserExit(void);
/* After the windows have closed: starts the installer when one is due. */
void UpdateUiOnQuit(void);

/* The Settings page. Fills controls (hidden or not is up to the caller) and returns how many. */
int UpdateUiCreatePage(HWND settings, HINSTANCE instance, HFONT title, HFONT text, HWND *controls);
void UpdateUiSettingsCommand(int id, int notification);

#endif

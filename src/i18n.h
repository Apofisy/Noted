#ifndef NOTED_I18N_H
#define NOTED_I18N_H
/* Translation of the interface.
 *
 * The code is written in English. Text is looked up in assets/lang/translations.tsv
 * at the last moment, where it is handed to Windows to be shown: menus, buttons,
 * message boxes, format strings. Text that has no entry stays as it is, and what the
 * user writes in their notes never goes through here.
 *
 * Include this AFTER all system headers: it puts itself in front of a few of them. */
#include <windows.h>
#include <commdlg.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { LANG_EN, LANG_DE, LANG_ES, LANG_FR, LANG_IT, LANG_PT, LANG_ZH, LANG_HI, LANG_PL, LANG_COUNT };

void I18nInit(const wchar_t *settings_path); /* NULL: follow the language of Windows */
void I18nUseLanguage(int language);          /* change it now (the installer's choice) */
int I18nLanguage(void);
const wchar_t *I18nLanguageName(int language); /* in that language itself */
BOOL I18nSaveLanguage(const wchar_t *settings_path, int language);
const wchar_t *Tr(const wchar_t *english);
/* For tests: load a table from memory. Returns the number of translations in use. */
int I18nLoadTable(const char *utf8, size_t bytes, int language);

BOOL I18nAppendMenu(HMENU menu, UINT flags, UINT_PTR id, const wchar_t *text);
BOOL I18nInsertMenu(HMENU menu, UINT position, UINT flags, UINT_PTR id, const wchar_t *text);
int I18nMessageBox(HWND owner, const wchar_t *text, const wchar_t *caption, UINT flags);
HWND I18nCreateWindowEx(DWORD ex, const wchar_t *class_name, const wchar_t *name, DWORD style, int x, int y,
                        int width, int height, HWND parent, HMENU menu, HINSTANCE instance, void *param);
BOOL I18nSetWindowText(HWND window, const wchar_t *text);
int I18nDrawText(HDC dc, const wchar_t *text, int length, RECT *rect, UINT format);
/* The file dialogs with their title and the names of their file types translated. */
BOOL I18nGetOpenFileName(OPENFILENAMEW *dialog);
BOOL I18nGetSaveFileName(OPENFILENAMEW *dialog);
#ifndef __cplusplus
int I18nPrintf(wchar_t *buffer, size_t capacity, const wchar_t *format, ...);
#endif

#ifdef __cplusplus
}
#endif

#ifndef NOTED_I18N_IMPLEMENTATION
#undef AppendMenuW
#define AppendMenuW I18nAppendMenu
#undef InsertMenuW
#define InsertMenuW I18nInsertMenu
#undef MessageBoxW
#define MessageBoxW I18nMessageBox
#undef CreateWindowExW
#define CreateWindowExW I18nCreateWindowEx
#undef SetWindowTextW
#define SetWindowTextW I18nSetWindowText
#undef GetOpenFileNameW
#define GetOpenFileNameW I18nGetOpenFileName
#undef GetSaveFileNameW
#define GetSaveFileNameW I18nGetSaveFileName
#ifndef __cplusplus
#define swprintf_s I18nPrintf
#endif
#endif

#endif

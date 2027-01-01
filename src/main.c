#include <windows.h>
#include <windowsx.h>
#include <winhttp.h>
#include <commdlg.h>
#include <commctrl.h>
#include <objbase.h>
#include <ole2.h>
#include <richedit.h>
#include <richole.h>
#include <tom.h>
#include <shellapi.h>
#include <shlobj.h>
#include <mmsystem.h>
#include <wtsapi32.h>
#ifdef _MSC_VER
#include "gdiplus_c_shim.h"
#else
#include <gdiplus/gdiplus.h>
#endif
#include <dwmapi.h>
#include <uxtheme.h>

/* Ask Windows for the modern (version 6) common controls: themed buttons,
 * lists, edit boxes and tooltips. */
#ifdef _MSC_VER
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#endif
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>
#include "excel_paste.h"
#include "tables.h"
#include "onenote.h"
#include "onenote_ink.h"
#include "links.h"
#include "notes_file.h"
#include <shlwapi.h>
#include "main_menu.h"
#include "note_lock.h"
#include "sealed_files.h"
#include "sketch.h"
#include "spell_review.h"
#include "noted_resources.h"
#include "reminder_picker.h"
#include "emoji_picker.h"
#include "code_dialog.h"
#include "shapes.h"
#include "crash_report.h"
#include "ai_setup.h"
#include "ai_ui.h"
#include "ocr.h"
#include "update_ui.h"
#include "i18n.h"

#define APP_CLASS L"NotedManagerWindow"
#define NOTE_CLASS L"NotedStickyWindow"
#define TEXT_PROMPT_CLASS L"NotedTextPromptWindow"
#define COLOR_PICKER_CLASS L"NotedColorPickerWindow"
#define APP_TITLE L"Noted"
#define DEFAULT_NOTE_COLOR RGB(255, 249, 196)
#define MAX_IMAGE_BYTES (32u * 1024u * 1024u)
#define ID_SAVE_TIMER 1
#define ID_PICKER_SHADE_TIMER 2
#define ID_NOTE_SCROLL_TIMER 3
#define ID_NOTE_MENU_TIMER 0x4E4D
#define PENCIL_CLASS L"NotedPencilScrollbar"
#define TITLE_BUTTONS_CLASS L"NotedTitleButtons"
#define PENCIL_BAR_WIDTH 18      /* expanded (hovered) width */
#define PENCIL_BAR_MIN_WIDTH 10  /* collapsed width, also the text margin */
#define PENCIL_ANIM_TIMER 1
#define PENCIL_PAGE_TIMER 2
#define PENCIL_ANIM_STEP 2
#define ID_TRAY_ICON 1
#define ID_TRAY_OPEN 1901
#define ID_TRAY_EXIT 1902
#define WM_TRAYICON (WM_APP + 1)
#define WM_NOTED_EXIT (WM_APP + 2)
#define WM_NOTED_RESTORE_STYLE (WM_APP + 3)
#define WM_NOTED_PROTECT (WM_APP + 48) /* to the manager, once after start */
#define WM_NOTED_REPAINT (WM_APP + 9) /* a note was just shown: make its text area paint */
#define RENAME_EXTRA_CLICK_MS 1000u
#define COLOR_SWATCH_MENU_WIDTH 6u   /* a little square: Windows adds the check mark column */
#define COLOR_SWATCH_MENU_HEIGHT 20u
/* the colour grids: COLOR_GRID commands each */
#define COLOR_GRID_COLUMNS 8
#define COLOR_GRID 40
#define IDM_SWATCH_TEXT 6000
#define IDM_SWATCH_HIGHLIGHT 6100
#define IDM_SWATCH_NOTE 6200
#define ID_PROMPT_EDIT 1701
#define ID_MANAGER_SEARCH 1801
#define ID_MANAGER_LIST 1802
#define ID_MANAGER_NEW 1804
#define ID_MANAGER_STATUS 1805
#define ID_MANAGER_RENAME 1806
#define ID_MANAGER_COPY_NOTE 1810
#define ID_MANAGER_PASTE_NOTE 1811
#define ID_MANAGER_PASTE_PLAIN 1812
#define ID_MANAGER_CUT_NOTE 1874
#define ID_MANAGER_COPY_LINK 1875
#define ID_SECTION_LIST 1820
#define ID_PANE_TITLE 1821
#define ID_PANE_EDITOR 1822
#define ID_PANE_POPOUT 1823
#define ID_PANE_PIN 1824
#define ID_PANE_CODE 1825
#define ID_PANE_COPY 1826
#define ID_PANE_TAGS 1827
#define ID_TRASH_RESTORE 1880
#define ID_TRASH_DELETE 1881
#define ID_TRASH_EMPTY 1882
#define TRASH_KEEP_DAYS 30
#define ID_PANE_SYNC_TIMER 5
#define ID_NOTE_TO_PANE_TIMER 6

enum {
    IDM_NEW_NOTE = 1001,
    IDM_SAVE,
    IDM_EXIT,
    IDM_UNDO = 1101,
    IDM_CUT,
    IDM_COPY,
    IDM_PASTE,
    IDM_SELECT_ALL,
    IDM_PASTE_PLAIN,
    IDM_REDO = 1107,
    IDM_CLOSE_NOTE = 1201,
    IDM_DELETE_NOTE,
    IDM_ALWAYS_ON_TOP,
    IDM_ROLL_UP,
    IDM_RENAME_NOTE,
    IDM_COLOR_NONE = 1219,
    IDM_COLOR_CREAM = 1220,
    IDM_COLOR_BLUE,
    IDM_COLOR_GREEN,
    IDM_COLOR_PINK,
    IDM_COLOR_CUSTOM,
    IDM_SHOW_ALL = 1301,
    IDM_HIDE_ALL,
    IDM_ABOUT = 1401,
    IDM_REPORT_PROBLEM,
    IDM_SUGGEST_IDEA,
    IDM_LEARN_NOTED,
    IDM_INSERT_LINK = 1501,
    IDM_INSERT_PICTURE,
    IDM_INSERT_FILE,
    IDM_INSERT_SEPARATOR,
    IDM_FONT,
    IDM_TEXT_COLOR,
    IDM_SIZE_8 = 1530,
    IDM_SIZE_9,
    IDM_SIZE_10,
    IDM_SIZE_11,
    IDM_SIZE_12,
    IDM_SIZE_14,
    IDM_SIZE_16,
    IDM_SIZE_18,
    IDM_SIZE_24,
    IDM_SIZE_36,
    IDM_SIZE_48,
    IDM_BOLD = 1560,
    IDM_ITALIC,
    IDM_UNDERLINE,
    IDM_STRIKEOUT,
    IDM_CASE_UPPER = 1580,
    IDM_CASE_LOWER,
    IDM_CASE_TITLE,
    IDM_HIGHLIGHT_NONE = 1600,
    IDM_HIGHLIGHT_YELLOW,
    IDM_HIGHLIGHT_GREEN,
    IDM_HIGHLIGHT_BLUE,
    IDM_HIGHLIGHT_PINK,
    IDM_HIGHLIGHT_ORANGE,
    IDM_HIGHLIGHT_RED,
    IDM_HIGHLIGHT_PURPLE,
    IDM_HIGHLIGHT_CYAN,
    IDM_HIGHLIGHT_WHEEL,
    IDM_ALIGN_LEFT = 1620,
    IDM_ALIGN_CENTER,
    IDM_ALIGN_RIGHT,
    IDM_BULLETS,
    IDM_NUMBERED,     /* 1. 2. 3. list */
    IDM_INDENT,
    IDM_OUTDENT,
    IDM_STYLE_NORMAL, /* the paragraph styles, in this order */
    IDM_STYLE_H1,
    IDM_STYLE_H2,
    IDM_STYLE_H3,
    IDM_CLEAR_FORMAT,
    IDM_TEXT_NONE = 1639,
    IDM_TEXT_BLACK = 1640,
    IDM_TEXT_RED,
    IDM_TEXT_ORANGE,
    IDM_TEXT_GREEN,
    IDM_TEXT_BLUE,
    IDM_TEXT_PURPLE,
    IDM_TEXT_WHEEL,
    IDM_TEXT_AUTOMATIC,
    IDM_TEXT_RECENT,      /* + 0..4: the colours used last, newest first */
    IDM_HIGHLIGHT_RECENT = IDM_TEXT_RECENT + 5,
    IDM_HIGHLIGHT_RECENT_LAST = IDM_HIGHLIGHT_RECENT + 4
};

enum {
    IDM_BACKUP_NOW = 2001,
    IDM_RESTORE_BACKUP,
    IDM_OPEN_BACKUPS,
    IDM_TOGGLE_STARTUP,
    IDM_TOGGLE_HOTKEYS,
    IDM_TOGGLE_DARK,
    IDM_EXPORT_NOTE = 2010,
    IDM_IMPORT_NOTE,
    IDM_EMAIL_NOTE,
    IDM_TAGS = 2020,
    IDM_CHECKLIST,
    IDM_OPACITY_100 = 2030,
    IDM_OPACITY_90,
    IDM_OPACITY_80,
    IDM_OPACITY_70,
    IDM_OPACITY_60,
    IDM_OPACITY_50,
    IDM_OPACITY_40,
    IDM_REMIND_10M = 2050,
    IDM_REMIND_1H,
    IDM_REMIND_TOMORROW,
    IDM_REMIND_CUSTOM,
    IDM_REMIND_DAILY,
    IDM_REMIND_WEEKLY,
    IDM_REMIND_CLEAR,
    IDM_COLOR_DARK = 2070,
    IDM_BULK_SHOW = 2080,
    IDM_BULK_HIDE,
    IDM_BULK_DELETE,
    IDM_BULK_COLOR,
    IDM_BULK_TAGS,
    IDM_BULK_EXPORT,
    IDM_CODE_BLOCK = 2100,
    IDM_FOCUS_SEARCH,
    IDM_VIEW_NOTEBOOK,
    IDM_VIEW_LIST,
    IDM_PIN_NOTE,
    IDM_WIKI_WRAP = 2110,
    IDM_HISTORY = 2120,
    IDM_FIND_IN_NOTE = 2130, /* Ctrl+F in a note's text: find in that note (elsewhere: the search box) */
    IDM_REPLACE_IN_NOTE,     /* Ctrl+H */
    IDM_PRINT_NOTE,          /* Ctrl+P */
    IDM_INSERT_TABLE,
    IDM_TABLE_ROW_ABOVE,     /* the table the cursor is in (tables.c) */
    IDM_TABLE_ROW_BELOW,
    IDM_TABLE_COL_LEFT,
    IDM_TABLE_COL_RIGHT,
    IDM_TABLE_DELETE_ROW,
    IDM_TABLE_DELETE_COL,
    IDM_TABLE_DELETE,
    IDM_TABLE_SELECT,
    IDM_TABLE_SELECT_ROW,
    IDM_TABLE_SELECT_CELL,
    IDM_TABLE_NEW,
    IDM_TABLE_MERGE_SELECTED,
    IDM_TABLE_MERGE,
    IDM_TABLE_MERGE_LEFT,
    IDM_TABLE_MERGE_UP,
    IDM_TABLE_MERGE_DOWN,
    IDM_TABLE_UNMERGE,
    IDM_TABLE_SPLIT,
    IDM_TABLE_SORT_UP,
    IDM_TABLE_SORT_DOWN,
    IDM_TABLE_SORT_ROWS,
    IDM_TABLE_HEADER,
    IDM_TABLE_HIDE_BORDERS,
    IDM_TABLE_FILL_NONE,
    IDM_TABLE_FILL,                          /* the colours offered */
    IDM_TABLE_FILL_CUSTOM = IDM_TABLE_FILL + 40,
    IDM_TABLE_FILL_RECENT,
    IDM_TABLE_BORDER = IDM_TABLE_FILL_RECENT + 5,
    IDM_TABLE_BORDER_CUSTOM = IDM_TABLE_BORDER + 40,
    IDM_TABLE_BORDER_RECENT,
    IDM_TABLE_LINE_NONE = IDM_TABLE_BORDER_RECENT + 5,
    IDM_TABLE_LINE_THIN,
    IDM_TABLE_LINE_MEDIUM,
    IDM_TABLE_LINE_THICK,
    IDM_TABLE_FIT,
    IDM_TABLE_COPY,
    IDM_TABLE_SAVE_XLSX,
    IDM_TABLE_SAVE_CSV,
    IDM_TABLE_IMPORT,
    IDM_IMPORT_ONENOTE,      /* File > Import from OneNote */
    IDM_LIST_123,            /* the kinds of numbered list, in the order of LIST_123... */
    IDM_LIST_123_PAREN,
    IDM_LIST_ABC,
    IDM_LIST_ABC_PAREN,
    IDM_LIST_ABC_UPPER,
    IDM_LIST_ROMAN,
    IDM_LIST_ROMAN_UPPER,
    IDM_LIST_OFF
};

#define IDM_EMOJI_PICKER 1718 /* opens the emoji picker */

enum {
    NOTE_TOPMOST = 1,
    NOTE_ROLLED = 2,
    NOTE_HIDDEN = 4
};

#define PIN_FLAT 1   /* pinned in All notes, Recent, Reminders, Trash... */
#define PIN_GROUP 2  /* pinned in its group */
#define PIN_BRANCH 4 /* pinned in its branch */
#define CHECK_OFF L'\x2610'
#define CHECK_ON L'\x2611'
#define ID_ALARM_TIMER 4
#define ID_HOTKEY_NEW 1
#define ID_HOTKEY_TOGGLE 2
#define ALARM_REPEAT_NONE 0
#define ALARM_REPEAT_DAILY 1
#define ALARM_REPEAT_WEEKLY 2   /* every 7 days, on the weekday of the reminder */
#define ALARM_REPEAT_MONTHLY 3
#define ALARM_REPEAT_YEARLY 4
#define ALARM_REPEAT_DAYS 5     /* every week on the days in the weekday mask */
/* The repeat setting holds the kind in the low byte; bits 8-14 the weekdays (bit 8 = Sunday)
 * for DAYS; bits 16-20 the day of the month and bits 21-24 the month a monthly or yearly
 * reminder keeps to (a reminder on the 31st goes back to the 31st after a short month). */
#define ALARM_KIND(r) ((r) & 0xFF)
#define ALARM_MASK(r) (((r) >> 8) & 0x7F)
#define ALARM_ANCHOR_DAY(r) (((r) >> 16) & 0x1F)
#define ALARM_ANCHOR_MONTH(r) (((r) >> 21) & 0xF)

typedef struct Note Note;

typedef struct NoteLink {
    LONG start;
    LONG end;
    WCHAR *target;
    struct NoteLink *next;
} NoteLink;

typedef struct {
    BYTE underline_type;
    BOOL underlined;
} LinkUnderlineFormat;

/* A file of a locked note, kept encrypted under a key of its own (which is inside the note's text). */
typedef struct {
    BYTE place; /* 0: attachments, 1: pictures */
    BYTE key[SEALED_KEY_BYTES];
    WCHAR name[MAX_PATH];
} SealedName;

struct Note {
    SealedName *files;
    int file_count;
    HWND window;
    HWND editor;
    HMENU menu;
    HBRUSH brush;
    COLORREF color;
    BOOL menu_visible;
    BOOL menu_update;
    BOOL topmost;
    BOOL rolled;
    BOOL hidden;
    BOOL caption_click_pending;
    BOOL caption_mouse_down;
    BOOL caption_mouse_moved;
    BOOL pending_link_click;
    BOOL tracking_mouse_leave;
    LONG pending_link_position;
    DWORD caption_click_tick;
    int x;
    int y;
    int width;
    int expanded_height;
    WCHAR title[MAX_NOTE_TITLE_CHARS];
    FILETIME created;
    FILETIME modified;
    WCHAR *initial_text;
    BYTE *initial_rtf;
    DWORD initial_rtf_length;
    NoteLink *links;
    NoteLink *hovered_link;
    LinkUnderlineFormat *hovered_underline;
    LONG hovered_underline_length;
    WCHAR *link_text_snapshot;
    LONG link_text_length;
    BOOL updating_links;
    HWND scrollbar;
    BOOL scroll_hot;
    BOOL scroll_dragging;
    BOOL scroll_tracking_leave;
    BOOL scroll_active;
    BOOL taskbar_mode;
    RECT normal_rect;
    int opacity;                 /* percent, 0 is treated as 100 */
    FILETIME alarm;              /* UTC; all zero means no reminder */
    int alarm_repeat;
    WCHAR tags[MAX_NOTE_TAGS_CHARS];
    HWND title_buttons;
    HWND title_tooltip;
    int title_button_hot;
    int title_button_pressed;
    BOOL title_button_tracking;
    BOOL scroll_over_thumb;
    int scroll_page_dir;
    int scroll_page_y;
    int scroll_width;
    int scroll_drag_offset;
    int scroll_pos;
    int scroll_max;
    int scroll_native; /* the editor's own scroll limit, which counts pictures */
    LONG scroll_length; /* characters in the note when the limit was measured (a picture is one) */
    int scroll_page;
    int scroll_lines;
    int scroll_abs;
    COLORREF scroll_color;
    /* Password lock: a locked note's text is stored encrypted. While it is
     * shut, the encrypted bytes live in sealed and the editor stays empty
     * and read-only; unlocking decrypts them back into the editor. */
    ShapeSet *shapes; /* shapes drawn on the note (shapes.c); saved in shapes.txt */
    int room_bottom;  /* how far down the shapes reached when the empty lines under the text were last right */
    BOOL locked;
    BYTE *sealed;
    size_t sealed_length;
    WCHAR folder[MAX_FOLDER_CHARS]; /* the branch it is filed in, "" = none */
    int page_order; /* position among the pages of its branch (1, 2, 3...) */
    int page_level; /* 0 = page, 1 = sub-page, 2 = sub-sub-page */
    int branch_order; /* position in the list shown when its branch is picked (0 = not placed) */
    int all_order;    /* position in the All notes list (0 = not placed) */
    /* Pins are per list: pinned in its group, in its branch, in the other lists. */
    int pins;         /* PIN_GROUP | PIN_BRANCH | PIN_FLAT bits */
    int pin_seq;      /* 1, 2, 3... in the order notes were pinned (newest = highest) */
    int pin_slot;     /* the row it held when pinned (the "custom" setting keeps it there) */
    int list_rank;    /* its row in the list on screen (temporary) */
    BOOL wiki_dirty; /* its [[links]] need re-colouring */
    DWORD trashed_day; /* days since 1601 when it went to the Trash; 0 = not in it */
    FILETIME history_time; /* when its last version snapshot was taken */
    Note *next;
};


static HINSTANCE g_instance;
static HWND g_manager;
static HWND g_note_list;
static HWND g_search_edit;
static HWND g_main_menu;
static HACCEL g_accelerators;
static int g_sort_column = -1;
static BOOL g_sort_ascending = TRUE;
static Note *g_last_manager_click_note;
static DWORD g_last_manager_click_tick;
static Note *g_notes;
static Note *g_active_note;
static WCHAR g_data_path[MAX_PATH];
static BOOL g_loading;
static BOOL g_shutting_down;
static BOOL g_dirty;
static BOOL g_load_failed; /* the notes did not all load: nothing may be written over them */
static HMODULE g_rich_edit_module;
static ULONG_PTR g_gdiplus_token;
static HICON g_app_icon_small;
static HICON g_app_icon_large;
static BOOL g_tray_icon_installed;
static UINT g_taskbar_created_message;

static HMENU CreateMenuBar(BOOL is_note);
static void OpenEmojiPicker(Note *note, HWND editor);
static void ShapesChanged(Note *note, HWND editor);
static void NoteEditorChanged(Note *note);
static void EnsureRoomForShapes(Note *note, HWND editor);
static void OpenCodeDialog(Note *note, HWND editor);
static void ApplyParagraphStyle(HWND editor, UINT command);
static void ClearTextFormatting(HWND editor);
static LONG BodyTextSize(void);
static void IndentParagraphs(HWND editor, BOOL more);
static void ToggleNumberedList(HWND editor);
static void OpenFindInNote(HWND editor, BOOL replace);
static void PrintNoteEditor(HWND owner, HWND editor, const WCHAR *title);
static void InsertTableAt(HWND editor, int columns, int rows);
static void FindEditorChanged(HWND editor);
static BOOL AppendTableCommands(HMENU menu, HWND editor);
static BOOL RunTableCommand(HWND window, HWND editor, UINT command);
static void ShapesFilePath(WCHAR *path, size_t capacity);
static BOOL ShowPictureContextMenu(Note *note, HWND editor, POINT screen);
static BOOL PictureDoubleClick(Note *note, HWND editor, LPARAM lparam);
static void CopyPictureText(HWND window, Note *note, HWND editor, BOOL in_text);
static BOOL GetBackupFolder(WCHAR *path, size_t capacity);
static int g_code_language; /* the language last chosen in the code window */
static BOOL SaveAllNotes(HWND owner, BOOL report_error);
static BOOL LoadNotes(HWND owner);
static int g_unfinished_change; /* what NotesFinishInterruptedLockChange found at start */
static void ScheduleSave(void);
static Note *CreateNote(const WCHAR *text);
static void SetNoteMenuVisible(Note *note, BOOL visible);
static void MarkNoteModified(Note *note);
static BOOL GetFoldersPath(WCHAR *path, size_t capacity);
static void RefreshNoteList(void);
static void FormatAlarmFriendly(const Note *note, WCHAR *text, size_t capacity);
static void ShowStatusMessage(const WCHAR *text);
static BOOL g_restart_wanted;
static BOOL GetSettingsPath(WCHAR *path, size_t capacity);
static void OpenSelectedNote(void);
static BOOL UnlockLockedNotes(HWND owner);
static void RecoverLockPassword(HWND window);
static void MakeRecoveryCode(HWND window);
static void RenameNote(Note *note, HWND owner);
static BOOL AppendColorSwatch(HMENU menu, UINT command, COLORREF color);
static void AppendColorGrid(HMENU menu, const COLORREF *colors, UINT first, int recent_kind, UINT recent_first);
static void DrawColorSwatch(const DRAWITEMSTRUCT *item);
static void DeleteNote(Note *note, HWND owner);
static void CopyNoteToClipboard(Note *note);
static void PasteNoteInto(Note *note, BOOL plain_text);
static void PastePlainAtCursor(Note *note);
static void SuspendEditorUndo(HWND editor, BOOL suspend);
static void ShowNoteListContextMenu(Note *note, POINT point);
static int CALLBACK CompareNoteRows(LPARAM left, LPARAM right, LPARAM sort);
static void HandleEditorCommand(Note *note, UINT command);
static void OpenLinkAtRange(Note *note, CHARRANGE range);
static void FreeNoteLinks(NoteLink *link);
static DWORD CountNoteLinks(Note *note);
static BOOL RestoreNoteLinks(Note *note);
static void UpdateNoteLinksAfterChange(Note *note);
static NoteLink *FindNoteLinkAtPosition(Note *note, LONG position);
static void ClearLinkHover(Note *note);
static void SetLinkHover(Note *note, NoteLink *link);
static void SyncPencilScrollbar(Note *note, BOOL force);
static void PositionPencilBar(Note *note);
static void RefreshNoteButtons(Note *note);
static void MaybeDailyBackup(void);
static int CollectSelectedNotes(Note **notes, int capacity);
static void BulkSetHidden(Note **notes, int count, BOOL hidden);
static void BulkDelete(Note **notes, int count, HWND owner);
static void ShowTrashMenu(Note *clicked, POINT point);
static void PaneShowSearchHit(void);
#define ID_SEARCH_TIMER 11
#define ID_KEEP_NOTES_TIMER 12
static void HistoryMaybeSnapshot(Note *note, const BYTE *rtf, size_t length);
static void DestroyNotesForGood(Note **notes, int count);
static BYTE *ReadWholeFile(const WCHAR *path, size_t *length);
static void ForOldCopies(void (*with)(const WCHAR *path, void *data), void *data);
static BOOL ScrubOneBackup(const WCHAR *path, const FILETIME *created, int created_count);
static BOOL AskLockPassword(HWND owner, const WCHAR *message);
static void HistoryDeleteFor(const Note *note);
static void HistoryDeleteLocked(Note *note);
static ULONGLONG HistoryTicks(FILETIME time);
static void HistoryEnsureBaselines(void);
static void ShowVersionHistory(HWND owner, Note *note);
static void BulkSetTags(Note **notes, int count, HWND owner);
static void ApplyEditorTextTone(Note *note);
static void KeepLatestLockSettings(void);
static BOOL CreateBackup(void);
static BOOL LoadShapesFile(void);
static void ApplyTitleBarTheme(HWND window);
static void ApplyNoteOpacity(Note *note);
static void ToggleChecklistItem(Note *note, LONG index);
static void ToggleChecklistItemOn(HWND editor, LONG index);
static void ToggleChecklistLinesOn(HWND editor);
/* lists (see "Lists" further down) */
enum { LIST_OFF, LIST_BULLET, LIST_123, LIST_123_PAREN, LIST_ABC, LIST_ABC_PAREN, LIST_ABC_UPPER, LIST_ROMAN,
       LIST_ROMAN_UPPER };
static BOOL IsNumbered(WORD numbering);
static int ListKindOf(const PARAFORMAT2 *paragraph);
static void AppendListKinds(HMENU menu, int current);
static WCHAR CharAt(HWND editor, LONG index);
static BOOL IsDarkColor(COLORREF color);
static BOOL NoteExists(const Note *wanted);
static void PutClipboardBytes(UINT format, const void *data, size_t bytes);
static void SaveSettings(void);
static void NoteEditorChanged(Note *note);
static void PaneNoteDestroyed(Note *note);
static void CreateNoteInManager(void);
static void TogglePinnedTag(Note *note);
static void ConvertPinnedTags(void);
static void FlushPaneToNote(void);
static void LayoutManager(HWND window, int width, int height);

/* Sounds: a few short effects in the sounds folder next to Noted.exe. Each has
 * a main version and an alternative one, chosen in Settings > Audio. */
enum { SND_NEW_NOTE, SND_TRASH, SND_RESTORE, SND_EMPTY_TRASH, SND_REMINDER, SND_LOCK, SND_COUNT };
static BOOL PlaySoundEvent(int id);
static BOOL SoundWanted(int id);
static void WikiTitleChanged(const WCHAR *old_title, Note *renamed);
static void WikiRestyleAllSoon(void);
static void WikiScheduleStyle(void);
static void WikiPaneLoaded(void);
static void WikiPickerUpdate(HWND editor, Note *owner);
static BOOL WikiEditorMessage(HWND editor, UINT message, WPARAM wparam);
static BOOL WikiClickedLink(HWND editor, LPARAM lparam, WCHAR *title, size_t capacity);
static BOOL WikiSetCursor(HWND editor, LPARAM lparam);
static void WikiOpen(Note *from, const WCHAR *title);
static void WikiWrapSelection(HWND editor);
static void UpdateBacklinks(void);
static void SetManagerViewMode(BOOL notebook);
static void HandleCommand(HWND owner, UINT command);
static void UpdateMenuChecks(Note *note, HMENU menu);
static BOOL LoadAppIcons(void);
static void DestroyAppIcons(void);
static BOOL AddTrayIcon(HWND window);
static void RemoveTrayIcon(HWND window);
static void ShowManagerFromTray(void);
static void NotePreview(const Note *note, WCHAR *text, size_t capacity);
static void NoteShownTitle(const Note *note, WCHAR *text, size_t capacity);
static const WCHAR *ShownName(const WCHAR *name);
static Note *RibbonTextNote(void);
static HWND RibbonTextEditor(void);
static void KeepNotesUp(BOOL manager_minimized);
static void ShowTrayContextMenu(HWND window);

typedef struct {
    BYTE *data;
    size_t length;
    size_t capacity;
    size_t position;
    BOOL failed;
} MemoryStream;

typedef struct {
    WCHAR *text;
    size_t capacity;
    HWND window;
    HWND edit;
    BOOL accepted;
} TextPrompt;

typedef struct {
    HWND window;
    HWND owner;
    Note *note;
    BOOL for_highlight;
    BOOL for_note;
    BOOL dragging_hue;
    BOOL dragging_shade;
    BOOL shade_refresh_pending;
    double hue;
    double saturation;
    double value;
    HBITMAP hue_bitmap;
    DWORD *shade_pixels;
} ColorPicker;

static const UINT g_size_commands[] = {
    IDM_SIZE_8, IDM_SIZE_9, IDM_SIZE_10, IDM_SIZE_11, IDM_SIZE_12,
    IDM_SIZE_14, IDM_SIZE_16, IDM_SIZE_18, IDM_SIZE_24, IDM_SIZE_36,
    IDM_SIZE_48
};

static const WORD g_size_points[] = { 8, 9, 10, 11, 12, 14, 16, 18, 24, 36, 48 };

/* Where Noted keeps its notes, settings, backups and history: in
 * %APPDATA%\Noted, or - in the portable edition - in a "Noted-Data" folder next
 * to the program, so everything travels together. */
static BOOL NotedDataRoot(WCHAR *path, size_t capacity)
{
#ifdef NOTED_PORTABLE
    WCHAR exe[MAX_PATH];
    DWORD got = GetModuleFileNameW(NULL, exe, MAX_PATH);
    if (got > 0 && got < MAX_PATH) {
        WCHAR *slash = wcsrchr(exe, L'\\');
        if (slash) {
            *slash = L'\0';
            swprintf_s(path, capacity, L"%s\\Noted-Data", exe);
            if (CreateDirectoryW(path, NULL) || GetLastError() == ERROR_ALREADY_EXISTS) {
                return TRUE;
            }
        }
    }
#endif
    WCHAR appdata[MAX_PATH];
    DWORD length = GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return FALSE;
    swprintf_s(path, capacity, L"%s\\Noted", appdata);
    if (!CreateDirectoryW(path, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
        return FALSE;
    }
    return TRUE;
}

/* One copy of Noted per notes folder. A second start does not open a second
 * copy (two copies would overwrite each other's notes): it asks the running copy
 * to show its manager, and quits. The key is made from the notes folder, so a
 * portable copy and an installed one, which keep different notes, can both run. */
static WCHAR g_instance_key[40];

static BOOL CALLBACK FindRunningManager(HWND window, LPARAM result)
{
    WCHAR name[64];
    if (GetClassNameW(window, name, (int)_countof(name)) > 0 && wcscmp(name, APP_CLASS) == 0 &&
        GetPropW(window, g_instance_key) != NULL) {
        *(HWND *)result = window;
        return FALSE;
    }
    return TRUE;
}

/* Returns TRUE when this is the only copy and may go on; FALSE when another copy
 * for the same notes is running (it is brought to the front, unless this start is
 * the quiet one at sign-in). */
static HANDLE g_instance_mutex;

/* Settings > Appearance > Language. A new language needs the windows made again, so Noted restarts.
 * Returns TRUE when the choice was saved; the caller then closes Noted, which opens it again. */
static BOOL SaveAppLanguage(HWND window, int chosen)
{
    if (chosen < 0 || chosen >= LANG_COUNT || chosen == I18nLanguage()) return FALSE;
    if (MessageBoxW(window, L"Noted will close and open again to change the language. Your notes are saved first.",
                    L"App language", MB_OKCANCEL | MB_ICONINFORMATION) != IDOK) return FALSE;
    WCHAR path[MAX_PATH];
    if (!GetSettingsPath(path, MAX_PATH) || !I18nSaveLanguage(path, chosen)) {
        MessageBoxW(window, L"Noted could not save the language choice.", L"App language", MB_OK | MB_ICONERROR);
        return FALSE;
    }
    g_restart_wanted = TRUE;
    return TRUE;
}

static void StartAgain(void)
{
    WCHAR exe[MAX_PATH], command[MAX_PATH + 4];
    if (!GetModuleFileNameW(NULL, exe, MAX_PATH)) return;
    if (g_instance_mutex) CloseHandle(g_instance_mutex); /* or the new copy would think Noted is still open */
    g_instance_mutex = NULL;
    swprintf_s(command, _countof(command), L"\"%s\"", exe);
    STARTUPINFOW startup = { sizeof(startup) };
    PROCESS_INFORMATION process;
    if (CreateProcessW(exe, command, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &process)) {
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
}

static BOOL BecomeTheOnlyCopy(BOOL quiet)
{
    WCHAR root[MAX_PATH];
    if (!NotedDataRoot(root, _countof(root))) return TRUE;
    DWORD hash = 2166136261u;
    for (const WCHAR *c = root; *c; ++c) hash = (hash ^ (DWORD)towlower(*c)) * 16777619u;
    swprintf_s(g_instance_key, _countof(g_instance_key), L"Noted-%08lX", (unsigned long)hash);
    WCHAR mutex_name[64];
    swprintf_s(mutex_name, _countof(mutex_name), L"Local\\%s", g_instance_key);
    HANDLE mutex = CreateMutexW(NULL, FALSE, mutex_name); /* kept for as long as Noted runs */
    g_instance_mutex = mutex;
    if (!mutex || GetLastError() != ERROR_ALREADY_EXISTS) return TRUE;
    if (!quiet) {
        for (int tries = 0; tries < 25; ++tries) {
            HWND running = NULL;
            EnumWindows(FindRunningManager, (LPARAM)&running);
            if (running) {
                PostMessageW(running, WM_TRAYICON, ID_TRAY_ICON, WM_LBUTTONUP); /* as if its tray icon was clicked */
                break;
            }
            Sleep(100); /* it may still be starting */
        }
    }
    return FALSE;
}

static BOOL GetDataPath(void)
{
    if (!NotedDataRoot(g_data_path, MAX_PATH)) return FALSE;
    DWORD length = (DWORD)wcslen(g_data_path);
    if (length + 11 >= MAX_PATH) {
        return FALSE;
    }
    wcscat_s(g_data_path, MAX_PATH, L"\\notes.dat");
    return TRUE;
}

static void ShowFileError(HWND owner, const WCHAR *operation)
{
    WCHAR message[384];
    swprintf_s(message, _countof(message),
             L"Noted could not %s its notes file.\n\n%s", Tr(operation),
             g_data_path[0] ? g_data_path : Tr(L"(unknown path)"));
    MessageBoxW(owner, message, APP_TITLE, MB_OK | MB_ICONERROR);
}

static BOOL AppendColorSwatch(HMENU menu, UINT command, COLORREF color)
{
    MENUITEMINFOW item = { 0 };
    item.cbSize = (UINT)sizeof(item);
    item.fMask = MIIM_FTYPE | MIIM_ID | MIIM_DATA;
    item.fType = MFT_OWNERDRAW;
    item.wID = command;
    item.dwItemData = (ULONG_PTR)color;
    return InsertMenuItemW(menu, GetMenuItemCount(menu), TRUE, &item);
}

/* The last colours used for writing and for highlighting, newest first; kept in settings.ini. The newest one is
 * what a click on the ribbon's colour button applies. */
#define RECENT_COLORS 5
enum { RECENT_TEXT, RECENT_HIGHLIGHT, RECENT_TABLE, RECENT_KINDS };
static COLORREF g_recent[RECENT_KINDS][RECENT_COLORS];
static int g_recent_count[RECENT_KINDS];
static const WCHAR *const kRecentKey[RECENT_KINDS] = { L"Text", L"Highlight", L"Table" };

static COLORREF RecentColor(int kind, int index)
{
    if (index < g_recent_count[kind]) return g_recent[kind][index];
    return kind == RECENT_TEXT ? RGB(210, 35, 35) : RGB(255, 242, 153);
}

static void LoadRecentColors(const WCHAR *path)
{
    for (int kind = 0; kind < RECENT_KINDS; ++kind) {
        WCHAR list[96] = L"";
        GetPrivateProfileStringW(L"Colors", kRecentKey[kind], L"", list, (DWORD)_countof(list), path);
        const WCHAR *at = list;
        int count = 0;
        while (*at && count < RECENT_COLORS) {
            WCHAR *end = NULL;
            unsigned long value = wcstoul(at, &end, 16);
            if (end == at) break;
            g_recent[kind][count++] = (COLORREF)(value & 0xFFFFFF);
            at = *end == L',' ? end + 1 : end;
        }
        g_recent_count[kind] = count;
    }
}

static BOOL GetSettingsPath(WCHAR *path, size_t capacity);

static void RememberColor(int kind, COLORREF color)
{
    int at = 0;
    while (at < g_recent_count[kind] && g_recent[kind][at] != color) ++at;
    if (at == g_recent_count[kind] && g_recent_count[kind] < RECENT_COLORS) ++g_recent_count[kind];
    if (at >= RECENT_COLORS) at = RECENT_COLORS - 1;
    for (; at > 0; --at) g_recent[kind][at] = g_recent[kind][at - 1];
    g_recent[kind][0] = color;

    WCHAR path[MAX_PATH], list[96] = L"";
    if (!GetSettingsPath(path, MAX_PATH)) return;
    for (int i = 0; i < g_recent_count[kind]; ++i) {
        size_t used = wcslen(list);
        _snwprintf_s(list + used, _countof(list) - used, _TRUNCATE, L"%s%06lX", i ? L"," : L"",
                     (unsigned long)g_recent[kind][i]);
    }
    WritePrivateProfileStringW(L"Colors", kRecentKey[kind], list, path);
}

static void DrawColorSwatch(const DRAWITEMSTRUCT *item)
{
    HDC dc = item->hDC;
    const BOOL chosen = (item->itemState & ODS_SELECTED) != 0;
    FillRect(dc, &item->rcItem, GetSysColorBrush(COLOR_MENU));
    if ((COLORREF)item->itemData == CLR_NONE) return; /* the gap */
    const int width = item->rcItem.right - item->rcItem.left, height = item->rcItem.bottom - item->rcItem.top;
    const int side = (width < height ? width : height) - 4;
    RECT square;
    square.left = item->rcItem.left + (width - side) / 2;
    square.top = item->rcItem.top + (height - side) / 2;
    square.right = square.left + side;
    square.bottom = square.top + side;
    COLORREF previous_color = SetDCBrushColor(dc, (COLORREF)item->itemData);
    FillRect(dc, &square, (HBRUSH)GetStockObject(DC_BRUSH));
    if (previous_color != CLR_INVALID) {
        SetDCBrushColor(dc, previous_color);
    }
    FrameRect(dc, &square, GetSysColorBrush(COLOR_GRAYTEXT));
    if (chosen) { /* a ring round the square under the mouse */
        InflateRect(&square, 2, 2);
        FrameRect(dc, &square, GetSysColorBrush(COLOR_HIGHLIGHT));
        InflateRect(&square, -1, -1);
        FrameRect(dc, &square, GetSysColorBrush(COLOR_HIGHLIGHT));
    }
}

/* For writing, lines and names: greys, bright, dark, middle, and a few more. */
static const COLORREF kInkColors[COLOR_GRID] = {
    RGB(0, 0, 0),       RGB(64, 64, 64),    RGB(89, 89, 89),    RGB(127, 127, 127),
    RGB(165, 165, 165), RGB(191, 191, 191), RGB(217, 217, 217), RGB(255, 255, 255),
    RGB(210, 35, 35),   RGB(230, 110, 0),   RGB(242, 194, 0),   RGB(0, 130, 55),
    RGB(0, 183, 195),   RGB(35, 90, 200),   RGB(135, 45, 170),  RGB(227, 0, 140),
    RGB(127, 16, 16),   RGB(138, 66, 0),    RGB(127, 96, 0),    RGB(11, 90, 36),
    RGB(0, 102, 112),   RGB(22, 58, 128),   RGB(84, 27, 107),   RGB(138, 0, 84),
    RGB(232, 100, 90),  RGB(242, 157, 75),  RGB(247, 218, 85),  RGB(76, 175, 106),
    RGB(79, 208, 216),  RGB(90, 138, 230),  RGB(168, 108, 200), RGB(240, 98, 180),
    RGB(244, 166, 160), RGB(248, 201, 154), RGB(196, 143, 94),  RGB(139, 90, 43),
    RGB(122, 117, 116), RGB(16, 124, 16),   RGB(0, 120, 212),   RGB(106, 90, 205) };

/* For what goes behind the writing: highlighter, shading, note paper. */
static const COLORREF kPaperColors[COLOR_GRID] = {
    RGB(255, 242, 153), RGB(190, 235, 180), RGB(180, 220, 250), RGB(255, 195, 215),
    RGB(255, 165, 70),  RGB(255, 125, 125), RGB(205, 160, 240), RGB(100, 235, 235),
    RGB(255, 241, 0),   RGB(140, 224, 90),  RGB(90, 165, 240),  RGB(240, 110, 160),
    RGB(245, 140, 40),  RGB(230, 75, 75),   RGB(160, 115, 215), RGB(0, 200, 200),
    DEFAULT_NOTE_COLOR, RGB(220, 245, 220), RGB(214, 235, 255), RGB(255, 225, 235),
    RGB(255, 229, 204), RGB(255, 214, 214), RGB(235, 220, 250), RGB(210, 245, 245),
    RGB(233, 224, 204), RGB(200, 170, 140), RGB(180, 190, 215), RGB(150, 215, 210),
    RGB(198, 217, 160), RGB(230, 184, 175), RGB(213, 196, 232), RGB(242, 230, 160),
    RGB(255, 255, 255), RGB(242, 242, 242), RGB(217, 217, 217), RGB(191, 191, 191),
    RGB(150, 150, 150), RGB(110, 110, 110), RGB(45, 47, 53),    RGB(0, 0, 0) };

/* A grid of little squares, beside the words already in the menu (append those first). The colours used last, when
 * `recent_kind` is not -1, are a row under it. */
static void AppendColorGrid(HMENU menu, const COLORREF *colors, UINT first, int recent_kind, UINT recent_first)
{
    for (int column = 0; column < COLOR_GRID_COLUMNS; ++column) {
        for (int i = column; i < COLOR_GRID; i += COLOR_GRID_COLUMNS) {
            AppendColorSwatch(menu, first + (UINT)i, colors[i]);
            if (i == column) { /* a new column of the menu starts here */
                MENUITEMINFOW start = { 0 };
                start.cbSize = (UINT)sizeof(start);
                start.fMask = MIIM_FTYPE;
                start.fType = MFT_OWNERDRAW | (column ? MFT_MENUBREAK : MFT_MENUBARBREAK);
                SetMenuItemInfoW(menu, (UINT)(GetMenuItemCount(menu) - 1), TRUE, &start);
            }
        }
        if (recent_kind >= 0 && column < g_recent_count[recent_kind]) {
            AppendColorSwatch(menu, 0, CLR_NONE); /* a small gap; a separator would widen the column */
            EnableMenuItem(menu, (UINT)(GetMenuItemCount(menu) - 1), MF_BYPOSITION | MF_DISABLED);
            AppendColorSwatch(menu, recent_first + (UINT)column, g_recent[recent_kind][column]);
        }
    }
}

static HMENU CreateMenuBar(BOOL is_note)
{
    HMENU bar = CreateMenu();
    HMENU file = CreatePopupMenu();
    HMENU edit = CreatePopupMenu();
    HMENU note = CreatePopupMenu();
    HMENU view = CreatePopupMenu();
    HMENU help = CreatePopupMenu();
    HMENU colors = CreatePopupMenu();
    HMENU tools = CreatePopupMenu();
    HMENU opacity = CreatePopupMenu();
    HMENU reminder = CreatePopupMenu();

    if (!bar || !file || !edit || !note || !view || !help || !colors ||
        !tools || !opacity || !reminder) {
        if (tools) DestroyMenu(tools);
        if (opacity) DestroyMenu(opacity);
        if (reminder) DestroyMenu(reminder);
        if (bar) DestroyMenu(bar);
        if (file) DestroyMenu(file);
        if (edit) DestroyMenu(edit);
        if (note) DestroyMenu(note);
        if (view) DestroyMenu(view);
        if (help) DestroyMenu(help);
        if (colors) DestroyMenu(colors);
        return NULL;
    }

    if (!AppendMenuW(colors, MF_STRING, IDM_COLOR_NONE, L"&None") ||
        !AppendMenuW(colors, MF_STRING, IDM_COLOR_CUSTOM, L"&Custom...")) {
        MessageBoxW(NULL, L"Noted could not create its colour menu.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        DestroyMenu(bar);
        DestroyMenu(file);
        DestroyMenu(edit);
        DestroyMenu(note);
        DestroyMenu(view);
        DestroyMenu(help);
        DestroyMenu(colors);
        return NULL;
    }
    AppendColorGrid(colors, kPaperColors, IDM_SWATCH_NOTE, -1, 0);

    AppendMenuW(file, MF_STRING, IDM_NEW_NOTE, L"&New note\tCtrl+N");
    AppendMenuW(file, MF_STRING, IDM_SAVE, L"&Save now\tCtrl+S");
    AppendMenuW(file, MF_SEPARATOR, 0, NULL);
    AppendMenuW(file, MF_STRING, IDM_IMPORT_NOTE, L"&Import note...");
    AppendMenuW(file, MF_STRING, IDM_IMPORT_ONENOTE, L"Import from &OneNote...");
    if (is_note) {
        AppendMenuW(file, MF_STRING, IDM_EXPORT_NOTE, L"E&xport note...");
        AppendMenuW(file, MF_STRING, IDM_EMAIL_NOTE, L"Send as &email draft...");
        AppendMenuW(file, MF_STRING, IDM_PRINT_NOTE, L"&Print...\tCtrl+P");
        AppendMenuW(file, MF_SEPARATOR, 0, NULL);
        AppendMenuW(file, MF_STRING, IDM_CLOSE_NOTE, L"&Close note");
    }
    AppendMenuW(file, MF_SEPARATOR, 0, NULL);
    AppendMenuW(file, MF_STRING, IDM_EXIT, L"&Exit Noted");

    AppendMenuW(edit, MF_STRING, IDM_UNDO, L"&Undo\tCtrl+Z");
    AppendMenuW(edit, MF_STRING, IDM_REDO, L"&Redo\tCtrl+Y");
    AppendMenuW(edit, MF_SEPARATOR, 0, NULL);
    AppendMenuW(edit, MF_STRING, IDM_CUT, L"&Cut\tCtrl+X");
    AppendMenuW(edit, MF_STRING, IDM_COPY, L"&Copy\tCtrl+C");
    AppendMenuW(edit, MF_STRING, IDM_PASTE, L"&Paste\tCtrl+V");
    AppendMenuW(edit, MF_STRING, IDM_SELECT_ALL, L"&Select all\tCtrl+A");
    if (is_note) {
        AppendMenuW(edit, MF_STRING, IDM_FIND_IN_NOTE, L"&Find...\tCtrl+F");
        AppendMenuW(edit, MF_STRING, IDM_REPLACE_IN_NOTE, L"R&eplace...\tCtrl+H");
    }
    AppendMenuW(edit, MF_SEPARATOR, 0, NULL);
    AppendMenuW(edit, MF_STRING, IDM_CHECKLIST, L"Check&list item\tCtrl+L");
    AppendMenuW(edit, MF_STRING, IDM_CODE_BLOCK, L"&Code...");
    AppendMenuW(edit, MF_STRING, IDM_INSERT_SEPARATOR,
                L"Insert &separator");
    AppendMenuW(edit, MF_STRING, IDM_EMOJI_PICKER, L"&Emoji...");
    if (is_note) AppendMenuW(edit, MF_STRING, IDM_INSERT_TABLE, L"&Table...");

    for (int i = 0; i < 7; ++i) {
        WCHAR label[24];
        if (i == 0) wcscpy_s(label, _countof(label), L"None (solid)");
        else swprintf_s(label, _countof(label), L"%d%%", i * 10);
        AppendMenuW(opacity, MF_STRING, IDM_OPACITY_100 + i, label);
    }
    AppendMenuW(reminder, MF_STRING, IDM_REMIND_10M, L"In 10 &minutes");
    AppendMenuW(reminder, MF_STRING, IDM_REMIND_1H, L"In 1 &hour");
    AppendMenuW(reminder, MF_STRING, IDM_REMIND_TOMORROW,
                L"&Tomorrow at 09:00");
    AppendMenuW(reminder, MF_STRING, IDM_REMIND_CUSTOM, L"&Custom...");
    AppendMenuW(reminder, MF_SEPARATOR, 0, NULL);
    AppendMenuW(reminder, MF_STRING, IDM_REMIND_DAILY, L"Repeat &daily");
    AppendMenuW(reminder, MF_STRING, IDM_REMIND_WEEKLY, L"Repeat &weekly");
    AppendMenuW(reminder, MF_SEPARATOR, 0, NULL);
    AppendMenuW(reminder, MF_STRING, IDM_REMIND_CLEAR, L"C&lear reminder");

    AppendMenuW(tools, MF_STRING, IDM_BACKUP_NOW, L"&Back up now");
    AppendMenuW(tools, MF_STRING, IDM_RESTORE_BACKUP,
                L"&Restore from backup...");
    AppendMenuW(tools, MF_STRING, IDM_OPEN_BACKUPS, L"&Open backup folder");
    AppendMenuW(tools, MF_SEPARATOR, 0, NULL);
    AppendMenuW(tools, MF_STRING, IDM_TOGGLE_STARTUP, L"&Start with Windows");
    AppendMenuW(tools, MF_STRING, IDM_TOGGLE_HOTKEYS,
                L"Global &hotkeys (Ctrl+Alt+N / H)");
    AppendMenuW(tools, MF_STRING, IDM_TOGGLE_DARK, L"&Dark mode");

    AppendMenuW(note, MF_POPUP, (UINT_PTR)colors, L"&Colour...");
    AppendMenuW(note, MF_POPUP, (UINT_PTR)reminder, L"Re&minder");
    AppendMenuW(note, MF_STRING, IDM_TAGS, L"&Tags...");
    AppendMenuW(note, MF_STRING, IDM_PIN_NOTE, L"&Pin in the manager lists");
    AppendMenuW(note, MF_STRING, IDM_ALWAYS_ON_TOP, L"&Keep on top of other windows");
    AppendMenuW(note, MF_STRING, IDM_RENAME_NOTE, L"&Rename...");
    AppendMenuW(note, MF_STRING, IDM_HISTORY, L"Version &history...");
    AppendMenuW(note, MF_STRING, IDM_DELETE_NOTE, L"&Delete note...");

    if (is_note) {
        AppendMenuW(view, MF_STRING, IDM_ROLL_UP, L"&Roll up");
        AppendMenuW(view, MF_POPUP, (UINT_PTR)opacity, L"&Transparency");
        AppendMenuW(view, MF_SEPARATOR, 0, NULL);
    } else {
        DestroyMenu(opacity); /* the notes manager has it on the View tab */
        AppendMenuW(view, MF_STRING, IDM_VIEW_NOTEBOOK, L"&Notebook view");
        AppendMenuW(view, MF_STRING, IDM_VIEW_LIST, L"&List view");
        AppendMenuW(view, MF_STRING, IDM_FOCUS_SEARCH, L"&Search notes\tCtrl+K");
        AppendMenuW(view, MF_SEPARATOR, 0, NULL);
    }
    AppendMenuW(view, MF_STRING, IDM_SHOW_ALL, L"&Show all notes");
    AppendMenuW(view, MF_STRING, IDM_HIDE_ALL, L"&Hide all notes");

    AppendMenuW(help, MF_STRING, IDM_LEARN_NOTED, L"&Learn Noted");
    AppendMenuW(help, MF_SEPARATOR, 0, NULL);
    AppendMenuW(help, MF_STRING, IDM_REPORT_PROBLEM, L"&Report a problem");
    AppendMenuW(help, MF_STRING, IDM_SUGGEST_IDEA, L"&Suggest an idea");
    AppendMenuW(help, MF_SEPARATOR, 0, NULL);
    AppendMenuW(help, MF_STRING, IDM_ABOUT, L"&About Noted");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)file, L"&File");
    if (is_note) {
        AppendMenuW(bar, MF_POPUP, (UINT_PTR)edit, L"&Edit");
        AppendMenuW(bar, MF_POPUP, (UINT_PTR)note, L"&Note");
    } else {
        DestroyMenu(edit);
        DestroyMenu(note);
    }
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)view, L"&View");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)tools, L"&Tools");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)help, L"&Help");
    return bar;
}

static LRESULT CALLBACK TextPromptProc(HWND window, UINT message,
                                       WPARAM wparam, LPARAM lparam)
{
    TextPrompt *prompt =
        (TextPrompt *)GetWindowLongPtrW(window, GWLP_USERDATA);
    switch (message) {
    case WM_CREATE:
        prompt = (TextPrompt *)((CREATESTRUCTW *)lparam)->lpCreateParams;
        prompt->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)prompt);
        prompt->edit = CreateWindowExW(
            WS_EX_CLIENTEDGE, L"EDIT", prompt->text,
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
            12, 12, 336, 24, window, (HMENU)(INT_PTR)ID_PROMPT_EDIT,
            g_instance, NULL);
        if (!prompt->edit) return -1;
        SendMessageW(prompt->edit, EM_LIMITTEXT,
                     (WPARAM)(prompt->capacity - 1), 0);
        SendMessageW(prompt->edit, EM_SETSEL, 0, -1);
        if (!CreateWindowExW(
                0, L"BUTTON", L"OK",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                188, 46, 76, 26, window, (HMENU)(INT_PTR)IDOK,
                g_instance, NULL) ||
            !CreateWindowExW(
                0, L"BUTTON", L"Cancel",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                272, 46, 76, 26, window, (HMENU)(INT_PTR)IDCANCEL,
                g_instance, NULL)) {
            return -1;
        }
        return 0;
    case WM_COMMAND:
        if (LOWORD(wparam) == IDCANCEL) {
            DestroyWindow(window);
            return 0;
        }
        if (!prompt) break;
        if (LOWORD(wparam) == IDOK) {
            HWND edit = GetDlgItem(window, ID_PROMPT_EDIT);
            int length = edit ? GetWindowTextW(
                edit, prompt->text, (int)prompt->capacity) : 0;
            if (length <= 0) {
                MessageBoxW(window, L"Enter text within the allowed length.",
                            APP_TITLE, MB_OK | MB_ICONINFORMATION);
                if (edit) SetFocus(edit);
                return 0;
            }
            prompt->accepted = TRUE;
            DestroyWindow(window);
            return 0;
        }
        break;
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

static BOOL PromptForText(HWND owner, const WCHAR *title, WCHAR *text,
                          size_t capacity)
{
    if (capacity < 2) {
        MessageBoxW(owner, L"Noted could not open the text-entry dialog.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return FALSE;
    }
    static BOOL class_registered;
    if (!class_registered) {
        WNDCLASSEXW window_class = { 0 };
        window_class.cbSize = sizeof(window_class);
        window_class.lpfnWndProc = TextPromptProc;
        window_class.hInstance = g_instance;
        window_class.hCursor = LoadCursorW(NULL, IDC_ARROW);
        window_class.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        window_class.lpszClassName = TEXT_PROMPT_CLASS;
        if (!RegisterClassExW(&window_class) &&
            GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            MessageBoxW(owner, L"Noted could not open the text-entry dialog.",
                        APP_TITLE, MB_OK | MB_ICONERROR);
            return FALSE;
        }
        class_registered = TRUE;
    }

    HWND previous_focus = GetFocus();
    TextPrompt prompt = { text, capacity, NULL, NULL, FALSE };
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    DWORD ex_style = WS_EX_DLGMODALFRAME;
    RECT bounds = { 0, 0, 360, 84 };
    AdjustWindowRectEx(&bounds, style, FALSE, ex_style);
    RECT owner_bounds;
    GetWindowRect(owner, &owner_bounds);
    int width = bounds.right - bounds.left;
    int height = bounds.bottom - bounds.top;
    int x = owner_bounds.left + (owner_bounds.right - owner_bounds.left - width) / 2;
    int y = owner_bounds.top + (owner_bounds.bottom - owner_bounds.top - height) / 2;
    prompt.window = CreateWindowExW(
        ex_style, TEXT_PROMPT_CLASS, title, style, x, y, width, height,
        owner, NULL, g_instance, &prompt);
    if (!prompt.window) {
        MessageBoxW(owner, L"Noted could not open the text-entry dialog.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return FALSE;
    }
    SetWindowLongPtrW(prompt.window, GWLP_USERDATA, (LONG_PTR)&prompt);

    EnableWindow(owner, FALSE);
    ShowWindow(prompt.window, SW_SHOW);
    SetForegroundWindow(prompt.window);
    SetFocus(GetDlgItem(prompt.window, ID_PROMPT_EDIT));
    MSG message = { 0 };
    int message_result = 1;
    while (IsWindow(prompt.window) &&
           (message_result = GetMessageW(&message, NULL, 0, 0)) > 0) {
        if (!IsDialogMessageW(prompt.window, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    if (message_result == -1) {
        DestroyWindow(prompt.window);
        MessageBoxW(owner, L"Noted encountered an error in the text-entry dialog.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
    } else if (message_result == 0) {
        PostQuitMessage((int)message.wParam);
    }
    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
    if (previous_focus && IsWindow(previous_focus)) {
        SetFocus(previous_focus);
    } else {
        SetFocus(owner);
    }
    return prompt.accepted;
}

/* Emoji: the coloured picker (emoji_picker.c) puts a small picture in the note;
 * its "More emoji" link opens the Windows emoji panel (Win + .) for text emoji. */
/* Opens the Windows emoji panel over `editor` (Win + .). */
static HWND g_emoji_panel_editor;
static void CALLBACK PressEmojiPanelKeys(HWND unused, UINT message, UINT_PTR id, DWORD time)
{
    (void)unused;
    (void)message;
    (void)time;
    KillTimer(NULL, id);
    HWND editor = g_emoji_panel_editor;
    g_emoji_panel_editor = NULL;
    if (!editor || !IsWindow(editor) || !IsWindowVisible(editor)) return;
    HWND root = GetAncestor(editor, GA_ROOT);
    if (GetForegroundWindow() != root) return; /* they went to another program meanwhile */
    SetFocus(editor);
    INPUT keys[4] = { 0 };
    keys[0].type = INPUT_KEYBOARD; keys[0].ki.wVk = VK_LWIN;
    keys[1].type = INPUT_KEYBOARD; keys[1].ki.wVk = VK_OEM_PERIOD;
    keys[2] = keys[1]; keys[2].ki.dwFlags = KEYEVENTF_KEYUP;
    keys[3] = keys[0]; keys[3].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(4, keys, sizeof(INPUT));
}

/* Not at once: our own emoji picker is still closing, and keys sent now are lost with it. */
static void OpenEmojiPanel(HWND editor)
{
    if (!editor) return;
    SetForegroundWindow(GetAncestor(editor, GA_ROOT));
    SetFocus(editor);
    g_emoji_panel_editor = editor;
    SetTimer(NULL, 0, 250, PressEmojiPanelKeys);
}

static HMENU CreateEditorContextMenu(Note *note)
{
    HMENU menu = CreatePopupMenu();
    HMENU sizes = CreatePopupMenu();
    HMENU styles = CreatePopupMenu();
    HMENU cases = CreatePopupMenu();
    HMENU highlights = CreatePopupMenu();
    HMENU paragraphs = CreatePopupMenu();
    HMENU text_colors = CreatePopupMenu();
    if (!menu || !sizes || !styles || !cases || !highlights || !paragraphs ||
        !text_colors) {
        if (menu) DestroyMenu(menu);
        if (sizes) DestroyMenu(sizes);
        if (styles) DestroyMenu(styles);
        if (cases) DestroyMenu(cases);
        if (highlights) DestroyMenu(highlights);
        if (paragraphs) DestroyMenu(paragraphs);
        if (text_colors) DestroyMenu(text_colors);
        return NULL;
    }

    BOOL palettes_ready =
        AppendMenuW(text_colors, MF_STRING, IDM_TEXT_NONE, L"&None") &&
        AppendMenuW(text_colors, MF_STRING, IDM_TEXT_AUTOMATIC, L"&Automatic") &&
        AppendMenuW(text_colors, MF_STRING, IDM_TEXT_WHEEL, L"&Custom...") &&
        AppendMenuW(highlights, MF_STRING, IDM_HIGHLIGHT_NONE, L"&None") &&
        AppendMenuW(highlights, MF_STRING, IDM_HIGHLIGHT_WHEEL, L"&Custom...");
    if (!palettes_ready) {
        MessageBoxW(note->window, L"Noted could not create the colour palettes.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        DestroyMenu(menu);
        DestroyMenu(sizes);
        DestroyMenu(styles);
        DestroyMenu(cases);
        DestroyMenu(highlights);
        DestroyMenu(paragraphs);
        DestroyMenu(text_colors);
        return NULL;
    }

    AppendColorGrid(text_colors, kInkColors, IDM_SWATCH_TEXT, RECENT_TEXT, IDM_TEXT_RECENT);
    AppendColorGrid(highlights, kPaperColors, IDM_SWATCH_HIGHLIGHT, RECENT_HIGHLIGHT, IDM_HIGHLIGHT_RECENT);

    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    SendMessageW(note->editor, EM_GETCHARFORMAT, SCF_SELECTION,
                 (LPARAM)&format);
    PARAFORMAT2 paragraph = { 0 };
    paragraph.cbSize = sizeof(paragraph);
    SendMessageW(note->editor, EM_GETPARAFORMAT, 0, (LPARAM)&paragraph);

    AppendMenuW(menu, MF_STRING, IDM_CUT, L"&Cut");
    AppendMenuW(menu, MF_STRING, IDM_COPY, L"&Copy");
    AppendMenuW(menu, MF_STRING, IDM_PASTE, L"&Paste");
    AppendMenuW(menu, MF_STRING, IDM_PASTE_PLAIN,
                L"Paste as plain text\tCtrl+Shift+V");
    AppendMenuW(menu, MF_STRING, IDM_SELECT_ALL, L"&Select all");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    HMENU table_menu = CreatePopupMenu();
    if (table_menu) {
        if (AppendTableCommands(table_menu, note->editor)) {
            AppendMenuW(menu, MF_POPUP, (UINT_PTR)table_menu, L"&Table");
            AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
        } else {
            DestroyMenu(table_menu);
            AppendMenuW(menu, MF_STRING, IDM_TABLE_IMPORT, L"Insert a table from an Excel or CSV file...");
        }
    }
    AppendMenuW(menu, MF_STRING, IDM_INSERT_LINK, L"&Insert link...");
    AppendMenuW(menu, MF_STRING, IDM_WIKI_WRAP, L"Link to a &note  [[ ]]");
    AppendMenuW(menu, MF_STRING, IDM_EMOJI_PICKER, L"&Emoji...");
    AppendMenuW(menu, MF_STRING, IDM_INSERT_PICTURE, L"&Insert picture...");
    AppendMenuW(menu, MF_STRING, IDM_INSERT_FILE, L"&Insert file path...");
    AppendMenuW(menu, MF_STRING, IDM_INSERT_SEPARATOR,
                L"Insert &separator");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, IDM_FONT, L"&Font...");

    AppendMenuW(menu, MF_POPUP, (UINT_PTR)text_colors, L"&Text colour");

    for (size_t i = 0; i < _countof(g_size_commands); ++i) {
        WCHAR label[16];
        swprintf(label, _countof(label), L"&%u pt", g_size_points[i]);
        AppendMenuW(sizes, MF_STRING, g_size_commands[i], label);
    }
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)sizes, L"&Size");

    AppendMenuW(styles, MF_STRING |
                ((format.dwEffects & CFE_BOLD) ? MF_CHECKED : MF_UNCHECKED),
                IDM_BOLD, L"&Bold");
    AppendMenuW(styles, MF_STRING |
                ((format.dwEffects & CFE_ITALIC) ? MF_CHECKED : MF_UNCHECKED),
                IDM_ITALIC, L"&Italic");
    AppendMenuW(styles, MF_STRING |
                ((format.dwEffects & CFE_UNDERLINE) ? MF_CHECKED : MF_UNCHECKED),
                IDM_UNDERLINE, L"&Underline");
    AppendMenuW(styles, MF_STRING |
                ((format.dwEffects & CFE_STRIKEOUT) ? MF_CHECKED : MF_UNCHECKED),
                IDM_STRIKEOUT, L"&Strikethrough");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)styles, L"&Style");

    AppendMenuW(cases, MF_STRING, IDM_CASE_UPPER, L"&UPPERCASE");
    AppendMenuW(cases, MF_STRING, IDM_CASE_LOWER, L"&lowercase");
    AppendMenuW(cases, MF_STRING, IDM_CASE_TITLE, L"&Title Case");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)cases, L"&Case");

    AppendMenuW(menu, MF_POPUP, (UINT_PTR)highlights, L"&Highlight");

    AppendMenuW(paragraphs, MF_STRING |
                ((paragraph.wAlignment == PFA_LEFT) ? MF_CHECKED : MF_UNCHECKED),
                IDM_ALIGN_LEFT, L"&Align left");
    AppendMenuW(paragraphs, MF_STRING |
                ((paragraph.wAlignment == PFA_CENTER) ? MF_CHECKED : MF_UNCHECKED),
                IDM_ALIGN_CENTER, L"&Center");
    AppendMenuW(paragraphs, MF_STRING |
                ((paragraph.wAlignment == PFA_RIGHT) ? MF_CHECKED : MF_UNCHECKED),
                IDM_ALIGN_RIGHT, L"&Align right");
    AppendMenuW(paragraphs, MF_SEPARATOR, 0, NULL);
    AppendMenuW(paragraphs, MF_STRING |
                ((paragraph.wNumbering == PFN_BULLET) ? MF_CHECKED : MF_UNCHECKED),
                IDM_BULLETS, L"&Bulleted list");
    HMENU numbered_kinds = CreatePopupMenu();
    if (numbered_kinds) {
        AppendListKinds(numbered_kinds, ListKindOf(&paragraph));
        AppendMenuW(paragraphs, MF_POPUP | (IsNumbered(paragraph.wNumbering) ? MF_CHECKED : 0),
                    (UINT_PTR)numbered_kinds, L"&Numbered list (1. 2. 3. / a. b. c.)");
    }
    AppendMenuW(paragraphs, MF_STRING, IDM_INDENT, L"&Indent\tTab");
    AppendMenuW(paragraphs, MF_STRING | (paragraph.dxStartIndent > 0 ? 0 : MF_GRAYED), IDM_OUTDENT,
                L"&Outdent\tShift+Tab");
    AppendMenuW(paragraphs, MF_SEPARATOR, 0, NULL);
    AppendMenuW(paragraphs, MF_STRING, IDM_STYLE_H1, L"Heading &1\tCtrl+Alt+1");
    AppendMenuW(paragraphs, MF_STRING, IDM_STYLE_H2, L"Heading &2\tCtrl+Alt+2");
    AppendMenuW(paragraphs, MF_STRING, IDM_STYLE_H3, L"Heading &3\tCtrl+Alt+3");
    AppendMenuW(paragraphs, MF_STRING, IDM_STYLE_NORMAL, L"N&ormal text\tCtrl+Alt+0");
    AppendMenuW(paragraphs, MF_STRING, IDM_CLEAR_FORMAT, L"Clear &formatting\tCtrl+Space");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)paragraphs, L"&Paragraph");


    CHARRANGE selection;
    SendMessageW(note->editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    EnableMenuItem(menu, IDM_CUT,
                   MF_BYCOMMAND | (selection.cpMin == selection.cpMax
                                      ? MF_GRAYED : MF_ENABLED));
    EnableMenuItem(menu, IDM_COPY,
                   MF_BYCOMMAND | (selection.cpMin == selection.cpMax
                                      ? MF_GRAYED : MF_ENABLED));
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT) &&
        !IsClipboardFormatAvailable(CF_TEXT) &&
        !IsClipboardFormatAvailable(CF_BITMAP) &&
        !IsClipboardFormatAvailable(CF_DIB)) {
        EnableMenuItem(menu, IDM_PASTE, MF_BYCOMMAND | MF_GRAYED);
    }
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT) &&
        !IsClipboardFormatAvailable(CF_TEXT)) {
        EnableMenuItem(menu, IDM_PASTE_PLAIN, MF_BYCOMMAND | MF_GRAYED);
    }
    return menu;
}

static void AddNoteToList(Note *note)
{
    note->next = g_notes;
    g_notes = note;
}

static void RemoveNoteFromList(Note *note)
{
    if (!note) return;
    Note **cursor = &g_notes;
    while (*cursor && *cursor != note) {
        cursor = &(*cursor)->next;
    }
    if (*cursor == note) {
        *cursor = note->next;
    }
    if (g_active_note == note) {
        g_active_note = NULL;
    }
}

static int GetNoteFrameHeight(Note *note)
{
    RECT bounds = { 0, 0, 0, 0 };
    DWORD style = (DWORD)GetWindowLongPtrW(note->window, GWL_STYLE);
    DWORD ex_style = (DWORD)GetWindowLongPtrW(note->window, GWL_EXSTYLE);
    if (!AdjustWindowRectEx(&bounds, style, GetMenu(note->window) != NULL,
                            ex_style)) {
        return 0;
    }
    return bounds.bottom - bounds.top;
}

static void SetNoteRolled(Note *note, BOOL rolled)
{
    if (!note || note->rolled == rolled) {
        return;
    }

    if (rolled && !note->menu_visible) {
        SetNoteMenuVisible(note, TRUE);
        if (!note->menu_visible) return;
    }

    if (rolled && IsZoomed(note->window)) ShowWindow(note->window, SW_RESTORE);
    RECT rect;
    GetWindowRect(note->window, &rect);
    if (rolled) {
        int height = GetNoteFrameHeight(note);
        if (height <= 0) {
            MessageBoxW(note->window, L"Noted could not roll up the note.",
                        APP_TITLE, MB_OK | MB_ICONERROR);
            return;
        }
        note->expanded_height = rect.bottom - rect.top;
        note->rolled = TRUE;
        ShowWindow(note->editor, SW_HIDE);
        if (note->scrollbar) ShowWindow(note->scrollbar, SW_HIDE);
        CheckMenuItem(note->menu, IDM_ROLL_UP, MF_BYCOMMAND | MF_CHECKED);
        SetWindowPos(note->window, NULL, 0, 0, rect.right - rect.left, height,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    } else {
        note->rolled = FALSE;
        ShowWindow(note->editor, SW_SHOW);
        if (note->scrollbar && note->scroll_active) {
            ShowWindow(note->scrollbar, SW_SHOWNA);
        }
        CheckMenuItem(note->menu, IDM_ROLL_UP, MF_BYCOMMAND | MF_UNCHECKED);
        int restore_height = note->expanded_height > 60 ? note->expanded_height : 220;
        SetWindowPos(note->window, NULL, 0, 0, rect.right - rect.left,
                     restore_height, SWP_NOMOVE | SWP_NOZORDER);
        /* Make sure the editor really comes back: full size, shown and painted (it was hidden at a
         * different size while rolled up). */
        RECT client;
        GetClientRect(note->window, &client);
        SetWindowPos(note->editor, NULL, 0, 0, client.right > 0 ? client.right : 1,
                     client.bottom > 0 ? client.bottom : 1, SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        if (note->scrollbar) {
            PositionPencilBar(note);
            SyncPencilScrollbar(note, TRUE);
        }
        RedrawWindow(note->window, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    }
    MarkNoteModified(note);
    ScheduleSave();
}

static void SetNoteColor(Note *note, COLORREF color)
{
    if (!note) {
        return;
    }

    HBRUSH brush = CreateSolidBrush(color);
    if (!brush) {
        MessageBoxW(note->window, L"Noted could not change the note color.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return;
    }
    if (note->brush) DeleteObject(note->brush);
    note->color = color;
    note->brush = brush;
    if (note->editor) {
        SendMessageW(note->editor, EM_SETBKGNDCOLOR, FALSE, color);
        ApplyEditorTextTone(note);
    }
    InvalidateRect(note->window, NULL, TRUE);
    if (note->editor) {
        InvalidateRect(note->editor, NULL, TRUE);
    }
    if (note->window) {
        ApplyTitleBarTheme(note->window);
        RefreshNoteButtons(note);
    }
    MarkNoteModified(note);
    ScheduleSave();
}

static void SetNoteMenuVisible(Note *note, BOOL visible)
{
    if (!note || note->menu_visible == visible) {
        return;
    }

    /* Full screen has nowhere to slide to, so there the menu stays out while you click in the text. */
    if (!visible && IsZoomed(note->window)) return;

    POINT text_before = { 0, 0 };
    ClientToScreen(note->window, &text_before);
    note->menu_update = TRUE;
    note->menu_visible = visible;
    SetMenu(note->window, visible ? note->menu : NULL);
    if (GetMenu(note->window) != (visible ? note->menu : NULL)) {
        note->menu_visible = !visible;
        note->menu_update = FALSE;
        MessageBoxW(note->window, L"Noted could not update the note menu.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return;
    }

    SetWindowPos(note->window, NULL, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE |
                     SWP_FRAMECHANGED);
    DrawMenuBar(note->window);

    if (!note->rolled && !IsZoomed(note->window) && !IsIconic(note->window) &&
        IsWindowVisible(note->window)) {
        /* The title bar moves to make or take the menu's room, so the text stays where it is:
         * otherwise it jumps under the pointer and a click lands on another line. */
        POINT text_after = { 0, 0 };
        ClientToScreen(note->window, &text_after);
        int shift = text_after.y - text_before.y;
        RECT rect;
        GetWindowRect(note->window, &rect);
        if (shift > 0) { /* the menu came out: up, but never off the top of the screen */
            MONITORINFO monitor = { sizeof(monitor) };
            if (GetMonitorInfoW(MonitorFromWindow(note->window, MONITOR_DEFAULTTONEAREST), &monitor)) {
                int room = rect.top - monitor.rcWork.top;
                if (shift > room) shift = room > 0 ? room : 0;
            }
        }
        if (shift != 0) {
            SetWindowPos(note->window, NULL, rect.left, rect.top - shift,
                         rect.right - rect.left, rect.bottom - rect.top + shift,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }

    if (note->rolled) {
        RECT rect;
        GetWindowRect(note->window, &rect);
        int height = GetNoteFrameHeight(note);
        if (height > 0) {
            SetWindowPos(note->window, NULL, 0, 0,
                         rect.right - rect.left, height,
                         SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }
    note->menu_update = FALSE;
}

/* Notes are tool windows, which have no taskbar button. Minimizing swaps the
 * window to an app window so it shows up in the taskbar, and restoring swaps
 * it back. The style only changes while the window is hidden. */
/* Settings > Desktop notes: every popped-out note gets its own taskbar button. */
static BOOL g_notes_in_taskbar;
static BOOL g_alarm_shake = TRUE; /* when a reminder goes off: bring the note forward and shake it */

static void SetNoteTaskbarStyle(Note *note, BOOL in_taskbar)
{
    HWND window = note->window;
    LONG_PTR style = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if (in_taskbar || g_notes_in_taskbar) {
        style = (style & ~(LONG_PTR)WS_EX_TOOLWINDOW) | WS_EX_APPWINDOW;
    } else {
        style = (style & ~(LONG_PTR)WS_EX_APPWINDOW) | WS_EX_TOOLWINDOW;
    }
    SetWindowLongPtrW(window, GWL_EXSTYLE, style);
}

/* The window style only takes effect while the window is hidden, so a note that is
 * showing is hidden for a moment and shown again. */
static void ApplyNotesTaskbarSetting(void)
{
    for (Note *note = g_notes; note; note = note->next) {
        if (!note->window || note->taskbar_mode) continue;
        BOOL showing = !note->hidden && IsWindowVisible(note->window) && !IsIconic(note->window);
        if (showing) ShowWindow(note->window, SW_HIDE);
        SetNoteTaskbarStyle(note, FALSE);
        if (showing) ShowWindow(note->window, SW_SHOWNOACTIVATE);
    }
}

static void MinimizeNoteToTaskbar(Note *note)
{
    if (!note || !note->window || note->hidden || IsIconic(note->window)) {
        return;
    }
    if (!IsZoomed(note->window)) GetWindowRect(note->window, &note->normal_rect);
    note->taskbar_mode = TRUE;
    ShowWindow(note->window, SW_HIDE);
    SetNoteTaskbarStyle(note, TRUE);
    ShowWindow(note->window, SW_SHOWMINNOACTIVE);
}

static void RestoreNoteFromTaskbar(Note *note, BOOL show)
{
    if (!note || !note->taskbar_mode) return;
    note->taskbar_mode = FALSE;
    ShowWindow(note->window, SW_HIDE);
    SetNoteTaskbarStyle(note, FALSE);
    if (show) {
        ShowWindow(note->window, SW_SHOW);
        SetForegroundWindow(note->window);
    }
}

static void HideNote(Note *note)
{
    if (note && note->taskbar_mode) {
        if (IsIconic(note->window)) ShowWindow(note->window, SW_RESTORE);
        RestoreNoteFromTaskbar(note, FALSE);
    }
    if (note && !note->hidden) {
        note->hidden = TRUE;
        ShowWindow(note->window, SW_HIDE);
        MarkNoteModified(note);
        ScheduleSave();
    }
}

/* The title of a locked note is encrypted with it: while it is shut it is "Locked note". */
static const WCHAR *TitleOrLocked(const Note *note)
{
    return note->sealed && !note->title[0] ? Tr(L"Locked note") : ShownName(note->title);
}

static void SetNoteWindowTitle(Note *note)
{
    if (!note || !note->window) {
        return;
    }

    /* The reminder time goes in the title bar so it is visible on the note
     * itself, e.g. "(alarm clock) Tomorrow 09:00 - Noted - Call vendor". */
    WCHAR caption[MAX_NOTE_TITLE_CHARS + 96];
    WCHAR when[80] = L"";
    WCHAR shown[MAX_NOTE_TITLE_CHARS + 8];
    NoteShownTitle(note, shown, _countof(shown)); /* no title yet: its first line, as in the list */
    FormatAlarmFriendly(note, when, _countof(when));
    if (when[0]) {
        swprintf_s(caption, _countof(caption), L"\x23F0 %s - Noted - %s", when,
                   shown);
    } else {
        swprintf_s(caption, _countof(caption), L"%sNoted - %s",
                   note->locked ? L"\U0001F512 " : L"", shown);
    }
    WCHAR current[MAX_NOTE_TITLE_CHARS + 96] = L"";
    GetWindowTextW(note->window, current, (int)_countof(current));
    if (wcscmp(current, caption) != 0) SetWindowTextW(note->window, caption);
}

static void RenameNote(Note *note, HWND owner)
{
    if (!note) {
        return;
    }

    if (!owner) owner = note->window;
    if (note->sealed) {
        MessageBoxW(owner, L"Unlock this note to rename it.", APP_TITLE, MB_OK | MB_ICONINFORMATION);
        return;
    }
    WCHAR title[MAX_NOTE_TITLE_CHARS];
    wcscpy_s(title, _countof(title), note->title);
    if (!PromptForText(owner, L"Rename note", title,
                       _countof(title))) {
        return;
    }

    size_t start = 0;
    size_t end = wcslen(title);
    while (start < end && iswspace(title[start])) ++start;
    while (end > start && iswspace(title[end - 1])) --end;
    if (start == end) {
        MessageBoxW(owner, L"Enter a note name.",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (start > 0) {
        wmemmove(title, title + start, end - start);
    }
    title[end - start] = L'\0';
    if (wcscmp(title, note->title) == 0) {
        return;
    }

    WCHAR old_title[MAX_NOTE_TITLE_CHARS];
    wcscpy_s(old_title, _countof(old_title), note->title);
    wcscpy_s(note->title, _countof(note->title), title);
    SetNoteWindowTitle(note);
    MarkNoteModified(note);
    ScheduleSave();
    RefreshNoteList();
    WikiTitleChanged(old_title, note);
}

static BOOL CreateNoteWindow(Note *note)
{
    note->brush = CreateSolidBrush(note->color);
    note->menu = CreateMenuBar(TRUE);
    note->menu_visible = TRUE;
    if (!note->brush || !note->menu) {
        if (note->brush) DeleteObject(note->brush);
        if (note->menu) DestroyMenu(note->menu);
        return FALSE;
    }

    if (note->width <= 0 || note->expanded_height <= 0) {
        RECT work = { 0, 0, GetSystemMetrics(SM_CXSCREEN),
                      GetSystemMetrics(SM_CYSCREEN) };
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        int note_count = 0;
        for (Note *item = g_notes; item; item = item->next) {
            ++note_count;
        }
        int offset = (note_count % 12) * 24;
        note->x = work.left + 80 + offset;
        note->y = work.top + 80 + offset;
        note->width = 300;
        note->expanded_height = 220;
    }

    /* A note saved on a screen that is gone (a second monitor unplugged, another resolution)
     * would open out of sight: bring it back so its title bar can be reached. */
    {
        RECT saved = { note->x, note->y, note->x + note->width, note->y + note->expanded_height };
        MONITORINFO monitor = { sizeof(monitor) };
        HMONITOR where = MonitorFromRect(&saved, MONITOR_DEFAULTTONEAREST);
        if (where && GetMonitorInfoW(where, &monitor)) {
            RECT work = monitor.rcWork;
            int w = note->width, h = note->expanded_height;
            if (w > work.right - work.left) w = work.right - work.left;
            if (h > work.bottom - work.top) h = work.bottom - work.top;
            int x = note->x, y = note->y;
            if (x + w < work.left + 100) x = work.left;
            if (x > work.right - 100) x = work.right - w;
            if (y < work.top) y = work.top;
            if (y > work.bottom - 60) y = work.bottom - h;
            if (x + w > work.right && x > work.right - 100) x = work.right - w;
            note->x = x;
            note->y = y;
            note->width = w;
            note->expanded_height = h;
        }
    }

    note->window = CreateWindowExW(
        g_notes_in_taskbar ? WS_EX_APPWINDOW : WS_EX_TOOLWINDOW, NOTE_CLASS, L"Noted",
        /* No native minimize or maximize: Windows draws them as soon as the note shows in the
         * taskbar, underneath Noted's own minimize and pin, and each looked like two symbols. */
        WS_OVERLAPPEDWINDOW & ~(DWORD)(WS_MINIMIZEBOX | WS_MAXIMIZEBOX),
        note->x, note->y, note->width,
        note->expanded_height,
        NULL, note->menu, g_instance, note);
    if (!note->window) {
        DeleteObject(note->brush);
        DestroyMenu(note->menu);
        return FALSE;
    }

    SetNoteWindowTitle(note);
    AddNoteToList(note);
    if (note->opacity <= 0) note->opacity = 100;
    ApplyNoteOpacity(note);
    if (note->topmost) {
        SetWindowPos(note->window, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        CheckMenuItem(note->menu, IDM_ALWAYS_ON_TOP,
                      MF_BYCOMMAND | MF_CHECKED);
    }
    if (note->rolled) {
        note->rolled = FALSE;
        SetNoteRolled(note, TRUE);
    }
    if (note->hidden) {
        ShowWindow(note->window, SW_HIDE);
    } else {
        ShowWindow(note->window, SW_SHOWNOACTIVATE);
        UpdateWindow(note->window);
    }
    return TRUE;
}

static Note *CreateNote(const WCHAR *text)
{
    int note_count = 0;
    for (Note *item = g_notes; item; item = item->next) {
        ++note_count;
    }
    if (note_count >= MAX_NOTES) {
        MessageBoxW(g_manager, L"Noted has reached its 500-note limit.",
                    APP_TITLE, MB_OK | MB_ICONWARNING);
        return NULL;
    }

    Note *note = (Note *)calloc(1, sizeof(*note));
    if (!note) {
        MessageBoxW(g_manager, L"Not enough memory to create a note.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return NULL;
    }
    note->color = DEFAULT_NOTE_COLOR;
    wcscpy_s(note->title, _countof(note->title), L"Untitled note");
    GetSystemTimeAsFileTime(&note->created);
    note->modified = note->created;
    if (text) {
        size_t length = wcslen(text);
        note->initial_text = (WCHAR *)calloc(length + 1, sizeof(WCHAR));
        if (!note->initial_text) {
            free(note);
            MessageBoxW(g_manager, L"Not enough memory to create a note.",
                        APP_TITLE, MB_OK | MB_ICONERROR);
            return NULL;
        }
        wcscpy_s(note->initial_text, length + 1, text);
    }

    if (!CreateNoteWindow(note)) {
        free(note->initial_text);
        free(note->initial_rtf);
        free(note->link_text_snapshot);
        FreeNoteLinks(note->links);
        if (note->files) SecureZeroMemory(note->files, (size_t)note->file_count * sizeof(*note->files));
        free(note->files);
        free(note);
        MessageBoxW(g_manager, L"Noted could not create a note window.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return NULL;
    }
    g_active_note = note;
    SetForegroundWindow(note->window);
    SetFocus(note->editor);
    ScheduleSave();
    RefreshNoteList();
    PlaySoundEvent(SND_NEW_NOTE);
    return note;
}

static BOOL WriteExact(FILE *file, const void *data, size_t size, size_t count)
{
    return fwrite(data, size, count, file) == count;
}

static DWORD CALLBACK RtfWriteCallback(DWORD_PTR cookie, LPBYTE buffer,
                                       LONG bytes, LONG *written)
{
    MemoryStream *stream = (MemoryStream *)cookie;
    *written = 0;
    if (bytes < 0 || stream->length > MAX_RTF_BYTES ||
        (size_t)bytes > MAX_RTF_BYTES - stream->length) {
        stream->failed = TRUE;
        return ERROR_FILE_TOO_LARGE;
    }

    size_t required = stream->length + (size_t)bytes;
    if (required > stream->capacity) {
        size_t capacity = stream->capacity ? stream->capacity : 4096;
        while (capacity < required) {
            if (capacity > MAX_RTF_BYTES / 2) {
                capacity = MAX_RTF_BYTES;
                break;
            }
            capacity *= 2;
        }
        BYTE *data = (BYTE *)realloc(stream->data, capacity);
        if (!data) {
            stream->failed = TRUE;
            return ERROR_NOT_ENOUGH_MEMORY;
        }
        stream->data = data;
        stream->capacity = capacity;
    }

    memcpy(stream->data + stream->length, buffer, (size_t)bytes);
    stream->length = required;
    *written = bytes;
    return 0;
}

static DWORD CALLBACK RtfReadCallback(DWORD_PTR cookie, LPBYTE buffer,
                                      LONG bytes, LONG *read)
{
    MemoryStream *stream = (MemoryStream *)cookie;
    size_t remaining = stream->position < stream->length
                           ? stream->length - stream->position : 0;
    if (bytes <= 0 || remaining == 0) {
        *read = 0;
        return 0;
    }
    size_t amount = bytes > 0 && (size_t)bytes < remaining
                        ? (size_t)bytes : remaining;
    memcpy(buffer, stream->data + stream->position, amount);
    stream->position += amount;
    *read = (LONG)amount;
    return 0;
}

static BOOL GetEditorRtf(HWND editor, MemoryStream *content)
{
    EDITSTREAM stream = { 0 };
    stream.dwCookie = (DWORD_PTR)content;
    stream.pfnCallback = RtfWriteCallback;
    SendMessageW(editor, EM_STREAMOUT, SF_RTF, (LPARAM)&stream);
    return stream.dwError == 0 && !content->failed && content->length > 0;
}

static DWORD CALLBACK RtfCountCallback(DWORD_PTR cookie, LPBYTE buffer, LONG bytes, LONG *written)
{
    (void)buffer;
    if (bytes > 0) *(ULONGLONG *)cookie += (ULONGLONG)bytes;
    *written = bytes;
    return 0;
}

static BOOL EditorTooBig(HWND editor)
{
    ULONGLONG total = 0;
    EDITSTREAM stream = { 0 };
    stream.dwCookie = (DWORD_PTR)&total;
    stream.pfnCallback = RtfCountCallback;
    SendMessageW(editor, EM_STREAMOUT, SF_RTF, (LPARAM)&stream);
    return total > MAX_NOTE_BYTES;
}

/* After something was added at `from`: if the note could no longer be saved, takes it out again and
 * says so. TRUE if it did. */
static BOOL TakeBackIfTooBig(HWND editor, HWND owner, LONG from)
{
    if (!EditorTooBig(editor)) return FALSE;
    CHARRANGE after;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&after);
    SendMessageW(editor, EM_UNDO, 0, 0);
    if (EditorTooBig(editor) && from >= 0 && after.cpMax > from) {
        CHARRANGE added = { from, after.cpMax };
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&added);
        SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)L"");
    }
    MessageBoxW(owner,
                L"That would make this note too large to be saved, so it was not added.\n\n"
                L"Put it in another note, or add large pictures as floating pictures (Draw tab).",
                APP_TITLE, MB_OK | MB_ICONWARNING);
    return TRUE;
}

static BOOL SetEditorRtf(HWND editor, BYTE *data, size_t length)
{
    MemoryStream content = { 0 };
    content.data = data;
    content.length = length;
    EDITSTREAM stream = { 0 };
    stream.dwCookie = (DWORD_PTR)&content;
    stream.pfnCallback = RtfReadCallback;
    SendMessageW(editor, EM_STREAMIN, SF_RTF, (LPARAM)&stream);
    return stream.dwError == 0;
}

static WCHAR *GetEditorText(Note *note, LONG *length)
{
    GETTEXTLENGTHEX request = { 0 };
    request.flags = GTL_NUMCHARS | GTL_PRECISE;
    request.codepage = 1200;
    LRESULT text_length =
        SendMessageW(note->editor, EM_GETTEXTLENGTHEX, (WPARAM)&request, 0);
    if (text_length < 0 || text_length > MAX_TEXT_CHARS) return NULL;

    WCHAR *text = (WCHAR *)calloc((size_t)text_length + 1, sizeof(WCHAR));
    if (!text) return NULL;
    LRESULT copied = TableTextRange(note->editor, 0, (LONG)text_length, text);
    if (copied < 0 || copied > text_length) {
        free(text);
        return NULL;
    }
    text[copied] = L'\0';
    *length = (LONG)copied;
    return text;
}

static void SetLinkFormatting(Note *note, LONG start, LONG end, BOOL enabled)
{
    if (start < 0 || end <= start) return;
    CHARRANGE range = { start, end };
    SendMessageW(note->editor, EM_EXSETSEL, 0, (LPARAM)&range);
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    format.dwMask = CFM_LINK | CFM_UNDERLINE | CFM_UNDERLINETYPE;
    if (enabled) {
        format.dwEffects = CFE_LINK | CFE_UNDERLINE;
        format.bUnderlineType = CFU_UNDERLINE;
    } /* otherwise all zero: no longer a link, and no line under it */
    SendMessageW(note->editor, EM_SETCHARFORMAT, SCF_SELECTION,
                 (LPARAM)&format);
}

static void SetCharacterUnderline(HWND editor, LONG position,
                                  const LinkUnderlineFormat *underline)
{
    CHARRANGE character = { position, position + 1 };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&character);
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    format.dwMask = CFM_UNDERLINE | CFM_UNDERLINETYPE;
    format.dwEffects = underline->underlined ? CFE_UNDERLINE : 0;
    format.bUnderlineType = underline->underline_type;
    SendMessageW(editor, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&format);
}

/* Hover formatting temporarily moves the selection. Freeze painting and keep
 * the scroll position so the view and scrollbar do not jump or flicker. */
static void BeginEditorFormatting(HWND editor, POINT *scroll)
{
    scroll->x = 0;
    scroll->y = 0;
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)scroll);
    SendMessageW(editor, WM_SETREDRAW, FALSE, 0);
}

static void EndEditorFormatting(HWND editor, const POINT *scroll)
{
    SendMessageW(editor, EM_SETSCROLLPOS, 0, (LPARAM)scroll);
    SendMessageW(editor, WM_SETREDRAW, TRUE, 0);
    RedrawWindow(editor, NULL, NULL,
                 RDW_INVALIDATE | RDW_FRAME | RDW_UPDATENOW);
}

static void ClearLinkHover(Note *note)
{
    if (!note || !note->hovered_link || !note->hovered_underline) return;

    LinkUnderlineFormat *underline = note->hovered_underline;
    LONG length = note->hovered_underline_length;
    LONG start = note->hovered_link->start;
    note->hovered_link = NULL;
    note->hovered_underline = NULL;
    note->hovered_underline_length = 0;

    CHARRANGE selection;
    POINT scroll;
    SendMessageW(note->editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    BeginEditorFormatting(note->editor, &scroll);
    BOOL was_updating = note->updating_links;
    note->updating_links = TRUE;
    for (LONG i = 0; i < length; ++i) {
        SetCharacterUnderline(note->editor, start + i, &underline[i]);
    }
    SendMessageW(note->editor, EM_EXSETSEL, 0, (LPARAM)&selection);
    note->updating_links = was_updating;
    EndEditorFormatting(note->editor, &scroll);
    free(underline);
}

static void SetLinkHover(Note *note, NoteLink *link)
{
    if (!note || note->hovered_link == link) return;
    ClearLinkHover(note);
    if (!link) return;

    LONG length = link->end - link->start;
    if (length <= 0 || length > 2048) return;
    LinkUnderlineFormat *underline = (LinkUnderlineFormat *)calloc(
        (size_t)length, sizeof(*underline));
    if (!underline) {
        MessageBoxW(note->window, L"Not enough memory to display the link.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return;
    }

    CHARRANGE selection;
    POINT scroll;
    SendMessageW(note->editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    BeginEditorFormatting(note->editor, &scroll);
    BOOL was_updating = note->updating_links;
    note->updating_links = TRUE;
    for (LONG i = 0; i < length; ++i) {
        CHARRANGE character = { link->start + i, link->start + i + 1 };
        SendMessageW(note->editor, EM_EXSETSEL, 0, (LPARAM)&character);
        CHARFORMAT2W format = { 0 };
        format.cbSize = sizeof(format);
        SendMessageW(note->editor, EM_GETCHARFORMAT, SCF_SELECTION,
                     (LPARAM)&format);
        underline[i].underlined = (format.dwEffects & CFE_UNDERLINE) != 0;
        underline[i].underline_type = format.bUnderlineType;
    }
    SendMessageW(note->editor, EM_EXSETSEL, 0, (LPARAM)&selection);

    CHARRANGE range = { link->start, link->end };
    SendMessageW(note->editor, EM_EXSETSEL, 0, (LPARAM)&range);
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    format.dwMask = CFM_UNDERLINE | CFM_UNDERLINETYPE;
    format.dwEffects = CFE_UNDERLINE;
    format.bUnderlineType = CFU_UNDERLINE;
    SendMessageW(note->editor, EM_SETCHARFORMAT, SCF_SELECTION,
                 (LPARAM)&format);
    SendMessageW(note->editor, EM_EXSETSEL, 0, (LPARAM)&selection);
    note->updating_links = was_updating;
    EndEditorFormatting(note->editor, &scroll);

    note->hovered_link = link;
    note->hovered_underline = underline;
    note->hovered_underline_length = length;
}

static void FreeNoteLinks(NoteLink *link)
{
    while (link) {
        NoteLink *next = link->next;
        free(link->target);
        free(link);
        link = next;
    }
}

static DWORD CountNoteLinks(Note *note)
{
    DWORD count = 0;
    for (NoteLink *link = note->links; link; link = link->next) {
        if (++count > MAX_NOTE_LINKS) return count;
    }
    return count;
}

static BOOL RestoreNoteLinks(Note *note)
{
    LONG text_length = 0;
    WCHAR *text = GetEditorText(note, &text_length);
    if (!text) return FALSE;

    CHARRANGE selection;
    SendMessageW(note->editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    note->updating_links = TRUE;
    NoteLink **current = &note->links;
    while (*current) {
        NoteLink *link = *current;
        if (link->start < 0 || link->end <= link->start ||
            link->end > text_length || !link->target || !link->target[0]) {
            *current = link->next;
            link->next = NULL;
            FreeNoteLinks(link);
            continue;
        }
        SetLinkFormatting(note, link->start, link->end, TRUE);
        current = &link->next;
    }
    SendMessageW(note->editor, EM_EXSETSEL, 0, (LPARAM)&selection);
    note->updating_links = FALSE;
    free(note->link_text_snapshot);
    note->link_text_snapshot = text;
    note->link_text_length = text_length;
    return TRUE;
}

static LONG MapPositionAfterEdit(LONG position, LONG old_start,
                                 LONG old_end, LONG delta)
{
    if (position <= old_start) return position;
    if (position >= old_end) return position + delta;
    return old_start;
}

static void UpdateNoteLinksAfterChange(Note *note)
{
    if (!note || !note->editor || note->updating_links) return;

    LONG new_length = 0;
    WCHAR *new_text = GetEditorText(note, &new_length);
    if (!new_text) {
        MessageBoxW(note->window,
                    L"Noted could not update hyperlink positions. "
                    L"Save the note and try again.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return;
    }
    if (!note->link_text_snapshot) {
        note->link_text_snapshot = new_text;
        note->link_text_length = new_length;
        return;
    }

    LONG old_length = note->link_text_length;
    LONG prefix = 0;
    while (prefix < old_length && prefix < new_length &&
           note->link_text_snapshot[prefix] == new_text[prefix]) {
        ++prefix;
    }
    LONG suffix = 0;
    while (suffix < old_length - prefix && suffix < new_length - prefix &&
           note->link_text_snapshot[old_length - suffix - 1] ==
               new_text[new_length - suffix - 1]) {
        ++suffix;
    }
    if (prefix == old_length && prefix == new_length) {
        free(new_text);
        return;
    }

    LONG old_end = old_length - suffix;
    LONG delta = new_length - old_length;
    CHARRANGE selection;
    SendMessageW(note->editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    note->updating_links = TRUE;
    NoteLink **current = &note->links;
    while (*current) {
        NoteLink *link = *current;
        LONG start = link->start;
        LONG end = link->end;
        BOOL keep = TRUE;
        BOOL reformat = FALSE;
        if (old_end <= start) {
            /* The edit is before this hyperlink (typing right in front of it included). */
            link->start += delta;
            link->end += delta;
        } else if (prefix >= end) {
            /* The edit is after this hyperlink: what is typed right after it is not part of it. */
        } else if (prefix >= start && old_end <= end) {
            link->end += delta;
            reformat = TRUE;
            if (link->end <= link->start) keep = FALSE;
        } else {
            keep = FALSE;
        }

        if (keep && reformat) {
            /* A link Noted made from a typed address follows the address as it is edited. */
            WCHAR was[PASTED_TARGET_MAX], now[PASTED_TARGET_MAX];
            if (LinkIsBare(note->link_text_snapshot + start, end - start, was, _countof(was)) &&
                wcscmp(was, link->target) == 0) {
                WCHAR *target = LinkIsBare(new_text + link->start, link->end - link->start, now,
                                           _countof(now)) ? _wcsdup(now) : NULL;
                if (target) {
                    free(link->target);
                    link->target = target;
                } else {
                    keep = FALSE;
                }
            }
        }

        if (!keep) {
            LONG clear_start = MapPositionAfterEdit(start, prefix, old_end,
                                                    delta);
            LONG clear_end = MapPositionAfterEdit(end, prefix, old_end, delta);
            if (clear_start < 0) clear_start = 0;
            if (clear_end > new_length) clear_end = new_length;
            SetLinkFormatting(note, clear_start, clear_end, FALSE);
            if (note->hovered_link == link) { /* it goes: forget that the mouse is over it */
                free(note->hovered_underline);
                note->hovered_link = NULL;
                note->hovered_underline = NULL;
                note->hovered_underline_length = 0;
            }
            *current = link->next;
            link->next = NULL;
            FreeNoteLinks(link);
            continue;
        }
        if (reformat) {
            SetLinkFormatting(note, link->start, link->end, TRUE);
        }
        current = &link->next;
    }
    SendMessageW(note->editor, EM_EXSETSEL, 0, (LPARAM)&selection);
    note->updating_links = FALSE;
    free(note->link_text_snapshot);
    note->link_text_snapshot = new_text;
    note->link_text_length = new_length;
}

/* Shapes live in shapes.txt next to notes.dat: one line per shape, tagged with the creation
 * time of the note it belongs to. */
static void ShapesFilePath(WCHAR *path, size_t capacity)
{
    wcscpy_s(path, capacity, g_data_path);
    WCHAR *slash = wcsrchr(path, L'\\');
    if (slash) slash[1] = L'\0';
    wcscat_s(path, capacity, L"shapes.txt");
}

/* Floating pictures keep their own copy of the file in a "pictures" folder next to notes.dat. */
static void UpdatePictureDir(void)
{
    if (!g_data_path[0] && !GetDataPath()) return;
    WCHAR dir[MAX_PATH];
    wcscpy_s(dir, _countof(dir), g_data_path);
    WCHAR *slash = wcsrchr(dir, L'\\');
    if (slash) slash[1] = L'\0';
    wcscat_s(dir, _countof(dir), L"pictures");
    ShapesSetPictureDir(dir);
}

/* The shapes of a locked note are kept inside its encrypted text (after this mark), never in shapes.txt. */
#define SEAL_SHAPES_MARK "\r\n%%NOTED-SHAPES%%\r\n"
static size_t HistoryTextLength(const BYTE *data, size_t length, const char **shapes);

/* After the shapes: the floating pictures they use, so a locked note leaves no readable copy of them in
 * the pictures folder. Each is its file name, a zero byte, 4 bytes of length, then the file. */
#define SEAL_PICTURES_MARK "\r\n%%NOTED-PICTURES%%\r\n"
#define SEAL_MAX_PICTURES 512
/* Picture files that are inside a locked note now; removed after the next successful save. */
static WCHAR g_dropped_pictures[SEAL_MAX_PICTURES * 2][40];
static int g_dropped_count;

static BOOL PictureDirPath(WCHAR *dir, size_t capacity)
{
    if (!g_data_path[0] && !GetDataPath()) return FALSE;
    wcscpy_s(dir, capacity, g_data_path);
    WCHAR *slash = wcsrchr(dir, L'\\');
    if (slash) slash[1] = L'\0';
    wcscat_s(dir, capacity, L"pictures");
    return TRUE;
}

/* `embedded` (if given) receives the names of the picture files that went inside, up to SEAL_MAX_PICTURES. */
static BYTE *RtfWithShapes(const BYTE *rtf, size_t length, ShapeSet *shapes, size_t *out_length,
                           WCHAR (*embedded)[40], int *embedded_count)
{
    char *text = ShapesSerialize(shapes);
    if (!text) { /* drawings that cannot be written out must not be left behind */
        *out_length = 0;
        if (embedded_count) *embedded_count = 0;
        return NULL;
    }
    size_t text_length = strlen(text);
    const size_t mark = sizeof(SEAL_SHAPES_MARK) - 1, picture_mark = sizeof(SEAL_PICTURES_MARK) - 1;
    size_t capacity = length + mark + text_length + picture_mark + 4096;
    BYTE *joined = (BYTE *)malloc(capacity);
    *out_length = 0;
    if (embedded_count) *embedded_count = 0;
    if (joined) {
        size_t n = 0;
        memcpy(joined, rtf, length);
        n = length;
        memcpy(joined + n, SEAL_SHAPES_MARK, mark);
        n += mark;
        if (text_length) memcpy(joined + n, text, text_length);
        n += text_length;
        static WCHAR names[SEAL_MAX_PICTURES][40];
        int count = ShapesPictureNames(shapes, names, SEAL_MAX_PICTURES);
        WCHAR dir[MAX_PATH];
        BOOL have_dir = count > 0 && PictureDirPath(dir, _countof(dir));
        BOOL marked = FALSE;
        for (int i = 0; have_dir && i < count; ++i) {
            WCHAR path[MAX_PATH * 2];
            swprintf_s(path, _countof(path), L"%s\\%s", dir, names[i]);
            HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                                      FILE_ATTRIBUTE_NORMAL, NULL);
            if (file == INVALID_HANDLE_VALUE) continue;
            LARGE_INTEGER size;
            char name8[64];
            int name_len = WideCharToMultiByte(CP_UTF8, 0, names[i], -1, name8, (int)sizeof(name8), NULL, NULL);
            /* keep a megabyte of room under the largest note the file can hold */
            if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0 || name_len <= 0 ||
                (unsigned long long)n + (unsigned long long)size.QuadPart + 128 + picture_mark >
                    (unsigned long long)MAX_RTF_BYTES - (1u << 20)) {
                CloseHandle(file);
                continue;
            }
            size_t need = n + (marked ? 0 : picture_mark) + (size_t)name_len + 4 + (size_t)size.QuadPart;
            if (need > capacity) {
                BYTE *bigger = (BYTE *)realloc(joined, need + 4096);
                if (!bigger) {
                    CloseHandle(file);
                    continue;
                }
                joined = bigger;
                capacity = need + 4096;
            }
            size_t start = n;
            if (!marked) {
                memcpy(joined + n, SEAL_PICTURES_MARK, picture_mark);
                n += picture_mark;
            }
            memcpy(joined + n, name8, (size_t)name_len);
            n += (size_t)name_len;
            DWORD size32 = (DWORD)size.QuadPart, got = 0;
            memcpy(joined + n, &size32, 4);
            n += 4;
            if (ReadFile(file, joined + n, size32, &got, NULL) && got == size32) {
                n += size32;
                marked = TRUE;
                if (embedded && embedded_count && *embedded_count < SEAL_MAX_PICTURES) {
                    wcscpy_s(embedded[(*embedded_count)++], 40, names[i]);
                }
            } else {
                n = start; /* unreadable: leave this one out */
            }
            CloseHandle(file);
        }
        *out_length = n;
    }
    if (text) {
        SecureZeroMemory(text, text_length);
        free(text);
    }
    return joined;
}

/* A locked note's link addresses are as private as its text: they go at the very end of the sealed
 * bytes, written as in the notes file, followed by their size and a mark. */
#define SEAL_LINKS_MARK "NTDLINKS"

/* The title of a locked note follows its links, the same way. */
#define SEAL_TITLE_MARK "NTDTITLE"

static BOOL AppendSealedTail(BYTE **data, size_t *length, const BYTE *tail, size_t tail_length,
                             const char *tail_mark)
{
    if (!tail_length) return TRUE;
    BYTE *bigger = (BYTE *)malloc(*length + tail_length + 12);
    if (!bigger) return FALSE;
    memcpy(bigger, *data, *length);
    memcpy(bigger + *length, tail, tail_length);
    DWORD size32 = (DWORD)tail_length;
    memcpy(bigger + *length + tail_length, &size32, 4);
    memcpy(bigger + *length + tail_length + 4, tail_mark, 8);
    SecureZeroMemory(*data, *length);
    free(*data);
    *data = bigger;
    *length += tail_length + 12;
    return TRUE;
}

static BOOL AppendSealedLinks(BYTE **data, size_t *length, const BYTE *links, size_t links_length)
{
    return AppendSealedTail(data, length, links, links_length, SEAL_LINKS_MARK);
}

static BOOL AppendSealedTitle(BYTE **data, size_t *length, const WCHAR *title)
{
    return AppendSealedTail(data, length, (const BYTE *)title, wcslen(title) * sizeof(WCHAR), SEAL_TITLE_MARK);
}

static size_t SealedTitleSize(const BYTE *plain, size_t length)
{
    DWORD size32 = 0;
    if (length < 12 || memcmp(plain + length - 8, SEAL_TITLE_MARK, 8) != 0) return 0;
    memcpy(&size32, plain + length - 12, 4);
    return size32 <= length - 12 ? (size_t)size32 + 12 : 0;
}

/* `size` is what SealedTitleSize gave for the same bytes. */
static void TakeSealedTitle(WCHAR title[MAX_NOTE_TITLE_CHARS], const BYTE *plain, size_t length, size_t size)
{
    size_t chars = (size - 12) / sizeof(WCHAR);
    if (chars >= MAX_NOTE_TITLE_CHARS) chars = MAX_NOTE_TITLE_CHARS - 1;
    memcpy(title, plain + length - size, chars * sizeof(WCHAR));
    title[chars] = L'\0';
}

/* A title that says something about its note. */
static BOOL TitleTells(const WCHAR *title)
{
    return title[0] && wcscmp(title, L"Untitled note") != 0;
}

/* Whether a link can be written so that the file can be read again. */
static BOOL LinkCanBeSaved(const NoteLink *link)
{
    size_t chars = link->target ? wcslen(link->target) : 0;
    return link->start >= 0 && link->end > link->start && link->end <= MAX_TEXT_CHARS && chars > 0 &&
           chars <= MAX_LINK_TARGET_CHARS;
}

/* A damaged link is dropped: it must never stop all the notes from being saved. */
static void DropBadLinks(Note *note)
{
    for (NoteLink **current = &note->links; *current;) {
        NoteLink *link = *current;
        if (LinkCanBeSaved(link)) {
            current = &link->next;
            continue;
        }
        if (note->hovered_link == link) {
            free(note->hovered_underline);
            note->hovered_link = NULL;
            note->hovered_underline = NULL;
            note->hovered_underline_length = 0;
        }
        *current = link->next;
        link->next = NULL;
        FreeNoteLinks(link);
    }
}

static BOOL AppendNoteLinks(BYTE **data, size_t *length, const NoteLink *links)
{
    size_t size = 0;
    for (const NoteLink *link = links; link; link = link->next) {
        if (!LinkCanBeSaved(link)) continue;
        size += sizeof(FileLinkV4) + (link->target ? wcslen(link->target) : 0) * sizeof(WCHAR);
    }
    if (!size) return TRUE;
    BYTE *raw = (BYTE *)malloc(size), *at = raw;
    if (!raw) return FALSE;
    for (const NoteLink *link = links; link; link = link->next) {
        if (!LinkCanBeSaved(link)) continue;
        size_t chars = link->target ? wcslen(link->target) : 0;
        FileLinkV4 record = { link->start, link->end, (DWORD)chars };
        memcpy(at, &record, sizeof(record));
        at += sizeof(record);
        if (chars) memcpy(at, link->target, chars * sizeof(WCHAR));
        at += chars * sizeof(WCHAR);
    }
    BOOL ok = AppendSealedLinks(data, length, raw, size);
    SecureZeroMemory(raw, size);
    free(raw);
    return ok;
}

/* How many bytes at the end of a decrypted note are its links (none in notes locked before this). */
static size_t SealedLinksSize(const BYTE *plain, size_t length)
{
    DWORD size32 = 0;
    if (length < 12 || memcmp(plain + length - 8, SEAL_LINKS_MARK, 8) != 0) return 0;
    memcpy(&size32, plain + length - 12, 4);
    return size32 <= length - 12 ? (size_t)size32 + 12 : 0;
}

static void TakeSealedLinks(Note *note, const BYTE *links, size_t size)
{
    FreeNoteLinks(note->links);
    note->links = NULL;
    NoteLink **tail = &note->links;
    for (size_t pos = 0; pos + sizeof(FileLinkV4) <= size;) {
        FileLinkV4 record;
        memcpy(&record, links + pos, sizeof(record));
        pos += sizeof(record);
        size_t chars = record.target_length;
        if (!chars || chars > MAX_LINK_TARGET_CHARS || pos + chars * sizeof(WCHAR) > size) break;
        NoteLink *link = (NoteLink *)calloc(1, sizeof(NoteLink));
        WCHAR *target = (WCHAR *)calloc(chars + 1, sizeof(WCHAR));
        if (!link || !target) {
            free(link);
            free(target);
            break;
        }
        memcpy(target, links + pos, chars * sizeof(WCHAR));
        pos += chars * sizeof(WCHAR);
        link->start = record.start;
        link->end = record.end;
        link->target = target;
        *tail = link;
        tail = &link->next;
    }
}

/* ---- attached files of notes deleted for good ----
 * Their names wait here until the notes file without those notes is safely written. */
#define ATTACHMENT_LINK L"noted-attachment:"
#define MAX_ORPHAN_FILES 256
static BOOL AttachmentsFolder(WCHAR *path, size_t capacity);
static WCHAR g_orphan_files[MAX_ORPHAN_FILES][MAX_PATH];
static int g_orphan_count;

static void QueueAttachments(const Note *note)
{
    for (const NoteLink *link = note->links; link && g_orphan_count < MAX_ORPHAN_FILES; link = link->next) {
        if (!link->target || _wcsnicmp(link->target, ATTACHMENT_LINK, wcslen(ATTACHMENT_LINK)) != 0) continue;
        const WCHAR *name = link->target + wcslen(ATTACHMENT_LINK);
        if (!name[0] || wcspbrk(name, L"\\/:*?\"<>|") || wcslen(name) >= MAX_PATH) continue;
        wcscpy_s(g_orphan_files[g_orphan_count++], MAX_PATH, name);
    }
}

static void WaitForAttachmentCopy(void);
static void RemoveOrphanAttachments(void)
{
    WCHAR folder[MAX_PATH];
    if (!g_orphan_count || !AttachmentsFolder(folder, _countof(folder))) return;
    for (int i = 0; i < g_orphan_count; ++i) {
        BOOL used = FALSE;
        for (Note *note = g_notes; note && !used; note = note->next) {
            /* what a shut locked note links to cannot be read: keep the file */
            if (note->sealed) used = TRUE;
            for (NoteLink *link = note->links; link && !used; link = link->next) {
                if (link->target && _wcsnicmp(link->target, ATTACHMENT_LINK, wcslen(ATTACHMENT_LINK)) == 0 &&
                    _wcsicmp(link->target + wcslen(ATTACHMENT_LINK), g_orphan_files[i]) == 0) {
                    used = TRUE;
                }
            }
        }
        if (used) continue;
        WCHAR path[MAX_PATH * 2];
        swprintf_s(path, _countof(path), L"%s\\%s", folder, g_orphan_files[i]);
        DeleteFileW(path);
    }
    g_orphan_count = 0;
}

/* ---- the files of locked notes ----
 * An attached file (and a picture too big to go inside the text) is encrypted into "<note>~<name>.locked"
 * beside the original, and the original is erased once the note holding the key is safely saved. */
#define SEAL_FILES_MARK "NTDFILES"
#define MAX_ERASE 512
static WCHAR g_erase[MAX_ERASE][MAX_PATH * 2];
static int g_erase_count;
static int g_still_readable; /* files of notes being locked that could not be encrypted */

static BOOL SealedFolder(int place, WCHAR *path, size_t capacity)
{
    if (place == 1) return PictureDirPath(path, capacity);
    return AttachmentsFolder(path, capacity);
}

static BOOL BackupAttachments(WCHAR *path, size_t capacity)
{
    if (!GetBackupFolder(path, capacity)) return FALSE;
    wcscat_s(path, capacity, L"\\attachments");
    CreateDirectoryW(path, NULL);
    return TRUE;
}

static void LockedName(WCHAR *path, size_t capacity, const WCHAR *folder, FILETIME made, const WCHAR *name,
                       const WCHAR *end)
{
    swprintf_s(path, capacity, L"%s\\%08lX%08lX~%s%s", folder, (unsigned long)made.dwHighDateTime,
               (unsigned long)made.dwLowDateTime, name, end);
}

static BOOL FileExists(const WCHAR *path)
{
    return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

static void ForNoteFiles(const WCHAR *folder, FILETIME made,
                         void (*with)(const WCHAR *path, const WCHAR *folder, const WCHAR *name, void *data), void *data);

static void QueueErase(const WCHAR *path)
{
    for (int i = 0; i < g_erase_count; ++i) {
        if (_wcsicmp(g_erase[i], path) == 0) return;
    }
    if (g_erase_count < MAX_ERASE && wcslen(path) < MAX_PATH * 2) wcscpy_s(g_erase[g_erase_count++], MAX_PATH * 2, path);
}

static void UnqueueErase(const WCHAR *path)
{
    for (int i = 0; i < g_erase_count; ++i) {
        if (_wcsicmp(g_erase[i], path) != 0) continue;
        wcscpy_s(g_erase[i], MAX_PATH * 2, g_erase[--g_erase_count]);
        return;
    }
}

/* After a safe save. A file another program holds open stays queued, and the user is told. */
static void EraseQueued(void)
{
    int left = 0;
    for (int i = 0; i < g_erase_count; ++i) {
        if (EraseFile(g_erase[i])) continue;
        if (left != i) wcscpy_s(g_erase[left], MAX_PATH * 2, g_erase[i]);
        ++left;
    }
    if (left) {
        ShowStatusMessage(L"Some files of a locked note are open in another program and can still be read. "
                          L"Close them, then lock again.");
    }
    g_erase_count = left;
}

static const WCHAR *LinkedFile(const NoteLink *link)
{
    if (!link->target || _wcsnicmp(link->target, ATTACHMENT_LINK, wcslen(ATTACHMENT_LINK)) != 0) return NULL;
    const WCHAR *name = link->target + wcslen(ATTACHMENT_LINK);
    return name[0] && !wcspbrk(name, L"\\/:*?\"<>|") && wcslen(name) < MAX_PATH - 40 ? name : NULL;
}

static BOOL NoteLinksFile(const Note *note, const WCHAR *name)
{
    for (const NoteLink *link = note->links; link; link = link->next) {
        const WCHAR *linked = LinkedFile(link);
        if (linked && _wcsicmp(linked, name) == 0) return TRUE;
    }
    return FALSE;
}

/* A file that a note without a lock also links to stays readable. */
static BOOL FileIsShared(const Note *but, const WCHAR *name)
{
    for (const Note *note = g_notes; note; note = note->next) {
        if (note != but && !note->locked && NoteLinksFile(note, name)) return TRUE;
    }
    return FALSE;
}

static BOOL SealedFolder(int place, WCHAR *path, size_t capacity);
static void LockedName(WCHAR *path, size_t capacity, const WCHAR *folder, FILETIME made, const WCHAR *name,
                       const WCHAR *end);

/* May the readable file be erased? 0: yes. 1: no, a note without a lock uses it, or a note locked by an
 * earlier build that has no encrypted copy of it. 2: not yet, a note being locked has not made its copy. */
static int FileStillNeeded(const Note *but, const WCHAR *name)
{
    int needed = 0;
    WCHAR folder[MAX_PATH], copy[MAX_PATH * 2];
    for (const Note *note = g_notes; note; note = note->next) {
        if (note == but || !NoteLinksFile(note, name)) continue;
        if (!note->locked) return 1;
        if (!SealedFolder(0, folder, _countof(folder))) return 1;
        LockedName(copy, _countof(copy), folder, note->created, name, L".locked");
        if (GetFileAttributesW(copy) != INVALID_FILE_ATTRIBUTES) continue;
        if (note->sealed) return 1;
        needed = 2;
    }
    return needed;
}

static SealedName *SealedEntry(Note *note, int place, const WCHAR *name, BOOL add)
{
    for (int i = 0; i < note->file_count; ++i) {
        if (note->files[i].place == place && _wcsicmp(note->files[i].name, name) == 0) return &note->files[i];
    }
    if (!add || wcslen(name) >= MAX_PATH) return NULL;
    SealedName *more = (SealedName *)malloc(((size_t)note->file_count + 1) * sizeof(SealedName));
    if (!more) return NULL;
    SealedName *entry = &more[note->file_count];
    memset(entry, 0, sizeof(*entry));
    entry->place = (BYTE)place;
    wcscpy_s(entry->name, _countof(entry->name), name);
    if (!SealedNewKey(entry->key)) {
        free(more);
        return NULL;
    }
    if (note->file_count) {
        memcpy(more, note->files, (size_t)note->file_count * sizeof(SealedName));
        SecureZeroMemory(note->files, (size_t)note->file_count * sizeof(SealedName));
    }
    free(note->files);
    note->files = more;
    return &note->files[note->file_count++];
}

static void ForgetSealedNames(Note *note)
{
    if (note->files) SecureZeroMemory(note->files, (size_t)note->file_count * sizeof(SealedName));
    free(note->files);
    note->files = NULL;
    note->file_count = 0;
}

/* Brings the encrypted copy of one file up to date. With `drop`, its readable copies are to be erased. */
static void SealOne(Note *note, int place, const WCHAR *name, BOOL drop)
{
    WCHAR folder[MAX_PATH], plain[MAX_PATH * 2], locked[MAX_PATH * 2];
    if (!SealedFolder(place, folder, _countof(folder))) return;
    swprintf_s(plain, _countof(plain), L"%s\\%s", folder, name);
    LockedName(locked, _countof(locked), folder, note->created, name, L".locked");
    SealedName *entry = SealedEntry(note, place, name, FALSE);
    BOOL fresh = !entry;
    if (fresh) entry = SealedEntry(note, place, name, FileExists(plain));
    if (!entry) return;
    UnqueueErase(locked); /* in use again, also when the lock was taken off a moment ago */
    WIN32_FILE_ATTRIBUTE_DATA from, to;
    /* a new key opens no copy made before it, however recent that copy is */
    if (GetFileAttributesExW(plain, GetFileExInfoStandard, &from) &&
        (fresh || !GetFileAttributesExW(locked, GetFileExInfoStandard, &to) ||
         CompareFileTime(&from.ftLastWriteTime, &to.ftLastWriteTime) > 0) &&
        !SealFile(plain, locked, entry->key)) {
        if (fresh) {
            EraseFile(locked);
            SecureZeroMemory(entry, sizeof(*entry));
            --note->file_count;
        }
        if (drop) ++g_still_readable;
        return;
    }
    WCHAR kept[MAX_PATH], copy[MAX_PATH * 2], old[MAX_PATH * 2];
    if (place == 0 && FileExists(locked) && BackupAttachments(kept, _countof(kept))) {
        LockedName(copy, _countof(copy), kept, note->created, name, L".locked");
        CopyFileW(locked, copy, FALSE);
        swprintf_s(old, _countof(old), L"%s\\%s", kept, name);
        if (drop && FileExists(copy) && !FileIsShared(note, name)) QueueErase(old);
    }
    if (drop && FileExists(plain) && FileExists(locked)) QueueErase(plain);
}

/* A picture that went inside the text and has since been taken out of the note. */
typedef struct {
    WCHAR (*shown)[40];
    int count;
} Shown;

static void DropUnusedPicture(const WCHAR *path, const WCHAR *folder, const WCHAR *name, void *data)
{
    const Shown *pictures = (const Shown *)data;
    for (int i = 0; i < pictures->count; ++i) {
        if (_wcsicmp(pictures->shown[i], name) == 0) return;
    }
    size_t length = wcslen(path);
    if (length < 7 || _wcsicmp(path + length - 7, L".sealed") != 0) return;
    WCHAR plain[MAX_PATH * 2];
    swprintf_s(plain, _countof(plain), L"%s\\%s", folder, name);
    QueueErase(plain);
    QueueErase(path);
}

/* What the note had and no longer uses must not stay behind, readable or not. */
static void DropUnusedFiles(Note *note, WCHAR (*shown)[40], int shown_count)
{
    for (int i = 0; i < note->file_count; ++i) {
        const SealedName *entry = &note->files[i];
        BOOL used = entry->place == 0 && NoteLinksFile(note, entry->name);
        for (int k = 0; entry->place == 1 && k < shown_count && !used; ++k) used = _wcsicmp(shown[k], entry->name) == 0;
        if (used) continue;
        WCHAR folder[MAX_PATH], path[MAX_PATH * 2];
        if (!SealedFolder(entry->place, folder, _countof(folder))) continue;
        LockedName(path, _countof(path), folder, note->created, entry->name, L".locked");
        QueueErase(path);
        swprintf_s(path, _countof(path), L"%s\\%s", folder, entry->name);
        if (entry->place == 1 || !FileStillNeeded(note, entry->name)) QueueErase(path);
        SecureZeroMemory(&note->files[i], sizeof(note->files[i]));
        note->files[i--] = note->files[--note->file_count];
    }
    Shown pictures = { shown, shown_count };
    WCHAR folder[MAX_PATH];
    if (PictureDirPath(folder, _countof(folder))) ForNoteFiles(folder, note->created, DropUnusedPicture, &pictures);
}

/* Every file the note has. `embedded` are the pictures that went inside its encrypted text. */
static void UpdateSealedFiles(Note *note, WCHAR (*embedded)[40], int embedded_count, BOOL drop)
{
    for (const NoteLink *link = note->links; link; link = link->next) {
        const WCHAR *name = LinkedFile(link);
        if (!name) continue;
        /* a shared one is encrypted too, so this note keeps it whatever becomes of the other */
        BOOL shared = FileIsShared(note, name);
        int needed = FileStillNeeded(note, name);
        SealOne(note, 0, name, drop && !needed);
        if (drop && (shared || needed == 1)) ++g_still_readable;
    }
    static WCHAR shown[SEAL_MAX_PICTURES][40];
    int count = ShapesPictureNames(note->shapes, shown, SEAL_MAX_PICTURES);
    WCHAR folder[MAX_PATH], marker[MAX_PATH * 2];
    if (!PictureDirPath(folder, _countof(folder))) return;
    if (drop) DropUnusedFiles(note, shown, count);
    for (int i = 0; i < count; ++i) {
        BOOL inside = FALSE;
        for (int k = 0; k < embedded_count && !inside; ++k) inside = _wcsicmp(embedded[k], shown[i]) == 0;
        if (!inside) {
            SealOne(note, 1, shown[i], drop);
            continue;
        }
        /* so that a copy left behind by a crash is known for what it is at the next start */
        LockedName(marker, _countof(marker), folder, note->created, shown[i], L".sealed");
        HANDLE file = CreateFileW(marker, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    }
}

static BOOL AppendSealedFiles(BYTE **data, size_t *length, const Note *note)
{
    size_t size = 0;
    for (int i = 0; i < note->file_count; ++i) {
        size += 3 + wcslen(note->files[i].name) * sizeof(WCHAR) + SEALED_KEY_BYTES;
    }
    if (!size) return TRUE;
    BYTE *bigger = (BYTE *)malloc(*length + size + 12), *at;
    if (!bigger) return FALSE;
    memcpy(bigger, *data, *length);
    at = bigger + *length;
    for (int i = 0; i < note->file_count; ++i) {
        WORD chars = (WORD)wcslen(note->files[i].name);
        *at++ = note->files[i].place;
        memcpy(at, &chars, 2);
        at += 2;
        memcpy(at, note->files[i].name, chars * sizeof(WCHAR));
        at += chars * sizeof(WCHAR);
        memcpy(at, note->files[i].key, SEALED_KEY_BYTES);
        at += SEALED_KEY_BYTES;
    }
    DWORD size32 = (DWORD)size;
    memcpy(at, &size32, 4);
    memcpy(at + 4, SEAL_FILES_MARK, 8);
    SecureZeroMemory(*data, *length);
    free(*data);
    *data = bigger;
    *length += size + 12;
    return TRUE;
}

/* Reads the list at the end of `plain` into the note; returns how many bytes it took. */
static size_t TakeSealedFiles(Note *note, const BYTE *plain, size_t length)
{
    DWORD size32 = 0;
    if (length < 12 || memcmp(plain + length - 8, SEAL_FILES_MARK, 8) != 0) return 0;
    memcpy(&size32, plain + length - 12, 4);
    if (size32 > length - 12) return 0;
    const BYTE *at = plain + length - 12 - size32, *end = plain + length - 12;
    ForgetSealedNames(note);
    while (end - at >= 3) {
        BYTE place = *at++;
        WORD chars = 0;
        memcpy(&chars, at, 2);
        at += 2;
        if (!chars || chars >= MAX_PATH || (size_t)(end - at) < chars * sizeof(WCHAR) + SEALED_KEY_BYTES) break;
        WCHAR name[MAX_PATH] = { 0 };
        memcpy(name, at, chars * sizeof(WCHAR));
        at += chars * sizeof(WCHAR);
        SealedName *entry = wcspbrk(name, L"\\/:*?\"<>|") ? NULL : SealedEntry(note, place == 1, name, TRUE);
        if (entry) memcpy(entry->key, at, SEALED_KEY_BYTES);
        at += SEALED_KEY_BYTES;
    }
    return (size_t)size32 + 12;
}

/* The readable files of a note being opened. FALSE when a picture could not be brought back. */
static BOOL RestoreSealedFiles(Note *note)
{
    BOOL pictures = TRUE;
    for (int i = 0; i < note->file_count; ++i) {
        SealedName *entry = &note->files[i];
        WCHAR folder[MAX_PATH], plain[MAX_PATH * 2], locked[MAX_PATH * 2];
        if (!SealedFolder(entry->place, folder, _countof(folder))) continue;
        CreateDirectoryW(folder, NULL);
        swprintf_s(plain, _countof(plain), L"%s\\%s", folder, entry->name);
        LockedName(locked, _countof(locked), folder, note->created, entry->name, L".locked");
        UnqueueErase(plain);
        if (!FileExists(plain) && FileExists(locked) && !UnsealFile(locked, plain, entry->key) && entry->place == 1) {
            pictures = FALSE;
        }
    }
    return pictures;
}

/* The lock was taken off: the readable files stay, the encrypted ones are not needed. */
static void ReleaseSealedFiles(Note *note)
{
    for (int i = 0; i < note->file_count; ++i) {
        WCHAR folder[MAX_PATH], plain[MAX_PATH * 2], locked[MAX_PATH * 2];
        if (!SealedFolder(note->files[i].place, folder, _countof(folder))) continue;
        swprintf_s(plain, _countof(plain), L"%s\\%s", folder, note->files[i].name);
        LockedName(locked, _countof(locked), folder, note->created, note->files[i].name, L".locked");
        if (FileExists(plain)) QueueErase(locked);
    }
    ForgetSealedNames(note);
}

/* Calls `with` for every "<note>~*" file in `folder`. */
static void ForNoteFiles(const WCHAR *folder, FILETIME made,
                         void (*with)(const WCHAR *path, const WCHAR *folder, const WCHAR *name, void *data), void *data)
{
    WCHAR pattern[MAX_PATH * 2], path[MAX_PATH * 2], name[MAX_PATH];
    LockedName(pattern, _countof(pattern), folder, made, L"*", L"");
    WIN32_FIND_DATAW found;
    HANDLE find = FindFirstFileW(pattern, &found);
    if (find == INVALID_HANDLE_VALUE) return;
    do {
        const WCHAR *mark = wcschr(found.cFileName, L'~');
        if (!mark) continue;
        wcscpy_s(name, _countof(name), mark + 1);
        WCHAR *end = wcsrchr(name, L'.');
        if (!end || (_wcsicmp(end, L".locked") != 0 && _wcsicmp(end, L".sealed") != 0)) continue;
        *end = L'\0';
        swprintf_s(path, _countof(path), L"%s\\%s", folder, found.cFileName);
        with(path, folder, name, data);
    } while (FindNextFileW(find, &found));
    FindClose(find);
}

/* A readable file left beside a shut note (Noted was stopped while it was open). */
static void DropLeftOpen(const WCHAR *path, const WCHAR *folder, const WCHAR *name, void *data)
{
    (void)path;
    WCHAR plain[MAX_PATH * 2];
    swprintf_s(plain, _countof(plain), L"%s\\%s", folder, name);
    if (!FileStillNeeded((const Note *)data, name)) EraseFile(plain);
}

static void CleanLeftOpen(void)
{
    for (Note *note = g_notes; note; note = note->next) {
        if (!note->sealed) continue;
        for (int place = 0; place < 2; ++place) {
            WCHAR folder[MAX_PATH];
            if (SealedFolder(place, folder, _countof(folder))) ForNoteFiles(folder, note->created, DropLeftOpen, note);
        }
    }
}

/* Writes the shapes beside shapes.txt without touching it. Returns 1 when a new file is waiting, 0 when
 * there are no shapes at all, -1 when it could not be written. */
static int WriteShapesAside(WCHAR *waiting, size_t capacity)
{
    UpdatePictureDir();
    if (!g_data_path[0]) return -1;
    WCHAR path[MAX_PATH];
    ShapesFilePath(path, _countof(path));
    swprintf_s(waiting, capacity, L"%s.tmp", path);
    BOOL any = FALSE;
    for (Note *note = g_notes; note; note = note->next) {
        if (note->locked && !note->sealed) continue; /* an open locked note keeps its shapes in its encrypted text */
        if (ShapesAny(note->shapes)) any = TRUE;
    }
    if (!any) return 0;
    FILE *file = _wfopen(waiting, L"wb");
    if (!file) return -1;
    for (Note *note = g_notes; note; note = note->next) {
        if (note->locked && !note->sealed) continue;
        char tag[24];
        sprintf_s(tag, sizeof(tag), "%08lX%08lX", (unsigned long)note->created.dwHighDateTime,
                  (unsigned long)note->created.dwLowDateTime);
        ShapesWrite(note->shapes, file, tag);
    }
    if (NotesCloseDurably(file)) return 1;
    DeleteFileW(waiting);
    return -1;
}

static BOOL PutShapesInPlace(int state, const WCHAR *waiting)
{
    WCHAR path[MAX_PATH];
    ShapesFilePath(path, _countof(path));
    if (state == 1) return NotesReplaceFile(waiting, path);
    return DeleteFileW(path) || GetLastError() == ERROR_FILE_NOT_FOUND;
}

/* The files of pictures that went inside a locked note, now that it is safely on disk. */
static void RemoveSealedPictureFiles(void)
{
    WCHAR dir[MAX_PATH];
    if (!g_dropped_count || !PictureDirPath(dir, _countof(dir))) return;
    static WCHAR shown[SEAL_MAX_PICTURES][40];
    for (int i = 0; i < g_dropped_count; ++i) {
        BOOL used = FALSE;
        for (Note *note = g_notes; note && !used; note = note->next) {
            int count = ShapesPictureNames(note->shapes, shown, SEAL_MAX_PICTURES);
            for (int k = 0; k < count; ++k) {
                if (_wcsicmp(shown[k], g_dropped_pictures[i]) == 0) used = TRUE;
            }
        }
        if (used) continue;
        WCHAR path[MAX_PATH * 2];
        swprintf_s(path, _countof(path), L"%s\\%s", dir, g_dropped_pictures[i]);
        EraseFile(path);
    }
    g_dropped_count = 0;
}

/* ---- pictures nobody uses any more ----
 * A floating picture is copied into the "pictures" folder. When the picture is deleted from every note
 * (and from every backup and every earlier version that could bring it back), its file is only
 * taking space: it is removed when Noted starts. Files younger than two days are always kept. */
static BOOL FindBytes(const BYTE *data, size_t length, const char *needle)
{
    size_t n = strlen(needle);
    if (n == 0 || length < n) return FALSE;
    for (size_t i = 0; i + n <= length; ++i) {
        if (data[i] == (BYTE)needle[0] && memcmp(data + i, needle, n) == 0) return TRUE;
    }
    return FALSE;
}

/* FALSE when the file could not be looked through: then nothing may be called unused. */
static BOOL MarkPicturesUsedIn(const WCHAR *path, char names[][48], BOOL *used, int count)
{
    FILE *file = _wfopen(path, L"rb");
    if (!file) return GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES;
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    rewind(file);
    BOOL looked = size == 0;
    if (size > 0 && size < 64L * 1024 * 1024) {
        BYTE *data = (BYTE *)malloc((size_t)size);
        if (data && fread(data, 1, (size_t)size, file) == (size_t)size) {
            for (int i = 0; i < count; ++i) {
                if (!used[i] && FindBytes(data, (size_t)size, names[i])) used[i] = TRUE;
            }
            looked = TRUE;
        }
        free(data);
    }
    fclose(file);
    return looked;
}

static BOOL MarkPicturesInFolder(const WCHAR *folder, const WCHAR *mask, char names[][48], BOOL *used, int count)
{
    WCHAR pattern[MAX_PATH];
    swprintf_s(pattern, _countof(pattern), L"%s\\%s", folder, mask);
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW(pattern, &data);
    if (find == INVALID_HANDLE_VALUE) return TRUE;
    BOOL all = TRUE;
    do {
        WCHAR path[MAX_PATH];
        swprintf_s(path, _countof(path), L"%s\\%s", folder, data.cFileName);
        if (!MarkPicturesUsedIn(path, names, used, count)) all = FALSE;
    } while (FindNextFileW(find, &data));
    FindClose(find);
    return all;
}

static void CleanOrphanPictures(void)
{
    if (!g_data_path[0]) return;
    /* What a locked note uses cannot be read, so with any locked note nothing is thrown away. */
    for (Note *note = g_notes; note; note = note->next) {
        if (note->locked) return;
    }
    WCHAR dir[MAX_PATH];
    wcscpy_s(dir, _countof(dir), g_data_path);
    WCHAR *slash = wcsrchr(dir, L'\\');
    if (slash) slash[1] = L'\0';
    wcscat_s(dir, _countof(dir), L"pictures");
    WCHAR pattern[MAX_PATH];
    swprintf_s(pattern, _countof(pattern), L"%s\\pic*", dir);
    static char names[400][48];
    static WCHAR wide[400][48];
    static BOOL used[400];
    int count = 0;
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    ULONGLONG now_ticks = ((ULONGLONG)now.dwHighDateTime << 32) | now.dwLowDateTime;
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW(pattern, &data);
    if (find == INVALID_HANDLE_VALUE) return;
    do {
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        ULONGLONG written = ((ULONGLONG)data.ftLastWriteTime.dwHighDateTime << 32) | data.ftLastWriteTime.dwLowDateTime;
        if (now_ticks - written < 2ULL * 24 * 3600 * 10000000ULL) continue;
        if (wcslen(data.cFileName) >= 40 || count >= 400) continue;
        if (!WideCharToMultiByte(CP_UTF8, 0, data.cFileName, -1, names[count], 48, NULL, NULL)) continue;
        wcscpy_s(wide[count], 48, data.cFileName);
        used[count] = FALSE;
        ++count;
    } while (FindNextFileW(find, &data));
    FindClose(find);
    if (count == 0) return;
    WCHAR shapes[MAX_PATH];
    ShapesFilePath(shapes, _countof(shapes));
    BOOL all = MarkPicturesUsedIn(shapes, names, used, count);
    WCHAR folder[MAX_PATH];
    if (GetBackupFolder(folder, _countof(folder))) all = MarkPicturesInFolder(folder, L"*.shp", names, used, count) && all;
    if (NotedDataRoot(folder, _countof(folder))) {
        wcscat_s(folder, _countof(folder), L"\\History");
        all = MarkPicturesInFolder(folder, L"*.hist", names, used, count) && all;
    }
    if (NotedDataRoot(folder, _countof(folder))) {
        wcscat_s(folder, _countof(folder), L"\\Damaged");
        all = MarkPicturesInFolder(folder, L"*.shp", names, used, count) && all;
    }
    if (!all) return;
    for (int i = 0; i < count; ++i) {
        if (used[i]) continue;
        WCHAR path[MAX_PATH * 2];
        swprintf_s(path, _countof(path), L"%s\\%s", dir, wide[i]);
        DeleteFileW(path);
    }
}

static BOOL LoadShapesFile(void)
{
    if (!g_data_path[0] && !GetDataPath()) return FALSE;
    UpdatePictureDir();
    WCHAR path[MAX_PATH];
    ShapesFilePath(path, _countof(path));
    FILE *file = _wfopen(path, L"rb");
    if (!file) return GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES; /* none is fine; unreadable is not */
    char line[16384];
    while (fgets(line, sizeof(line), file)) {
        if (line[0] != 'S' || line[1] != '|' || strlen(line) < 20 || line[18] != '|') continue;
        char tag[17];
        memcpy(tag, line + 2, 16);
        tag[16] = '\0';
        char *end = NULL;
        unsigned long high = strtoul((char[]){ tag[0], tag[1], tag[2], tag[3], tag[4], tag[5], tag[6], tag[7], 0 }, &end, 16);
        unsigned long low = strtoul(tag + 8, &end, 16);
        for (Note *note = g_notes; note; note = note->next) {
            if (note->created.dwHighDateTime == high && note->created.dwLowDateTime == low) {
                ShapesParse(&note->shapes, line + 19);
                break;
            }
        }
    }
    BOOL ok = !ferror(file);
    fclose(file);
    return ok;
}

static BOOL SaveAllNotes(HWND owner, BOOL report_error)
{
    if (g_load_failed) return FALSE;
    FlushPaneToNote();
    if (!g_data_path[0] && !GetDataPath()) {
        if (report_error) ShowFileError(owner, L"locate");
        return FALSE;
    }
    DWORD count = 0;
    for (Note *note = g_notes; note; note = note->next) {
        if (++count > MAX_NOTES) {
            if (report_error) {
                MessageBoxW(owner, L"Noted has more notes than its storage limit.",
                            APP_TITLE, MB_OK | MB_ICONERROR);
            }
            return FALSE;
        }
    }

    if (wcslen(g_data_path) + 5 >= MAX_PATH) {
        if (report_error) ShowFileError(owner, L"save");
        return FALSE;
    }
    WCHAR temporary_path[MAX_PATH];
    wcscpy_s(temporary_path, MAX_PATH, g_data_path);
    wcscat_s(temporary_path, MAX_PATH, L".tmp");

    FILE *file = _wfopen(temporary_path, L"wb");
    if (!file) {
        if (report_error) ShowFileError(owner, L"save");
        return FALSE;
    }

    /* Use the oldest format that can hold everything, so older builds can
     * still read files that do not use the newer features. */
    BOOL any_locked = FALSE, any_folder = FALSE;
    for (Note *note = g_notes; note; note = note->next) {
        if (note->locked) any_locked = TRUE;
        if (note->folder[0] || note->trashed_day) any_folder = TRUE;
    }
    DWORD version = any_locked ? 9u : any_folder ? 8u : 5u;
    FileHeader header = { FILE_MAGIC, version, count };
    BOOL ok = WriteExact(file, &header, sizeof(header), 1);
    for (Note *note = g_notes; ok && note; note = note->next) {
        DropBadLinks(note);
        DWORD link_count = CountNoteLinks(note);
        if (link_count > MAX_NOTE_LINKS) {
            ok = FALSE;
            break;
        }
        RECT rect = { 0, 0, 0, 0 };
        if (note->window) {
            if (IsIconic(note->window) || IsZoomed(note->window)) rect = note->normal_rect;
            else GetWindowRect(note->window, &rect);
        }
        if (note->window && !note->menu_visible && !note->rolled) {
            rect.top -= GetSystemMetrics(SM_CYMENU);
        }
        int width = rect.right - rect.left;
        int height = note->rolled ? note->expanded_height : rect.bottom - rect.top;

        FileNoteV4 record = { 0 };
        record.note.note.x = rect.left;
        record.note.note.y = rect.top;
        /* kept within what loading accepts: a size outside it would make the whole file unreadable */
        record.note.note.width = max(120, min(10000, width > 0 ? width : note->width));
        record.note.note.height = max(80, min(10000, height > 0 ? height : 220));
        record.note.note.color = (DWORD)note->color;
        record.note.note.flags = (note->topmost ? NOTE_TOPMOST : 0) |
                                 (note->rolled ? NOTE_ROLLED : 0) |
                                 (note->hidden ? NOTE_HIDDEN : 0);
        record.note.created = note->created;
        record.note.modified = note->modified;
        BOOL links_inside = note->locked && !note->sealed; /* the title goes inside too */
        record.link_count = links_inside ? 0 : link_count;
        if (!links_inside) wcscpy_s(record.note.title, _countof(record.note.title), note->title);
        MemoryStream content = { 0 };
        BOOL content_ok;
        if (note->sealed) {
            /* Still shut: write the encrypted bytes exactly as loaded. */
            content.data = (BYTE *)malloc(note->sealed_length);
            content_ok = content.data != NULL;
            if (content_ok) {
                memcpy(content.data, note->sealed, note->sealed_length);
                content.length = note->sealed_length;
            }
        } else {
            NoteLink *hovered_link = note->hovered_link;
            if (hovered_link) ClearLinkHover(note);
            content_ok = note->editor && GetEditorRtf(note->editor, &content);
            if (hovered_link) SetLinkHover(note, hovered_link);
            if (content_ok && note->locked) {
                /* Open locked note: encrypt before it touches the disk (its shapes go inside). */
                BYTE *sealed = NULL;
                size_t sealed_length = 0;
                size_t joined_length = 0;
                static WCHAR embedded[SEAL_MAX_PICTURES][40];
                int embedded_count = 0;
                BYTE *joined = RtfWithShapes(content.data, content.length, note->shapes, &joined_length,
                                             embedded, &embedded_count);
                if (joined) {
                    UpdateSealedFiles(note, embedded, embedded_count, FALSE);
                    SecureZeroMemory(content.data, content.length);
                    free(content.data);
                    content.data = joined;
                    content.length = joined_length;
                }
                content_ok = joined && AppendSealedFiles(&content.data, &content.length, note) &&
                             AppendNoteLinks(&content.data, &content.length, note->links) &&
                             AppendSealedTitle(&content.data, &content.length, note->title) &&
                             NoteLockSeal(content.data, content.length, &sealed, &sealed_length);
                SecureZeroMemory(content.data, content.length);
                free(content.data);
                content.data = sealed;
                content.length = sealed_length;
            }
        }
        content_ok = content_ok && content.length <= MAX_RTF_BYTES;
        if (content_ok) {
            if (note->locked) HistoryDeleteLocked(note); /* no readable copy of a locked note */
            else if (!note->sealed) HistoryMaybeSnapshot(note, content.data, content.length);
        }
        if (!content_ok) {
            free(content.data);
            ok = FALSE;
            if (report_error) {
                WCHAR which[MAX_NOTE_TITLE_CHARS + 160];
                swprintf_s(which, _countof(which),
                           note->locked
                               ? L"Nothing could be saved because of the note \"%s\". Free some disk space "
                                 L"and try again."
                               : L"Nothing could be saved because of the note \"%s\". If it holds large "
                                 L"pictures, remove one.",
                           note->title);
                MessageBoxW(owner, which, APP_TITLE, MB_OK | MB_ICONERROR);
                report_error = FALSE;
            }
            break;
        }
        record.note.note.content_length = (DWORD)content.length;
        FileNoteExtV5 extension = { 0 };
        extension.opacity = (DWORD)(note->opacity > 0 ? note->opacity : 100);
        extension.alarm = note->alarm;
        extension.alarm_repeat = (DWORD)note->alarm_repeat;
        extension.flags = note->locked ? NOTE_EXT_LOCKED : 0;
        wcscpy_s(extension.tags, _countof(extension.tags), note->tags);
        ok = WriteExact(file, &record, sizeof(record), 1) &&
             WriteExact(file, &extension, sizeof(extension), 1);
        if (ok && version >= 7) {
            FileNoteExtV7 folder = { 0 };
            wcscpy_s(folder.folder, _countof(folder.folder), note->folder);
            ok = WriteExact(file, &folder, sizeof(folder), 1);
        }
        if (ok && version >= 8) {
            FileNoteExtV8 page = { 0 };
            page.page_order = note->page_order;
            /* the pin data rides in the upper bits of the level field */
            page.page_level = (LONG)(((DWORD)(note->page_level & 15)) |
                                     ((DWORD)(note->pins & 7) << 4) |
                                     ((DWORD)(note->pin_slot & 1023) << 7) |
                                     ((DWORD)(note->pin_seq & 32767) << 17));
            page.reserved[0] = note->trashed_day;
            /* both orders share one field: All notes in the top half */
            page.reserved[1] = ((DWORD)(note->all_order & 0xFFFF) << 16) |
                               (DWORD)(note->branch_order & 0xFFFF);
            ok = WriteExact(file, &page, sizeof(page), 1);
        }
        if (ok) {
            ok = WriteExact(file, content.data, 1, content.length);
        }
        free(content.data);
        for (NoteLink *link = links_inside ? NULL : note->links; ok && link; link = link->next) {
            size_t target_length = link->target ? wcslen(link->target) : 0;
            if (link->start < 0 || link->end <= link->start ||
                target_length == 0 || target_length > MAX_LINK_TARGET_CHARS) {
                ok = FALSE;
                break;
            }
            FileLinkV4 link_record = {
                link->start, link->end, (DWORD)target_length
            };
            ok = WriteExact(file, &link_record, sizeof(link_record), 1) &&
                 WriteExact(file, link->target, sizeof(WCHAR), target_length);
        }
    }

    if (!NotesCloseDurably(file)) {
        ok = FALSE;
    }
    /* The new file replaces the old one only if it reads back correctly. */
    if (ok && NotesFileCheck(temporary_path, NULL, NULL) != NOTES_OK) ok = FALSE;
    WCHAR shapes_waiting[MAX_PATH + 8];
    int shapes_state = ok ? WriteShapesAside(shapes_waiting, _countof(shapes_waiting)) : -1;
    if (shapes_state < 0) ok = FALSE;
    if (ok) MaybeDailyBackup();
    if (ok && !NotesReplaceFile(temporary_path, g_data_path)) {
        ok = FALSE;
    }
    if (ok && !PutShapesInPlace(shapes_state, shapes_waiting)) {
        if (report_error) ShowFileError(owner, L"save the drawings beside");
        return FALSE;
    }
    if (ok) {
        RemoveSealedPictureFiles();
        RemoveOrphanAttachments();
        if (g_erase_count) {
            WaitForAttachmentCopy();
            EraseQueued();
        }
        g_dirty = FALSE;
        return TRUE;
    }
    EraseFile(temporary_path); /* it may hold what was being unlocked */
    if (shapes_state == 1) EraseFile(shapes_waiting);
    if (report_error) ShowFileError(owner, L"save");
    return FALSE;
}

static BOOL ReadExact(FILE *file, void *data, size_t size, size_t count)
{
    return fread(data, size, count, file) == count;
}

/* The creation time is how drawings, history and backups tell one note from another, so no two
 * notes may share it (a page brought in twice from OneNote carries the same time both times). */
#define RENUMBER_REACH 16 /* more notes than ever share one time */
static void MakeCreatedUnique(Note *note)
{
    for (Note *other = g_notes; other;) {
        if (other != note && CompareFileTime(&other->created, &note->created) == 0) {
            if (++note->created.dwLowDateTime == 0) ++note->created.dwHighDateTime;
            other = g_notes; /* the new time may be taken too */
        } else {
            other = other->next;
        }
    }
}

static BOOL LoadNotes(HWND owner)
{
    if (!GetDataPath()) {
        ShowFileError(owner, L"locate");
        return FALSE;
    }

    FILE *file = _wfopen(g_data_path, L"rb");
    if (!file) {
        if (errno == ENOENT) return TRUE;
        ShowFileError(owner, L"open");
        return FALSE;
    }

    FileHeader header;
    BOOL ok = ReadExact(file, &header, sizeof(header), 1) &&
              header.magic == FILE_MAGIC &&
              header.version >= 1 && header.version <= FILE_VERSION &&
              header.count <= MAX_NOTES;
    g_loading = TRUE;
    for (DWORD i = 0; ok && i < header.count; ++i) {
        FileNote record;
        FileNoteV3 record_v3 = { 0 };
        DWORD link_count = 0;
        FileNoteExtV5 extension = { 0 };
        FileNoteExtV7 folder_record = { 0 };
        FileNoteExtV8 page_record = { 0 };
        extension.opacity = 100;
        if (header.version >= 4) {
            FileNoteV4 record_v4 = { 0 };
            ok = ReadExact(file, &record_v4, sizeof(record_v4), 1);
            record_v3 = record_v4.note;
            record = record_v3.note;
            link_count = record_v4.link_count;
            if (ok && link_count > MAX_NOTE_LINKS) ok = FALSE;
            if (ok && header.version >= 5) {
                ok = ReadExact(file, &extension, sizeof(extension), 1) &&
                     wmemchr(extension.tags, L'\0',
                             _countof(extension.tags)) != NULL;
            }
            if (ok && header.version >= 7) {
                ok = ReadExact(file, &folder_record, sizeof(folder_record), 1) &&
                     wmemchr(folder_record.folder, L'\0',
                             _countof(folder_record.folder)) != NULL;
            }
            if (ok && header.version >= 8) {
                ok = ReadExact(file, &page_record, sizeof(page_record), 1);
            }
        } else if (header.version >= 3) {
            ok = ReadExact(file, &record_v3, sizeof(record_v3), 1);
            record = record_v3.note;
        } else {
            ok = ReadExact(file, &record, sizeof(record), 1);
        }
        if (ok && header.version >= 3 &&
            !wmemchr(record_v3.title, L'\0', _countof(record_v3.title))) {
            ok = FALSE;
        }
        ok = ok &&
             (header.version == 1
                  ? record.content_length <= MAX_TEXT_CHARS
                  : record.content_length > 0 &&
                        record.content_length <= MAX_RTF_BYTES) &&
             record.width >= 120 && record.width <= 10000 &&
             record.height >= 80 && record.height <= 10000;
        if (!ok) break;

        WCHAR *text = NULL;
        BYTE *rtf = NULL;
        if (header.version == 1) {
            text = (WCHAR *)calloc((size_t)record.content_length + 1,
                                   sizeof(WCHAR));
        } else {
            rtf = (BYTE *)malloc(record.content_length);
        }
        Note *note = (Note *)calloc(1, sizeof(*note));
        if ((!text && !rtf) || !note) {
            free(text);
            free(rtf);
            free(note);
            ok = FALSE;
            break;
        }
        if (header.version == 1) {
            ok = ReadExact(file, text, sizeof(WCHAR), record.content_length);
        } else {
            ok = ReadExact(file, rtf, 1, record.content_length);
        }
        for (DWORD link_index = 0; ok && link_index < link_count;
             ++link_index) {
            FileLinkV4 link_record;
            ok = ReadExact(file, &link_record, sizeof(link_record), 1) &&
                 link_record.start >= 0 &&
                 link_record.end > link_record.start &&
                 link_record.end <= MAX_TEXT_CHARS &&
                 link_record.target_length > 0 &&
                 link_record.target_length <= MAX_LINK_TARGET_CHARS;
            if (!ok) break;
            WCHAR *target = (WCHAR *)calloc(
                (size_t)link_record.target_length + 1, sizeof(WCHAR));
            NoteLink *link = (NoteLink *)calloc(1, sizeof(*link));
            if (!target || !link ||
                !ReadExact(file, target, sizeof(WCHAR),
                           link_record.target_length) ||
                wmemchr(target, L'\0', link_record.target_length)) {
                free(target);
                free(link);
                ok = FALSE;
                break;
            }
            link->start = link_record.start;
            link->end = link_record.end;
            link->target = target;
            link->next = note->links;
            note->links = link;
        }
        if (!ok) {
            free(text);
            free(rtf);
            FreeNoteLinks(note->links);
            free(note);
            break;
        }

        note->color = (COLORREF)record.color;
        note->opacity = (extension.opacity >= 20 && extension.opacity <= 100)
                            ? (int)extension.opacity : 100;
        note->alarm = extension.alarm;
        note->alarm_repeat = (int)extension.alarm_repeat;
        if (ALARM_KIND(note->alarm_repeat) > ALARM_REPEAT_DAYS) note->alarm_repeat = 0;
        wcscpy_s(note->tags, _countof(note->tags), extension.tags);
        wcscpy_s(note->folder, _countof(note->folder), folder_record.folder);
        note->page_order = page_record.page_order;
        {
            DWORD packed = (DWORD)page_record.page_level;
            int level = (int)(packed & 15);
            note->page_level = level <= 2 ? level : 0;
            note->pins = (int)((packed >> 4) & 7);
            note->pin_slot = (int)((packed >> 7) & 1023);
            note->pin_seq = (int)((packed >> 17) & 32767);
        }
        if (header.version >= 3) {
            wcscpy_s(note->title, _countof(note->title), record_v3.title);
            note->created = record_v3.created;
            note->modified = record_v3.modified;
        } else {
            wcscpy_s(note->title, _countof(note->title), L"Untitled note");
        }
        note->topmost = (record.flags & NOTE_TOPMOST) != 0;
        note->rolled = (record.flags & NOTE_ROLLED) != 0;
        note->hidden = (record.flags & NOTE_HIDDEN) != 0;
        note->history_time = note->modified;
        if (header.version >= 8) {
            note->branch_order = (int)(page_record.reserved[1] & 0xFFFF);
            note->all_order = (int)(page_record.reserved[1] >> 16);
        }
        if (header.version >= 8 && page_record.reserved[0] > 0 &&
            page_record.reserved[0] < 10000000u) {
            note->trashed_day = page_record.reserved[0];
            note->hidden = TRUE;
        }
        if (header.version >= 6 && (extension.flags & NOTE_EXT_LOCKED)) {
            note->locked = TRUE;
            if (rtf && NoteLockIsSealed(rtf, record.content_length)) {
                note->sealed = rtf;
                note->sealed_length = record.content_length;
                rtf = NULL;
                note->hidden = TRUE;
            }
        }
        note->x = record.x;
        note->y = record.y;
        note->width = record.width;
        note->expanded_height = record.height;
        note->initial_text = text;
        note->initial_rtf = rtf;
        note->initial_rtf_length = rtf ? record.content_length : 0;
        if (!CreateNoteWindow(note)) {
            free(note->initial_text);
            free(note->initial_rtf);
            free(note->sealed);
            free(note->link_text_snapshot);
            FreeNoteLinks(note->links);
            if (note->files) SecureZeroMemory(note->files, (size_t)note->file_count * sizeof(*note->files));
            free(note->files);
            free(note);
            ok = FALSE;
            break;
        }
    }
    g_loading = FALSE;
    fclose(file);
    RefreshNoteList();
    if (!ok) {
        MessageBoxW(owner,
                    L"The saved notes file is invalid or could not be read. "
                    L"Noted has left the file in place for recovery.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return FALSE;
    }
    g_dirty = FALSE;
    /* notes in the Trash give way first, so drawings stay with the page that is in use */
    for (int trashed = 1; trashed >= 0; --trashed) {
        for (Note *note = g_notes; note; note = note->next) {
            if (!note->locked && (note->trashed_day != 0) == (trashed != 0)) MakeCreatedUnique(note);
        }
    }
    return TRUE;
}

static void ScheduleSave(void)
{
    if (g_loading || g_shutting_down) return;
    g_dirty = TRUE;
    if (g_manager) {
        SetTimer(g_manager, ID_SAVE_TIMER, 800, NULL);
    }
}

static void MarkNoteModified(Note *note)
{
    if (note && !g_loading && !g_shutting_down) {
        GetSystemTimeAsFileTime(&note->modified);
    }
}

static void FormatNoteDate(FILETIME timestamp, WCHAR *text, size_t capacity)
{
    if (timestamp.dwLowDateTime == 0 && timestamp.dwHighDateTime == 0) {
        wcscpy_s(text, capacity, L"Unknown");
        return;
    }

    FILETIME local_timestamp;
    SYSTEMTIME time;
    if (!FileTimeToLocalFileTime(&timestamp, &local_timestamp) ||
        !FileTimeToSystemTime(&local_timestamp, &time)) {
        wcscpy_s(text, capacity, L"Unknown");
        return;
    }
    swprintf_s(text, capacity, L"%04u-%02u-%02u",
               time.wYear, time.wMonth, time.wDay);
}

static BOOL ContainsIgnoreCase(const WCHAR *text, const WCHAR *query)
{
    if (!query[0]) return TRUE;
    for (const WCHAR *start = text; *start; ++start) {
        const WCHAR *left = start;
        const WCHAR *right = query;
        while (*left && *right && towlower(*left) == towlower(*right)) {
            ++left;
            ++right;
        }
        if (!*right) return TRUE;
    }
    return FALSE;
}

static Note *GetSelectedNote(void)
{
    if (!g_note_list) return NULL;
    int index = ListView_GetNextItem(g_note_list, -1, LVNI_SELECTED);
    if (index < 0) return NULL;

    LVITEMW item = { 0 };
    item.mask = LVIF_PARAM;
    item.iItem = index;
    return ListView_GetItem(g_note_list, &item) ? (Note *)item.lParam : NULL;
}

/* ---- Notebook view: sections, note list and an editor pane ----------------
 * The manager can show a OneNote-style layout: sections on the left (built
 * from note tags), the note list in the middle and the selected note's editor
 * on the right. The pane edits the same note as its sticky window: text is
 * copied between the two editors a moment after each change, so the note can
 * be read and edited in either place.
 */
enum {
    SECTION_ALL = 0,
    SECTION_RECENT,
    SECTION_PINNED,
    SECTION_REMINDERS,
    SECTION_UNTAGGED,
    SECTION_UNFILED,   /* notes not in any branch */
    SECTION_BRANCHES,  /* the "Branches" heading: all notes */
    SECTION_TAGS,      /* the "Tags" heading: all notes */
    SECTION_TRASH,     /* deleted notes, kept for 30 days */
    SECTION_TAG = 100, /* one tag (and its sub-tags) */
    SECTION_FOLDER     /* one branch (and the branches inside it) */
};

#define SECTION_TAG_CHARS MAX_FOLDER_CHARS

static HFONT g_font_ui;
static HFONT g_font_title;
static Note *g_command_note;
static HWND g_section_list;
static HWND g_pane_title;
static HWND g_pane_editor;
static HWND g_pane_popout;
static HWND g_pane_pin;
static HWND g_pane_code;
static HWND g_pane_copy;
static HWND g_pane_tags;
static HWND g_pane_reminder; /* "Reminder: Tomorrow 09:00" beside the buttons */
static HWND g_pane_tagbox;   /* the open note's tags, editable under its title */
static HWND g_pane_branch;   /* the open note's branch (dropdown) */
static HWND g_add_page;      /* "Add page" above the page list */
static HWND g_trash_button;  /* the Trash: fixed at the bottom of the left column */
static BOOL g_trash_drop_hot; /* notes are being dragged over it */
#define ID_TRASH_BUTTON 1872
#define ID_PANE_TAGBOX 1829
#define ID_PANE_BRANCH 1830
#define ID_ADD_PAGE 1831
static WCHAR g_status_message[200];
static DWORD g_status_since;
#define ID_STATUS_TIMER 8
#define ID_PANE_REMINDER 1828
static WCHAR g_spell_language[SPELL_LANGUAGE_CHARS];
static BOOL g_live_spell = TRUE;
static const WCHAR *SpellLanguage(void);
static void MarkPaneEdited(void);
/* Set while an Insert command was given on the notebook page: it then goes into the page itself, so that
 * Ctrl+Z can take it back. */
static BOOL g_insert_in_pane;
static void RibbonFormatCommand(UINT command);
static BOOL g_notebook_view = TRUE;
/* The two columns left of the note can be folded away (View > Sections / Pages / Note only). */
static BOOL g_show_sections = TRUE;
static BOOL g_show_pages = TRUE;
/* The branch picked in the tree: a section or tag path, optionally narrowed
 * to one title group and one note. */
static int g_section_kind = SECTION_ALL;
static WCHAR g_section_tag[SECTION_TAG_CHARS];
static WCHAR g_section_title[MAX_NOTE_TITLE_CHARS];
static BOOL g_section_has_title;
static Note *g_section_note;
static Note *g_pane_note;
static BOOL g_pane_dirty;
/* The note's own window (the popped-out note) was changed after the pane last copied the note. The pane's
 * copy is then out of date and must never be written back over it (an emoji put into a popped-out note
 * used to vanish a moment later, when the pane copied its older text back). */
static BOOL g_note_ahead;
static BOOL g_pane_syncing;
static BOOL g_list_refreshing;

static BOOL NoteHasTag(const Note *note, const WCHAR *tag)
{
    const WCHAR *p = note->tags;
    size_t wanted = wcslen(tag);
    while (*p) {
        while (*p == L',' || *p == L';' || iswspace(*p)) ++p;
        const WCHAR *start = p;
        while (*p && *p != L',' && *p != L';') ++p;
        const WCHAR *end = p;
        while (end > start && iswspace(end[-1])) --end;
        size_t length = (size_t)(end - start);
        if (length > 0 && length == wanted &&
            _wcsnicmp(start, tag, length) == 0) {
            return TRUE;
        }
    }
    return FALSE;
}

static BOOL NoteIsPinned(const Note *note)
{
    return note->pins != 0 || NoteHasTag(note, L"pinned");
}

/* Days since 1601, for "how long has it been in the Trash". */
static DWORD TodayDays(void)
{
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    ULONGLONG ticks = ((ULONGLONG)now.dwHighDateTime << 32) | now.dwLowDateTime;
    return (DWORD)(ticks / (86400ULL * 10000000ULL));
}

static BOOL NoteIsRecent(const Note *note)
{
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    ULONGLONG current = ((ULONGLONG)now.dwHighDateTime << 32) | now.dwLowDateTime;
    ULONGLONG changed = ((ULONGLONG)note->modified.dwHighDateTime << 32) |
                        note->modified.dwLowDateTime;
    return changed + 7ULL * 86400ULL * 10000000ULL >= current;
}

/* ---- Branches (folders) and tags (labels) ----------------------------------
 * The left panel has two separate trees under one roof:
 *
 *   Branches   folders the user creates, nested as deep as wanted
 *              ("Animal/Mammal"); each note sits in at most one branch and
 *              is listed inside it. Branches exist even when empty; the list
 *              of them is kept in branches.txt next to the notes.
 *   Tags       labels typed on notes ("urgent", "vendor"); a note can carry
 *              several. Clicking a tag lists the notes that carry it.
 */
#define TREE_SECTION 0
#define TREE_HEADER 1
#define TREE_FOLDER 2
#define TREE_NOTE 3
#define TREE_TAG 4
#define MAX_TAG_PATHS 256
#define MAX_FOLDERS 512
#define MAX_TREE_STATE 2048

typedef struct {
    int kind;
    int section;  /* SECTION_FOLDER, SECTION_TAG, SECTION_UNFILED or special */
    int level;
    int count;    /* notes in the branch, shown on the right (0 = none) */
    int fkind;    /* FK_BRANCH, FK_GROUP, FK_TAGS or FK_TRASH for entries the user can move */
    Note *note;
    DWORD key;    /* identity, used to keep a branch open across refreshes */
    HTREEITEM item;
    WCHAR path[MAX_FOLDER_CHARS]; /* folder or tag path */
    WCHAR label[MAX_NOTE_TITLE_CHARS];
} TreeNode;

typedef struct {
    TreeNode *nodes;
    int count;
    int capacity;
} TreeList;

static TreeList g_tree;
static BOOL g_tree_building;
static DWORD g_tree_opened[MAX_TREE_STATE];
static int g_tree_opened_count;
static DWORD g_tree_closed[MAX_TREE_STATE];
static int g_tree_closed_count;
static WCHAR g_folders[MAX_FOLDERS][MAX_FOLDER_CHARS];
static COLORREF g_folder_colors[MAX_FOLDERS]; /* CLR_INVALID = automatic */
/* What each entry is. A Branch holds Groups (and notes); a Group holds notes
 * only and may stand on its own. TAGS and the Trash are fixed entries that can
 * be moved up and down among the top-level ones but never deleted or put inside
 * a branch. Entries are kept in the user's order, which is the tree's order. */
#define FK_GROUP 0
#define FK_BRANCH 1
#define FK_TAGS 2
#define FK_TRASH 3
#define FOLDER_TAGS_NAME L"\x01TAGS"
#define FOLDER_TRASH_NAME L"\x01TRASH"
#define GENERAL_GROUP L"General"
static int g_folder_kind[MAX_FOLDERS];
static BOOL g_folders_ready; /* loaded: new entries now go above a bottom Trash */
typedef struct {
    WCHAR path[MAX_FOLDER_CHARS];
    COLORREF color;
    int kind;
} FolderEntryCopy;
static int g_folder_count;
static BOOL g_folders_loaded;
static BOOL g_folders_changed; /* the branch dropdown needs refilling */

/* "Animal / Mammal /" -> "Animal/Mammal". Returns FALSE when empty. */
static BOOL TidyPath(const WCHAR *text, WCHAR *out, size_t capacity)
{
    size_t length = 0;
    BOOL slash = FALSE;
    for (const WCHAR *c = text; *c; ++c) {
        if (*c == L'/' || *c == L'\\') {
            while (length > 0 && iswspace(out[length - 1])) --length;
            if (length > 0) slash = TRUE;
            while (c[1] && iswspace(c[1])) ++c;
            continue;
        }
        if (*c == L',' || *c == L';' || *c == L'\r' || *c == L'\n') continue;
        if (length == 0 && iswspace(*c)) continue;
        if (length + 2 >= capacity) break;
        if (slash) {
            out[length++] = L'/';
            slash = FALSE;
        }
        out[length++] = *c;
    }
    while (length > 0 && iswspace(out[length - 1])) --length;
    out[length] = L'\0';
    return length > 0;
}

/* A note's tags, tidied; "pinned" is left out (it has its own section). */
static int NoteTagPaths(const Note *note, WCHAR (*paths)[SECTION_TAG_CHARS],
                        int capacity)
{
    int count = 0;
    const WCHAR *p = note->tags;
    while (*p && count < capacity) {
        while (*p == L',' || *p == L';' || iswspace(*p)) ++p;
        const WCHAR *start = p;
        while (*p && *p != L',' && *p != L';') ++p;
        WCHAR raw[SECTION_TAG_CHARS * 2];
        size_t length = (size_t)(p - start);
        if (length >= _countof(raw)) length = _countof(raw) - 1;
        wmemcpy(raw, start, length);
        raw[length] = L'\0';
        if (!TidyPath(raw, paths[count], SECTION_TAG_CHARS) ||
            _wcsicmp(paths[count], L"pinned") == 0) {
            continue;
        }
        BOOL duplicate = FALSE;
        for (int i = 0; i < count; ++i) {
            if (_wcsicmp(paths[i], paths[count]) == 0) duplicate = TRUE;
        }
        if (!duplicate) ++count;
    }
    return count;
}

static BOOL PathInBranch(const WCHAR *path, const WCHAR *branch)
{
    size_t length = wcslen(branch);
    return length > 0 && _wcsnicmp(path, branch, length) == 0 &&
           (path[length] == L'\0' || path[length] == L'/');
}

/* Tagged with the tag or one of its sub-tags. */
static BOOL NoteInTagBranch(const Note *note, const WCHAR *branch)
{
    WCHAR paths[16][SECTION_TAG_CHARS];
    int count = NoteTagPaths(note, paths, 16);
    for (int i = 0; i < count; ++i) {
        if (PathInBranch(paths[i], branch)) return TRUE;
    }
    return FALSE;
}

/* ---- The list of branches ---------------------------------------------------- */
static BOOL GetFoldersPath(WCHAR *path, size_t capacity)
{
    if (!g_data_path[0] && !GetDataPath()) return FALSE;
    wcscpy_s(path, capacity, g_data_path);
    WCHAR *slash = wcsrchr(path, L'\\');
    if (!slash) return FALSE;
    *slash = L'\0';
    wcscat_s(path, capacity, L"\\branches.txt");
    return TRUE;
}

static int FindFolder(const WCHAR *path)
{
    for (int i = 0; i < g_folder_count; ++i) {
        if (_wcsicmp(g_folders[i], path) == 0) return i;
    }
    return -1;
}

static int CompareFolderPaths(const WCHAR *a, const WCHAR *b)
{
    for (;; ++a, ++b) {
        WCHAR x = *a == L'/' ? 1 : (WCHAR)towlower(*a);
        WCHAR y = *b == L'/' ? 1 : (WCHAR)towlower(*b);
        if (x != y || !x) return (int)x - (int)y;
    }
}

static BOOL IsSpecialFolder(const WCHAR *path)
{
    return path[0] == L'\x01';
}

/* Two levels at most: "Branch/Group". Anything deeper is folded into its group. */
static void FlattenFolderPath(WCHAR *path)
{
    WCHAR *first = wcschr(path, L'/');
    if (!first) return;
    WCHAR *second = wcschr(first + 1, L'/');
    if (second) *second = L'\0';
}

static int NextPageOrder(const WCHAR *folder);

/* Add one entry exactly as given (no ancestors), at the end. Returns its index. */
static int AddFolderExact(const WCHAR *path, int kind)
{
    int index = FindFolder(path);
    if (index >= 0) return index;
    if (g_folder_count >= MAX_FOLDERS) return -1;
    index = g_folder_count++;
    if (g_folders_ready && kind != FK_TRASH && index > 0 &&
        g_folder_kind[index - 1] == FK_TRASH) {
        /* New entries go above a Trash that sits at the bottom. */
        wcscpy_s(g_folders[index], MAX_FOLDER_CHARS, g_folders[index - 1]);
        g_folder_colors[index] = g_folder_colors[index - 1];
        g_folder_kind[index] = g_folder_kind[index - 1];
        --index;
    }
    wcscpy_s(g_folders[index], MAX_FOLDER_CHARS, path);
    g_folder_colors[index] = CLR_INVALID;
    g_folder_kind[index] = kind;
    g_folders_changed = TRUE;
    return index;
}

/* Add a group (or the group at the end of a "Branch/Group" path) and make sure
 * its branch exists above it. */
static void AddFolder(const WCHAR *path)
{
    WCHAR tidy[MAX_FOLDER_CHARS];
    if (IsSpecialFolder(path)) return;
    if (!TidyPath(path, tidy, _countof(tidy))) return;
    FlattenFolderPath(tidy);
    WCHAR *slash = wcsrchr(tidy, L'/');
    if (slash) {
        WCHAR branch[MAX_FOLDER_CHARS];
        wcscpy_s(branch, _countof(branch), tidy);
        branch[slash - tidy] = L'\0';
        int parent = AddFolderExact(branch, FK_BRANCH);
        if (parent >= 0) g_folder_kind[parent] = FK_BRANCH; /* a group in it makes it one */
    }
    AddFolderExact(tidy, FK_GROUP);
}

static void EnsureSpecialFolders(void)
{
    AddFolderExact(FOLDER_TAGS_NAME, FK_TAGS);
    AddFolderExact(FOLDER_TRASH_NAME, FK_TRASH);
}

static const WCHAR *FolderKindLetter(int kind)
{
    return kind == FK_BRANCH ? L"B" : kind == FK_TAGS ? L"T" : kind == FK_TRASH ? L"X" : L"G";
}

static void SaveFolders(void)
{
    WCHAR path[MAX_PATH];
    if (!GetFoldersPath(path, _countof(path))) return;
    FILE *file = _wfopen(path, L"w, ccs=UTF-8");
    if (!file) return;
    /* name <TAB> colour (RRGGBB or -) <TAB> kind (G group, B branch, T tags, X trash) */
    for (int i = 0; i < g_folder_count; ++i) {
        const WCHAR *name = g_folders[i];
        WCHAR shown[MAX_FOLDER_CHARS];
        if (IsSpecialFolder(name)) {
            swprintf_s(shown, _countof(shown), L"*%s", name + 1);
            name = shown;
        }
        if (g_folder_colors[i] == CLR_INVALID) {
            fwprintf(file, L"%s\t-\t%s\n", name, FolderKindLetter(g_folder_kind[i]));
        } else {
            fwprintf(file, L"%s\t%02X%02X%02X\t%s\n", name,
                     GetRValue(g_folder_colors[i]), GetGValue(g_folder_colors[i]),
                     GetBValue(g_folder_colors[i]), FolderKindLetter(g_folder_kind[i]));
        }
    }
    fclose(file);
}

/* A group's ball or a branch's text colour: its own, else its branch's, else
 * one picked from a friendly set by its name, so each has a colour from the
 * start. */
static COLORREF FolderColor(const WCHAR *path)
{
    WCHAR walk[MAX_FOLDER_CHARS];
    wcscpy_s(walk, _countof(walk), path);
    for (;;) {
        int index = FindFolder(walk);
        if (index >= 0 && g_folder_colors[index] != CLR_INVALID) {
            return g_folder_colors[index];
        }
        WCHAR *slash = wcsrchr(walk, L'/');
        if (!slash) break;
        *slash = L'\0';
    }
    static const COLORREF automatic[] = {
        RGB(16, 124, 16),  RGB(196, 143, 94), RGB(0, 183, 195),  RGB(122, 117, 116),
        RGB(194, 57, 179), RGB(255, 185, 0),  RGB(227, 0, 140),  RGB(0, 120, 212),
        RGB(232, 17, 35),  RGB(135, 100, 184),
    };
    DWORD hash = 0;
    for (const WCHAR *c = walk; *c; ++c) hash = hash * 31 + (DWORD)towlower(*c);
    return automatic[hash % _countof(automatic)];
}

static BOOL GetSettingsPath(WCHAR *path, size_t capacity);

/* Old tags become [[links]]: once, every tag a note carried is written at the
 * end of its text as [[tag]] and taken off the note. "pinned" stays a tag. */
static void MigrateTagsToLinks(void)
{
    WCHAR settings[MAX_PATH];
    BOOL have_settings = GetSettingsPath(settings, MAX_PATH);
    if (have_settings && GetPrivateProfileIntW(L"Noted", L"TagsAsLinks", 0, settings)) {
        return;
    }
    int converted = 0;
    for (Note *note = g_notes; note; note = note->next) {
        if (note->sealed || !note->editor || !note->tags[0]) continue;
        WCHAR links[512] = L"";
        WCHAR keep[MAX_NOTE_TAGS_CHARS] = L"";
        const WCHAR *p = note->tags;
        while (*p) {
            while (*p == L',' || *p == L';' || iswspace(*p)) ++p;
            const WCHAR *start = p;
            while (*p && *p != L',' && *p != L';') ++p;
            const WCHAR *end = p;
            while (end > start && iswspace(end[-1])) --end;
            size_t length = (size_t)(end - start);
            if (length == 0) continue;
            if (length == 6 && _wcsnicmp(start, L"pinned", 6) == 0) {
                wcscpy_s(keep, _countof(keep), L"pinned");
                continue;
            }
            if (wcslen(links) + length + 6 >= _countof(links)) continue;
            if (links[0]) wcscat_s(links, _countof(links), L" ");
            wcscat_s(links, _countof(links), L"[[");
            wcsncat_s(links, _countof(links), start, length);
            wcscat_s(links, _countof(links), L"]]");
        }
        if (!links[0]) continue;
        WCHAR added[600];
        swprintf_s(added, _countof(added), L"\r\r%s", links);
        SendMessageW(note->editor, EM_SETSEL, 0x7FFFFFFF, 0x7FFFFFFF);
        SendMessageW(note->editor, EM_REPLACESEL, FALSE, (LPARAM)added);
        wcscpy_s(note->tags, _countof(note->tags), keep);
        MarkNoteModified(note);
        ++converted;
    }
    if (have_settings) WritePrivateProfileStringW(L"Noted", L"TagsAsLinks", L"1", settings);
    if (converted) ScheduleSave();
}

/* Branches and groups from branches.txt, then every note gets a home: notes
 * with no group go to "General", and old nesting deeper than two levels is
 * folded into its group. */
static void LoadFolders(void)
{
    g_folders_loaded = TRUE;
    WCHAR path[MAX_PATH];
    if (GetFoldersPath(path, _countof(path))) {
        FILE *file = _wfopen(path, L"r, ccs=UTF-8");
        if (file) {
            WCHAR line[MAX_FOLDER_CHARS * 2];
            while (fgetws(line, (int)_countof(line), file)) {
                size_t end = wcslen(line);
                while (end > 0 && (line[end - 1] == L'\n' || line[end - 1] == L'\r')) {
                    line[--end] = L'\0';
                }
                /* "Night Shift<TAB>C48F5E<TAB>B"; older files have no kind. */
                COLORREF color = CLR_INVALID;
                int kind = -1;
                WCHAR *tab = wcschr(line, L'\t');
                if (tab) {
                    *tab = L'\0';
                    WCHAR *second = wcschr(tab + 1, L'\t');
                    if (second) {
                        *second = L'\0';
                        switch (second[1]) {
                        case L'B': kind = FK_BRANCH; break;
                        case L'T': kind = FK_TAGS; break;
                        case L'X': kind = FK_TRASH; break;
                        default: kind = FK_GROUP; break;
                        }
                    }
                    unsigned int rgb = 0;
                    if (swscanf_s(tab + 1, L"%6x", &rgb) == 1) {
                        color = RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
                    }
                }
                int index;
                if (line[0] == L'*') {
                    index = AddFolderExact(_wcsicmp(line, L"*TAGS") == 0
                                               ? FOLDER_TAGS_NAME : FOLDER_TRASH_NAME,
                                           _wcsicmp(line, L"*TAGS") == 0 ? FK_TAGS : FK_TRASH);
                } else {
                    WCHAR tidy[MAX_FOLDER_CHARS];
                    if (!TidyPath(line, tidy, _countof(tidy))) continue;
                    FlattenFolderPath(tidy);
                    index = AddFolderExact(tidy, kind >= 0 ? kind : FK_GROUP);
                }
                if (index >= 0 && color != CLR_INVALID) g_folder_colors[index] = color;
            }
            fclose(file);
        }
    }
    /* A folder with folders inside it is a branch. */
    for (int i = 0, n = g_folder_count; i < n; ++i) {
        if (IsSpecialFolder(g_folders[i]) || !wcschr(g_folders[i], L'/')) continue;
        WCHAR parent[MAX_FOLDER_CHARS];
        wcscpy_s(parent, _countof(parent), g_folders[i]);
        *wcsrchr(parent, L'/') = L'\0';
        int at = AddFolderExact(parent, FK_BRANCH);
        if (at >= 0) g_folder_kind[at] = FK_BRANCH;
    }
    for (Note *note = g_notes; note; note = note->next) {
        if (note->folder[0]) {
            FlattenFolderPath(note->folder);
            AddFolder(note->folder); /* a group exists while a note is in it */
        }
    }
    /* An older file had folders of any depth and notes with no folder. */
    BOOL moved_notes = FALSE;
    for (Note *note = g_notes; note; note = note->next) {
        if (note->folder[0]) continue;
        AddFolderExact(GENERAL_GROUP, FK_GROUP);
        wcscpy_s(note->folder, _countof(note->folder), GENERAL_GROUP);
        note->page_order = NextPageOrder(GENERAL_GROUP);
        note->page_level = 0;
        MarkNoteModified(note);
        moved_notes = TRUE;
    }
    EnsureSpecialFolders();
    {
        /* The Trash always sits at the bottom. */
        int trash = FindFolder(FOLDER_TRASH_NAME);
        if (trash >= 0 && trash != g_folder_count - 1) {
            WCHAR name[MAX_FOLDER_CHARS];
            wcscpy_s(name, _countof(name), g_folders[trash]);
            COLORREF color = g_folder_colors[trash];
            int kind = g_folder_kind[trash];
            for (int i = trash; i < g_folder_count - 1; ++i) {
                wcscpy_s(g_folders[i], MAX_FOLDER_CHARS, g_folders[i + 1]);
                g_folder_colors[i] = g_folder_colors[i + 1];
                g_folder_kind[i] = g_folder_kind[i + 1];
            }
            wcscpy_s(g_folders[g_folder_count - 1], MAX_FOLDER_CHARS, name);
            g_folder_colors[g_folder_count - 1] = color;
            g_folder_kind[g_folder_count - 1] = kind;
        }
    }
    g_folders_ready = TRUE;
    g_folders_changed = TRUE;
    SaveFolders();
    if (moved_notes) ScheduleSave();
    MigrateTagsToLinks();
}
static BOOL NoteIsRecent(const Note *note);

static int FolderKindOf(const WCHAR *path)
{
    int index = FindFolder(path);
    return index >= 0 ? g_folder_kind[index] : FK_GROUP;
}

/* A group is picked: its pages have their own order and can be dragged and
 * indented. */
static BOOL SectionIsGroup(void)
{
    return g_section_kind == SECTION_FOLDER && FolderKindOf(g_section_tag) == FK_GROUP;
}

/* A branch is picked: the list has one general order of its own, which can be
 * changed by dragging and has nothing to do with the groups the pages are in. */
static BOOL SectionIsBranch(void)
{
    return g_section_kind == SECTION_FOLDER && FolderKindOf(g_section_tag) == FK_BRANCH;
}

/* A group or a branch is picked: its list can be put in order by dragging. */
static BOOL SectionIsOrdered(void)
{
    return g_section_kind == SECTION_FOLDER;
}

/* All notes, Recent, Pinned, Reminders or the Trash: these lists share one
 * general order of the user's own, which dragging changes. */
static BOOL SectionIsFlatList(void)
{
    return g_section_kind == SECTION_ALL || g_section_kind == SECTION_RECENT ||
           g_section_kind == SECTION_PINNED || g_section_kind == SECTION_REMINDERS ||
           g_section_kind == SECTION_TRASH;
}

/* "Branch/Group" is inside "Branch". */
static BOOL FolderIsInside(const WCHAR *child, const WCHAR *branch)
{
    size_t length = wcslen(branch);
    return _wcsnicmp(child, branch, length) == 0 && child[length] == L'/';
}

static void FolderParentOf(const WCHAR *path, WCHAR *parent, size_t capacity)
{
    wcscpy_s(parent, capacity, path);
    WCHAR *slash = wcsrchr(parent, L'/');
    if (slash) *slash = L'\0';
    else parent[0] = L'\0';
}

/* Where a dragged or moved entry lands, relative to another entry. */
#define PLACE_BEFORE 0
#define PLACE_AFTER 1
#define PLACE_INTO 2

/* Move an entry (with what is inside it) next to another one. Branches, TAGS
 * and the Trash are always top level; a group goes into a branch when dropped
 * onto it or beside one of its groups, and out of any branch when dropped
 * beside a top-level entry. dry_run only says whether the move is allowed. */
static BOOL PlaceFolder(const WCHAR *source, const WCHAR *anchor_path, int place,
                        BOOL dry_run, BOOL *name_clash)
{
    if (name_clash) *name_clash = FALSE;
    int s = FindFolder(source);
    int a = FindFolder(anchor_path);
    if (s < 0 || a < 0 || s == a) return FALSE;
    int kind = g_folder_kind[s];
    if (kind == FK_TRASH) return FALSE; /* the Trash stays at the bottom */
    if (g_folder_kind[a] == FK_TRASH && place != PLACE_BEFORE) return FALSE; /* nothing goes below it */
    WCHAR anchor[MAX_FOLDER_CHARS];
    wcscpy_s(anchor, _countof(anchor), g_folders[a]);
    WCHAR new_parent[MAX_FOLDER_CHARS] = L"";
    if (kind == FK_GROUP) {
        if (place == PLACE_INTO) {
            if (g_folder_kind[a] != FK_BRANCH) return FALSE;
            wcscpy_s(new_parent, _countof(new_parent), anchor);
        } else {
            FolderParentOf(anchor, new_parent, _countof(new_parent));
        }
    } else {
        if (place == PLACE_INTO) return FALSE;
        FolderParentOf(anchor, new_parent, _countof(new_parent));
        if (new_parent[0]) wcscpy_s(anchor, _countof(anchor), new_parent);
        if (_wcsicmp(anchor, g_folders[s]) == 0) return FALSE; /* onto its own group */
        a = FindFolder(anchor);
        if (a < 0) return FALSE;
        new_parent[0] = L'\0';
    }
    const WCHAR *slash = wcsrchr(g_folders[s], L'/');
    const WCHAR *name = slash ? slash + 1 : g_folders[s];
    WCHAR new_path[MAX_FOLDER_CHARS * 2];
    if (kind == FK_GROUP && new_parent[0]) {
        swprintf_s(new_path, _countof(new_path), L"%s/%s", new_parent, name);
    } else {
        wcscpy_s(new_path, _countof(new_path), g_folders[s]);
        if (kind == FK_GROUP) wcscpy_s(new_path, _countof(new_path), name);
    }
    if (wcslen(new_path) >= MAX_FOLDER_CHARS) return FALSE; /* too long a name to be kept */
    BOOL path_changes = _wcsicmp(new_path, g_folders[s]) != 0;
    if (path_changes && FindFolder(new_path) >= 0) {
        if (name_clash) *name_clash = TRUE;
        return FALSE;
    }
    if (dry_run) return TRUE;

    /* Take the entry (and what is inside it) out, then put it back. */
    static FolderEntryCopy block[MAX_FOLDERS];
    int block_count = 0;
    WCHAR source_path[MAX_FOLDER_CHARS];
    wcscpy_s(source_path, _countof(source_path), g_folders[s]);
    int kept = 0;
    for (int i = 0; i < g_folder_count; ++i) {
        BOOL moving = i == s || (kind == FK_BRANCH && FolderIsInside(g_folders[i], source_path));
        if (moving) {
            wcscpy_s(block[block_count].path, MAX_FOLDER_CHARS, g_folders[i]);
            block[block_count].color = g_folder_colors[i];
            block[block_count].kind = g_folder_kind[i];
            ++block_count;
            continue;
        }
        if (kept != i) {
            wcscpy_s(g_folders[kept], MAX_FOLDER_CHARS, g_folders[i]);
            g_folder_colors[kept] = g_folder_colors[i];
            g_folder_kind[kept] = g_folder_kind[i];
        }
        ++kept;
    }
    g_folder_count = kept;
    if (kind == FK_GROUP) wcscpy_s(block[0].path, MAX_FOLDER_CHARS, new_path);

    int anchor_index = FindFolder(anchor);
    int at = anchor_index;
    if (place == PLACE_AFTER || place == PLACE_INTO) {
        at = anchor_index + 1;
        for (int i = 0; i < g_folder_count; ++i) {
            if (FolderIsInside(g_folders[i], anchor) && i + 1 > at) at = i + 1;
        }
    }
    if (at < 0) at = g_folder_count;
    for (int i = g_folder_count - 1; i >= at; --i) {
        wcscpy_s(g_folders[i + block_count], MAX_FOLDER_CHARS, g_folders[i]);
        g_folder_colors[i + block_count] = g_folder_colors[i];
        g_folder_kind[i + block_count] = g_folder_kind[i];
    }
    for (int i = 0; i < block_count; ++i) {
        wcscpy_s(g_folders[at + i], MAX_FOLDER_CHARS, block[i].path);
        g_folder_colors[at + i] = block[i].color;
        g_folder_kind[at + i] = block[i].kind;
    }
    g_folder_count += block_count;

    if (path_changes) {
        for (Note *note = g_notes; note; note = note->next) {
            if (_wcsicmp(note->folder, source_path) == 0) {
                wcscpy_s(note->folder, _countof(note->folder), new_path);
                MarkNoteModified(note);
            }
        }
        if (g_section_kind == SECTION_FOLDER &&
            _wcsicmp(g_section_tag, source_path) == 0) {
            wcscpy_s(g_section_tag, _countof(g_section_tag), new_path);
        }
        ScheduleSave();
    }
    g_folders_changed = TRUE;
    SaveFolders();
    return TRUE;
}

/* Up or down among the entries at the same level (same branch). */
static void MoveFolderStep(const WCHAR *path, int direction)
{
    int index = FindFolder(path);
    if (index < 0) return;
    WCHAR parent[MAX_FOLDER_CHARS];
    FolderParentOf(g_folders[index], parent, _countof(parent));
    for (int k = index + direction; k >= 0 && k < g_folder_count; k += direction) {
        WCHAR other[MAX_FOLDER_CHARS];
        FolderParentOf(g_folders[k], other, _countof(other));
        if (_wcsicmp(other, parent) != 0) continue;
        WCHAR neighbour[MAX_FOLDER_CHARS];
        wcscpy_s(neighbour, _countof(neighbour), g_folders[k]);
        PlaceFolder(path, neighbour, direction < 0 ? PLACE_BEFORE : PLACE_AFTER, FALSE,
                    NULL);
        return;
    }
}

/* Make sure the "General" group exists, for notes that would have no home. */
static void EnsureGeneralGroup(void)
{
    if (FindFolder(GENERAL_GROUP) >= 0) return;
    /* After the last group, before the Trash. */
    int trash = FindFolder(FOLDER_TRASH_NAME);
    int at = trash >= 0 ? trash : g_folder_count;
    if (g_folder_count >= MAX_FOLDERS) return;
    for (int i = g_folder_count - 1; i >= at; --i) {
        wcscpy_s(g_folders[i + 1], MAX_FOLDER_CHARS, g_folders[i]);
        g_folder_colors[i + 1] = g_folder_colors[i];
        g_folder_kind[i + 1] = g_folder_kind[i];
    }
    wcscpy_s(g_folders[at], MAX_FOLDER_CHARS, GENERAL_GROUP);
    g_folder_colors[at] = CLR_INVALID;
    g_folder_kind[at] = FK_GROUP;
    ++g_folder_count;
    g_folders_changed = TRUE;
}

/* Every note has a home: a note with no group goes to "General". */
static void HomeUnfiledNotes(void)
{
    BOOL moved = FALSE;
    for (Note *note = g_notes; note; note = note->next) {
        if (note->folder[0]) continue;
        EnsureGeneralGroup();
        wcscpy_s(note->folder, _countof(note->folder), GENERAL_GROUP);
        note->page_order = NextPageOrder(GENERAL_GROUP);
        note->page_level = 0;
        MarkNoteModified(note);
        moved = TRUE;
    }
    if (moved) {
        SaveFolders();
        ScheduleSave();
    }
}

static BOOL NoteInSection(const Note *note)
{
    /* Deleted notes show only in the Trash; nothing else lists them. */
    if (note->trashed_day) return g_notebook_view && g_section_kind == SECTION_TRASH;
    if (!g_notebook_view) return TRUE;
    switch (g_section_kind) {
    case SECTION_TRASH:
        return FALSE;
    case SECTION_RECENT:
        return NoteIsRecent(note);
    case SECTION_PINNED:
        return NoteIsPinned(note);
    case SECTION_REMINDERS:
        return note->alarm.dwLowDateTime || note->alarm.dwHighDateTime;
    case SECTION_UNFILED:
        return note->folder[0] == L'\0';
    case SECTION_FOLDER:
        /* A group: its own pages. A branch: its own pages and its groups'. */
        if (FolderKindOf(g_section_tag) == FK_BRANCH) {
            return PathInBranch(note->folder, g_section_tag);
        }
        return _wcsicmp(note->folder, g_section_tag) == 0;
    case SECTION_TAG:
        return NoteInTagBranch(note, g_section_tag);
    default:
        return TRUE;
    }
}

/* The first line of a note's text, for the tree and the list. */
static void NotePreview(const Note *note, WCHAR *text, size_t capacity)
{
    text[0] = L'\0';
    if (note->sealed) {
        wcscpy_s(text, capacity, L"\U0001F512 Locked note");
        return;
    }
    if (!note->editor) return;
    /* Read the text itself: hidden notes have zero-width editors, so their
     * "lines" would be one character each. */
    WCHAR text_start[400] = { 0 };
    TEXTRANGEW range = { { 0, 399 }, text_start };
    LRESULT total = SendMessageW(note->editor, EM_GETTEXTRANGE, 0, (LPARAM)&range);
    if (total <= 0) return;
    if (total > 399) total = 399;
    text_start[total] = L'\0';
    WCHAR *cursor = text_start;
    while (*cursor) {
        WCHAR *start = cursor;
        while (*cursor && *cursor != L'\r' && *cursor != L'\n' && *cursor != 0x0B) {
            ++cursor;
        }
        if (*cursor) *cursor++ = L'\0';
        for (WCHAR *c = start; *c; ++c) {
            if (*c == 0xFFFC || *c < 32) *c = L' ';
        }
        while (*start && iswspace(*start)) ++start;
        size_t length = wcslen(start);
        while (length > 0 && iswspace(start[length - 1])) start[--length] = L'\0';
        if (length == 0) continue;
        if (length > 48) {
            start[47] = L'\0';
            swprintf_s(text, capacity, L"%s\x2026", start);
        } else {
            wcscpy_s(text, capacity, start);
        }
        return;
    }
}

/* "General", "Untitled note" and the like are saved as they are; on screen they follow the language. */
static const WCHAR *ShownName(const WCHAR *name)
{
    static const WCHAR *const given[] = { L"General", L"Pages", L"Untitled note", L"Untitled page" };
    for (int i = 0; i < (int)_countof(given); ++i) {
        if (wcscmp(name, given[i]) == 0) return Tr(given[i]);
    }
    return name;
}

/* The name to show for a note: its title, or its first line while it has no real title ("Untitled note" when
 * it is empty too). */
static void NoteShownTitle(const Note *note, WCHAR *text, size_t capacity)
{
    if (note->title[0] && wcscmp(note->title, L"Untitled note") != 0) {
        wcscpy_s(text, capacity, ShownName(note->title));
        return;
    }
    if (note->sealed) {
        wcscpy_s(text, capacity, TitleOrLocked(note));
        return;
    }
    text[0] = L'\0';
    if (!note->sealed) NotePreview(note, text, capacity);
    if (!text[0]) wcscpy_s(text, capacity, Tr(L"Untitled note"));
}

/* The title box above the page: a note without a real title shows an empty box with its first line as the grey
 * hint (typing there gives it a real title). */
static void ShowPaneTitle(const Note *note)
{
    if (!g_pane_title) return;
    BOOL untitled = note && !note->sealed && (!note->title[0] || wcscmp(note->title, L"Untitled note") == 0);
    WCHAR hint[MAX_NOTE_TITLE_CHARS + 8] = L"Untitled note";
    if (untitled) NoteShownTitle(note, hint, _countof(hint));
    SendMessageW(g_pane_title, 0x1501 /* EM_SETCUEBANNER */, TRUE, (LPARAM)Tr(hint));
    /* a note in the Trash can't be edited: its box is greyed, where a hint would not show */
    const WCHAR *text = !note ? L""
                        : untitled ? (note->trashed_day ? hint : L"")
                        : note->sealed && !note->title[0] ? Tr(L"Locked note")
                                                          : note->title;
    WCHAR current[MAX_NOTE_TITLE_CHARS] = L"";
    GetWindowTextW(g_pane_title, current, (int)_countof(current));
    if (wcscmp(current, text) != 0) SetWindowTextW(g_pane_title, text);
}

/* How a note is named in the tree: its title, or its first line when it has
 * no real title. */
static void NoteTreeLabel(const Note *note, WCHAR *text, size_t capacity)
{
    if (note->title[0] && wcscmp(note->title, L"Untitled note") != 0) {
        swprintf_s(text, capacity, L"%s%s", note->locked ? L"\U0001F512 " : L"",
                   ShownName(note->title));
        return;
    }
    if (note->sealed) {
        swprintf_s(text, capacity, L"\U0001F512 %s", TitleOrLocked(note));
        return;
    }
    NotePreview(note, text, capacity);
    if (!text[0]) wcscpy_s(text, capacity, Tr(L"Untitled note"));
}

static DWORD TreeKey(int kind, int section, const WCHAR *path, const Note *note)
{
    DWORD hash = 2166136261u;
    hash = (hash ^ (DWORD)kind) * 16777619u;
    hash = (hash ^ (DWORD)section) * 16777619u;
    for (const WCHAR *c = path; c && *c; ++c) {
        hash = (hash ^ (DWORD)towlower(*c)) * 16777619u;
    }
    ULONG_PTR pointer = (ULONG_PTR)note;
    for (int i = 0; i < (int)sizeof(pointer); ++i) {
        hash = (hash ^ (DWORD)(pointer & 0xFF)) * 16777619u;
        pointer >>= 8;
    }
    return hash;
}

static void AddTreeNode(TreeList *list, int kind, int section, int level, int count,
                        Note *note, const WCHAR *path, const WCHAR *label)
{
    if (list->count == list->capacity) {
        int capacity = list->capacity ? list->capacity * 2 : 256;
        TreeNode *grown = (TreeNode *)realloc(list->nodes,
                                              (size_t)capacity * sizeof(TreeNode));
        if (!grown) return;
        list->nodes = grown;
        list->capacity = capacity;
    }
    TreeNode *node = &list->nodes[list->count++];
    memset(node, 0, sizeof(*node));
    node->kind = kind;
    node->section = section;
    node->level = level;
    node->count = count;
    node->note = note;
    wcscpy_s(node->path, _countof(node->path), path ? path : L"");
    wcscpy_s(node->label, _countof(node->label), label);
    node->key = TreeKey(kind, section, node->path, note);
}

static int CompareNotesByCreated(const void *a, const void *b)
{
    const Note *left = *(const Note *const *)a;
    const Note *right = *(const Note *const *)b;
    return (int)CompareFileTime(&left->created, &right->created);
}

static int NotesInFolder(const WCHAR *path, BOOL with_inside)
{
    int count = 0;
    for (Note *note = g_notes; note; note = note->next) {
        if (note->trashed_day) continue;
        if (_wcsicmp(note->folder, path) == 0 ||
            (with_inside && FolderIsInside(note->folder, path))) {
            ++count;
        }
    }
    return count;
}

/* A branch (ALL CAPS) or a group (a coloured ball, drawn before its name),
 * and for a branch the groups inside it. */
static void AddFolderNode(TreeList *list, int index, int level)
{
    const WCHAR *path = g_folders[index];
    int kind = g_folder_kind[index];
    const WCHAR *slash = wcsrchr(path, L'/');
    const WCHAR *name = ShownName(slash ? slash + 1 : path);
    WCHAR label[MAX_NOTE_TITLE_CHARS];
    int before = list->count;
    if (kind == FK_BRANCH) {
        wcscpy_s(label, _countof(label), name);
        CharUpperW(label);
        AddTreeNode(list, TREE_FOLDER, SECTION_FOLDER, level, NotesInFolder(path, TRUE),
                    NULL, path, label);
    } else {
        /* Leading spaces leave room for the ball. */
        swprintf_s(label, _countof(label), L"     %s", name);
        AddTreeNode(list, TREE_FOLDER, SECTION_FOLDER, level, NotesInFolder(path, FALSE),
                    NULL, path, label);
    }
    if (list->count > before) list->nodes[list->count - 1].fkind = kind;
    if (kind != FK_BRANCH) return;
    size_t length = wcslen(path);
    for (int i = 0; i < g_folder_count; ++i) {
        const WCHAR *child = g_folders[i];
        if (FolderIsInside(child, path) && !wcschr(child + length + 1, L'/')) {
            AddFolderNode(list, i, level + 1);
        }
    }
}

static void BuildTree(TreeList *list)
{
    if (!g_folders_loaded) LoadFolders();
    HomeUnfiledNotes();
    ConvertPinnedTags();
    int counts[5] = { 0 };
    int trashed = 0;
    for (Note *note = g_notes; note; note = note->next) {
        if (note->folder[0]) AddFolder(note->folder); /* a group exists while a note is in it */
        if (note->trashed_day) {
            ++trashed;
            continue;
        }
        ++counts[SECTION_ALL];
        if (NoteIsRecent(note)) ++counts[SECTION_RECENT];
        if (NoteIsPinned(note)) ++counts[SECTION_PINNED];
        if (note->alarm.dwLowDateTime || note->alarm.dwHighDateTime) {
            ++counts[SECTION_REMINDERS];
        }
    }

    /* Leading spaces leave a fixed column for the icon drawn before the name,
     * so every row's text starts at the same place (as with the groups). */
    static const WCHAR *names[4] = {
        L"     All notes", L"     Recent", L"     Pinned", L"     Reminders"
    };
    for (int kind = 0; kind < 4; ++kind) {
        AddTreeNode(list, TREE_SECTION, kind, 0, counts[kind], NULL, NULL, Tr(names[kind]));
    }
    /* Then the user's own order: branches, loose groups, TAGS and the Trash. */
    for (int i = 0; i < g_folder_count; ++i) {
        if (wcschr(g_folders[i], L'/')) continue; /* shown inside its branch */
        int before = list->count;
        switch (g_folder_kind[i]) {
        case FK_TAGS:
            AddTreeNode(list, TREE_HEADER, SECTION_TAGS, 0, 0, NULL, g_folders[i], Tr(L"TAGS"));
            break;
        case FK_TRASH:
            continue; /* added last, below everything */
        default:
            AddFolderNode(list, i, 0);
            continue;
        }
        if (list->count > before) list->nodes[list->count - 1].fkind = g_folder_kind[i];
    }
    (void)trashed; /* the Trash has its own row below the tree */
}
static BOOL KeyIn(const DWORD *keys, int count, DWORD key)
{
    for (int i = 0; i < count; ++i) {
        if (keys[i] == key) return TRUE;
    }
    return FALSE;
}

static void ForgetKey(DWORD *keys, int *count, DWORD key)
{
    for (int i = 0; i < *count; ++i) {
        if (keys[i] == key) {
            keys[i] = keys[--*count];
            return;
        }
    }
}

static void RememberBranchOpen(DWORD key, BOOL open)
{
    ForgetKey(g_tree_opened, &g_tree_opened_count, key);
    ForgetKey(g_tree_closed, &g_tree_closed_count, key);
    if (open && g_tree_opened_count < MAX_TREE_STATE) {
        g_tree_opened[g_tree_opened_count++] = key;
    } else if (!open && g_tree_closed_count < MAX_TREE_STATE) {
        g_tree_closed[g_tree_closed_count++] = key;
    }
}

/* Everything starts open, until the user closes it. */
static BOOL BranchShouldBeOpen(const TreeNode *node)
{
    return !KeyIn(g_tree_closed, g_tree_closed_count, node->key);
}

/* The tree node that matches the current filter; when that branch is gone
 * the filter falls back to All notes. */
static int FindSelectedBranch(void)
{
    if (g_section_kind == SECTION_TRASH) return -1; /* the Trash is not in the tree */
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < g_tree.count; ++i) {
            const TreeNode *node = &g_tree.nodes[i];
            if (node->section != g_section_kind) continue;
            BOOL path_ok = (g_section_kind != SECTION_FOLDER &&
                            g_section_kind != SECTION_TAG) ||
                           _wcsicmp(node->path, g_section_tag) == 0;
            if (!path_ok) continue;
            if (g_section_note) {
                if (node->kind == TREE_NOTE && node->note == g_section_note) return i;
            } else if (node->kind != TREE_NOTE) {
                return i;
            }
        }
        if (g_section_note) {
            g_section_note = NULL;
            --pass; /* look again for the branch itself */
            continue;
        }
        g_section_kind = SECTION_ALL;
        g_section_tag[0] = L'\0';
    }
    return 0;
}

static void FillBranchPicker(void);
static void SelectNoteInList(Note *wanted);

static void RefreshSectionList(void)
{
    if (!g_section_list) return;
    TreeList fresh = { 0 };
    BuildTree(&fresh);

    BOOL same_shape = fresh.count == g_tree.count;
    for (int i = 0; same_shape && i < fresh.count; ++i) {
        same_shape = fresh.nodes[i].key == g_tree.nodes[i].key &&
                     fresh.nodes[i].level == g_tree.nodes[i].level;
    }
    g_tree_building = TRUE;
    if (same_shape) {
        /* Same branches: only labels and counts may have changed. */
        BOOL counts_changed = FALSE;
        for (int i = 0; i < fresh.count; ++i) {
            fresh.nodes[i].item = g_tree.nodes[i].item;
            if (fresh.nodes[i].count != g_tree.nodes[i].count) counts_changed = TRUE;
            if (wcscmp(fresh.nodes[i].label, g_tree.nodes[i].label) != 0) {
                TVITEMW item = { 0 };
                item.mask = TVIF_TEXT;
                item.hItem = fresh.nodes[i].item;
                item.pszText = fresh.nodes[i].label;
                TreeView_SetItem(g_section_list, &item);
            }
        }
        if (counts_changed) InvalidateRect(g_section_list, NULL, FALSE);
        free(g_tree.nodes);
        g_tree = fresh;
    } else {
        SendMessageW(g_section_list, WM_SETREDRAW, FALSE, 0);
        TreeView_DeleteAllItems(g_section_list);
        free(g_tree.nodes);
        g_tree = fresh;
        HTREEITEM parents[16] = { 0 };
        for (int i = 0; i < g_tree.count; ++i) {
            TreeNode *node = &g_tree.nodes[i];
            int level = node->level < 15 ? node->level : 15;
            TVINSERTSTRUCTW insert = { 0 };
            insert.hParent = level > 0 ? parents[level - 1] : TVI_ROOT;
            insert.hInsertAfter = TVI_LAST;
            insert.item.mask = TVIF_TEXT | TVIF_PARAM | TVIF_STATE | TVIF_CHILDREN;
            /* A branch always shows its arrow, even while it has no groups. */
            insert.item.cChildren = node->fkind == FK_BRANCH || node->fkind == FK_TAGS ? 1 : 0;
            insert.item.pszText = node->label;
            insert.item.lParam = (LPARAM)i;
            /* Branches (and TAGS) are bold. */
            insert.item.stateMask = TVIS_BOLD;
            insert.item.state = node->fkind == FK_BRANCH || node->fkind == FK_TAGS
                                    ? TVIS_BOLD : 0;
            node->item = TreeView_InsertItem(g_section_list, &insert);
            parents[level] = node->item;
        }
        for (int i = 0; i < g_tree.count; ++i) {
            if (BranchShouldBeOpen(&g_tree.nodes[i])) {
                TreeView_Expand(g_section_list, g_tree.nodes[i].item, TVE_EXPAND);
            }
        }
        SendMessageW(g_section_list, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(g_section_list, NULL, TRUE);
    }
    int selected = FindSelectedBranch();
    if (selected >= 0 && selected < g_tree.count) {
        HTREEITEM item = g_tree.nodes[selected].item;
        if (TreeView_GetSelection(g_section_list) != item) {
            TreeView_SelectItem(g_section_list, item);
        }
        if (!same_shape) TreeView_EnsureVisible(g_section_list, item);
    }
    if (g_section_kind == SECTION_TRASH && TreeView_GetSelection(g_section_list)) {
        TreeView_SelectItem(g_section_list, NULL); /* the Trash is picked, not a tree row */
    }
    g_tree_building = FALSE;
    if (g_trash_button) InvalidateRect(g_trash_button, NULL, FALSE);
    if (g_folders_changed) FillBranchPicker();
}

/* The user picked a branch, a tag or a note in the tree. */
static void ChooseSectionFromList(void)
{
    if (g_tree_building) return;
    HTREEITEM item = TreeView_GetSelection(g_section_list);
    if (!item) return;
    TVITEMW query = { 0 };
    query.mask = TVIF_PARAM;
    query.hItem = item;
    if (!TreeView_GetItem(g_section_list, &query)) return;
    int index = (int)query.lParam;
    if (index < 0 || index >= g_tree.count) return;
    const TreeNode *node = &g_tree.nodes[index];
    if (node->note && !NoteExists(node->note)) return;
    if (node->kind == TREE_HEADER) {
        g_section_kind = node->section; /* shows all notes, like All notes */
        g_section_tag[0] = L'\0';
        g_section_note = NULL;
        return;
    }
    g_section_kind = node->section;
    wcscpy_s(g_section_tag, _countof(g_section_tag), node->path);
    g_section_note = node->kind == TREE_NOTE ? node->note : NULL;
}

static const TreeNode *TreeNodeFromItem(HTREEITEM item)
{
    TVITEMW query = { 0 };
    query.mask = TVIF_PARAM;
    query.hItem = item;
    if (!item || !TreeView_GetItem(g_section_list, &query)) return NULL;
    int index = (int)query.lParam;
    return index >= 0 && index < g_tree.count ? &g_tree.nodes[index] : NULL;
}

/* ---- Pins ------------------------------------------------------------------
 * A pin holds a note in place in the list it was pinned from: in its group, in
 * its branch, or in the other lists (All notes, Recent...). A pinned note
 * cannot be dragged until it is unpinned. Settings > Pinned notes says where
 * the pinned notes sit. */
static int g_pin_mode = 1; /* 0 newest on top, oldest at the bottom; 1 top; 2 bottom; 3 custom */

static int PinBitForView(void)
{
    if (g_notebook_view && g_section_kind == SECTION_FOLDER) {
        return FolderKindOf(g_section_tag) == FK_BRANCH ? PIN_BRANCH : PIN_GROUP;
    }
    return PIN_FLAT;
}

static int NextPinSeq(void)
{
    int highest = 0;
    for (Note *note = g_notes; note; note = note->next) {
        if (note->pins && note->pin_seq > highest) highest = note->pin_seq;
    }
    if (highest < 32000) return highest + 1;
    /* Out of numbers: renumber the pins in their order. */
    int next = 1;
    for (int pass = 1; pass <= 32000; ++pass) {
        for (Note *note = g_notes; note; note = note->next) {
            if (note->pins && note->pin_seq == pass) note->pin_seq = next++;
        }
    }
    return next;
}

/* The old "pinned" tag becomes a pin in every list. */
static void RemovePinnedTag(Note *note)
{
    WCHAR result[MAX_NOTE_TAGS_CHARS] = L"";
    const WCHAR *p = note->tags;
    while (*p) {
        while (*p == L',' || *p == L';' || iswspace(*p)) ++p;
        const WCHAR *start = p;
        while (*p && *p != L',' && *p != L';') ++p;
        const WCHAR *end = p;
        while (end > start && iswspace(end[-1])) --end;
        size_t length = (size_t)(end - start);
        if (length == 0) continue;
        if (length == 6 && _wcsnicmp(start, L"pinned", 6) == 0) continue;
        if (result[0]) wcscat_s(result, _countof(result), L", ");
        wcsncat_s(result, _countof(result), start, length);
    }
    wcscpy_s(note->tags, _countof(note->tags), result);
}

static void ConvertPinnedTags(void)
{
    for (Note *note = g_notes; note; note = note->next) {
        if (!NoteHasTag(note, L"pinned")) continue;
        RemovePinnedTag(note);
        note->pins = PIN_FLAT | PIN_GROUP | PIN_BRANCH;
        if (note->pin_seq <= 0) note->pin_seq = NextPinSeq();
        ScheduleSave();
    }
}

static int PinnedNoteRow(const Note *note)
{
    int rows = g_note_list ? ListView_GetItemCount(g_note_list) : 0;
    for (int row = 0; row < rows; ++row) {
        LVITEMW item = { 0 };
        item.mask = LVIF_PARAM;
        item.iItem = row;
        if (ListView_GetItem(g_note_list, &item) && (Note *)item.lParam == note) return row;
    }
    return 0;
}

/* Pin or unpin in the list that is open (its group, its branch, or the others). */
static void TogglePinnedTag(Note *note)
{
    if (!note) return;
    int bit = PinBitForView();
    if (note->pins & bit) {
        note->pins &= ~bit;
    } else {
        note->pins |= bit;
        note->pin_seq = NextPinSeq();
        note->pin_slot = PinnedNoteRow(note);
    }
    ScheduleSave(); /* a pin is not an edit: the modified time stays */
}

/* Setting the default colour also repaints every character, so the colours the
 * user chose are noted first and put back afterwards. */
typedef struct { CHARRANGE range; COLORREF color; } ColorRun;
typedef struct { ColorRun *items; int count, capacity; } ColorRuns;

#define DARK_NOTE_TEXT RGB(236, 236, 236)

/* A range of one colour is recorded whole; a mixed one is halved. */
static void FindColorRuns(HWND editor, LONG from, LONG to, ColorRuns *runs)
{
    CHARRANGE range = { from, to };
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&range);
    SendMessageW(editor, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&format);
    if (!(format.dwMask & CFM_COLOR) && to - from > 1) {
        LONG middle = from + (to - from) / 2;
        FindColorRuns(editor, from, middle, runs);
        FindColorRuns(editor, middle, to, runs);
        return;
    }
    /* CLR_INVALID marks text with no colour of its own: it follows the note. */
    if (runs->count == runs->capacity) {
        int capacity = runs->capacity ? runs->capacity * 2 : 32;
        ColorRun *grown = (ColorRun *)realloc(runs->items, (size_t)capacity * sizeof(*grown));
        if (!grown) return;
        runs->items = grown;
        runs->capacity = capacity;
    }
    runs->items[runs->count].range = range;
    runs->items[runs->count].color =
        (format.dwEffects & CFE_AUTOCOLOR) || format.crTextColor == DARK_NOTE_TEXT ? CLR_INVALID : format.crTextColor;
    runs->count++;
}

/* In a table a selection that reaches over the end of a cell grows to the whole row, and painting one cell's
 * run would then repaint its neighbours: the runs are looked for one cell at a time. */
static void FindColorRunsByCell(HWND editor, LONG length, ColorRuns *runs)
{
    WCHAR *text = (WCHAR *)calloc((size_t)length + 2, sizeof(WCHAR));
    if (!text) {
        FindColorRuns(editor, 0, length, runs);
        return;
    }
    /* the raw text has the table's own marks, so its positions are the control's */
    GETTEXTEX raw = { (DWORD)(((size_t)length + 1) * sizeof(WCHAR)), GT_RAWTEXT, 1200, NULL, NULL };
    LONG got = (LONG)SendMessageW(editor, EM_GETTEXTEX, (WPARAM)&raw, (LPARAM)text);
    if (got > length) got = length;
    BOOL table = FALSE;
    for (LONG i = 0; i < got && !table; ++i) table = text[i] == 0x07;
    if (!table) {
        FindColorRuns(editor, 0, length, runs);
    } else {
        LONG from = 0;
        for (LONG i = 0; i <= got; ++i) {
            BOOL edge = i == got || text[i] == 0x07 || text[i] == 0xFFF9 || text[i] == 0xFFFB ||
                        (text[i] == L'\r' && i && (text[i - 1] == 0xFFF9 || text[i - 1] == 0xFFFB));
            if (!edge) continue;
            if (i > from) FindColorRuns(editor, from, i, runs);
            from = i + 1;
        }
    }
    free(text);
}

static void ApplyToneTo(HWND editor, COLORREF color)
{
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    format.dwMask = CFM_COLOR;
    if (IsDarkColor(color)) {
        format.crTextColor = DARK_NOTE_TEXT;
    } else {
        format.dwEffects = CFE_AUTOCOLOR;
    }

    DWORD old_mask = (DWORD)SendMessageW(editor, EM_GETEVENTMASK, 0, 0);
    SendMessageW(editor, EM_SETEVENTMASK, 0, (LPARAM)(old_mask & ~(DWORD)(ENM_CHANGE | ENM_SELCHANGE)));
    POINT scroll = { 0, 0 };
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    CHARRANGE saved;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&saved);
    SendMessageW(editor, WM_SETREDRAW, FALSE, 0);

    GETTEXTLENGTHEX ask = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    LONG length = (LONG)SendMessageW(editor, EM_GETTEXTLENGTHEX, (WPARAM)&ask, 0);
    ColorRuns runs = { 0 };
    if (length > 0) FindColorRunsByCell(editor, length, &runs);
    SuspendEditorUndo(editor, TRUE); /* not an edit: Ctrl+Z must not step through it */

    SendMessageW(editor, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&format);

    CHARFORMAT2W own = { 0 };
    own.cbSize = sizeof(own);
    own.dwMask = CFM_COLOR;
    for (int i = 0; i < runs.count; ++i) {
        own.crTextColor = runs.items[i].color;
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&runs.items[i].range);
        SendMessageW(editor, EM_SETCHARFORMAT, SCF_SELECTION,
                     (LPARAM)(runs.items[i].color == CLR_INVALID ? &format : &own));
    }
    free(runs.items);
    SuspendEditorUndo(editor, FALSE);

    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&saved);
    SendMessageW(editor, EM_SETSCROLLPOS, 0, (LPARAM)&scroll);
    SendMessageW(editor, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(editor, NULL, TRUE);
    SendMessageW(editor, EM_SETEVENTMASK, 0, (LPARAM)old_mask);
}

static void UpdatePinButton(void)
{
    if (!g_pane_pin) return;
    SetWindowTextW(g_pane_pin, g_pane_note && (g_pane_note->pins & PinBitForView())
                                   ? L"\x2605 Unpin" : L"\x2606 Pin");
}

/* Copy the pane's text into its note's editor (the sticky window's editor). */
static void FlushPaneToNote(void)
{
    if (g_manager) KillTimer(g_manager, ID_PANE_SYNC_TIMER);
    if (!g_pane_dirty) return;
    if (g_note_ahead && GetFocus() != g_pane_editor) {
        g_pane_dirty = FALSE; /* the note's window is newer: the pane will be refreshed from it instead */
        return;
    }
    /* While a ribbon format command borrows the pane as the note's editor
     * there is nothing to copy (and copying would reset the selection). */
    if (g_pane_note && g_pane_note->editor == g_pane_editor) return;
    g_pane_dirty = FALSE;
    if (!g_pane_note || !NoteExists(g_pane_note) || !g_pane_note->editor ||
        g_pane_note->sealed) {
        return;
    }
    MemoryStream rtf = { 0 };
    if (GetEditorRtf(g_pane_editor, &rtf) && rtf.length > 0) {
        g_pane_syncing = TRUE;
        SetEditorRtf(g_pane_note->editor, rtf.data, rtf.length);
        g_pane_syncing = FALSE;
    } else if (rtf.failed) {
        free(rtf.data);
        TakeBackIfTooBig(g_pane_editor, g_manager, -1); /* never drop the change without a word */
        return;
    }
    free(rtf.data);
    if (!g_pane_note->title[0] || wcscmp(g_pane_note->title, L"Untitled note") == 0) {
        /* no title yet: the hint above the page and the window's caption follow its first line */
        g_pane_syncing = TRUE;
        ShowPaneTitle(g_pane_note);
        g_pane_syncing = FALSE;
        SetNoteWindowTitle(g_pane_note);
    }
}

static void EnablePane(BOOL enabled)
{
    if (g_pane_editor) EnableWindow(g_pane_editor, enabled);
    if (g_pane_title) EnableWindow(g_pane_title, enabled);
    if (g_pane_popout) EnableWindow(g_pane_popout, enabled);
    if (g_pane_pin) EnableWindow(g_pane_pin, enabled);
    if (g_pane_code) EnableWindow(g_pane_code, enabled);
    if (g_pane_copy) EnableWindow(g_pane_copy, enabled);
    if (g_pane_tags) EnableWindow(g_pane_tags, enabled);
    if (g_pane_tagbox) EnableWindow(g_pane_tagbox, enabled);
    if (g_pane_branch) EnableWindow(g_pane_branch, enabled);
}

/* ---- The branch dropdown under the note's title ---------------------------- */
#define BRANCH_PICK_NONE ((LPARAM)-1)
#define BRANCH_PICK_NEW ((LPARAM)-2)

static void SyncBranchPicker(void)
{
    if (!g_pane_branch) return;
    const WCHAR *folder = g_pane_note && NoteExists(g_pane_note) ? g_pane_note->folder
                                                                 : L"";
    int wanted = 0;
    int items = (int)SendMessageW(g_pane_branch, CB_GETCOUNT, 0, 0);
    for (int i = 0; i < items; ++i) {
        LPARAM data = SendMessageW(g_pane_branch, CB_GETITEMDATA, (WPARAM)i, 0);
        if (data >= 0 && data < g_folder_count &&
            _wcsicmp(g_folders[data], folder) == 0) {
            wanted = i;
        }
    }
    if (SendMessageW(g_pane_branch, CB_GETCURSEL, 0, 0) != wanted) {
        SendMessageW(g_pane_branch, CB_SETCURSEL, (WPARAM)wanted, 0);
    }
}

/* Every branch and group in the user's order (groups under their branch),
 * then "New group...". */
static void FillBranchPicker(void)
{
    g_folders_changed = FALSE;
    if (!g_pane_branch) return;
    SendMessageW(g_pane_branch, WM_SETREDRAW, FALSE, 0);
    SendMessageW(g_pane_branch, CB_RESETCONTENT, 0, 0);
    for (int i = 0; i < g_folder_count; ++i) {
        const WCHAR *path = g_folders[i];
        if (IsSpecialFolder(path) || wcschr(path, L'/')) continue;
        WCHAR label[MAX_FOLDER_CHARS + 16];
        if (g_folder_kind[i] == FK_BRANCH) {
            swprintf_s(label, _countof(label), L"%s", ShownName(path));
            CharUpperW(label);
        } else {
            swprintf_s(label, _countof(label), L"\x25CF  %s", ShownName(path));
        }
        int at = (int)SendMessageW(g_pane_branch, CB_ADDSTRING, 0, (LPARAM)label);
        SendMessageW(g_pane_branch, CB_SETITEMDATA, (WPARAM)at, (LPARAM)i);
        if (g_folder_kind[i] != FK_BRANCH) continue;
        for (int k = 0; k < g_folder_count; ++k) {
            if (!FolderIsInside(g_folders[k], path)) continue;
            swprintf_s(label, _countof(label), L"        \x25CF  %s",
                       ShownName(g_folders[k] + wcslen(path) + 1));
            at = (int)SendMessageW(g_pane_branch, CB_ADDSTRING, 0, (LPARAM)label);
            SendMessageW(g_pane_branch, CB_SETITEMDATA, (WPARAM)at, (LPARAM)k);
        }
    }
    int at = (int)SendMessageW(g_pane_branch, CB_ADDSTRING, 0,
                               (LPARAM)Tr(L"\x2795  New group..."));
    SendMessageW(g_pane_branch, CB_SETITEMDATA, (WPARAM)at, BRANCH_PICK_NEW);
    SendMessageW(g_pane_branch, WM_SETREDRAW, TRUE, 0);
    SyncBranchPicker();
}
/* ---- Pages: their order in a branch, and sub-pages -------------------------
 * Like OneNote: the pages of a branch are listed in the user's order, and a
 * page can be indented under the one above it (up to two levels). A page and
 * the sub-pages under it move together. */
static int ComparePageOrder(const void *a, const void *b)
{
    const Note *left = *(const Note *const *)a;
    const Note *right = *(const Note *const *)b;
    /* Pages not placed yet (order 0) go after the placed ones, oldest first. */
    int lo = left->page_order > 0 ? left->page_order : INT_MAX;
    int ro = right->page_order > 0 ? right->page_order : INT_MAX;
    if (lo != ro) return lo < ro ? -1 : 1;
    return (int)CompareFileTime(&left->created, &right->created);
}

/* The pages of a branch in order, renumbered 1..n with sensible levels (a
 * page is at most one level deeper than the page above it). */
static int BranchPages(const WCHAR *folder, Note **pages, int capacity)
{
    int count = 0;
    for (Note *note = g_notes; note && count < capacity; note = note->next) {
        if (_wcsicmp(note->folder, folder) == 0) pages[count++] = note;
    }
    qsort(pages, (size_t)count, sizeof(pages[0]), ComparePageOrder);
    BOOL changed = FALSE;
    for (int i = 0; i < count; ++i) {
        int highest = i == 0 ? 0 : pages[i - 1]->page_level + 1;
        int level = pages[i]->page_level;
        if (level > highest) level = highest;
        if (level < 0) level = 0;
        if (level > 2) level = 2;
        if (pages[i]->page_order != i + 1 || pages[i]->page_level != level) {
            pages[i]->page_order = i + 1;
            pages[i]->page_level = level;
            changed = TRUE;
        }
    }
    if (changed) ScheduleSave();
    return count;
}

static int NextPageOrder(const WCHAR *folder)
{
    int highest = 0;
    for (Note *note = g_notes; note; note = note->next) {
        if (_wcsicmp(note->folder, folder) == 0 && note->page_order > highest) {
            highest = note->page_order;
        }
    }
    return highest + 1;
}

/* Index just past a page's block (the page and the sub-pages under it). */
static int PageBlockEnd(Note **pages, int count, int index)
{
    int end = index + 1;
    while (end < count && pages[end]->page_level > pages[index]->page_level) ++end;
    return end;
}

static void RenumberPages(Note **pages, int count)
{
    for (int i = 0; i < count; ++i) pages[i]->page_order = i + 1;
    ScheduleSave();
}

/* Tab / Shift+Tab: make a page a sub-page of the one above, or undo that. */
static void IndentPage(Note *note, int delta)
{
    if (!note || !note->folder[0]) return;
    Note *pages[MAX_NOTES];
    int count = BranchPages(note->folder, pages, MAX_NOTES);
    int index = -1;
    for (int i = 0; i < count; ++i) {
        if (pages[i] == note) index = i;
    }
    if (index < 0) return;
    int highest = index == 0 ? 0 : pages[index - 1]->page_level + 1;
    if (highest > 2) highest = 2;
    int level = note->page_level + delta;
    if (level < 0) level = 0;
    if (level > highest) level = highest;
    if (level == note->page_level) return;
    /* The sub-pages under it shift with it. */
    int end = PageBlockEnd(pages, count, index);
    int shift = level - note->page_level;
    for (int i = index; i < end; ++i) {
        int moved = pages[i]->page_level + shift;
        pages[i]->page_level = moved < 0 ? 0 : moved > 2 ? 2 : moved;
    }
    ScheduleSave();
    RefreshNoteList();
    SelectNoteInList(note);
}

/* Alt+Up / Alt+Down: move a page (with its sub-pages) past its neighbour. */
static void MovePage(Note *note, int direction)
{
    if (!note || !note->folder[0]) return;
    Note *pages[MAX_NOTES];
    Note *reordered[MAX_NOTES];
    int count = BranchPages(note->folder, pages, MAX_NOTES);
    int index = -1;
    for (int i = 0; i < count; ++i) {
        if (pages[i] == note) index = i;
    }
    if (index < 0) return;
    int end = PageBlockEnd(pages, count, index);
    int out = 0;
    if (direction < 0) {
        if (index == 0) return;
        int before = index - 1; /* start of the block above */
        while (before > 0 && pages[before]->page_level > note->page_level) --before;
        for (int i = 0; i < before; ++i) reordered[out++] = pages[i];
        for (int i = index; i < end; ++i) reordered[out++] = pages[i];
        for (int i = before; i < index; ++i) reordered[out++] = pages[i];
        for (int i = end; i < count; ++i) reordered[out++] = pages[i];
    } else {
        if (end >= count) return;
        int after = PageBlockEnd(pages, count, end); /* the block below */
        for (int i = 0; i < index; ++i) reordered[out++] = pages[i];
        for (int i = end; i < after; ++i) reordered[out++] = pages[i];
        for (int i = index; i < end; ++i) reordered[out++] = pages[i];
        for (int i = after; i < count; ++i) reordered[out++] = pages[i];
    }
    RenumberPages(reordered, out);
    BranchPages(note->folder, pages, MAX_NOTES); /* settle levels */
    RefreshNoteList();
    SelectNoteInList(note);
}

/* A new page straight under the selected one, one level deeper. */
static void AddSubPage(void)
{
    Note *parent = GetSelectedNote();
    if (!parent || !parent->folder[0] || !SectionIsGroup()) {
        CreateNoteInManager();
        return;
    }
    Note *pages[MAX_NOTES];
    int count = BranchPages(parent->folder, pages, MAX_NOTES);
    int index = -1;
    for (int i = 0; i < count; ++i) {
        if (pages[i] == parent) index = i;
    }
    CreateNoteInManager(); /* new page at the end of this branch */
    /* The new page is the one now selected in the list (g_section_note is cleared
     * on the way, since the tree has no row for a single page). */
    Note *child = GetSelectedNote();
    if (!child || index < 0 || child == parent) return;
    child->page_level = parent->page_level < 2 ? parent->page_level + 1 : 2;
    int end = PageBlockEnd(pages, count, index);
    Note *reordered[MAX_NOTES];
    int out = 0;
    for (int i = 0; i < end; ++i) reordered[out++] = pages[i];
    reordered[out++] = child;
    for (int i = end; i < count; ++i) reordered[out++] = pages[i];
    RenumberPages(reordered, out);
    RefreshNoteList();
    SelectNoteInList(child);
}

/* Page keys in the middle list, like OneNote: Tab / Shift+Tab indent and
 * outdent, Alt+Up / Alt+Down move the page. */
static LRESULT CALLBACK PageListProc(HWND list, UINT message, WPARAM wparam,
                                     LPARAM lparam, UINT_PTR id, DWORD_PTR data)
{
    (void)id;
    (void)data;
    BOOL pages = g_notebook_view && SectionIsGroup();
    if (pages && message == WM_KEYDOWN && wparam == VK_TAB) {
        IndentPage(GetSelectedNote(), (GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1);
        return 0;
    }
    if (pages && message == WM_CHAR && wparam == L'\t') return 0;
    if (pages && message == WM_SYSKEYDOWN && (wparam == VK_UP || wparam == VK_DOWN)) {
        MovePage(GetSelectedNote(), wparam == VK_UP ? -1 : 1);
        return 0;
    }
    return DefSubclassProc(list, message, wparam, lparam);
}

/* File notes in a branch ("" = no branch); the tree follows the first one
 * when the current view would lose it. */
static void MoveNotesToFolder(Note **notes, int count, const WCHAR *folder)
{
    if (!folder[0]) return; /* every note stays in a branch or group */
    int moved = 0;
    for (int i = 0; i < count; ++i) {
        Note *note = notes[i];
        if (!NoteExists(note) || _wcsicmp(note->folder, folder) == 0) continue;
        note->page_order = NextPageOrder(folder); /* last page of the branch */
        note->page_level = 0;
        wcscpy_s(note->folder, _countof(note->folder), folder);
        MarkNoteModified(note);
        ++moved;
    }
    if (!moved) return;
    AddFolder(folder);
    ScheduleSave();
    if (count == 1 && !NoteInSection(notes[0])) {
        g_section_kind = SECTION_FOLDER;
        wcscpy_s(g_section_tag, _countof(g_section_tag), folder);
        g_section_note = notes[0];
    }
    RefreshNoteList();
    if (count == 1) SelectNoteInList(notes[0]);
    WCHAR message[200];
    swprintf_s(message, _countof(message), L"\U0001F4C1 %d note%s moved to %s", moved,
               moved == 1 ? L"" : L"s", folder);
    ShowStatusMessage(message);
}

/* A branch or group name: no slashes (they would nest), no stray spaces. */
static void CleanFolderName(WCHAR *name)
{
    WCHAR *out = name;
    for (const WCHAR *c = name; *c; ++c) {
        if (*c == L'/' || *c == L'\\') continue;
        if (*c < 32 || *c == 0x7F || *c == L',' || *c == L';') continue;
        if (out == name && iswspace(*c)) continue;
        *out++ = *c;
    }
    while (out > name && iswspace(out[-1])) --out;
    *out = L'\0';
}

/* Ask for a name and create a branch or a group. A group goes inside the
 * branch "inside", or stands on its own when that is empty. */
static BOOL PromptNewEntry(HWND owner, int kind, const WCHAR *inside, WCHAR *created,
                           size_t capacity)
{
    WCHAR name[MAX_FOLDER_CHARS] = L"";
    WCHAR title[MAX_FOLDER_CHARS + 48];
    if (kind == FK_BRANCH) {
        wcscpy_s(title, _countof(title), L"New branch (a heading that holds groups)");
    } else if (inside && inside[0]) {
        swprintf_s(title, _countof(title), L"New group inside %s", inside);
    } else {
        wcscpy_s(title, _countof(title), L"New group (it holds notes)");
    }
    if (!PromptForText(owner, title, name, _countof(name))) return FALSE;
    CleanFolderName(name);
    if (!name[0]) return FALSE;
    WCHAR full[MAX_FOLDER_CHARS * 2];
    if (kind == FK_GROUP && inside && inside[0]) {
        swprintf_s(full, _countof(full), L"%s/%s", inside, name);
    } else {
        wcscpy_s(full, _countof(full), name);
    }
    if (wcslen(full) >= capacity || wcslen(full) >= MAX_FOLDER_CHARS) return FALSE;
    if (FindFolder(full) < 0) {
        if (kind == FK_BRANCH) AddFolderExact(full, FK_BRANCH);
        else AddFolder(full);
    }
    int index = FindFolder(full);
    if (index >= 0) wcscpy_s(created, capacity, g_folders[index]);
    else wcscpy_s(created, capacity, full);
    SaveFolders();
    return TRUE;
}

/* "New group..." from the pane's dropdown: next to where the note is now. */
static BOOL PromptNewFolder(HWND owner, const WCHAR *near_folder, WCHAR *created,
                            size_t capacity)
{
    WCHAR inside[MAX_FOLDER_CHARS] = L"";
    if (near_folder && near_folder[0]) {
        if (FolderKindOf(near_folder) == FK_BRANCH) {
            wcscpy_s(inside, _countof(inside), near_folder);
        } else {
            FolderParentOf(near_folder, inside, _countof(inside));
        }
    }
    return PromptNewEntry(owner, FK_GROUP, inside, created, capacity);
}
static void OnBranchPicked(HWND owner)
{
    Note *note = g_pane_note;
    if (!g_pane_branch || !note || !NoteExists(note)) return;
    int index = (int)SendMessageW(g_pane_branch, CB_GETCURSEL, 0, 0);
    LPARAM data = SendMessageW(g_pane_branch, CB_GETITEMDATA, (WPARAM)index, 0);
    WCHAR folder[MAX_FOLDER_CHARS] = L"";
    if (data == BRANCH_PICK_NEW) {
        if (!PromptNewFolder(owner, note->folder, folder, _countof(folder))) {
            SyncBranchPicker();
            return;
        }
    } else if (data >= 0 && data < g_folder_count) {
        wcscpy_s(folder, _countof(folder), g_folders[data]);
    }
    MoveNotesToFolder(&note, 1, folder);
    SyncBranchPicker();
}

/* Put the open note's tags in the tag box (unless the user is typing there). */
static void UpdatePaneTagBox(void)
{
    SyncBranchPicker();
    if (!g_pane_tagbox || GetFocus() == g_pane_tagbox) return;
    const WCHAR *tags = g_pane_note && NoteExists(g_pane_note) ? g_pane_note->tags
                                                               : L"";
    WCHAR current[MAX_NOTE_TAGS_CHARS] = L"";
    GetWindowTextW(g_pane_tagbox, current, (int)_countof(current));
    if (wcscmp(current, tags) != 0) SetWindowTextW(g_pane_tagbox, tags);
}

/* Show when the open note's reminder goes off, next to its buttons. */
static void UpdatePaneReminder(void)
{
    UpdatePaneTagBox();
    if (!g_pane_reminder) return;
    WCHAR text[120] = L"";
    if (g_pane_note && NoteExists(g_pane_note)) {
        WCHAR when[80];
        FormatAlarmFriendly(g_pane_note, when, _countof(when));
        if (when[0]) {
            swprintf_s(text, _countof(text), L"\x23F0  Reminder: %s", when);
        } else if (g_pane_note->sealed) {
            wcscpy_s(text, _countof(text), L"\U0001F512  Locked");
        }
        if (g_pane_note->trashed_day) {
            wcscpy_s(text, _countof(text), L"\U0001F5D1  In the Trash: right-click the page to restore it");
        }
    }
    WCHAR current[120] = L"";
    GetWindowTextW(g_pane_reminder, current, (int)_countof(current));
    if (wcscmp(current, text) != 0) SetWindowTextW(g_pane_reminder, text);
}

static void LoadNoteIntoPane(Note *note, BOOL force)
{
    if (!g_pane_editor) return;
    if (!force && note == g_pane_note) return;
    /* A colour or font window is borrowing the page as its note's editor: no other note may move in. */
    if (note != g_pane_note && g_pane_note && g_pane_note->editor == g_pane_editor) return;
    if (note != g_pane_note) FlushPaneToNote();
    g_pane_note = note;
    g_pane_syncing = TRUE;
    if (note && note->sealed) {
        /* Locked: show a notice instead of the text; nothing can be typed. */
        SetWindowTextW(g_pane_editor,
                       Tr(L"\r\n   \U0001F512  This note is locked.\r\n\r\n"
                          L"   To read it, click Unlock on the Review tab and type "
                          L"your Noted password."));
        SetWindowTextW(g_pane_title, note->title[0] ? note->title : Tr(L"Locked note"));
        SendMessageW(g_pane_editor, EM_SETBKGNDCOLOR, FALSE, note->color);
        ApplyToneTo(g_pane_editor, note->color);
        SendMessageW(g_pane_editor, EM_EMPTYUNDOBUFFER, 0, 0);
        EnablePane(FALSE);
    } else if (!note || !note->editor) {
        g_pane_note = NULL;
        SetWindowTextW(g_pane_editor, L"");
        SetWindowTextW(g_pane_title, L"");
        EnablePane(FALSE);
    } else {
        MemoryStream rtf = { 0 };
        if (GetEditorRtf(note->editor, &rtf) && rtf.length > 0) {
            SetEditorRtf(g_pane_editor, rtf.data, rtf.length);
        } else {
            SetWindowTextW(g_pane_editor, L"");
        }
        free(rtf.data);
        ShowPaneTitle(note);
        SendMessageW(g_pane_editor, EM_SETBKGNDCOLOR, FALSE, note->color);
        ApplyToneTo(g_pane_editor, note->color);
        SpellSetLiveChecking(g_pane_editor, g_live_spell,
                             g_live_spell ? SpellLanguage() : NULL);
        SendMessageW(g_pane_editor, EM_SETMODIFY, FALSE, 0);
        SendMessageW(g_pane_editor, EM_EMPTYUNDOBUFFER, 0, 0);
        EnablePane(TRUE);
        ShapesPlace(g_pane_editor, note->shapes);
        EnsureRoomForShapes(note, g_pane_editor); /* shapes below the text need room to be scrolled to */
    }
    g_pane_syncing = FALSE;
    g_pane_dirty = FALSE;
    g_note_ahead = FALSE; /* the pane has just copied the note */
    {
        /* A note in the Trash can be read but not changed. */
        BOOL read_only = g_pane_note && g_pane_note->trashed_day;
        SendMessageW(g_pane_editor, EM_SETREADONLY, read_only, 0);
        SendMessageW(g_pane_title, EM_SETREADONLY, read_only, 0);
        if (g_pane_tagbox) SendMessageW(g_pane_tagbox, EM_SETREADONLY, read_only, 0);
    }
    UpdatePinButton();
    UpdatePaneReminder();
    WikiPaneLoaded();
    PaneShowSearchHit();
}

static void UpdatePaneFromSelection(void)
{
    if (!g_notebook_view || g_list_refreshing) return;
    Note *chosen[2];
    int count = CollectSelectedNotes(chosen, 2);
    if (count == 1) LoadNoteIntoPane(chosen[0], FALSE);
}

/* Called when a note's own editor changed: refresh the pane if it shows it. */
static void NoteEditorChanged(Note *note)
{
    if (!g_manager || note != g_pane_note || g_pane_syncing) return;
    if (GetFocus() == g_pane_editor) return;
    g_note_ahead = TRUE;
    SetTimer(g_manager, ID_NOTE_TO_PANE_TIMER, 400, NULL);
}

static void PaneNoteDestroyed(Note *note)
{
    if (note == g_section_note) g_section_note = NULL;
    if (note != g_pane_note) return;
    g_pane_dirty = FALSE;
    g_pane_note = NULL;
    if (g_pane_editor) {
        g_pane_syncing = TRUE;
        SetWindowTextW(g_pane_editor, L"");
        SetWindowTextW(g_pane_title, L"");
        g_pane_syncing = FALSE;
        EnablePane(FALSE);
    }
    UpdatePaneReminder();
}

static void SelectNoteInList(Note *wanted)
{
    if (!g_note_list || !wanted) return;
    int count = ListView_GetItemCount(g_note_list);
    for (int row = 0; row < count; ++row) {
        LVITEMW item = { 0 };
        item.mask = LVIF_PARAM;
        item.iItem = row;
        if (ListView_GetItem(g_note_list, &item) && (Note *)item.lParam == wanted) {
            ListView_SetItemState(g_note_list, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
            ListView_SetItemState(g_note_list, row, LVIS_SELECTED | LVIS_FOCUSED,
                                  LVIS_SELECTED | LVIS_FOCUSED);
            ListView_EnsureVisible(g_note_list, row, FALSE);
            return;
        }
    }
}

/* A new note made in the manager lives in the manager (not on the desktop)
 * until it is popped out. */
static void CreateNoteInManager(void)
{
    Note *note = CreateNote(NULL);
    if (!note) return;
    HideNote(note);
    /* The new note goes where the user is: into the picked branch, or with
     * the picked tag. */
    if (g_section_kind == SECTION_FOLDER) {
        note->page_order = NextPageOrder(g_section_tag);
        wcscpy_s(note->folder, _countof(note->folder), g_section_tag);
    } else if (g_section_kind == SECTION_TAG) {
        wcscpy_s(note->tags, _countof(note->tags), g_section_tag);
    } else if (g_section_kind == SECTION_PINNED) {
        note->pins = PIN_FLAT;
        note->pin_seq = NextPinSeq();
    } else if (g_section_kind != SECTION_RECENT) {
        g_section_kind = SECTION_ALL;
        g_section_tag[0] = L'\0';
    }
    if (!note->folder[0]) {
        /* A note always has a home: with no group picked it goes to General. */
        EnsureGeneralGroup();
        wcscpy_s(note->folder, _countof(note->folder), GENERAL_GROUP);
        note->page_order = NextPageOrder(GENERAL_GROUP);
    }
    BOOL titled = FALSE;
    g_section_note = note;
    ScheduleSave();
    RefreshNoteList();
    SelectNoteInList(note);
    LoadNoteIntoPane(note, TRUE);
    if (titled && g_pane_editor) {
        SetFocus(g_pane_editor);
    } else if (g_pane_title) {
        SetFocus(g_pane_title);
        SendMessageW(g_pane_title, EM_SETSEL, 0, -1);
    }
}

static void PopOutPaneNote(void)
{
    Note *note = g_pane_note;
    if (!note || !NoteExists(note)) return;
    if (note->sealed && (!UnlockLockedNotes(g_manager) || note->sealed)) return;
    FlushPaneToNote();
    if (note->hidden) {
        note->hidden = FALSE;
        MarkNoteModified(note);
        ScheduleSave();
    }
    ShowWindow(note->window, IsIconic(note->window) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(note->window);
    g_active_note = note;
    RefreshNoteList();
}

static void CopyFromPane(void)
{
    if (!g_pane_editor) return;
    CHARRANGE selection;
    SendMessageW(g_pane_editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    if (selection.cpMin == selection.cpMax) {
        CHARRANGE all = { 0, -1 };
        SendMessageW(g_pane_editor, EM_EXSETSEL, 0, (LPARAM)&all);
        SendMessageW(g_pane_editor, WM_COPY, 0, 0);
        SendMessageW(g_pane_editor, EM_EXSETSEL, 0, (LPARAM)&selection);
    } else {
        SendMessageW(g_pane_editor, WM_COPY, 0, 0);
    }
}

/* ---- Right-click menus in the manager ------------------------------------ */
static HMENU BuildNoteMenu(Note *note)
{
    HMENU menu = CreatePopupMenu();
    HMENU colors = CreatePopupMenu();
    HMENU opacity = CreatePopupMenu();
    HMENU reminder = CreatePopupMenu();
    if (!menu || !colors || !opacity || !reminder) {
        if (menu) DestroyMenu(menu);
        if (colors) DestroyMenu(colors);
        if (opacity) DestroyMenu(opacity);
        if (reminder) DestroyMenu(reminder);
        return NULL;
    }
    AppendMenuW(colors, MF_STRING, IDM_COLOR_CUSTOM, L"&Custom...");
    AppendColorGrid(colors, kPaperColors, IDM_SWATCH_NOTE, -1, 0);
    for (int i = 0; i < 7; ++i) {
        WCHAR label[24];
        if (i == 0) wcscpy_s(label, _countof(label), L"None (solid)");
        else swprintf_s(label, _countof(label), L"%d%%", i * 10);
        AppendMenuW(opacity, MF_STRING, IDM_OPACITY_100 + i, label);
    }
    AppendMenuW(reminder, MF_STRING, IDM_REMIND_10M, L"In 10 &minutes");
    AppendMenuW(reminder, MF_STRING, IDM_REMIND_1H, L"In 1 &hour");
    AppendMenuW(reminder, MF_STRING, IDM_REMIND_TOMORROW, L"&Tomorrow at 09:00");
    AppendMenuW(reminder, MF_STRING, IDM_REMIND_CUSTOM, L"&Custom...");
    AppendMenuW(reminder, MF_SEPARATOR, 0, NULL);
    AppendMenuW(reminder, MF_STRING, IDM_REMIND_DAILY, L"Repeat &daily");
    AppendMenuW(reminder, MF_STRING, IDM_REMIND_WEEKLY, L"Repeat &weekly");
    AppendMenuW(reminder, MF_SEPARATOR, 0, NULL);
    AppendMenuW(reminder, MF_STRING, IDM_REMIND_CLEAR, L"C&lear reminder");

    AppendMenuW(menu, MF_POPUP, (UINT_PTR)colors, L"&Colour");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)opacity, L"&Transparency");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)reminder, L"&Reminder");
    AppendMenuW(menu, MF_STRING, IDM_TAGS, L"&Tags...");
    AppendMenuW(menu, MF_STRING, IDM_HISTORY, L"Version &history...");
    AppendMenuW(menu, MF_STRING, IDM_PIN_NOTE, L"&Pin in this list");
    AppendMenuW(menu, MF_STRING, IDM_ALWAYS_ON_TOP, L"&Keep on top of other windows");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, ID_PANE_POPOUT, L"Show on the &desktop");
    AppendMenuW(menu, MF_STRING, IDM_EXPORT_NOTE, L"E&xport...");
    AppendMenuW(menu, MF_STRING, IDM_EMAIL_NOTE, L"Send as &email draft...");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, IDM_DELETE_NOTE, L"D&elete note...");
    UpdateMenuChecks(note, menu);
    UpdateMenuChecks(note, opacity);
    UpdateMenuChecks(note, reminder);
    return menu;
}

/* Links, pictures and file paths ask a question first, so they do not borrow the page for the whole command. */
static BOOL IsPaneInsert(UINT command)
{
    return command == IDM_INSERT_LINK || command == IDM_INSERT_PICTURE || command == IDM_INSERT_FILE;
}

static void InsertOnPage(Note *note, UINT command)
{
    FlushPaneToNote();
    g_insert_in_pane = TRUE;
    HandleEditorCommand(note, command);
    g_insert_in_pane = FALSE;
    if (NoteExists(note) && note == g_pane_note) SetFocus(g_pane_editor);
}

/* Commands that only change the text around the cursor. */
static BOOL IsInPlaceCommand(UINT command)
{
    if (command >= IDM_SWATCH_TEXT && command < IDM_SWATCH_HIGHLIGHT + COLOR_GRID) return TRUE;
    if (command >= IDM_INSERT_SEPARATOR && command <= IDM_HIGHLIGHT_RECENT_LAST) return TRUE;
    if (command >= IDM_LIST_123 && command <= IDM_LIST_OFF) return TRUE;
    switch (command) {
    case IDM_PASTE_PLAIN:
    case IDM_WIKI_WRAP:
        return TRUE;
    default:
        return FALSE;
    }
}
static BOOL IsNoteLevelCommand(UINT command)
{
    if (command == IDM_WIKI_WRAP) return FALSE; /* a text edit, not a note setting */
    if (command >= IDM_LIST_123 && command <= IDM_LIST_OFF) return FALSE; /* so are the list kinds */
    if (command >= IDM_TABLE_ROW_ABOVE && command <= IDM_TABLE_IMPORT) return FALSE; /* table edits run on the text */
    if (command >= IDM_SWATCH_TEXT && command < IDM_SWATCH_HIGHLIGHT + COLOR_GRID) return FALSE; /* the text too */
    return command >= 2001 || command == ID_PANE_POPOUT ||
           (command >= IDM_DELETE_NOTE && command <= IDM_COLOR_CUSTOM);
}

static void RunNoteMenuCommand(Note *note, UINT command)
{
    if (!note || !NoteExists(note)) return;
    FlushPaneToNote();
    if (command == ID_PANE_POPOUT) {
        LoadNoteIntoPane(note, FALSE);
        PopOutPaneNote();
        return;
    }
    g_command_note = note;
    HandleCommand(g_manager, command);
    g_command_note = NULL;
    if (NoteExists(note) && note == g_pane_note) {
        LoadNoteIntoPane(note, TRUE);
    }
    RefreshNoteList();
}

/* Right-click in the pane: the same text-editing menu a sticky note has, plus
 * the note's own settings. Commands run on the note's real editor (the pane
 * is copied across first and reloaded afterwards), so links and formatting
 * behave exactly as they do on the desktop. */
#define IS_WORD_CHAR(c) (iswalpha(c) || (c) == L'\'' || (c) == 0x2019)

/* The word around a character position, for spelling suggestions. */
static BOOL PaneWordAt(HWND editor, LONG at, CHARRANGE *range, WCHAR *word,
                       size_t capacity)
{
    if (at < 0) return FALSE;
    LONG from = at > 40 ? at - 40 : 0;
    WCHAR buffer[96] = { 0 };
    LONG got = TableTextRange(editor, from, from + 80, buffer);
    if (got <= 0) return FALSE;
    LONG i = at - from;
    if (i >= got) i = got - 1;
    if (!IS_WORD_CHAR(buffer[i])) {
        if (i > 0 && IS_WORD_CHAR(buffer[i - 1])) --i;
        else return FALSE;
    }
    LONG start = i, end = i;
    while (start > 0 && IS_WORD_CHAR(buffer[start - 1])) --start;
    while (end < got && IS_WORD_CHAR(buffer[end])) ++end;
    while (start < end && !iswalpha(buffer[start])) ++start;
    while (end > start && !iswalpha(buffer[end - 1])) --end;
    if (end - start < 2 || (size_t)(end - start) >= capacity) return FALSE;
    wmemcpy(word, buffer + start, (size_t)(end - start));
    word[end - start] = L'\0';
    range->cpMin = from + start;
    range->cpMax = from + end;
    return TRUE;
}

#define ID_SPELL_SUGGESTION 3950
#define ID_SPELL_IGNORE 3960
#define ID_SPELL_ADD 3961

/* A right-click in a table cell works on that cell: the text control leaves the cursor where it was, so the
 * table commands in the menu would otherwise change the cell the cursor was last in (or none). */
static void PlaceCaretInClickedTable(HWND editor, POINT screen_point)
{
    POINT client = screen_point;
    ScreenToClient(editor, &client);
    LRESULT hit = SendMessageW(editor, EM_CHARFROMPOS, 0, (LPARAM)&client);
    if (hit < 0 || !TableAt(editor, (LONG)hit, NULL, NULL, NULL, NULL, NULL, NULL)) return;
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    if (selection.cpMin != selection.cpMax && hit >= selection.cpMin && hit <= selection.cpMax) return;
    CHARRANGE at = { (LONG)hit, (LONG)hit };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&at);
}

/* The text control corrupts a table with merged cells when one of its column edges is dragged (it shows its own
 * resize cursor there). So that drag is done here instead: the grab is caught, the edge follows the pointer, and on
 * release the table's column widths are rewritten. Returns TRUE if the message was used; *changed if the table moved. */
static struct { BOOL active; HWND editor; long edge; LONG cp; int start_x; } g_edge_drag;

static BOOL MergedBorderDrag(HWND editor, UINT message, LPARAM lparam, BOOL *changed)
{
    if (changed) *changed = FALSE;
    if (message == WM_LBUTTONDOWN) {
        HCURSOR now = GetCursor();
        static const LPCWSTR plain[] = { IDC_IBEAM, IDC_ARROW, IDC_HAND, IDC_CROSS, IDC_SIZEALL, IDC_SIZEWE, IDC_SIZENS, IDC_SIZENWSE, IDC_SIZENESW, IDC_WAIT, IDC_APPSTARTING, IDC_NO };
        BOOL resize_shown = TRUE; /* the control's own pointer for a column edge */
        for (size_t i = 0; i < sizeof(plain) / sizeof(plain[0]); ++i)
            if (now == LoadCursorW(NULL, plain[i])) resize_shown = FALSE;
        POINT click = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        LRESULT hit = SendMessageW(editor, EM_CHARFROMPOS, 0, (LPARAM)&click);
        if (hit < 0 || !TableHasMerges(editor, (LONG)hit)) return FALSE;
        long edge = 0;
        LONG cp = 0;
        /* The pointer does not always change over a divider of a split row: a click right on one grabs it too
         * (closer than the text starts, so a click in a cell still puts the cursor there). */
        if (!resize_shown) {
            if (!TableEdgeNear(editor, click.x, click.y, 3.5, &edge, &cp)) return FALSE;
        } else if (!TableEdgeAtPoint(editor, click.x, click.y, &edge, &cp)) {
            ShowStatusMessage(L"Couldn't grab that column edge: try right-click > Table > Fit table to page width.");
            return TRUE;
        }
        g_edge_drag.active = TRUE;
        g_edge_drag.editor = editor;
        g_edge_drag.edge = edge;
        g_edge_drag.cp = cp;
        g_edge_drag.start_x = click.x;
        SetCapture(editor);
        SetCursor(LoadCursorW(NULL, IDC_SIZEWE));
        return TRUE;
    }
    if (!g_edge_drag.active || g_edge_drag.editor != editor) return FALSE;
    if (message == WM_MOUSEMOVE || message == WM_SETCURSOR) {
        SetCursor(LoadCursorW(NULL, IDC_SIZEWE));
        return TRUE;
    }
    if (message == WM_LBUTTONUP) {
        g_edge_drag.active = FALSE;
        ReleaseCapture();
        HDC dc = GetDC(NULL);
        int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
        if (dc) ReleaseDC(NULL, dc);
        long delta = (long)((long long)(GET_X_LPARAM(lparam) - g_edge_drag.start_x) * 1440 / (dpi > 0 ? dpi : 96));
        if (delta && TableMoveEdge(editor, g_edge_drag.cp, g_edge_drag.edge, delta) && changed) *changed = TRUE;
        return TRUE;
    }
    if (message == WM_CAPTURECHANGED) {
        g_edge_drag.active = FALSE;
    }
    return FALSE;
}

static void ShowPaneContextMenu(HWND editor, LPARAM lparam)
{
    Note *note = g_pane_note;
    if (!note || !NoteExists(note) || !note->editor) return;
    POINT point = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
    BOOL from_keyboard = point.x == -1 && point.y == -1;
    if (from_keyboard) {
        GetCaretPos(&point);
        ClientToScreen(editor, &point);
    }
    if (note->trashed_day) {
        ShowTrashMenu(note, point);
        return;
    }
    SetFocus(editor);
    if (!from_keyboard && ShowPictureContextMenu(note, editor, point)) return; /* right-click on a picture */
    if (!from_keyboard && !note->sealed) PlaceCaretInClickedTable(editor, point);

    /* Spelling suggestions for the word under the pointer. */
    WCHAR suggestions[6][64];
    int suggestion_count = 0;
    WCHAR word[64] = L"";
    CHARRANGE word_range = { 0, 0 };
    if (g_live_spell) {
        LONG at;
        if (from_keyboard) {
            CHARRANGE selection;
            SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
            at = selection.cpMin;
        } else {
            POINT client = point;
            ScreenToClient(editor, &client);
            at = (LONG)SendMessageW(editor, EM_CHARFROMPOS, 0, (LPARAM)&client);
        }
        if (PaneWordAt(editor, at, &word_range, word, _countof(word))) {
            suggestion_count = SpellSuggest(SpellLanguage(), word, suggestions,
                                            (int)_countof(suggestions));
        }
    }

    HWND real_editor = note->editor;
    note->editor = editor; /* so the menu reflects the pane's selection */
    HMENU menu = CreateEditorContextMenu(note);
    note->editor = real_editor;
    if (!menu) return;
    if (suggestion_count > 0) {
        UINT position = 0;
        if (suggestions[0][0]) {
            for (int i = 0; i < suggestion_count; ++i) {
                InsertMenuW(menu, position++, MF_BYPOSITION | MF_STRING,
                            ID_SPELL_SUGGESTION + i, suggestions[i]);
            }
            SetMenuDefaultItem(menu, ID_SPELL_SUGGESTION, FALSE);
        } else {
            InsertMenuW(menu, position++, MF_BYPOSITION | MF_STRING | MF_GRAYED, 0,
                        L"(no spelling suggestions)");
        }
        InsertMenuW(menu, position++, MF_BYPOSITION | MF_STRING, ID_SPELL_IGNORE,
                    L"Ignore this word");
        InsertMenuW(menu, position++, MF_BYPOSITION | MF_STRING, ID_SPELL_ADD,
                    L"Add to dictionary");
        InsertMenuW(menu, position, MF_BYPOSITION | MF_SEPARATOR, 0, NULL);
    }
    HMENU note_menu = BuildNoteMenu(note);
    if (note_menu) {
        AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
        AppendMenuW(menu, MF_POPUP, (UINT_PTR)note_menu, L"Note s&ettings");
    }
    UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, point.x,
                                  point.y, 0, g_manager, NULL);
    DestroyMenu(menu);
    if (!command) return;

    if (command >= ID_SPELL_SUGGESTION &&
        command < ID_SPELL_SUGGESTION + (UINT)suggestion_count) {
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&word_range);
        SendMessageW(editor, EM_REPLACESEL, TRUE,
                     (LPARAM)suggestions[command - ID_SPELL_SUGGESTION]);
        MarkPaneEdited();
        return;
    }
    if (command == ID_SPELL_IGNORE || command == ID_SPELL_ADD) {
        if (command == ID_SPELL_IGNORE) SpellIgnoreWord(SpellLanguage(), word);
        else SpellAddWord(SpellLanguage(), word);
        BOOL was = g_pane_syncing;
        g_pane_syncing = TRUE;
        SpellSetLiveChecking(editor, TRUE, SpellLanguage()); /* redraw squiggles */
        g_pane_syncing = was;
        return;
    }

    if (command == IDM_EMOJI_PICKER) {
        OpenEmojiPicker(note, editor);
        return;
    }
    if (IsNoteLevelCommand(command)) {
        RunNoteMenuCommand(note, command);
        return;
    }
    if (command == IDM_COPY || command == IDM_SELECT_ALL) {
        /* nothing changes: done right here, without the trip through the note's own editor and back */
        if (command == IDM_COPY) SendMessageW(editor, WM_COPY, 0, 0);
        else SendMessageW(editor, EM_SETSEL, 0, -1);
        return;
    }
    /* Tables are sized to the editor they are made in, and the note's own editor is as narrow as its pop-out
     * window: table commands, and pasting cells, are done in the pane itself. */
    if (!note->sealed && command >= IDM_TABLE_ROW_ABOVE && command <= IDM_TABLE_IMPORT) {
        if (RunTableCommand(g_manager, editor, command) && NoteExists(note)) FindEditorChanged(editor);
        return;
    }
    if (!note->sealed && (command == IDM_CUT || command == IDM_PASTE)) {
        /* as Ctrl+X and Ctrl+V do: the page handles its own links, and Ctrl+Z can take it back */
        SendMessageW(editor, command == IDM_CUT ? WM_CUT : WM_PASTE, 0, 0);
        if (command == IDM_PASTE) FindEditorChanged(editor);
        SetFocus(editor);
        return;
    }
    /* Formatting and clipboard commands work on the pane itself, as the ribbon's do: going through the
     * note's own editor means reloading the pane, which throws away what Ctrl+Z could take back. */
    if (!note->sealed && IsInPlaceCommand(command)) {
        ClearLinkHover(note);
        note->editor = editor;
        HandleEditorCommand(note, command);
        if (NoteExists(note)) note->editor = real_editor;
        if (NoteExists(note) && note == g_pane_note) {
            MarkPaneEdited();
            SetFocus(editor);
        }
        return;
    }
    if (!note->sealed && IsPaneInsert(command)) {
        InsertOnPage(note, command);
        return;
    }
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    POINT scroll = { 0, 0 };
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    FlushPaneToNote();
    SendMessageW(real_editor, EM_EXSETSEL, 0, (LPARAM)&selection);
    HandleEditorCommand(note, command);
    if (NoteExists(note) && note == g_pane_note) {
        SendMessageW(real_editor, EM_EXGETSEL, 0, (LPARAM)&selection);
        LoadNoteIntoPane(note, TRUE);
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&selection);
        SetFocus(editor);
        SendMessageW(editor, EM_SETSCROLLPOS, 0, (LPARAM)&scroll); /* the reload must not move the page */
    }
}
/* Red wavy underlines under misspelled words in the visible part of the
 * pane, drawn after RichEdit paints. The word being typed is left alone. */
/* While one frame is painted off-screen, the overlays (rules, shapes, squiggles) draw into this
 * copy instead of onto the window, so nothing flickers. */
static HDC g_paint_dc;

static HDC OverlayDC(HWND editor, BOOL *owned)
{
    if (g_paint_dc) {
        *owned = FALSE;
        return g_paint_dc;
    }
    *owned = TRUE;
    return GetDC(editor);
}

static void DrawSpellingSquiggles(HWND editor)
{
    if (!g_live_spell || !g_pane_note || g_pane_note->sealed ||
        !IsWindowEnabled(editor)) {
        return;
    }
    RECT client;
    GetClientRect(editor, &client);
    POINTL top_left = { 0, 0 }, bottom_right = { client.right, client.bottom };
    LONG first = (LONG)SendMessageW(editor, EM_CHARFROMPOS, 0, (LPARAM)&top_left);
    LONG last = (LONG)SendMessageW(editor, EM_CHARFROMPOS, 0, (LPARAM)&bottom_right);
    first = first > 40 ? first - 40 : 0;
    last += 40;
    if (last - first > 20000) last = first + 20000;
    if (last <= first) return;
    WCHAR *text = (WCHAR *)calloc((size_t)(last - first) + 2, sizeof(WCHAR));
    if (!text) return;
    LONG got = TableTextRange(editor, first, last, text);
    LONG starts[200], lengths[200];
    int count = got > 0 ? SpellFindErrors(SpellLanguage(), text, starts, lengths, 200)
                        : 0;
    free(text);
    if (count <= 0) return;

    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    /* Code blocks (the Code window) are not prose: leave them alone. The font of each
     * misspelling is read by selecting it for a moment, with the control frozen. */
    BOOL in_code[200] = { FALSE };
    /* Selecting a word to read its font would also move the real selection, and put it back as a plain start-to-end
     * range: a selection made backwards (dragged from its end to its start) would lose its anchor, and a drag
     * in progress would be broken by every repaint. So the font is only read while nothing is selected. */
    BOOL nothing_selected = selection.cpMin == selection.cpMax && !(GetKeyState(VK_LBUTTON) & 0x8000);
    if (nothing_selected) {
        DWORD mask = (DWORD)SendMessageW(editor, EM_SETEVENTMASK, 0, 0);
        SendMessageW(editor, WM_SETREDRAW, FALSE, 0);
        POINT scroll = { 0, 0 };
        SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
        for (int i = 0; i < count; ++i) {
            CHARRANGE probe = { first + starts[i], first + starts[i] + 1 };
            SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&probe);
            CHARFORMAT2W face = { 0 };
            face.cbSize = sizeof(face);
            SendMessageW(editor, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&face);
            in_code[i] = _wcsicmp(face.szFaceName, L"Consolas") == 0;
        }
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&selection);
        SendMessageW(editor, EM_SETSCROLLPOS, 0, (LPARAM)&scroll);
        SendMessageW(editor, WM_SETREDRAW, TRUE, 0);
        SendMessageW(editor, EM_SETEVENTMASK, 0, (LPARAM)mask);
        ValidateRect(editor, NULL); /* looks exactly as it did, so nothing to repaint */
    }
    SendMessageW(editor, EM_GETCHARFORMAT, SCF_DEFAULT, (LPARAM)&format);
    int fallback_height = (int)(format.yHeight * 96 / 1440 * 13 / 10) + 2;
    BOOL dc_owned = FALSE;
    HDC dc = OverlayDC(editor, &dc_owned);
    if (!dc) return;
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(222, 30, 30));
    HGDIOBJ old_pen = SelectObject(dc, pen);
    for (int i = 0; i < count; ++i) {
        LONG start = first + starts[i], end = start + lengths[i];
        if (in_code[i]) continue;
        if (selection.cpMin == selection.cpMax && selection.cpMin >= start &&
            selection.cpMin <= end) {
            continue; /* still being typed */
        }
        POINTL from = { 0, 0 }, to = { 0, 0 };
        SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&from, start);
        SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&to, end);
        LONG line = (LONG)SendMessageW(editor, EM_EXLINEFROMCHAR, 0, start);
        LONG next_start = (LONG)SendMessageW(editor, EM_LINEINDEX, line + 1, 0);
        int baseline = from.y + fallback_height - 3;
        if (next_start > start) {
            POINTL next = { 0, 0 };
            SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&next, next_start);
            if (next.y > from.y) baseline = next.y - 2;
        }
        if (to.y != from.y || to.x <= from.x) to.x = client.right - 4;
        if (baseline < 0 || from.y > client.bottom) continue;
        POINT wave[512];
        int points = 0;
        for (LONG x = from.x; x <= to.x && points < 512; x += 2) {
            wave[points].x = x;
            wave[points].y = baseline + ((points & 1) ? 0 : 2);
            ++points;
        }
        if (points > 1) Polyline(dc, wave, points);
    }
    SelectObject(dc, old_pen);
    DeleteObject(pen);
    if (dc_owned) ReleaseDC(editor, dc);
}

/* A shape that hangs below the last line of the text cannot be scrolled to (the text sets how far a note
 * scrolls). Empty lines are added at the end, as many as it takes for the page to reach below the lowest
 * shape, so the whole note can always be scrolled and seen. */
static void EnsureRoomForShapes(Note *note, HWND editor)
{
    if (!note || !editor || note->sealed || g_loading) return;
    int bottom = ShapesLowestBottom(note->shapes);
    if (bottom <= 0) return;
    GETTEXTLENGTHEX query = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    LONG length = (LONG)SendMessageW(editor, EM_GETTEXTLENGTHEX, (WPARAM)&query, 0);
    if (length < 0) return;
    POINT scroll = { 0, 0 };
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    POINTL end = { 0, 0 };
    SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&end, length);
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    SendMessageW(editor, EM_GETCHARFORMAT, SCF_DEFAULT, (LPARAM)&format);
    int line = format.yHeight > 0 ? (int)(format.yHeight * 96 / 1440 * 13 / 10) + 2 : 22;
    if (line < 14) line = 14;
    int content_bottom = scroll.y + (int)end.y + line;
    int need = bottom + 24 - content_bottom;
    if (need <= 0) return;
    int lines = (need + line - 1) / line;
    if (lines > 300) lines = 300;
    WCHAR *breaks = (WCHAR *)calloc((size_t)lines + 1, sizeof(WCHAR));
    if (!breaks) return;
    for (int i = 0; i < lines; ++i) breaks[i] = L'\r';
    DWORD mask = (DWORD)SendMessageW(editor, EM_SETEVENTMASK, 0, 0);
    CHARRANGE saved;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&saved);
    CHARRANGE at = { length, length };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&at);
    SendMessageW(editor, EM_REPLACESEL, FALSE, (LPARAM)breaks);
    if (saved.cpMin == saved.cpMax) SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&saved); /* a caret goes back; a selection is left as it is */
    SendMessageW(editor, EM_SETSCROLLPOS, 0, (LPARAM)&scroll);
    SendMessageW(editor, EM_SETEVENTMASK, 0, (LPARAM)mask);
    free(breaks);
    if (editor == g_pane_editor) MarkPaneEdited();
    else {
        MarkNoteModified(note);
        ScheduleSave();
    }
}

/* A shape was deleted or moved up: the empty lines that were added so it could be scrolled to are taken
 * out again, down to what the remaining shapes need. */
static void TrimRoomAfterShapes(Note *note, HWND editor, int bottom)
{
    if (!note || !editor || note->sealed || g_loading || !IsWindowVisible(editor)) return;
    GETTEXTLENGTHEX query = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    LONG length = (LONG)SendMessageW(editor, EM_GETTEXTLENGTHEX, (WPARAM)&query, 0);
    if (length < 2) return;
    WCHAR tail[402] = { 0 };
    LONG from = length > 400 ? length - 400 : 0;
    TEXTRANGEW range = { { from, length }, tail };
    LONG got = (LONG)SendMessageW(editor, EM_GETTEXTRANGE, 0, (LPARAM)&range);
    LONG run = 0;
    while (run < got && tail[got - 1 - run] == L'\r') ++run;
    if (run < 2) return;
    POINT scroll = { 0, 0 };
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    LONG cut = length - run + 1; /* one empty line stays */
    if (bottom > 0) {
        for (; cut < length; ++cut) {
            POINTL at = { 0, 0 };
            SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&at, cut);
            if (at.y + scroll.y > bottom + 24) break;
        }
    }
    if (cut >= length) return;
    DWORD mask = (DWORD)SendMessageW(editor, EM_SETEVENTMASK, 0, 0);
    CHARRANGE saved;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&saved);
    CHARRANGE extra = { cut, length };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&extra);
    SendMessageW(editor, EM_REPLACESEL, FALSE, (LPARAM)L"");
    if (saved.cpMin > cut) saved.cpMin = cut;
    if (saved.cpMax > cut || saved.cpMax < 0) saved.cpMax = cut;
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&saved);
    SendMessageW(editor, EM_SETEVENTMASK, 0, (LPARAM)mask);
    InvalidateRect(editor, NULL, TRUE);
}

/* editor: the one the shape was touched in. The same note can be open in the main window and popped
 * out; the change (and its wrapping) is copied from that one to the other, never the other way round. */
static void ShapesChanged(Note *note, HWND editor)
{
    if (!note) return;
    BOOL in_pane = editor && editor == g_pane_editor && note == g_pane_note;
    int bottom = ShapesLowestBottom(note->shapes);
    if (!ShapesDragging()) {
        if (bottom < note->room_bottom - 20) TrimRoomAfterShapes(note, in_pane ? g_pane_editor : note->editor, bottom);
        note->room_bottom = bottom;
    }
    EnsureRoomForShapes(note, in_pane ? g_pane_editor : note->editor);
    MarkNoteModified(note);
    ScheduleSave();
    if (in_pane) MarkPaneEdited(); /* wrapping changed the text's formatting */
    else NoteEditorChanged(note);
    if (note->editor) InvalidateRect(note->editor, NULL, FALSE);
    if (note == g_pane_note && g_pane_editor) InvalidateRect(g_pane_editor, NULL, FALSE);
}

/* A divider is a paragraph made only of U+2500 (the character the old divider was
 * made of). The editor paints that text; this paints a line over it that runs from one
 * side of the note to the other, whatever the width of the note. */
static void DrawRules(HWND editor)
{
    RECT client;
    GetClientRect(editor, &client);
    if (client.right < 40) return;
    POINTL top_left = { 0, 0 }, bottom_right = { client.right, client.bottom };
    LONG first = (LONG)SendMessageW(editor, EM_CHARFROMPOS, 0, (LPARAM)&top_left);
    LONG last = (LONG)SendMessageW(editor, EM_CHARFROMPOS, 0, (LPARAM)&bottom_right);
    first = first > 200 ? first - 200 : 0;
    last += 200;
    if (last - first > 20000) last = first + 20000;
    if (last <= first) return;
    WCHAR *text = (WCHAR *)calloc((size_t)(last - first) + 2, sizeof(WCHAR));
    if (!text) return;
    LONG got = TableTextRange(editor, first, last, text);
    GETTEXTLENGTHEX query = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    LONG whole = (LONG)SendMessageW(editor, EM_GETTEXTLENGTHEX, (WPARAM)&query, 0);
    HDC dc = NULL;
    BOOL rules_dc_owned = FALSE;
    HPEN pen = NULL;
    LONG i = 0;
    while (i < got) {
        BOOL starts = (i == 0 && first == 0) || (i > 0 && text[i - 1] == L'\r');
        LONG j = i;
        if (starts) {
            while (j < got && text[j] == 0x2500) ++j;
            BOOL ends = j < got ? text[j] == L'\r' : first + got >= whole;
            if (j > i && ends) {
                POINTL from = { 0, 0 }, to = { 0, 0 };
                SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&from, first + i);
                SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&to, first + j);
                LONG line = (LONG)SendMessageW(editor, EM_EXLINEFROMCHAR, 0, first + i);
                LONG next_start = (LONG)SendMessageW(editor, EM_LINEINDEX, line + 1, 0);
                int height = 18;
                if (next_start > first + i) {
                    POINTL next = { 0, 0 };
                    SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&next, next_start);
                    if (next.y > from.y) height = next.y - from.y;
                }
                if (to.y != from.y || to.x <= from.x) to.x = client.right - from.x;
                if (from.y + height >= 0 && from.y <= client.bottom) {
                    if (!dc) {
                        dc = OverlayDC(editor, &rules_dc_owned);
                        if (!dc) break;
                        int dpi = GetDeviceCaps(dc, LOGPIXELSY);
                        int thick = dpi > 96 ? dpi * 3 / 96 : 3;
                        LOGBRUSH brush = { BS_SOLID, RGB(126, 87, 194), 0 };
                        pen = ExtCreatePen(PS_GEOMETRIC | PS_SOLID | PS_ENDCAP_FLAT, (DWORD)thick, &brush, 0, NULL);
                    }
                    /* hide the characters, then draw the line */
                    RECT text_area = client;
                    SendMessageW(editor, EM_GETRECT, 0, (LPARAM)&text_area);
                    /* the paper colour, taken from a few spots in the row in case one is not
                     * readable (a scroll bar or another window over it) */
                    COLORREF back = CLR_INVALID;
                    {
                        /* Near the top of the row: the middle is where the line itself is drawn, and reading
                         * it back on a repaint would fill the whole row with the line's colour. */
                        int probe_y = from.y + 1 >= 0 ? from.y + 1 : from.y + height - 2;
                        int probe_x[] = { client.right - 2, text_area.right - 8, text_area.right / 2,
                                          to.x + 12, text_area.left + 1 };
                        for (int k = 0; k < 5 && back == CLR_INVALID; ++k) {
                            if (probe_x[k] > 0 && probe_x[k] < client.right) {
                                back = GetPixel(dc, probe_x[k], probe_y);
                            }
                        }
                    }
                    if (back != CLR_INVALID) {
                        /* the whole row, edge to edge: the glyph's ends and its under-hang used to
                         * peek out beside the line as a second, shorter stroke */
                        HBRUSH wipe = CreateSolidBrush(back);
                        int wipe_left = from.x - 4 < text_area.left ? from.x - 4 : text_area.left;
                        int wipe_right = to.x + 4 > text_area.right ? to.x + 4 : text_area.right;
                        /* Stay inside the divider's own row when text follows, or its top gets cut off. */
                        int under = next_start > first + i ? 0 : 8;
                        RECT glyphs = { wipe_left, from.y, wipe_right, from.y + height + under };
                        FillRect(dc, &glyphs, wipe);
                        DeleteObject(wipe);
                    }
                    int y = from.y + height / 2;
                    int left = text_area.left + 2, right = text_area.right - 2;
                    if (right > left && pen) {
                        HGDIOBJ old = SelectObject(dc, pen);
                        MoveToEx(dc, left, y, NULL);
                        LineTo(dc, right, y);
                        SelectObject(dc, old);
                    }
                }
            }
        }
        while (j < got && text[j] != L'\r') ++j;
        i = j + 1;
    }
    if (pen) DeleteObject(pen);
    if (dc && rules_dc_owned) ReleaseDC(editor, dc);
    free(text);
}

/* One frame of an editor, drawn off-screen and copied to the window in a single step. Used while a
 * shape is being moved, when repainting the text and then the shapes on the screen would flicker. */
/* While a shape is dragged, the text under it does not change, so it is drawn once into this picture
 * and each frame only copies it and draws the moving shape on top (re-rendering the text and big
 * pictures on every mouse move is what made the screen flicker). */
static HBITMAP g_text_cache;
static HWND g_text_cache_editor;
static int g_text_cache_w, g_text_cache_h;
static POINT g_text_cache_scroll;

static void DropTextCache(void)
{
    if (g_text_cache) DeleteObject(g_text_cache);
    g_text_cache = NULL;
    g_text_cache_editor = NULL;
}

static BOOL PaintEditorBuffered(HWND editor, ShapeSet *shapes, BOOL squiggles)
{
    RECT client;
    GetClientRect(editor, &client);
    int w = client.right, h = client.bottom;
    if (w < 8 || h < 8) return FALSE;
    PAINTSTRUCT ps;
    HDC window_dc = BeginPaint(editor, &ps);
    HDC memory = window_dc ? CreateCompatibleDC(window_dc) : NULL;
    HBITMAP bitmap = memory ? CreateCompatibleBitmap(window_dc, w, h) : NULL;
    BOOL done = FALSE;
    if (memory && bitmap) {
        HGDIOBJ old = SelectObject(memory, bitmap);
        POINT scroll = { 0, 0 };
        SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
        if (!g_text_cache || g_text_cache_editor != editor || g_text_cache_w != w || g_text_cache_h != h ||
            g_text_cache_scroll.y != scroll.y) {
            DropTextCache();
            g_text_cache = CreateCompatibleBitmap(window_dc, w, h);
            HDC cache_dc = g_text_cache ? CreateCompatibleDC(window_dc) : NULL;
            if (cache_dc) {
                HGDIOBJ cache_old = SelectObject(cache_dc, g_text_cache);
                DefSubclassProc(editor, WM_PRINTCLIENT, (WPARAM)cache_dc, PRF_CLIENT | PRF_ERASEBKGND);
                SelectObject(cache_dc, cache_old);
                DeleteDC(cache_dc);
                g_text_cache_editor = editor;
                g_text_cache_w = w;
                g_text_cache_h = h;
                g_text_cache_scroll = scroll;
            } else {
                DropTextCache();
            }
        }
        if (g_text_cache) {
            HDC cache_dc = CreateCompatibleDC(window_dc);
            HGDIOBJ cache_old = cache_dc ? SelectObject(cache_dc, g_text_cache) : NULL;
            if (cache_dc) BitBlt(memory, 0, 0, w, h, cache_dc, 0, 0, SRCCOPY);
            if (cache_dc) {
                SelectObject(cache_dc, cache_old);
                DeleteDC(cache_dc);
            }
        } else {
            DefSubclassProc(editor, WM_PRINTCLIENT, (WPARAM)memory, PRF_CLIENT | PRF_ERASEBKGND);
        }
        g_paint_dc = memory;
        DrawRules(editor);
        ShapesPaintDC(editor, shapes, memory);
        if (squiggles) DrawSpellingSquiggles(editor);
        g_paint_dc = NULL;
        BitBlt(window_dc, 0, 0, w, h, memory, 0, 0, SRCCOPY);
        SelectObject(memory, old);
        done = TRUE;
    }
    if (bitmap) DeleteObject(bitmap);
    if (memory) DeleteDC(memory);
    EndPaint(editor, &ps);
    return done;
}

/* Checklist boxes and custom links in the pane behave like the sticky note. */
/* ---- Wiki links: [[Note title]] ------------------------------------------
 * Typing [[ in a note opens a picker of your notes; choosing one writes
 * [[Title]]. A link is plain text, so it is found again by reading the text:
 * clicking it opens the note with that title (or creates it when it does not
 * exist yet), every note shows which other notes link to it, and renaming a
 * note rewrites the links that point to it. The colour (blue = the note
 * exists, amber = it does not) is cosmetic and is refreshed after changes.
 */
#define ID_WIKI_STYLE_TIMER 9
#define ID_BACKLINKS 1870
#define ID_BACKLINK_LABEL 1871
#define WIKI_MAX_MATCHES 8
#define WIKI_NAV_DEPTH 32
#define WIKI_MAX_LINE 3000

typedef struct {
    LONG start;       /* index of the first "[" */
    LONG end;         /* index just after the closing "]]" */
    LONG title_start; /* trimmed title inside the brackets */
    LONG title_end;
} WikiSpan;

static HWND g_backlinks;
static HWND g_backlink_label;
static int g_backlink_count;
static HWND g_wiki_picker;
static HWND g_wiki_editor;
static Note *g_wiki_owner;
static LONG g_wiki_open_start;
static Note *g_wiki_matches[WIKI_MAX_MATCHES];
static int g_wiki_match_count;
static BOOL g_wiki_swallow_char;
static BOOL g_wiki_pane_dirty;
static Note *g_nav_history[WIKI_NAV_DEPTH];
static int g_nav_count;
static WCHAR g_title_before_edit[MAX_NOTE_TITLE_CHARS];

static void WikiScheduleStyle(void)
{
    if (g_manager) SetTimer(g_manager, ID_WIKI_STYLE_TIMER, 450, NULL);
}

/* After a title or the set of notes changed: re-colour every note's links. */
static void WikiRestyleAllSoon(void)
{
    for (Note *note = g_notes; note; note = note->next) note->wiki_dirty = TRUE;
    g_wiki_pane_dirty = TRUE;
    WikiScheduleStyle();
}

static WCHAR *WikiText(HWND editor, LONG *length)
{
    GETTEXTLENGTHEX request = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    LRESULT total = SendMessageW(editor, EM_GETTEXTLENGTHEX, (WPARAM)&request, 0);
    if (total < 0 || total > MAX_TEXT_CHARS) return NULL;
    WCHAR *text = (WCHAR *)calloc((size_t)total + 1, sizeof(WCHAR));
    if (!text) return NULL;
    LRESULT copied = TableTextRange(editor, 0, (LONG)total, text);
    if (copied < 0 || copied > total) {
        free(text);
        return NULL;
    }
    text[copied] = L'\0';
    *length = (LONG)copied;
    return text;
}

/* Is there a [[...]] starting exactly at text[i]? */
static BOOL WikiMatchAt(const WCHAR *text, LONG length, LONG i, WikiSpan *span)
{
    if (i + 4 > length || text[i] != L'[' || text[i + 1] != L'[') return FALSE;
    LONG j = i + 2;
    LONG bar = -1;
    while (j + 1 < length) {
        WCHAR c = text[j];
        if (c == L']') {
            if (text[j + 1] == L']') break;
            return FALSE;
        }
        if (c == L'[' || c == L'\r' || c == L'\n' || c == 0x0B) return FALSE;
        if (c == L'|' && bar < 0) bar = j;
        if (j - i > MAX_NOTE_TITLE_CHARS + 8) return FALSE;
        ++j;
    }
    if (j + 1 >= length || text[j] != L']' || text[j + 1] != L']') return FALSE;
    LONG title_start = i + 2;
    LONG title_end = bar >= 0 ? bar : j;
    while (title_start < title_end && iswspace(text[title_start])) ++title_start;
    while (title_end > title_start && iswspace(text[title_end - 1])) --title_end;
    if (title_end <= title_start) return FALSE;
    span->start = i;
    span->end = j + 2;
    span->title_start = title_start;
    span->title_end = title_end;
    return TRUE;
}

static void WikiSpanTitle(const WCHAR *text, const WikiSpan *span, WCHAR *title,
                          size_t capacity)
{
    size_t length = (size_t)(span->title_end - span->title_start);
    if (length >= capacity) length = capacity - 1;
    wmemcpy(title, text + span->title_start, length);
    title[length] = L'\0';
}

/* The link under character position `position`, found by reading only that
 * line. The span is returned in whole-document positions. */
static BOOL WikiLinkAt(HWND editor, LONG position, WikiSpan *span, WCHAR *title,
                       size_t capacity)
{
    if (position < 0) return FALSE;
    LONG line = (LONG)SendMessageW(editor, EM_EXLINEFROMCHAR, 0, position);
    LONG start = (LONG)SendMessageW(editor, EM_LINEINDEX, (WPARAM)line, 0);
    LONG length = (LONG)SendMessageW(editor, EM_LINELENGTH, (WPARAM)start, 0);
    if (start < 0 || length < 4 || length > WIKI_MAX_LINE) return FALSE;
    WCHAR *text = (WCHAR *)calloc((size_t)length + 1, sizeof(WCHAR));
    if (!text) return FALSE;
    LRESULT copied = TableTextRange(editor, start, start + length, text);
    BOOL found = FALSE;
    for (LONG i = 0; copied > 0 && i < copied && !found;) {
        WikiSpan candidate;
        if (WikiMatchAt(text, (LONG)copied, i, &candidate)) {
            if (position >= start + candidate.start &&
                position < start + candidate.end) {
                WikiSpanTitle(text, &candidate, title, capacity);
                span->start = start + candidate.start;
                span->end = start + candidate.end;
                span->title_start = start + candidate.title_start;
                span->title_end = start + candidate.title_end;
                found = TRUE;
            }
            i = candidate.end;
        } else {
            ++i;
        }
    }
    free(text);
    return found;
}

static Note *WikiFindNote(const WCHAR *title, const Note *near_note)
{
    Note *found = NULL;
    for (Note *note = g_notes; note; note = note->next) {
        if (note->trashed_day || _wcsicmp(note->title, title) != 0) continue;
        if (!found) found = note;
        if (near_note && _wcsicmp(note->folder, near_note->folder) == 0) {
            return note;
        }
    }
    return found;
}

/* ---- Colouring ---------------------------------------------------------- */
static void WikiSetFormat(HWND editor, LONG from, LONG to, COLORREF color,
                          BOOL on)
{
    CHARRANGE range = { from, to };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&range);
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    format.dwMask = CFM_COLOR | CFM_UNDERLINE | CFM_UNDERLINETYPE;
    if (on) {
        format.crTextColor = color;
        format.dwEffects = CFE_UNDERLINE;
        format.bUnderlineType = CFU_UNDERLINE;
    } else {
        format.dwEffects = CFE_AUTOCOLOR;
        format.bUnderlineType = CFU_UNDERLINENONE;
    }
    SendMessageW(editor, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&format);
}

static void StyleWikiLinks(HWND editor, COLORREF note_color)
{
    if (!editor) return;
    LONG length = 0;
    WCHAR *text = WikiText(editor, &length);
    if (!text) return;
    BOOL dark = IsDarkColor(note_color);
    COLORREF found_color = dark ? RGB(120, 175, 245) : RGB(15, 108, 189);
    COLORREF missing_color = dark ? RGB(240, 170, 80) : RGB(196, 106, 0);

    /* No change notifications while formatting, and keep the view and the
     * caret exactly where they were. */
    DWORD old_mask = (DWORD)SendMessageW(editor, EM_GETEVENTMASK, 0, 0);
    SendMessageW(editor, EM_SETEVENTMASK, 0, (LPARAM)(old_mask & ~(DWORD)ENM_CHANGE));
    POINT scroll = { 0, 0 };
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    CHARRANGE saved;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&saved);
    SendMessageW(editor, WM_SETREDRAW, FALSE, 0);

    WikiSpan spans[256];
    int span_count = 0;
    for (LONG i = 0; i < length;) {
        WikiSpan span;
        if (WikiMatchAt(text, length, i, &span)) {
            WCHAR title[MAX_NOTE_TITLE_CHARS];
            WikiSpanTitle(text, &span, title, _countof(title));
            BOOL exists = WikiFindNote(title, NULL) != NULL;
            WikiSetFormat(editor, span.start, span.end,
                          exists ? found_color : missing_color, TRUE);
            if (span_count < (int)_countof(spans)) spans[span_count++] = span;
            i = span.end;
        } else {
            ++i;
        }
    }

    /* On the line being edited, undo the colouring of text that stopped being
     * a link (a bracket was deleted, say). */
    LONG caret_line = (LONG)SendMessageW(editor, EM_EXLINEFROMCHAR, 0, saved.cpMin);
    LONG line_start = (LONG)SendMessageW(editor, EM_LINEINDEX, (WPARAM)caret_line, 0);
    LONG line_length = (LONG)SendMessageW(editor, EM_LINELENGTH, (WPARAM)line_start, 0);
    if (line_start >= 0 && line_length > 0 && line_length < WIKI_MAX_LINE) {
        for (LONG k = line_start; k < line_start + line_length; ++k) {
            BOOL inside = FALSE;
            for (int s = 0; s < span_count; ++s) {
                if (k >= spans[s].start && k < spans[s].end) inside = TRUE;
            }
            if (inside) continue;
            CHARRANGE one = { k, k + 1 };
            SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&one);
            CHARFORMAT2W probe = { 0 };
            probe.cbSize = sizeof(probe);
            SendMessageW(editor, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&probe);
            if ((probe.dwEffects & CFE_UNDERLINE) &&
                !(probe.dwEffects & CFE_AUTOCOLOR) &&
                (probe.crTextColor == found_color ||
                 probe.crTextColor == missing_color)) {
                WikiSetFormat(editor, k, k + 1, 0, FALSE);
            }
        }
    }

    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&saved);
    if (saved.cpMin == saved.cpMax) {
        /* Typing right after a link must not continue the link's colour. */
        for (int s = 0; s < span_count; ++s) {
            if (spans[s].end == saved.cpMin) {
                WikiSetFormat(editor, saved.cpMin, saved.cpMin, 0, FALSE);
                break;
            }
        }
    }
    SendMessageW(editor, EM_SETSCROLLPOS, 0, (LPARAM)&scroll);
    SendMessageW(editor, WM_SETREDRAW, TRUE, 0);
    RedrawWindow(editor, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
    SendMessageW(editor, EM_SETEVENTMASK, 0, (LPARAM)old_mask);
    free(text);
}

/* ---- Backlinks --------------------------------------------------------- */
static void LayoutManagerNow(void)
{
    if (!g_manager) return;
    RECT client;
    GetClientRect(g_manager, &client);
    LayoutManager(g_manager, client.right, client.bottom);
}

static void UpdateBacklinks(void)
{
    if (!g_backlinks || !g_backlink_label) return;
    int previous = g_backlink_count;
    SendMessageW(g_backlinks, LB_RESETCONTENT, 0, 0);
    int count = 0;
    Note *current = g_pane_note;
    if (g_notebook_view && current && NoteExists(current) && !current->sealed) {
        for (Note *note = g_notes; note; note = note->next) {
            if (note == current || note->sealed || note->trashed_day || !note->editor) continue;
            LONG length = 0;
            WCHAR *text = WikiText(note->editor, &length);
            if (!text) continue;
            BOOL links_here = FALSE;
            for (LONG i = 0; i < length && !links_here;) {
                WikiSpan span;
                if (WikiMatchAt(text, length, i, &span)) {
                    WCHAR title[MAX_NOTE_TITLE_CHARS];
                    WikiSpanTitle(text, &span, title, _countof(title));
                    if (_wcsicmp(title, current->title) == 0) links_here = TRUE;
                    i = span.end;
                } else {
                    ++i;
                }
            }
            free(text);
            if (links_here) {
                WCHAR row[MAX_NOTE_TITLE_CHARS + 4];
                swprintf_s(row, _countof(row), L"\u2190 %s", note->title); /* linked from */
                int index = (int)SendMessageW(g_backlinks, LB_ADDSTRING, 0, (LPARAM)row);
                SendMessageW(g_backlinks, LB_SETITEMDATA, (WPARAM)index,
                             (LPARAM)note);
                ++count;
            }
        }
    }
    int incoming = count;
    /* The notes this note links to ([[Title]] in its text), shown with an arrow. */
    int outgoing = 0;
    if (g_notebook_view && current && NoteExists(current) && !current->sealed && g_pane_editor) {
        LONG length = 0;
        WCHAR *text = WikiText(g_pane_editor, &length);
        Note *seen[64];
        if (text) {
            for (LONG i = 0; i < length;) {
                WikiSpan span;
                if (!WikiMatchAt(text, length, i, &span)) {
                    ++i;
                    continue;
                }
                WCHAR title[MAX_NOTE_TITLE_CHARS];
                WikiSpanTitle(text, &span, title, _countof(title));
                i = span.end;
                Note *target = WikiFindNote(title, NULL);
                if (!target || target == current || target->trashed_day) continue;
                BOOL again = FALSE;
                for (int k = 0; k < outgoing; ++k) {
                    if (seen[k] == target) again = TRUE;
                }
                if (again || outgoing >= 64) continue;
                seen[outgoing++] = target;
                WCHAR row[MAX_NOTE_TITLE_CHARS + 4];
                swprintf_s(row, _countof(row), L"\u2192 %s", target->title);
                int index = (int)SendMessageW(g_backlinks, LB_ADDSTRING, 0, (LPARAM)row);
                SendMessageW(g_backlinks, LB_SETITEMDATA, (WPARAM)index, (LPARAM)target);
                ++count;
            }
            free(text);
        }
    }
    g_backlink_count = count;
    WCHAR label[120];
    if (!g_pane_note) {
        label[0] = L'\0';
    } else if (count == 0) {
        wcscpy_s(label, _countof(label),
                 L"\U0001F517 No links yet. Type [[ to link to another note.");
    } else if (incoming && outgoing) {
        swprintf_s(label, _countof(label), L"\U0001F517 Links to %d  \u00B7  Linked from %d", outgoing, incoming);
    } else if (outgoing) {
        swprintf_s(label, _countof(label), L"\U0001F517 Links to %d note%s", outgoing, outgoing == 1 ? L"" : L"s");
    } else {
        swprintf_s(label, _countof(label), L"\U0001F517 Linked from %d note%s", incoming, incoming == 1 ? L"" : L"s");
    }
    SetWindowTextW(g_backlink_label, label);
    if (previous != count) LayoutManagerNow();
}

/* ---- Moving between notes ------------------------------------------------ */
static void NavigateToNote(Note *target)
{
    if (!target || !NoteExists(target) || !g_manager) return;
    FlushPaneToNote();
    if (!IsWindowVisible(g_manager)) ShowManagerFromTray();
    SetForegroundWindow(g_manager);
    if (!g_notebook_view) {
        /* In the table view a note is opened on the desktop. */
        if (target->hidden) {
            target->hidden = FALSE;
            MarkNoteModified(target);
            ScheduleSave();
        }
        ShowWindow(target->window, IsIconic(target->window) ? SW_RESTORE : SW_SHOW);
        SetForegroundWindow(target->window);
        RefreshNoteList();
        return;
    }
    if (g_search_edit) SetWindowTextW(g_search_edit, L"");
    g_section_kind = target->folder[0] ? SECTION_FOLDER : SECTION_ALL;
    wcscpy_s(g_section_tag, _countof(g_section_tag), target->folder);
    g_section_note = target;
    RefreshNoteList();
    SelectNoteInList(target);
    LoadNoteIntoPane(target, FALSE);
}

static void WikiPushHistory(void)
{
    Note *current = g_pane_note;
    if (!current || !NoteExists(current)) return;
    if (g_nav_count > 0 && g_nav_history[g_nav_count - 1] == current) return;
    if (g_nav_count == WIKI_NAV_DEPTH) {
        memmove(g_nav_history, g_nav_history + 1,
                (WIKI_NAV_DEPTH - 1) * sizeof(g_nav_history[0]));
        --g_nav_count;
    }
    g_nav_history[g_nav_count++] = current;
}

static void WikiGoBack(void)
{
    while (g_nav_count > 0) {
        Note *previous = g_nav_history[--g_nav_count];
        if (previous && NoteExists(previous) && previous != g_pane_note) {
            NavigateToNote(previous);
            return;
        }
    }
    ShowStatusMessage(L"Nothing to go back to.");
}

/* Open the note a link names, creating it (beside `from`) when it is new. */
static void WikiOpen(Note *from, const WCHAR *title)
{
    FlushPaneToNote();
    Note *target = WikiFindNote(title, from);
    BOOL created = FALSE;
    /* A link to a shut note does nothing. Its title is hidden, so while any note is shut an unknown name
     * may be that one: no new note is made for it. */
    if (target && target->sealed) return;
    for (const Note *note = g_notes; !target && note; note = note->next) {
        if (note->sealed && !note->trashed_day) return;
    }
    if (!target) {
        target = CreateNote(NULL);
        if (!target) return;
        HideNote(target); /* it lives in the manager until popped out */
        wcscpy_s(target->title, _countof(target->title), title);
        SetNoteWindowTitle(target);
        if (from) {
            wcscpy_s(target->folder, _countof(target->folder), from->folder);
            target->page_order = NextPageOrder(target->folder);
            target->page_level = 0;
        }
        MarkNoteModified(target);
        ScheduleSave();
        created = TRUE;
    }
    WikiPushHistory();
    NavigateToNote(target);
    if (created) {
        WCHAR message[MAX_NOTE_TITLE_CHARS + 40];
        swprintf_s(message, _countof(message), L"\U0001F517 Created the note \"%s\".",
                   title);
        ShowStatusMessage(message);
        WikiRestyleAllSoon();
        if (g_pane_editor) SetFocus(g_pane_editor);
    }
}

/* ---- Renaming ------------------------------------------------------------- */
/* A note was renamed: make every [[old title]] say [[new title]]. */
static void WikiTitleChanged(const WCHAR *old_title, Note *renamed)
{
    if (!old_title || !old_title[0] || !renamed ||
        _wcsicmp(old_title, renamed->title) == 0 ||
        _wcsicmp(old_title, L"Untitled note") == 0) {
        return;
    }
    FlushPaneToNote();
    int changed_notes = 0;
    for (Note *note = g_notes; note; note = note->next) {
        if (note->sealed || !note->editor) continue;
        LONG length = 0;
        WCHAR *text = WikiText(note->editor, &length);
        if (!text) continue;
        WikiSpan hits[128];
        int hit_count = 0;
        for (LONG i = 0; i < length;) {
            WikiSpan span;
            if (WikiMatchAt(text, length, i, &span)) {
                WCHAR title[MAX_NOTE_TITLE_CHARS];
                WikiSpanTitle(text, &span, title, _countof(title));
                if (_wcsicmp(title, old_title) == 0 &&
                    hit_count < (int)_countof(hits)) {
                    hits[hit_count++] = span;
                }
                i = span.end;
            } else {
                ++i;
            }
        }
        free(text);
        if (hit_count == 0) continue;
        /* Last to first, so earlier positions stay valid. */
        for (int h = hit_count - 1; h >= 0; --h) {
            CHARRANGE range = { hits[h].title_start, hits[h].title_end };
            SendMessageW(note->editor, EM_EXSETSEL, 0, (LPARAM)&range);
            SendMessageW(note->editor, EM_REPLACESEL, TRUE, (LPARAM)renamed->title);
        }
        MarkNoteModified(note);
        ++changed_notes;
    }
    if (changed_notes > 0) {
        ScheduleSave();
        if (g_pane_note && NoteExists(g_pane_note)) {
            LoadNoteIntoPane(g_pane_note, TRUE);
        }
        WCHAR message[96];
        swprintf_s(message, _countof(message),
                   L"\U0001F517 Updated the links in %d note%s.", changed_notes,
                   changed_notes == 1 ? L"" : L"s");
        ShowStatusMessage(message);
    }
    WikiRestyleAllSoon();
}

static void WikiProcessTimer(void)
{
    if (g_manager) KillTimer(g_manager, ID_WIKI_STYLE_TIMER);
    if (g_wiki_pane_dirty) {
        g_wiki_pane_dirty = FALSE;
        if (g_pane_note && NoteExists(g_pane_note) && !g_pane_note->sealed &&
            g_pane_editor && IsWindowEnabled(g_pane_editor)) {
            StyleWikiLinks(g_pane_editor, g_pane_note->color);
        }
    }
    for (Note *note = g_notes; note; note = note->next) {
        if (!note->wiki_dirty) continue;
        note->wiki_dirty = FALSE;
        if (!note->sealed && note->editor) StyleWikiLinks(note->editor, note->color);
    }
    UpdateBacklinks();
}

/* ---- The picker that opens when you type [[ ------------------------------- */
static void WikiPickerHide(void)
{
    if (g_wiki_picker) ShowWindow(g_wiki_picker, SW_HIDE);
    g_wiki_editor = NULL;
    g_wiki_owner = NULL;
    g_wiki_match_count = 0;
}

static BOOL WikiPickerVisible(HWND editor)
{
    return g_wiki_picker && g_wiki_editor == editor && IsWindowVisible(g_wiki_picker);
}

static void WikiPickerAccept(int index)
{
    if (index < 0 || index >= g_wiki_match_count) return;
    Note *target = g_wiki_matches[index];
    HWND editor = g_wiki_editor;
    LONG start = g_wiki_open_start;
    if (!editor || !target || !NoteExists(target)) {
        WikiPickerHide();
        return;
    }
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    /* Replace what was typed after [[ (and a "]]" that was already there). */
    LONG end = selection.cpMax;
    if (CharAt(editor, end) == L']' && CharAt(editor, end + 1) == L']') end += 2;
    CHARRANGE range = { start, end };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&range);
    WCHAR replacement[MAX_NOTE_TITLE_CHARS + 4];
    swprintf_s(replacement, _countof(replacement), L"%s]]", target->title);
    WikiPickerHide();
    SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)replacement);
}

static LRESULT CALLBACK WikiPickerProc(HWND list, UINT message, WPARAM wparam,
                                       LPARAM lparam, UINT_PTR id, DWORD_PTR data)
{
    (void)id;
    (void)data;
    if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (message == WM_LBUTTONUP) {
        LRESULT hit = SendMessageW(list, LB_ITEMFROMPOINT, 0, lparam);
        if (HIWORD(hit) == 0 && LOWORD(hit) < (UINT)g_wiki_match_count) {
            WikiPickerAccept((int)LOWORD(hit));
            return 0;
        }
    }
    return DefSubclassProc(list, message, wparam, lparam);
}

static void WikiPickerEnsure(void)
{
    if (g_wiki_picker || !g_manager) return;
    g_wiki_picker = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST, L"LISTBOX", NULL,
        WS_POPUP | WS_BORDER | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 0, 0, 280, 100,
        g_manager, NULL, g_instance, NULL);
    if (!g_wiki_picker) return;
    if (g_font_ui) SendMessageW(g_wiki_picker, WM_SETFONT, (WPARAM)g_font_ui, TRUE);
    SetWindowSubclass(g_wiki_picker, WikiPickerProc, 3, 0);
}

/* After the text changed: open, refresh or close the picker. */
static void WikiPickerUpdate(HWND editor, Note *owner)
{
    if (!editor || !IsWindowEnabled(editor)) {
        WikiPickerHide();
        return;
    }
    /* A change in an editor that is not being typed in (the pane's text being
     * copied into its note, say) says nothing about the picker. Losing focus
     * closes it elsewhere. */
    if (GetFocus() != editor) return;
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    if (selection.cpMin != selection.cpMax) {
        WikiPickerHide();
        return;
    }
    LONG caret = selection.cpMin;
    LONG line = (LONG)SendMessageW(editor, EM_EXLINEFROMCHAR, 0, caret);
    LONG line_start = (LONG)SendMessageW(editor, EM_LINEINDEX, (WPARAM)line, 0);
    LONG from = caret - 140 > line_start ? caret - 140 : line_start;
    if (from < 0 || caret - from < 2) {
        WikiPickerHide();
        return;
    }
    WCHAR buffer[160] = { 0 };
    LONG count = TableTextRange(editor, from, caret, buffer);
    LONG open = -1;
    for (LONG k = count - 2; k >= 0; --k) {
        if (buffer[k] == L']') break;
        if (buffer[k] == L'[' && buffer[k + 1] == L'[') {
            open = k;
            break;
        }
    }
    if (open < 0) {
        WikiPickerHide();
        return;
    }
    for (LONG k = open + 2; k < count; ++k) {
        if (buffer[k] == L'[' || buffer[k] == L']' || buffer[k] == L'|') {
            WikiPickerHide();
            return;
        }
    }
    WCHAR prefix[160];
    LONG prefix_length = count - open - 2;
    wmemcpy(prefix, buffer + open + 2, (size_t)prefix_length);
    prefix[prefix_length] = L'\0';
    size_t lead = 0;
    while (prefix[lead] && iswspace(prefix[lead])) ++lead;

    /* Titles starting with what was typed first, then the ones containing it. */
    int found = 0;
    Note *matches[WIKI_MAX_MATCHES];
    for (int pass = 0; pass < 2 && found < WIKI_MAX_MATCHES; ++pass) {
        for (Note *note = g_notes; note && found < WIKI_MAX_MATCHES;
             note = note->next) {
            if (note == owner || note->trashed_day || note->title[0] == L'\0') continue;
            const WCHAR *hit = NULL;
            if (prefix[lead] == L'\0') {
                hit = note->title;
            } else {
                size_t wanted = wcslen(prefix + lead);
                if (pass == 0) {
                    if (_wcsnicmp(note->title, prefix + lead, wanted) == 0) hit = note->title;
                } else {
                    for (const WCHAR *c = note->title; *c; ++c) {
                        if (_wcsnicmp(c, prefix + lead, wanted) == 0) {
                            hit = c;
                            break;
                        }
                    }
                    if (hit == note->title) hit = NULL; /* already listed */
                }
            }
            if (!hit) continue;
            BOOL duplicate = FALSE;
            for (int d = 0; d < found; ++d) {
                if (matches[d] == note) duplicate = TRUE;
            }
            if (!duplicate) matches[found++] = note;
            if (prefix[lead] == L'\0' && pass == 0) continue;
        }
        if (prefix[lead] == L'\0') break;
    }
    if (found == 0) {
        WikiPickerHide();
        return;
    }
    WikiPickerEnsure();
    if (!g_wiki_picker) return;
    SendMessageW(g_wiki_picker, LB_RESETCONTENT, 0, 0);
    for (int i = 0; i < found; ++i) {
        g_wiki_matches[i] = matches[i];
        SendMessageW(g_wiki_picker, LB_ADDSTRING, 0, (LPARAM)matches[i]->title);
    }
    g_wiki_match_count = found;
    SendMessageW(g_wiki_picker, LB_SETCURSEL, 0, 0);
    g_wiki_editor = editor;
    g_wiki_owner = owner;
    g_wiki_open_start = from + open + 2;

    POINT at = { 0, 0 };
    SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&at, caret);
    ClientToScreen(editor, &at);
    int row_height = 22;
    SetWindowPos(g_wiki_picker, HWND_TOPMOST, at.x, at.y + row_height, 300,
                 found * row_height + 4, SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

/* Keys and focus changes the picker cares about. Returns TRUE when the
 * message was used up. */
static BOOL WikiEditorMessage(HWND editor, UINT message, WPARAM wparam)
{
    if (message == WM_CHAR && g_wiki_swallow_char &&
        (wparam == VK_RETURN || wparam == VK_TAB || wparam == VK_ESCAPE)) {
        g_wiki_swallow_char = FALSE;
        return TRUE;
    }
    if (message == WM_SYSKEYDOWN && wparam == VK_LEFT) {
        WikiGoBack();
        return TRUE;
    }
    if (message == WM_KILLFOCUS || message == WM_LBUTTONDOWN) {
        if (g_wiki_editor == editor) WikiPickerHide();
        return FALSE;
    }
    if (message != WM_KEYDOWN || !WikiPickerVisible(editor)) return FALSE;
    int current = (int)SendMessageW(g_wiki_picker, LB_GETCURSEL, 0, 0);
    switch (wparam) {
    case VK_DOWN:
        current = (current + 1) % g_wiki_match_count;
        SendMessageW(g_wiki_picker, LB_SETCURSEL, (WPARAM)current, 0);
        return TRUE;
    case VK_UP:
        current = (current + g_wiki_match_count - 1) % g_wiki_match_count;
        SendMessageW(g_wiki_picker, LB_SETCURSEL, (WPARAM)current, 0);
        return TRUE;
    case VK_RETURN:
    case VK_TAB:
        g_wiki_swallow_char = TRUE;
        WikiPickerAccept(current < 0 ? 0 : current);
        return TRUE;
    case VK_ESCAPE:
        g_wiki_swallow_char = TRUE;
        WikiPickerHide();
        return TRUE;
    default:
        return FALSE;
    }
}

/* A left click that ends on a link (and did not drag a selection) opens it. */
static BOOL WikiClickedLink(HWND editor, LPARAM lparam, WCHAR *title,
                            size_t capacity)
{
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    if (selection.cpMin != selection.cpMax) return FALSE;
    POINT point = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
    LRESULT position = SendMessageW(editor, EM_CHARFROMPOS, 0, (LPARAM)&point);
    WikiSpan span;
    return position >= 0 && WikiLinkAt(editor, (LONG)position, &span, title, capacity);
}

/* The hand cursor over a link. */
static BOOL WikiSetCursor(HWND editor, LPARAM lparam)
{
    if (LOWORD(lparam) != HTCLIENT) return FALSE;
    POINT point;
    if (!GetCursorPos(&point)) return FALSE;
    ScreenToClient(editor, &point);
    LRESULT position = SendMessageW(editor, EM_CHARFROMPOS, 0, (LPARAM)&point);
    WikiSpan span;
    WCHAR title[MAX_NOTE_TITLE_CHARS];
    if (position >= 0 &&
        WikiLinkAt(editor, (LONG)position, &span, title, _countof(title))) {
        SetCursor(LoadCursorW(NULL, IDC_HAND));
        return TRUE;
    }
    return FALSE;
}

/* Wrap the selected words in [[ ]] (or just type [[ to start a link). */
static void WikiWrapSelection(HWND editor)
{
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    LONG length = selection.cpMax - selection.cpMin;
    if (length <= 0 || length > MAX_NOTE_TITLE_CHARS) {
        SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)L"[[");
        return;
    }
    WCHAR text[MAX_NOTE_TITLE_CHARS + 8] = { 0 };
    WCHAR *body = text + 2;
    TEXTRANGEW range = { selection, body };
    SendMessageW(editor, EM_GETTEXTRANGE, 0, (LPARAM)&range);
    if (wcspbrk(body, L"[]|\r\n\v")) {
        SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)L"[[");
        return;
    }
    text[0] = L'[';
    text[1] = L'[';
    wcscat_s(text, _countof(text), L"]]");
    SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)text);
}

/* The pane just loaded a note: refresh its colours and its backlinks. */
static void WikiPaneLoaded(void)
{
    g_wiki_pane_dirty = TRUE;
    WikiScheduleStyle();
    UpdateBacklinks();
}

static void CreateBacklinkControls(HWND parent)
{
    g_backlink_label = CreateWindowExW(
        0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_NOTIFY, 0, 0, 10, 10, parent,
        (HMENU)(INT_PTR)ID_BACKLINK_LABEL, g_instance, NULL);
    g_backlinks = CreateWindowExW(
        0, L"LISTBOX", L"", WS_CHILD | WS_TABSTOP | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
        0, 0, 10, 10, parent, (HMENU)(INT_PTR)ID_BACKLINKS, g_instance, NULL);
}


/* A small check-mark cursor, drawn once, for the to-do boxes. */
static HCURSOR CheckCursor(void)
{
    static HCURSOR cursor;
    if (cursor) return cursor;
    const int size = 32;
    BITMAPINFO info = { 0 };
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = size;
    info.bmiHeader.biHeight = -size;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void *bits = NULL;
    HDC screen = GetDC(NULL);
    HDC memory = CreateCompatibleDC(screen);
    HBITMAP colour = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, NULL, 0);
    HBITMAP mask = CreateBitmap(size, size, 1, 1, NULL);
    if (screen) ReleaseDC(NULL, screen);
    if (memory && colour && mask && bits) {
        memset(bits, 0, (size_t)size * size * 4);
        HGDIOBJ old = SelectObject(memory, colour);
        GpGraphics *g = NULL;
        if (GdipCreateFromHDC(memory, &g) == Ok && g) {
            GdipSetSmoothingMode(g, SmoothingModeAntiAlias);
            GpPoint tick[3] = { { 6, 17 }, { 13, 24 }, { 26, 8 } };
            GpPen *outline = NULL, *ink = NULL;
            if (GdipCreatePen1(0xFFFFFFFFu, 7.0f, UnitPixel, &outline) == Ok) {
                GdipSetPenStartCap(outline, 2);
                GdipSetPenEndCap(outline, 2);
                GdipSetPenLineJoin(outline, 2);
                GdipDrawLinesI(g, outline, tick, 3);
                GdipDeletePen(outline);
            }
            if (GdipCreatePen1(0xFF1B8A3A, 3.4f, UnitPixel, &ink) == Ok) {
                GdipSetPenStartCap(ink, 2);
                GdipSetPenEndCap(ink, 2);
                GdipSetPenLineJoin(ink, 2);
                GdipDrawLinesI(g, ink, tick, 3);
                GdipDeletePen(ink);
            }
            GdipDeleteGraphics(g);
        }
        SelectObject(memory, old);
        ICONINFO icon = { FALSE, 13, 24, mask, colour };
        cursor = CreateIconIndirect(&icon);
    }
    if (colour) DeleteObject(colour);
    if (mask) DeleteObject(mask);
    if (memory) DeleteDC(memory);
    return cursor;
}

/* TRUE when the mouse is over a to-do box (the same test the click uses). */
static BOOL MouseOverCheckbox(HWND editor)
{
    POINT at;
    if (!GetCursorPos(&at)) return FALSE;
    ScreenToClient(editor, &at);
    LRESULT hit = SendMessageW(editor, EM_CHARFROMPOS, 0, (LPARAM)&at);
    if (hit < 0) return FALSE;
    WCHAR glyph = CharAt(editor, (LONG)hit);
    if (glyph != CHECK_OFF && glyph != CHECK_ON) return FALSE;
    POINT left = { 0, 0 }, right = { 0, 0 };
    SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&left, hit);
    SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&right, hit + 1);
    return at.x >= left.x - 3 && at.x <= right.x + 4 && right.y == left.y;
}

static BOOL CheckboxCursor(HWND editor, LPARAM lparam)
{
    if (LOWORD(lparam) != HTCLIENT || !MouseOverCheckbox(editor)) return FALSE;
    HCURSOR cursor = CheckCursor();
    if (!cursor) cursor = LoadCursorW(NULL, IDC_HAND);
    SetCursor(cursor);
    return TRUE;
}

/* The wheel scrolls by pixels, not by whole lines: a line holding a tall picture is as high as the picture, and
 * scrolling by lines would jump past it without ever showing its middle. */
/* Where the last line of the text ends, in the editor's client coordinates (it may be far below
 * the visible part). The position of a character is the top of its line, and a line holding a
 * picture or big text is much taller than an ordinary one, so the control is asked for the bottom. */
static int EditorLastLineBottom(HWND editor, int fallback)
{
    static const GUID text_document = { 0x8CC497C0, 0xA1DF, 0x11CE,
                                        { 0x80, 0x98, 0x00, 0xAA, 0x00, 0x47, 0xBE, 0x5D } };
    IUnknown *ole = NULL;
    if (!SendMessageW(editor, EM_GETOLEINTERFACE, 0, (LPARAM)&ole) || !ole) return fallback;
    int bottom = fallback;
    ITextDocument *document = NULL;
    if (SUCCEEDED(ole->lpVtbl->QueryInterface(ole, &text_document, (void **)&document)) && document) {
        GETTEXTLENGTHEX measure = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
        LONG length = (LONG)SendMessageW(editor, EM_GETTEXTLENGTHEX, (WPARAM)&measure, 0);
        LONG line = (LONG)SendMessageW(editor, EM_EXLINEFROMCHAR, 0, length < 0 ? 0 : length);
        LONG first = (LONG)SendMessageW(editor, EM_LINEINDEX, (WPARAM)line, 0);
        if (first < 0) first = 0;
        if (length - first > 400) first = length - 400;
        for (LONG cp = first; cp < length; ++cp) {
            ITextRange *range = NULL;
            if (FAILED(document->lpVtbl->Range(document, cp, cp + 1, &range)) || !range) continue;
            long x = 0, y = 0;
            /* start of the character, bottom of its box, client coordinates, even when off screen */
            if (range->lpVtbl->GetPoint(range, tomStart | TA_BOTTOM | 256 | 512, &x, &y) == S_OK &&
                (int)y > bottom) {
                bottom = (int)y;
            }
            range->lpVtbl->Release(range);
        }
        document->lpVtbl->Release(document);
    }
    ole->lpVtbl->Release(ole);
    return bottom;
}

static void ScrollEditorByWheel(HWND editor, WPARAM wparam)
{
    UINT wheel_lines = 3;
    SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &wheel_lines, 0);
    int delta = GET_WHEEL_DELTA_WPARAM(wparam);
    RECT client;
    GetClientRect(editor, &client);
    int step = wheel_lines == WHEEL_PAGESCROLL ? (client.bottom * 9 / 10) * (delta > 0 ? -1 : 1)
                                               : -delta * (int)wheel_lines * 22 / WHEEL_DELTA;
    if (step == 0 && delta != 0) step = delta > 0 ? -1 : 1;
    POINT position = { 0, 0 };
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&position);
    /* the end of the text: where its last line sits now, plus a line, is as far as it should scroll */
    GETTEXTLENGTHEX measure = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    LONG length = (LONG)SendMessageW(editor, EM_GETTEXTLENGTHEX, (WPARAM)&measure, 0);
    POINTL end = { 0, 0 };
    SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&end, length < 0 ? 0 : length);
    int content_bottom = position.y + EditorLastLineBottom(editor, (int)end.y + 18) + 8;
    int farthest = content_bottom - client.bottom;
    int wanted = position.y + step;
    if (step > 0 && wanted > farthest) wanted = farthest > position.y ? farthest : position.y;
    if (wanted < 0) wanted = 0;
    position.y = wanted;
    SendMessageW(editor, EM_SETSCROLLPOS, 0, (LPARAM)&position);
}

/* ---- Links that make themselves --------------------------------------------
 * Pasting from a web page keeps its links, links copied inside Noted travel with the words, and an
 * address typed without "http://" becomes a link at the next space or Enter. (Addresses that start with
 * http, www or mailto, and e-mail addresses, the editor control links by itself.) */
static void RemoveNoteLinksOverlapping(Note *note, LONG start, LONG end);

static PastedLink g_copied_links[PASTED_LINKS_MAX];
static int g_copied_count;
static DWORD g_copied_sequence;

/* So Ctrl+Z takes back what was typed, not the underline Noted added. */
static void SuspendEditorUndo(HWND editor, BOOL suspend)
{
    static const GUID text_document = { 0x8CC497C0, 0xA1DF, 0x11CE,
                                        { 0x80, 0x98, 0x00, 0xAA, 0x00, 0x47, 0xBE, 0x5D } };
    IUnknown *ole = NULL;
    if (!SendMessageW(editor, EM_GETOLEINTERFACE, 0, (LPARAM)&ole) || !ole) return;
    ITextDocument *document = NULL;
    if (SUCCEEDED(ole->lpVtbl->QueryInterface(ole, &text_document, (void **)&document)) && document) {
        document->lpVtbl->Undo(document, suspend ? tomSuspend : tomResume, NULL);
        document->lpVtbl->Release(document);
    }
    ole->lpVtbl->Release(ole);
}

/* Gives [start, end) of `editor` (the note's own, or the pane showing it) the look of a link. */
static void ShowAsLink(Note *note, HWND editor, LONG start, LONG end)
{
    CHARRANGE selection;
    POINT scroll;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    BeginEditorFormatting(editor, &scroll);
    BOOL was_updating = note->updating_links;
    note->updating_links = TRUE;
    SuspendEditorUndo(editor, TRUE);
    HWND real_editor = note->editor;
    note->editor = editor;
    SetLinkFormatting(note, start, end, TRUE);
    note->editor = real_editor;
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&selection);
    if (selection.cpMin == end && selection.cpMax == end) {
        /* what is typed next is not part of the link */
        CHARFORMAT2W plain = { 0 };
        plain.cbSize = sizeof(plain);
        plain.dwMask = CFM_LINK | CFM_UNDERLINE | CFM_UNDERLINETYPE; /* type 0: no line */
        SendMessageW(editor, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&plain);
    }
    SuspendEditorUndo(editor, FALSE);
    note->updating_links = was_updating;
    EndEditorFormatting(editor, &scroll);
}

/* A new link on [start, end) of the note. It replaces a shorter link Noted made itself, never one
 * made by hand. */
static BOOL AddFoundLink(Note *note, LONG start, LONG end, const WCHAR *target)
{
    if (end <= start || CountNoteLinks(note) >= MAX_NOTE_LINKS) return FALSE;
    for (NoteLink *link = note->links; link; link = link->next) {
        if (link->start >= end || link->end <= start) continue;
        WCHAR words[PASTED_TARGET_MAX] = L"", made[PASTED_TARGET_MAX];
        LONG length = link->end - link->start;
        if (length >= (LONG)_countof(words) || (link->start == start && link->end == end)) return FALSE;
        TEXTRANGEW range = { { link->start, link->end }, words };
        SendMessageW(note->editor, EM_GETTEXTRANGE, 0, (LPARAM)&range);
        if (!LinkIsBare(words, length, made, _countof(made)) || wcscmp(made, link->target) != 0) return FALSE;
    }
    NoteLink *added = (NoteLink *)calloc(1, sizeof(*added));
    WCHAR *copy = _wcsdup(target);
    if (!added || !copy) {
        free(added);
        free(copy);
        return FALSE;
    }
    ClearLinkHover(note);
    SuspendEditorUndo(note->editor, TRUE);
    RemoveNoteLinksOverlapping(note, start, end);
    SuspendEditorUndo(note->editor, FALSE);
    added->start = start;
    added->end = end;
    added->target = copy;
    added->next = note->links;
    note->links = added;
    ShowAsLink(note, note->editor, start, end);
    return TRUE;
}

/* The pane was just changed: copy it to the note now, so positions in both agree. */
static void SyncPaneForLinks(void)
{
    g_pane_dirty = TRUE;
    g_note_ahead = FALSE;
    FlushPaneToNote();
}

/* Shift+Insert and Ctrl+Insert go the same way as Ctrl+V and Ctrl+C, and Shift+Delete with text selected the
 * same way as Ctrl+X. The editor would also copy and cut by itself on Ctrl+C and Ctrl+X when they reach it,
 * Shift held or not, past the care taken for locked notes. */
static BOOL InsertKeyClipboard(HWND editor, UINT message, WPARAM key)
{
    /* not with Alt: AltGr+C and AltGr+X are letters on some keyboards */
    if (message == WM_KEYDOWN && (key == 'C' || key == 'X') && GetKeyState(VK_CONTROL) < 0 &&
        GetKeyState(VK_MENU) >= 0) {
        SendMessageW(editor, key == 'C' ? WM_COPY : WM_CUT, 0, 0);
        return TRUE;
    }
    if (message == WM_KEYDOWN && key == VK_DELETE && GetKeyState(VK_SHIFT) < 0 && GetKeyState(VK_CONTROL) >= 0) {
        CHARRANGE selection;
        SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
        if (selection.cpMin == selection.cpMax) return FALSE;
        SendMessageW(editor, WM_CUT, 0, 0);
        return TRUE;
    }
    if (message != WM_KEYDOWN || key != VK_INSERT) return FALSE;
    BOOL shift = GetKeyState(VK_SHIFT) < 0, control = GetKeyState(VK_CONTROL) < 0;
    if (shift == control) return FALSE;
    SendMessageW(editor, shift ? WM_PASTE : WM_COPY, 0, 0);
    return TRUE;
}

/* What is typed right after a link is not part of it: without this the underline would run on. */
static void PlainAfterLink(Note *note, HWND editor)
{
    if (!note || note->sealed) return;
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    if (selection.cpMin != selection.cpMax) return;
    for (NoteLink *link = note->links; link; link = link->next) {
        if (link->end != selection.cpMin) continue;
        CHARFORMAT2W plain = { 0 };
        plain.cbSize = sizeof(plain);
        plain.dwMask = CFM_LINK | CFM_UNDERLINE | CFM_UNDERLINETYPE; /* type 0: no line */
        SendMessageW(editor, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&plain);
        return;
    }
}

/* After a space, Enter or Tab: was the word before it an address? */
static void LinkTypedAddress(Note *note, HWND editor)
{
    if (!note || note->sealed || note->trashed_day) return;
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    if (selection.cpMin != selection.cpMax || selection.cpMin < 5) return;
    LONG from = selection.cpMin > 600 ? selection.cpMin - 600 : 0;
    WCHAR text[602] = L"";
    LONG got = TableTextRange(editor, from, selection.cpMin, text);
    if (got < 5 || got > 600 || !iswspace(text[got - 1])) return;
    LONG word = got - 1;
    while (word > 0 && !iswspace(text[word - 1])) --word;
    if (word == 0 && from > 0) return;
    LONG start, end;
    WCHAR target[PASTED_TARGET_MAX];
    if (!LinkNextBare(text, got - 1, word, &start, &end, target, _countof(target))) return;
    BOOL in_pane = editor == g_pane_editor;
    if (in_pane) SyncPaneForLinks();
    if (AddFoundLink(note, from + start, from + end, target)) {
        if (in_pane) ShowAsLink(note, editor, from + start, from + end);
        MarkNoteModified(note);
        ScheduleSave();
    }
}

static void RememberCopiedLinks(Note *note, CHARRANGE selection)
{
    LinksFree(g_copied_links, g_copied_count);
    g_copied_count = 0;
    LONG length = 0;
    WCHAR *text = GetEditorText(note, &length);
    if (!text) return;
    if (selection.cpMax < 0 || selection.cpMax > length) selection.cpMax = length;
    /* in the order the words appear, which is the order they are looked for when pasted */
    for (LONG at = selection.cpMin; at < selection.cpMax && g_copied_count < PASTED_LINKS_MAX; ++at) {
        NoteLink *link = FindNoteLinkAtPosition(note, at);
        if (!link) continue;
        LONG end = link->end < selection.cpMax ? link->end : selection.cpMax;
        if (end > length || end - at > PASTED_LABEL_MAX) continue;
        WCHAR *words = (WCHAR *)calloc((size_t)(end - at) + 1, sizeof(WCHAR));
        WCHAR *target = _wcsdup(link->target);
        if (words && target) {
            wmemcpy(words, text + at, (size_t)(end - at));
            g_copied_links[g_copied_count].text = words;
            g_copied_links[g_copied_count].target = target;
            ++g_copied_count;
        } else {
            free(words);
            free(target);
        }
        at = end - 1;
    }
    free(text);
}

/* [start, end) was just pasted: link the words that were links where they came from, and any address
 * written out in it. */
static void LinkPasted(Note *note, HWND editor, LONG start, LONG end, const PastedLink *links, int count)
{
    if (end <= start || note->sealed || note->trashed_day) return;
    BOOL in_pane = editor == g_pane_editor;
    if (in_pane) SyncPaneForLinks();
    LONG length = 0;
    WCHAR *text = GetEditorText(note, &length);
    if (!text) return;
    if (end > length) end = length;
    BOOL added = FALSE;
    LONG at = start, from, to;
    for (int i = 0; i < count; ++i) {
        if (!LinkFindLabel(text, end, at, links[i].text, &from, &to)) continue;
        if (AddFoundLink(note, from, to, links[i].target)) {
            if (in_pane) ShowAsLink(note, editor, from, to);
            added = TRUE;
        }
        at = to;
    }
    WCHAR target[PASTED_TARGET_MAX];
    for (at = start; LinkNextBare(text, end, at, &from, &to, target, _countof(target)); at = to) {
        if (AddFoundLink(note, from, to, target)) {
            if (in_pane) ShowAsLink(note, editor, from, to);
            added = TRUE;
        }
    }
    free(text);
    if (added) {
        MarkNoteModified(note);
        ScheduleSave();
    }
}

/* ---- GIFs ----
 * The GIF tab of the Windows emoji panel puts a still picture on the clipboard, plus the web address of the
 * real GIF. The GIF is fetched and becomes a floating picture, which plays (shapes.c). */
static BOOL GifAddressFromClipboard(HWND owner, WCHAR *url, int capacity)
{
    UINT format = RegisterClipboardFormatW(L"HTML Format");
    if (!format || !IsClipboardFormatAvailable(format) || !OpenClipboard(owner)) return FALSE;
    BOOL found = FALSE;
    HANDLE memory = GetClipboardData(format);
    const char *html = memory ? (const char *)GlobalLock(memory) : NULL;
    if (html) {
        SIZE_T size = GlobalSize(memory);
        char copy[4096];
        if (size > 0 && size < sizeof(copy)) {
            memcpy(copy, html, size);
            copy[size] = '\0';
            char *start = strstr(copy, "<!--StartFragment");
            start = start ? strstr(start, "-->") : NULL;
            char *end = start ? strstr(start, "<!--EndFragment") : NULL;
            if (end) {
                *end = '\0';
                start += 3;
                /* only when the picture is all there is: a paragraph copied from a page stays a paragraph */
                int images = 0;
                BOOL words = FALSE, in_tag = FALSE;
                for (char *c = start; *c; ++c) {
                    if (*c == '<') {
                        in_tag = TRUE;
                        if (_strnicmp(c, "<img", 4) == 0) ++images;
                    } else if (*c == '>') in_tag = FALSE;
                    else if (!in_tag && !isspace((unsigned char)*c)) words = TRUE;
                }
                char *src = images == 1 && !words ? strstr(start, "src=\"https://") : NULL;
                if (src) {
                    src += 5;
                    char *quote = strchr(src, '"');
                    if (quote && quote - src < capacity) {
                        *quote = '\0';
                        char *host = src + 8;
                        size_t host_length = strcspn(host, "/?#:");
                        size_t path_length = strcspn(src, "?#");
                        BOOL known = (host_length >= 10 && _strnicmp(host + host_length - 10, ".giphy.com", 10) == 0) ||
                                     (host_length >= 10 && _strnicmp(host + host_length - 10, ".tenor.com", 10) == 0);
                        if (known && path_length > 4 && _strnicmp(src + path_length - 4, ".gif", 4) == 0) {
                            found = MultiByteToWideChar(CP_UTF8, 0, src, -1, url, capacity) > 0;
                        }
                    }
                }
            }
        }
        GlobalUnlock(memory);
    }
    CloseClipboard();
    return found;
}

static BOOL DownloadGif(const WCHAR *url, const WCHAR *file)
{
    URL_COMPONENTS parts = { 0 };
    WCHAR host[256], path[2048], extra[2048];
    parts.dwStructSize = sizeof(parts);
    parts.lpszHostName = host;
    parts.dwHostNameLength = _countof(host);
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = _countof(path);
    parts.lpszExtraInfo = extra;
    parts.dwExtraInfoLength = _countof(extra);
    if (!WinHttpCrackUrl(url, 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS) return FALSE;
    WCHAR object[4100];
    swprintf(object, _countof(object), L"%ls%ls", path, extra);
    BOOL ok = FALSE;
    HINTERNET session = WinHttpOpen(L"Noted", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, NULL, NULL, 0);
    HINTERNET connection = session ? WinHttpConnect(session, host, parts.nPort, 0) : NULL;
    HINTERNET request = connection ? WinHttpOpenRequest(connection, L"GET", object, NULL, NULL, NULL,
                                                        WINHTTP_FLAG_SECURE) : NULL;
    if (request) {
        WinHttpSetTimeouts(request, 5000, 5000, 5000, 8000);
        DWORD status = 0, size = sizeof(status);
        if (WinHttpSendRequest(request, NULL, 0, NULL, 0, 0, 0) && WinHttpReceiveResponse(request, NULL) &&
            WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &status,
                                &size, NULL) && status == 200) {
            HANDLE out = CreateFileW(file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, NULL);
            if (out != INVALID_HANDLE_VALUE) {
                static BYTE block[65536];
                DWORD got = 0, written = 0;
                ULONGLONG total = 0, began = GetTickCount64();
                ok = TRUE;
                for (;;) {
                    if (!WinHttpReadData(request, block, sizeof(block), &got)) { ok = FALSE; break; }
                    if (!got) break;
                    if (total == 0 && (got < 4 || memcmp(block, "GIF8", 4) != 0)) { ok = FALSE; break; }
                    total += got;
                    if (total > MAX_IMAGE_BYTES || GetTickCount64() - began > 20000 ||
                        !WriteFile(out, block, got, &written, NULL) || written != got) { ok = FALSE; break; }
                }
                if (!total) ok = FALSE;
                CloseHandle(out);
                if (!ok) DeleteFileW(file);
            }
        }
    }
    if (request) WinHttpCloseHandle(request);
    if (connection) WinHttpCloseHandle(connection);
    if (session) WinHttpCloseHandle(session);
    return ok;
}

/* Puts a GIF file into the note as a floating picture at the cursor, with the text above and below it. */
static BOOL PlaceGif(Note *note, HWND editor, const WCHAR *file)
{
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    POINTL at = { 0, 0 };
    SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&at, selection.cpMin);
    POINT scroll = { 0, 0 };
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    int y = (int)at.y + scroll.y;
    UpdatePictureDir();
    if (!ShapesAddPictureAt(editor, &note->shapes, file, at.x > 0 ? (int)at.x : 0, y > 0 ? y : 0, 0, 0, 3)) return FALSE;
    ShapesChanged(note, editor);
    return TRUE;
}

/* TRUE when the paste was a GIF from the web and has been dealt with. */
static BOOL TryPasteGif(Note *note, HWND editor)
{
    WCHAR url[2048];
    if (!note || note->sealed || note->trashed_day || !GifAddressFromClipboard(editor, url, _countof(url))) return FALSE;
    WCHAR folder[MAX_PATH], file[MAX_PATH + 40];
    if (!GetTempPathW(_countof(folder), folder)) return FALSE;
    swprintf(file, _countof(file), L"%lsnoted-%lu.gif", folder, (unsigned long)GetTickCount());
    HCURSOR before = SetCursor(LoadCursorW(NULL, IDC_WAIT));
    BOOL got = DownloadGif(url, file);
    SetCursor(before);
    BOOL placed = got && PlaceGif(note, editor, file);
    if (got) DeleteFileW(file);
    if (!placed) {
        MessageBoxW(GetAncestor(editor, GA_ROOT),
                    L"Noted could not download this GIF. Check that you are online and try again.",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
    }
    return TRUE;
}

/* Is there formatted text with a table in it on the clipboard (one copied from a note or a word processor)? */
static BOOL ClipboardRtfHasTable(void)
{
    UINT format = RegisterClipboardFormatW(L"Rich Text Format");
    if (!format || !IsClipboardFormatAvailable(format) || !OpenClipboard(NULL)) return FALSE;
    BOOL found = FALSE;
    HANDLE data = GetClipboardData(format);
    const char *rtf = data ? (const char *)GlobalLock(data) : NULL;
    if (rtf) {
        size_t size = GlobalSize(data);
        for (size_t i = 0; !found && i + 6 <= size && rtf[i]; ++i) found = memcmp(rtf + i, "\\trowd", 6) == 0;
        GlobalUnlock(data);
    }
    CloseClipboard();
    return found;
}

/* TRUE when the window (a note's, or the manager with its pane) shows a locked note. */
static BOOL ShowsLockedNote(HWND window)
{
    if (window == g_manager) return g_pane_note && NoteExists(g_pane_note) && g_pane_note->locked;
    for (Note *note = g_notes; note; note = note->next) {
        if (note->window == window) return note->locked;
    }
    return FALSE;
}

static BYTE *PictureFromRtf(const BYTE *rtf, size_t length, size_t *size, int *width_twips, int *height_twips);

/* With the clipboard open: a picture selected by itself also goes as a picture, for programs that take no
 * formatted text. */
static void PutClipboardPicture(const BYTE *rtf, size_t length)
{
    size_t size = 0;
    int width_twips = 0, height_twips = 0;
    BYTE *bytes = PictureFromRtf(rtf, length, &size, &width_twips, &height_twips);
    if (!bytes || !size || size > 0x7FFFFFFF) {
        free(bytes);
        return;
    }
    if (size > 8 && memcmp(bytes, "\x89PNG", 4) == 0) PutClipboardBytes(RegisterClipboardFormatW(L"PNG"), bytes, size);
    IStream *stream = SHCreateMemStream(bytes, (UINT)size);
    GpBitmap *image = NULL;
    HBITMAP bitmap = NULL;
    if (stream && GdipCreateBitmapFromStream(stream, &image) == 0 && image &&
        GdipCreateHBITMAPFromBitmap(image, &bitmap, 0xFFFFFFFF) == 0 && bitmap &&
        !SetClipboardData(CF_BITMAP, bitmap)) {
        DeleteObject(bitmap);
    }
    if (image) GdipDisposeImage((GpImage *)image);
    if (stream) stream->lpVtbl->Release(stream);
    SecureZeroMemory(bytes, size);
    free(bytes);
}

/* Copy in a locked note. The editor's own copy cannot be used: marking the clipboard after it would be too late,
 * Windows' clipboard history may have taken the text by then. So it is all written here in one step, the marks
 * first. FALSE when nothing was copied. */
static BOOL CopyFromLockedNote(HWND editor, ShapeSet *shapes)
{
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    BOOL words = selection.cpMin != selection.cpMax;
    if (!words && !ShapesPicked(shapes)) return FALSE;

    WCHAR *text = NULL;
    size_t text_bytes = 0;
    MemoryStream rtf = { 0 };
    BOOL ready = TRUE;
    if (words) {
        GETTEXTLENGTHEX query = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
        LONG all = (LONG)SendMessageW(editor, EM_GETTEXTLENGTHEX, (WPARAM)&query, 0);
        text_bytes = ((size_t)(all > 0 ? all : 0) * 2 + 2) * sizeof(WCHAR); /* a line end becomes two */
        text = (WCHAR *)calloc(1, text_bytes);
        EDITSTREAM stream = { 0 };
        stream.dwCookie = (DWORD_PTR)&rtf;
        stream.pfnCallback = RtfWriteCallback;
        if (text) {
            GETTEXTEX part = { (DWORD)text_bytes, GT_SELECTION | GT_USECRLF, 1200, NULL, NULL };
            SendMessageW(editor, EM_GETTEXTEX, (WPARAM)&part, (LPARAM)text);
            SendMessageW(editor, EM_STREAMOUT, SF_RTF | SFF_SELECTION, (LPARAM)&stream);
        }
        ready = text && !stream.dwError && !rtf.failed && rtf.length;
    }
    BOOL copied = ready && OpenClipboard(editor);
    if (copied) {
        EmptyClipboard();
        NoteLockMarkLockedCopy();
        if (words) {
            PutClipboardBytes(CF_UNICODETEXT, text, (wcslen(text) + 1) * sizeof(WCHAR));
            char *formatted = (char *)calloc(rtf.length + 1, 1);
            if (formatted) {
                memcpy(formatted, rtf.data, rtf.length);
                PutClipboardBytes(RegisterClipboardFormatW(L"Rich Text Format"), formatted, rtf.length + 1);
                SecureZeroMemory(formatted, rtf.length);
                free(formatted);
            }
            if (selection.cpMax - selection.cpMin == 1) PutClipboardPicture(rtf.data, rtf.length);
        }
        CloseClipboard();
    }
    if (text) SecureZeroMemory(text, text_bytes);
    free(text);
    if (rtf.data) SecureZeroMemory(rtf.data, rtf.length);
    free(rtf.data);
    return copied;
}

/* Copy, cut and paste in a note or the pane, with the links going along. */
static LRESULT ClipboardWithLinks(Note *note, HWND editor, UINT message, WPARAM wparam, LPARAM lparam,
                                  ShapeSet **shapes, BOOL *changed)
{
    if (message == WM_PASTE && note && note->trashed_day) return 0; /* a note in the Trash is only read */
    if (message == WM_PASTE && TryPasteGif(note, editor)) return 0;
    if (message == WM_PASTE && ClipboardRtfHasTable()) TableStepOutside(editor);
    if (editor == g_pane_editor) FlushPaneToNote();
    CHARRANGE before, after;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&before);
    PastedLink *links = NULL;
    int count = 0;
    BOOL ours = FALSE;
    if (message == WM_PASTE) {
        if (g_copied_count && GetClipboardSequenceNumber() == g_copied_sequence) {
            ours = TRUE;
            count = g_copied_count;
        } else {
            links = (PastedLink *)calloc(PASTED_LINKS_MAX, sizeof(*links));
            if (links) count = LinksFromClipboard(editor, links, PASTED_LINKS_MAX);
        }
    } else {
        RememberCopiedLinks(note, before);
    }
    /* a table copied from a web page becomes a table; anything else, or a failure, pastes as usual */
    LRESULT done = 0;
    if (message != WM_PASTE && note && note->locked && !note->sealed) {
        if (!CopyFromLockedNote(editor, shapes ? *shapes : NULL)) return 0;
        if (message == WM_CUT && before.cpMin != before.cpMax &&
            !(SendMessageW(editor, EM_GETOPTIONS, 0, 0) & ECO_READONLY)) {
            SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)L""); /* Undo brings it back */
        }
    } else if (message != WM_PASTE || TryPasteExcelTable(editor) != EXCEL_PASTE_INSERTED) {
        done = DefSubclassProc(editor, message, wparam, lparam);
    }
    ShapesClipboardHook(editor, shapes, message, wparam, lparam, TRUE, changed);
    if (message == WM_PASTE) {
        if (TakeBackIfTooBig(editor, GetAncestor(editor, GA_ROOT), before.cpMin)) count = 0;
        SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&after);
        LinkPasted(note, editor, before.cpMin, after.cpMin, ours ? g_copied_links : links, count);
        if (links) LinksFree(links, count);
        free(links);
    } else {
        g_copied_sequence = GetClipboardSequenceNumber();
    }
    return done;
}

/* The text control scrolls to its old cursor on the first click after it gets the keyboard. So when a
 * click brings someone back to a note they had scrolled, a cursor left off the page is first moved to
 * where they point: otherwise clicking, or right-clicking to copy, jumps away, usually to the top. */
static LRESULT FocusEditorInPlace(HWND editor, WPARAM wparam, LPARAM lparam)
{
    POINT scroll = { 0, 0 };
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    POINT mouse;
    if (GetCursorPos(&mouse) && WindowFromPoint(mouse) == editor) {
        RECT page;
        GetClientRect(editor, &page);
        CHARRANGE selection;
        SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
        POINTL from = { 0, 0 }, to = { 0, 0 };
        SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&from, selection.cpMin);
        SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&to, selection.cpMax < 0 ? selection.cpMin : selection.cpMax);
        if (to.y < 0 || from.y >= page.bottom) {
            ScreenToClient(editor, &mouse);
            LONG at = (LONG)SendMessageW(editor, EM_CHARFROMPOS, 0, (LPARAM)&mouse);
            CHARRANGE here = { at, at };
            SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&here);
            SendMessageW(editor, EM_SETSCROLLPOS, 0, (LPARAM)&scroll);
        }
    }
    LRESULT result = DefSubclassProc(editor, WM_SETFOCUS, wparam, lparam);
    SendMessageW(editor, EM_SETSCROLLPOS, 0, (LPARAM)&scroll);
    return result;
}

/* TRUE when the cursor is inside a table (Tab then moves between its cells, as the control does itself). */
static BOOL CaretInTable(HWND editor)
{
    PARAFORMAT2 paragraph = { 0 };
    paragraph.cbSize = sizeof(paragraph);
    SendMessageW(editor, EM_GETPARAFORMAT, 0, (LPARAM)&paragraph);
    return (paragraph.dwMask & PFM_TABLE) && (paragraph.wEffects & PFE_TABLE);
}

/* The formatting keys of a note's text, the same as in OneNote and Word:
 *   Tab / Shift+Tab on a list item (or several selected lines)  indent / outdent
 *   Alt+Shift+Right / Left                                       indent / outdent
 *   Ctrl+Alt+1, 2, 3 / Ctrl+Alt+0                                Heading 1-3 / Normal text
 *   Ctrl+.  Ctrl+/                                               bulleted / numbered list
 *   Ctrl+Space                                                   clear formatting
 * Returns 1 when the key changed the text's formatting (the caller marks the note as changed), 2 for the
 * character a used key would have typed, 0 otherwise. */
static BOOL g_format_key_swallow_char;
static BOOL AutoListOnSpace(HWND editor);
static BOOL ListEnter(HWND editor);
static BOOL HeadingEnter(HWND editor);
static BOOL ListBackspace(HWND editor);
static void ToggleListKind(HWND editor, int kind);
static int EditorFormatKey(HWND editor, UINT message, WPARAM wparam)
{
    if (message == WM_CHAR || message == WM_SYSCHAR) {
        if (g_format_key_swallow_char) {
            g_format_key_swallow_char = FALSE;
            return wparam == L'\t' || wparam == L' ' || wparam < 32 || wparam == L'.' || wparam == L'/' ? 2 : FALSE;
        }
        if (message == WM_CHAR && wparam == L' ' && AutoListOnSpace(editor)) return 1;
        return FALSE;
    }
    if (message != WM_KEYDOWN && message != WM_SYSKEYDOWN) return FALSE;
    g_format_key_swallow_char = FALSE;
    BOOL ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0, alt = (GetKeyState(VK_MENU) & 0x8000) != 0,
         shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    if (message == WM_KEYDOWN && !ctrl && !alt && !shift && wparam == VK_RETURN &&
        (ListEnter(editor) || HeadingEnter(editor))) {
        g_format_key_swallow_char = TRUE;
        return 1;
    }
    if (message == WM_KEYDOWN && !ctrl && !alt && !shift && wparam == VK_BACK && ListBackspace(editor)) {
        g_format_key_swallow_char = TRUE;
        return 1;
    }
    if (wparam == VK_TAB && !ctrl && !alt) {
        if (CaretInTable(editor)) return FALSE;
        PARAFORMAT2 paragraph = { 0 };
        paragraph.cbSize = sizeof(paragraph);
        SendMessageW(editor, EM_GETPARAFORMAT, 0, (LPARAM)&paragraph);
        CHARRANGE selection;
        SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
        BOOL several = SendMessageW(editor, EM_EXLINEFROMCHAR, 0, selection.cpMin) !=
                       SendMessageW(editor, EM_EXLINEFROMCHAR, 0, selection.cpMax);
        BOOL list = paragraph.wNumbering != 0;
        if (!list && !several && !(shift && paragraph.dxStartIndent > 0)) return FALSE; /* a plain Tab */
        IndentParagraphs(editor, !shift);
        g_format_key_swallow_char = TRUE;
        return TRUE;
    }
    if (alt && shift && !ctrl && (wparam == VK_RIGHT || wparam == VK_LEFT)) {
        IndentParagraphs(editor, wparam == VK_RIGHT);
        return TRUE;
    }
    if (ctrl && alt && !shift && (wparam == '0' || wparam == '1' || wparam == '2' || wparam == '3')) {
        ApplyParagraphStyle(editor, wparam == '0' ? IDM_STYLE_NORMAL : wparam == '1' ? IDM_STYLE_H1
                                    : wparam == '2' ? IDM_STYLE_H2 : IDM_STYLE_H3);
        g_format_key_swallow_char = TRUE;
        return TRUE;
    }
    if (ctrl && !alt && !shift && wparam == VK_SPACE) {
        ClearTextFormatting(editor);
        g_format_key_swallow_char = TRUE;
        return TRUE;
    }
    if (ctrl && !alt && !shift && wparam == VK_OEM_PERIOD) {
        ToggleListKind(editor, LIST_BULLET);
        g_format_key_swallow_char = TRUE;
        return TRUE;
    }
    if (ctrl && !alt && !shift && wparam == VK_OEM_2) {
        ToggleNumberedList(editor);
        g_format_key_swallow_char = TRUE;
        return TRUE;
    }
    return FALSE;
}

/* The shapes get their messages through this, so putting the marker down (Esc, typing) is said. */
static BOOL ShapesMessageSaying(HWND editor, ShapeSet **set, UINT message, WPARAM wparam, LPARAM lparam,
                                LRESULT *result, BOOL *changed)
{
    int before = ShapesTool();
    BOOL used = ShapesMessage(editor, set, message, wparam, lparam, result, changed);
    if (before == SHAPE_TOOL_MARKER && ShapesTool() != SHAPE_TOOL_MARKER) {
        ShowStatusMessage(L"Marker off.");
        NotedMainMenuRefresh(g_main_menu);
    }
    return used;
}

static LRESULT CALLBACK PaneEditorProc(HWND editor, UINT message, WPARAM wparam,
                                       LPARAM lparam, UINT_PTR id,
                                       DWORD_PTR data)
{
    if (message == WM_SETFOCUS) return FocusEditorInPlace(editor, wparam, lparam);
    (void)id;
    (void)data;
    if (g_pane_note && !g_pane_note->sealed) {
        LRESULT used = 0;
        BOOL changed = FALSE;
        if (message == WM_PAINT && !ShapesDragging() && ShapesLowestBottom(g_pane_note->shapes) > g_pane_note->room_bottom)
            g_pane_note->room_bottom = ShapesLowestBottom(g_pane_note->shapes);
        if (message == WM_LBUTTONDBLCLK && PictureDoubleClick(g_pane_note, editor, lparam)) return 0;
        if (ShapesMessageSaying(editor, &g_pane_note->shapes, message, wparam, lparam, &used, &changed)) {
            if (changed) {
                ShapesWrapApply(editor, g_pane_note->shapes);
                ShapesChanged(g_pane_note, g_pane_editor);
            }
            if (message == WM_LBUTTONUP && !ShapesDragging()) {
                DropTextCache();
                RedrawWindow(editor, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW); /* one clean frame */
            }
            return used;
        }
        if (message == WM_COPY || message == WM_CUT || message == WM_PASTE) {
            LRESULT done = ClipboardWithLinks(g_pane_note, editor, message, wparam, lparam,
                                              &g_pane_note->shapes, &changed);
            if (changed) ShapesChanged(g_pane_note, g_pane_editor);
            return done;
        }
        ShapesClipboardHook(editor, &g_pane_note->shapes, message, wparam, lparam, FALSE, &changed);
        if (changed && message == WM_TIMER) ShapesChanged(g_pane_note, g_pane_editor);
    }
    if (WikiEditorMessage(editor, message, wparam)) return 0;
    if (g_pane_note && !g_pane_note->sealed) {
        int format_key = EditorFormatKey(editor, message, wparam);
        if (format_key == 1) MarkPaneEdited();
        if (format_key) return 0;
    }
    if (InsertKeyClipboard(editor, message, wparam)) return 0;
    if (message == WM_CHAR && (wparam >= 32 || wparam == L'' || wparam == L'	')) {
        PlainAfterLink(g_pane_note, editor);
    }
    if (message == WM_CHAR && (wparam == L' ' || wparam == L'\r' || wparam == L'\t') && g_pane_note) {
        LRESULT typed = DefSubclassProc(editor, message, wparam, lparam);
        LinkTypedAddress(g_pane_note, editor);
        return typed;
    }
    if (message == WM_SETCURSOR && LOWORD(lparam) == HTCLIENT && g_pane_note && !g_pane_note->sealed) {
        POINT over;
        GetCursorPos(&over);
        ScreenToClient(editor, &over);
        LRESULT at = SendMessageW(editor, EM_CHARFROMPOS, 0, (LPARAM)&over);
        if (at >= 0 && FindNoteLinkAtPosition(g_pane_note, (LONG)at)) {
            SetCursor(LoadCursorW(NULL, IDC_HAND));
            return TRUE;
        }
    }
    if (message == WM_MOUSEMOVE && g_pane_note && !g_pane_note->sealed && !(wparam & MK_LBUTTON)) {
        /* The control puts its text cursor back on every move, so the hand has to be set after it. */
        POINT over = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        LRESULT at = SendMessageW(editor, EM_CHARFROMPOS, 0, (LPARAM)&over);
        if (at >= 0 && FindNoteLinkAtPosition(g_pane_note, (LONG)at)) {
            LRESULT moved = DefSubclassProc(editor, message, wparam, lparam);
            SetCursor(LoadCursorW(NULL, IDC_HAND));
            return moved;
        }
    }
    if (message == WM_SETCURSOR && CheckboxCursor(editor, lparam)) return TRUE;
    if (message == WM_SETCURSOR && WikiSetCursor(editor, lparam)) return TRUE;
    if (message == WM_PAINT && ShapesDragging() && g_pane_note &&
        !g_pane_note->sealed && PaintEditorBuffered(editor, g_pane_note->shapes, TRUE)) {
        return 0;
    }
    if (message == WM_PAINT) {
        if (g_text_cache) DropTextCache();
        LRESULT result = DefSubclassProc(editor, message, wparam, lparam);
        DrawRules(editor);
        ShapesPaint(editor, g_pane_note && !g_pane_note->sealed ? g_pane_note->shapes : NULL);
        DrawSpellingSquiggles(editor);
        return result;
    }
    if (message == WM_CONTEXTMENU) {
        ShowPaneContextMenu(editor, lparam);
        return 0;
    }
    if (message == WM_MOUSEWHEEL && !(GET_KEYSTATE_WPARAM(wparam) & MK_CONTROL)) {
        if (g_pane_note) EnsureRoomForShapes(g_pane_note, editor);
        ScrollEditorByWheel(editor, wparam);
        return 0;
    }
    if (g_pane_note && !g_pane_note->sealed &&
        (message == WM_LBUTTONDOWN || message == WM_MOUSEMOVE || message == WM_LBUTTONUP || message == WM_SETCURSOR || message == WM_CAPTURECHANGED)) {
        BOOL moved = FALSE;
        if (MergedBorderDrag(editor, message, lparam, &moved)) {
            if (moved) MarkPaneEdited();
            return 0;
        }
    }
    if (message == WM_LBUTTONDOWN) {
        POINT click = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        LRESULT hit = SendMessageW(editor, EM_CHARFROMPOS, 0, (LPARAM)&click);
        if (hit >= 0) {
            WCHAR glyph = CharAt(editor, (LONG)hit);
            if (glyph == CHECK_OFF || glyph == CHECK_ON) {
                POINT left = { 0, 0 }, right = { 0, 0 };
                SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&left, hit);
                SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&right, hit + 1);
                if (click.x >= left.x - 3 && click.x <= right.x + 4 &&
                    right.y == left.y) {
                    ToggleChecklistItemOn(editor, (LONG)hit);
                    return 0;
                }
            }
        }
    }
    if (message == WM_LBUTTONUP && g_pane_note) {
        WCHAR wiki_title[MAX_NOTE_TITLE_CHARS];
        if (WikiClickedLink(editor, lparam, wiki_title, _countof(wiki_title))) {
            LRESULT result = DefSubclassProc(editor, message, wparam, lparam);
            WikiOpen(g_pane_note, wiki_title);
            return result;
        }
        POINT point = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        LRESULT position = SendMessageW(editor, EM_CHARFROMPOS, 0, (LPARAM)&point);
        CHARRANGE picked;
        SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&picked);
        if (position >= 0 && picked.cpMin == picked.cpMax &&
            FindNoteLinkAtPosition(g_pane_note, (LONG)position)) {
            LRESULT result = DefSubclassProc(editor, message, wparam, lparam);
            FlushPaneToNote();
            CHARRANGE range = { (LONG)position, (LONG)position + 1 };
            OpenLinkAtRange(g_pane_note, range);
            return result;
        }
    }
    return DefSubclassProc(editor, message, wparam, lparam);
}

static void LayoutManager(HWND window, int width, int height)
{
    const int margin = 16;
    const int ribbon_height = g_main_menu ? NotedMainMenuHeight(g_main_menu) : 0;
    const int search_top = ribbon_height + 10;
    int top = search_top + 40;
    int body_height = height - top - 40;
    MoveWindow(GetDlgItem(window, ID_MANAGER_SEARCH), margin, search_top,
               width - 2 * margin, 30, TRUE);
    if (g_main_menu) MoveWindow(g_main_menu, 0, 0, width, ribbon_height, TRUE);
    int update_width = UpdateUiLayout(width - margin, height - 30, 20);
    MoveWindow(GetDlgItem(window, ID_MANAGER_STATUS), margin, height - 30,
               width - 2 * margin - update_width, 20, TRUE);

    {
        /* The notebook list is a plain list of pages; the table view keeps its
         * column headers (they are how you sort). */
        LONG_PTR style = GetWindowLongPtrW(g_note_list, GWL_STYLE);
        LONG_PTR wanted = g_notebook_view ? (style | LVS_NOCOLUMNHEADER)
                                          : (style & ~(LONG_PTR)LVS_NOCOLUMNHEADER);
        if (wanted != style) {
            SetWindowLongPtrW(g_note_list, GWL_STYLE, wanted);
            SetWindowPos(g_note_list, NULL, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                             SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }
    }
    int controls = g_notebook_view ? SW_SHOW : SW_HIDE;
    ShowWindow(g_note_list, g_notebook_view && !g_show_pages ? SW_HIDE : SW_SHOW);
    HWND pane_controls[] = { g_section_list, g_pane_title, g_pane_editor,
                             g_pane_popout, g_pane_pin, g_pane_code,
                             g_pane_copy, g_pane_tags, g_pane_reminder,
                             g_pane_tagbox, g_pane_branch, g_add_page,
                             g_backlink_label, g_trash_button };
    for (size_t i = 0; i < _countof(pane_controls); ++i) {
        if (pane_controls[i]) ShowWindow(pane_controls[i], controls);
    }
    if (g_backlinks) {
        ShowWindow(g_backlinks, g_notebook_view && g_backlink_count > 0 ? SW_SHOW : SW_HIDE);
    }
    if (g_notebook_view) {
        /* Folded columns are hidden; the note takes their room. */
        int sections = g_show_sections ? SW_SHOW : SW_HIDE;
        int pages = g_show_pages ? SW_SHOW : SW_HIDE;
        ShowWindow(g_section_list, sections);
        if (g_trash_button) ShowWindow(g_trash_button, sections);
        if (g_add_page) ShowWindow(g_add_page, pages);
    }

    if (!g_notebook_view) {
        int list_width = width - 2 * margin;
        body_height -= AiUiLayout(margin, top + body_height, 240);
        MoveWindow(g_note_list, margin, top, list_width, body_height, TRUE);
        ListView_SetColumnWidth(g_note_list, 1, 150);
        ListView_SetColumnWidth(g_note_list, 2, 150);
        ListView_SetColumnWidth(g_note_list, 3, 130);
        ListView_SetColumnWidth(g_note_list, 4, 190);
        ListView_SetColumnWidth(g_note_list, 0,
                                list_width > 770 ? list_width - 620 : 150);
        return;
    }

    const int gap = 8;
    const int section_width = 240;
    int list_width = (width - 2 * margin) * 27 / 100;
    if (list_width < 230) list_width = 230;
    if (list_width > 340) list_width = 340;
    int list_x = margin + (g_show_sections ? section_width + gap : 0);
    int pane_x = list_x + (g_show_pages ? list_width + gap : 0);
    int pane_width = width - margin - pane_x;
    if (pane_width < 200) pane_width = 200;

    /* The tree, and the Trash on its own row at the bottom edge. */
    const int trash_height = 34;
    int download_height = AiUiLayout(margin, top + body_height - trash_height - 4, section_width);
    MoveWindow(g_section_list, margin, top, section_width, body_height - trash_height - 4 - download_height, TRUE);
    if (g_trash_button) {
        MoveWindow(g_trash_button, margin, top + body_height - trash_height, section_width,
                   trash_height, TRUE);
    }
    /* The middle column: "Add page" on top, then the page titles. */
    if (g_add_page) MoveWindow(g_add_page, list_x, top, 128, 30, TRUE);
    MoveWindow(g_note_list, list_x, top + 36, list_width, body_height - 36, TRUE);
    ListView_SetColumnWidth(g_note_list, 1, 0);
    ListView_SetColumnWidth(g_note_list, 3, 0);
    ListView_SetColumnWidth(g_note_list, 4, 0);
    ListView_SetColumnWidth(g_note_list, 2, 0);
    ListView_SetColumnWidth(g_note_list, 0, list_width - 24);

    /* Title, then a row with the note's branch (dropdown) and its tags. */
    MoveWindow(g_pane_title, pane_x, top, pane_width, 36, TRUE);
    int meta_y = top + 42;
    int branch_width = pane_width * 45 / 100;
    if (branch_width > 280) branch_width = 280;
    if (g_pane_branch) {
        MoveWindow(g_pane_branch, pane_x, meta_y, branch_width, 320, TRUE);
    }
    if (g_pane_tagbox) {
        MoveWindow(g_pane_tagbox, pane_x + branch_width + 8, meta_y,
                   pane_width - branch_width - 8, 26, TRUE);
    }
    top += 34; /* everything below moves down by that row */
    body_height -= 34;
    int button_y = top + 44;
    MoveWindow(g_pane_popout, pane_x, button_y, 92, 28, TRUE);
    MoveWindow(g_pane_pin, pane_x + 98, button_y, 86, 28, TRUE);
    MoveWindow(g_pane_code, pane_x + 190, button_y, 78, 28, TRUE);
    MoveWindow(g_pane_copy, pane_x + 274, button_y, 78, 28, TRUE);
    MoveWindow(g_pane_tags, pane_x + 358, button_y, 84, 28, TRUE);
    if (g_pane_reminder) {
        int reminder_x = pane_x + 454;
        int reminder_w = pane_x + pane_width - reminder_x;
        MoveWindow(g_pane_reminder, reminder_x, button_y,
                   reminder_w > 0 ? reminder_w : 0, 28, TRUE);
    }
    /* Under the page: "Linked from", the notes that link to this one. */
    int shown_links = g_backlink_count > 4 ? 4 : g_backlink_count;
    int links_height = 26 + (shown_links > 0 ? shown_links * 20 + 8 : 0);
    int editor_height = body_height - 82 - links_height;
    if (editor_height < 80) editor_height = 80;
    MoveWindow(g_pane_editor, pane_x, top + 82, pane_width, editor_height, TRUE);
    if (g_backlink_label) {
        MoveWindow(g_backlink_label, pane_x, top + 82 + editor_height + 4,
                   pane_width, 22, TRUE);
    }
    if (g_backlinks) {
        MoveWindow(g_backlinks, pane_x, top + 82 + editor_height + 28, pane_width,
                   shown_links * 20 + 4, TRUE);
    }
    /* Children were moved one by one; repaint everything so no ghost of a
     * button is left at its old position. */
    RedrawWindow(window, NULL, NULL,
                 RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

/* Fold or unfold the sections and pages columns. */
static void SetPanelsVisible(BOOL sections, BOOL pages)
{
    g_show_sections = sections;
    g_show_pages = pages;
    SaveSettings();
    if (g_manager) {
        RECT client;
        GetClientRect(g_manager, &client);
        LayoutManager(g_manager, client.right, client.bottom);
    }
    if (g_pane_editor && g_notebook_view && !sections && !pages) SetFocus(g_pane_editor);
}

static void SetManagerViewMode(BOOL notebook)
{
    if (g_notebook_view == notebook) return;
    FlushPaneToNote();
    g_notebook_view = notebook;
    SaveSettings();
    if (g_manager) {
        RECT client;
        GetClientRect(g_manager, &client);
        LayoutManager(g_manager, client.right, client.bottom);
    }
    RefreshNoteList();
    if (notebook) UpdatePaneFromSelection();
}

/* The tag box beside the title: on Enter (or leaving the box) the note gets
 * the typed tags and the tree follows it into its new branch. */
static void CommitPaneTags(void)
{
    Note *note = g_pane_note;
    if (!g_pane_tagbox || !note || !NoteExists(note) || note->sealed) return;
    WCHAR text[MAX_NOTE_TAGS_CHARS] = L"";
    GetWindowTextW(g_pane_tagbox, text, (int)_countof(text));
    /* "Animal / Wild ," -> tidy spacing; the tree tidies the rest. */
    size_t length = wcslen(text);
    while (length > 0 && (iswspace(text[length - 1]) || text[length - 1] == L',')) {
        text[--length] = L'\0';
    }
    const WCHAR *start = text;
    while (*start && iswspace(*start)) ++start;
    if (wcscmp(start, note->tags) == 0) return;
    wcscpy_s(note->tags, _countof(note->tags), start);
    MarkNoteModified(note);
    ScheduleSave();

    /* Tags are labels: the note stays where it is, the Tags list updates. */
    RefreshNoteList();
    SelectNoteInList(note);
    UpdatePinButton();
    ShowStatusMessage(note->tags[0] ? L"\U0001F3F7 Tags saved."
                                    : L"\U0001F3F7 Tags removed.");
}

/* Tab through the page's boxes in writing order: title, group, tags, then the note (Shift+Tab goes back).
 * The window is not a dialog, so nothing else moves the focus. */
static BOOL PaneTabKey(HWND from, UINT message, WPARAM wparam)
{
    if (wparam != VK_TAB && !(message == WM_CHAR && wparam == L'\t')) return FALSE;
    if (message == WM_CHAR) return TRUE; /* the Tab character itself: nothing to type in these boxes */
    if (message != WM_KEYDOWN || (GetKeyState(VK_CONTROL) & 0x8000) || (GetKeyState(VK_MENU) & 0x8000)) return FALSE;
    HWND order[4] = { g_pane_title, g_pane_branch, g_pane_tagbox, g_pane_editor };
    int at = -1;
    for (int i = 0; i < 4; ++i) if (order[i] == from) at = i;
    if (at < 0) return FALSE;
    int step = (GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1;
    for (int i = at + step; i >= 0 && i < 4; i += step) {
        if (order[i] && IsWindowVisible(order[i]) && IsWindowEnabled(order[i])) {
            SetFocus(order[i]);
            if (i != 3 && order[i] != g_pane_branch) SendMessageW(order[i], EM_SETSEL, 0, -1);
            return TRUE;
        }
    }
    return TRUE;
}

/* With the clipboard open. */
static void PutClipboardBytes(UINT format, const void *data, size_t bytes)
{
    HGLOBAL memory = format ? GlobalAlloc(GMEM_MOVEABLE, bytes) : NULL;
    void *into = memory ? GlobalLock(memory) : NULL;
    if (into) {
        memcpy(into, data, bytes);
        GlobalUnlock(memory);
        if (SetClipboardData(format, memory)) return;
    }
    if (memory) GlobalFree(memory);
}

static LRESULT CALLBACK PaneTabProc(HWND box, UINT message, WPARAM wparam, LPARAM lparam, UINT_PTR id,
                                    DWORD_PTR data)
{
    (void)id;
    (void)data;
    if ((message == WM_KEYDOWN || message == WM_CHAR) && PaneTabKey(box, message, wparam)) return 0;
    /* a locked note's title is hidden with it, so a copy of it is kept like its text */
    if ((message == WM_COPY || message == WM_CUT) && box == g_pane_title && g_pane_note &&
        NoteExists(g_pane_note) && g_pane_note->locked) {
        DWORD from = 0, to = 0;
        SendMessageW(box, EM_GETSEL, (WPARAM)&from, (LPARAM)&to);
        WCHAR title[MAX_NOTE_TITLE_CHARS] = L"";
        DWORD length = (DWORD)GetWindowTextW(box, title, _countof(title));
        if (from < to && to <= length && OpenClipboard(box)) {
            title[to] = L'\0';
            EmptyClipboard();
            NoteLockMarkLockedCopy();
            PutClipboardBytes(CF_UNICODETEXT, title + from, (to - from + 1) * sizeof(WCHAR));
            CloseClipboard();
            if (message == WM_CUT) SendMessageW(box, EM_REPLACESEL, TRUE, (LPARAM)L"");
        }
        SecureZeroMemory(title, sizeof(title));
        return 0;
    }
    return DefSubclassProc(box, message, wparam, lparam);
}

static LRESULT CALLBACK TagBoxProc(HWND box, UINT message, WPARAM wparam,
                                   LPARAM lparam, UINT_PTR id, DWORD_PTR data)
{
    (void)id;
    (void)data;
    if ((message == WM_KEYDOWN || message == WM_CHAR) && PaneTabKey(box, message, wparam)) return 0;
    if (message == WM_KEYDOWN && wparam == VK_RETURN) {
        CommitPaneTags();
        if (g_pane_editor) SetFocus(g_pane_editor);
        return 0;
    }
    if (message == WM_KEYDOWN && wparam == VK_ESCAPE) {
        SetWindowTextW(box, g_pane_note && NoteExists(g_pane_note) ? g_pane_note->tags
                                                                   : L"");
        if (g_pane_editor) SetFocus(g_pane_editor);
        return 0;
    }
    if (message == WM_CHAR && (wparam == L'\r' || wparam == 27)) return 0;
    if (message == WM_KILLFOCUS) {
        LRESULT result = DefSubclassProc(box, message, wparam, lparam);
        CommitPaneTags();
        return result;
    }
    return DefSubclassProc(box, message, wparam, lparam);
}

static BOOL CreateNotebookControls(HWND window)
{
    g_section_list = CreateWindowExW(
        0, WC_TREEVIEWW, L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | TVS_HASBUTTONS | TVS_LINESATROOT |
            TVS_SHOWSELALWAYS | TVS_FULLROWSELECT | TVS_TRACKSELECT |
            TVS_NOHSCROLL,
        0, 0, 10, 10, window, (HMENU)(INT_PTR)ID_SECTION_LIST, g_instance, NULL);
    if (g_section_list) {
        TreeView_SetExtendedStyle(g_section_list, TVS_EX_DOUBLEBUFFER,
                                  TVS_EX_DOUBLEBUFFER);
        TreeView_SetItemHeight(g_section_list, 26);
        TreeView_SetIndent(g_section_list, 14);
    }
    g_trash_button = CreateWindowExW(
        0, L"BUTTON", L"Trash", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0,
        10, 10, window, (HMENU)(INT_PTR)ID_TRASH_BUTTON, g_instance, NULL);
    g_pane_title = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 10, 10,
        window, (HMENU)(INT_PTR)ID_PANE_TITLE, g_instance, NULL);
    g_pane_popout = CreateWindowExW(
        0, L"BUTTON", L"Pop out", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 10,
        10, window, (HMENU)(INT_PTR)ID_PANE_POPOUT, g_instance, NULL);
    g_pane_pin = CreateWindowExW(
        0, L"BUTTON", L"\x2606 Pin", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0,
        10, 10, window, (HMENU)(INT_PTR)ID_PANE_PIN, g_instance, NULL);
    g_pane_code = CreateWindowExW(
        0, L"BUTTON", L"Code", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 10, 10,
        window, (HMENU)(INT_PTR)ID_PANE_CODE, g_instance, NULL);
    g_pane_copy = CreateWindowExW(
        0, L"BUTTON", L"Copy", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 10, 10,
        window, (HMENU)(INT_PTR)ID_PANE_COPY, g_instance, NULL);
    g_pane_tags = CreateWindowExW(
        0, L"BUTTON", L"Tags...", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 10,
        10, window, (HMENU)(INT_PTR)ID_PANE_TAGS, g_instance, NULL);
    g_add_page = CreateWindowExW(
        0, L"BUTTON", L"\x2795  Add page", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0,
        10, 10, window, (HMENU)(INT_PTR)ID_ADD_PAGE, g_instance, NULL);
    g_pane_branch = CreateWindowExW(
        0, L"COMBOBOX", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
        0, 0, 10, 300, window, (HMENU)(INT_PTR)ID_PANE_BRANCH, g_instance, NULL);
    g_pane_tagbox = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 10, 10, window,
        (HMENU)(INT_PTR)ID_PANE_TAGBOX, g_instance, NULL);
    if (g_pane_tagbox) {
        SendMessageW(g_pane_tagbox, EM_LIMITTEXT, MAX_NOTE_TAGS_CHARS - 1, 0);
        SendMessageW(g_pane_tagbox, 0x1501 /* EM_SETCUEBANNER */, TRUE,
                     (LPARAM)Tr(L"\U0001F3F7 Tags, e.g. urgent, vendor"));
        SetWindowSubclass(g_pane_tagbox, TagBoxProc, 3, 0);
    }
    g_pane_reminder = CreateWindowExW(
        0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_NOPREFIX | SS_ENDELLIPSIS |
            SS_CENTERIMAGE,
        0, 0, 10, 10, window, (HMENU)(INT_PTR)ID_PANE_REMINDER, g_instance, NULL);
    g_pane_editor = CreateWindowExW(
        0, L"RICHEDIT50W", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | WS_CLIPSIBLINGS | ES_MULTILINE |
            ES_AUTOVSCROLL | ES_WANTRETURN,
        0, 0, 10, 10, window, (HMENU)(INT_PTR)ID_PANE_EDITOR, g_instance, NULL);
    if (!g_section_list || !g_pane_title || !g_pane_popout || !g_pane_pin ||
        !g_pane_code || !g_pane_copy || !g_pane_tags || !g_pane_editor) {
        return FALSE;
    }
    HWND fonted[] = { g_section_list, g_pane_title, g_pane_popout, g_pane_pin,
                      g_pane_code, g_pane_copy, g_pane_tags, g_pane_reminder,
                      g_pane_tagbox, g_pane_branch, g_add_page };
    for (size_t i = 0; i < _countof(fonted); ++i) {
        SendMessageW(fonted[i], WM_SETFONT, (WPARAM)g_font_ui, TRUE);
    }
    SendMessageW(g_pane_title, WM_SETFONT, (WPARAM)g_font_title, TRUE);
    TreeView_SetItemHeight(g_section_list, 26); /* after the font, which resets it */
    SendMessageW(g_pane_title, 0x1501 /* EM_SETCUEBANNER */, FALSE,
                 (LPARAM)Tr(L"Untitled note"));
    SendMessageW(g_pane_editor, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
                 MAKELONG(12, 12));
    {
        /* Default look for plain text typed into an empty pane. */
        CHARFORMAT2W format = { 0 };
        format.cbSize = sizeof(format);
        format.dwMask = CFM_FACE | CFM_SIZE;
        format.yHeight = 220;
        wcscpy_s(format.szFaceName, _countof(format.szFaceName), L"Segoe UI");
        SendMessageW(g_pane_editor, EM_SETCHARFORMAT, SCF_DEFAULT,
                     (LPARAM)&format);
    }
    SendMessageW(g_pane_title, EM_LIMITTEXT, MAX_NOTE_TITLE_CHARS - 1, 0);
    SendMessageW(g_pane_editor, EM_SETLIMITTEXT, MAX_TEXT_CHARS, 0);
    SendMessageW(g_pane_editor, EM_SETEVENTMASK, 0,
                 ENM_CHANGE | ENM_LINK | ENM_SELCHANGE | ENM_DROPFILES);
    DragAcceptFiles(g_pane_editor, TRUE); /* pictures can be dropped on the page */
    SendMessageW(g_pane_editor, EM_AUTOURLDETECT, AURL_ENABLEURL | AURL_ENABLEEMAILADDR, 0);
    SetWindowSubclass(g_pane_editor, PaneEditorProc, 2, 0);
    SetWindowSubclass(g_pane_title, PaneTabProc, 4, 0);
    if (g_pane_branch) SetWindowSubclass(g_pane_branch, PaneTabProc, 4, 0);
    EnablePane(FALSE);
    return TRUE;
}

static BOOL NoteBodyContains(const Note *note, const WCHAR *query)
{
    if (!query[0] || !note->editor) return FALSE;
    int length = GetWindowTextLengthW(note->editor);
    if (length <= 0) return FALSE;
    WCHAR *text = (WCHAR *)calloc((size_t)length + 1, sizeof(WCHAR));
    if (!text) return FALSE;
    GetWindowTextW(note->editor, text, length + 1);
    BOOL found = ContainsIgnoreCase(text, query);
    free(text);
    return found;
}

/* " (daily)" or ", every day" for a repeating reminder. */
static void AlarmRepeatText(int repeat, BOOL friendly, WCHAR *out, size_t capacity)
{
    static const WCHAR *days[7] = { L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat" };
    out[0] = L'\0';
    switch (ALARM_KIND(repeat)) {
    case ALARM_REPEAT_DAILY:
        wcscpy_s(out, capacity, Tr(friendly ? L", every day" : L" (daily)"));
        break;
    case ALARM_REPEAT_WEEKLY:
        wcscpy_s(out, capacity, Tr(friendly ? L", every week" : L" (weekly)"));
        break;
    case ALARM_REPEAT_DAYS: {
        WCHAR list[40] = L"";
        static const int order[7] = { 1, 2, 3, 4, 5, 6, 0 };
        for (int i = 0; i < 7; ++i) {
            if (ALARM_MASK(repeat) & (1 << order[i])) {
                if (list[0]) wcscat_s(list, _countof(list), L", ");
                wcscat_s(list, _countof(list), Tr(days[order[i]]));
            }
        }
        swprintf_s(out, capacity, friendly ? L", every %s" : L" (%s)", list);
        break;
    }
    case ALARM_REPEAT_MONTHLY:
        wcscpy_s(out, capacity, Tr(friendly ? L", every month" : L" (monthly)"));
        break;
    case ALARM_REPEAT_YEARLY:
        wcscpy_s(out, capacity, Tr(friendly ? L", every year" : L" (yearly)"));
        break;
    default:
        break;
    }
}

static void FormatAlarmText(const Note *note, WCHAR *text, size_t capacity)
{
    text[0] = L'\0';
    if (!note->alarm.dwLowDateTime && !note->alarm.dwHighDateTime) return;
    FILETIME local_time;
    SYSTEMTIME time;
    if (!FileTimeToLocalFileTime(&note->alarm, &local_time) ||
        !FileTimeToSystemTime(&local_time, &time)) {
        return;
    }
    WCHAR repeat[48];
    AlarmRepeatText(note->alarm_repeat, FALSE, repeat, _countof(repeat));
    swprintf_s(text, capacity, L"%04u-%02u-%02u %02u:%02u%s", time.wYear,
               time.wMonth, time.wDay, time.wHour, time.wMinute, repeat);
}

/* "Today 14:30", "Tomorrow 09:00", "Friday 09:00", "Mon 24 Nov 09:00",
 * plus ", every day" / ", every week" for repeating reminders. */
static void FormatAlarmFriendly(const Note *note, WCHAR *text, size_t capacity)
{
    text[0] = L'\0';
    if (!note || (!note->alarm.dwLowDateTime && !note->alarm.dwHighDateTime)) return;
    FILETIME local;
    SYSTEMTIME when, now;
    if (!FileTimeToLocalFileTime(&note->alarm, &local) ||
        !FileTimeToSystemTime(&local, &when)) {
        return;
    }
    GetLocalTime(&now);
    SYSTEMTIME day_a = when, day_b = now;
    day_a.wHour = day_a.wMinute = day_a.wSecond = day_a.wMilliseconds = 0;
    day_b.wHour = day_b.wMinute = day_b.wSecond = day_b.wMilliseconds = 0;
    FILETIME file_a, file_b;
    SystemTimeToFileTime(&day_a, &file_a);
    SystemTimeToFileTime(&day_b, &file_b);
    LONGLONG a = (LONGLONG)(((ULONGLONG)file_a.dwHighDateTime << 32) | file_a.dwLowDateTime);
    LONGLONG b = (LONGLONG)(((ULONGLONG)file_b.dwHighDateTime << 32) | file_b.dwLowDateTime);
    LONGLONG days = (a - b) / 864000000000LL;

    WCHAR day[48] = L"";
    if (days == 0) {
        wcscpy_s(day, _countof(day), Tr(L"Today"));
    } else if (days == 1) {
        wcscpy_s(day, _countof(day), Tr(L"Tomorrow"));
    } else if (days == -1) {
        wcscpy_s(day, _countof(day), Tr(L"Yesterday"));
    } else {
        const WCHAR *pattern = days > 1 && days < 7       ? L"dddd"
                               : when.wYear == now.wYear ? L"ddd d MMM"
                                                         : L"ddd d MMM yyyy";
        GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &when, pattern, day,
                        (int)_countof(day), NULL);
    }
    WCHAR time[32] = L"";
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &when, NULL, time,
                    (int)_countof(time));
    WCHAR repeat[56];
    AlarmRepeatText(note->alarm_repeat, TRUE, repeat, _countof(repeat));
    swprintf_s(text, capacity, L"%s %s%s", day, time, repeat);
}

/* Notes in the list's normal order, pins aside... */
static int CompareShownBase(const void *a, const void *b)
{
    return CompareNoteRows((LPARAM)*(Note *const *)a, (LPARAM)*(Note *const *)b, 0);
}

static int CompareSeqNewestFirst(const void *a, const void *b)
{
    const Note *x = *(const Note *const *)a, *y = *(const Note *const *)b;
    return x->pin_seq == y->pin_seq ? 0 : x->pin_seq > y->pin_seq ? -1 : 1;
}

static int CompareSeqOldestFirst(const void *a, const void *b)
{
    return -CompareSeqNewestFirst(a, b);
}

static int CompareSlotThenSeq(const void *a, const void *b)
{
    const Note *x = *(const Note *const *)a, *y = *(const Note *const *)b;
    if (x->pin_slot != y->pin_slot) return x->pin_slot < y->pin_slot ? -1 : 1;
    return x->pin_seq < y->pin_seq ? -1 : x->pin_seq > y->pin_seq ? 1 : 0;
}

/* Where pinned notes go (the Pinned notes setting):
 *   0  the newest pins on top, the oldest at the bottom
 *   1  always on top (in the order they were pinned)
 *   2  always at the bottom
 *   3  custom: each stays at the row it had when pinned */
static void ApplyPinLayout(Note **rows, int count, int bit)
{
    static Note *pinned[MAX_NOTES];
    static Note *plain[MAX_NOTES];
    int p = 0, u = 0;
    for (int i = 0; i < count; ++i) {
        if (rows[i]->pins & bit) pinned[p++] = rows[i];
        else plain[u++] = rows[i];
    }
    if (p == 0) return;
    int out = 0;
    switch (g_pin_mode) {
    case 0: {
        qsort(pinned, (size_t)p, sizeof(pinned[0]), CompareSeqNewestFirst);
        int top = (p + 1) / 2;
        for (int i = 0; i < top; ++i) rows[out++] = pinned[i];
        for (int i = 0; i < u; ++i) rows[out++] = plain[i];
        for (int i = top; i < p; ++i) rows[out++] = pinned[i];
        break;
    }
    case 2:
        qsort(pinned, (size_t)p, sizeof(pinned[0]), CompareSeqOldestFirst);
        for (int i = 0; i < u; ++i) rows[out++] = plain[i];
        for (int i = 0; i < p; ++i) rows[out++] = pinned[i];
        break;
    case 3: {
        qsort(pinned, (size_t)p, sizeof(pinned[0]), CompareSlotThenSeq);
        for (int i = 0; i < u; ++i) rows[i] = plain[i];
        int have = u;
        for (int i = 0; i < p; ++i) {
            int at = pinned[i]->pin_slot < have ? pinned[i]->pin_slot : have;
            for (int k = have; k > at; --k) rows[k] = rows[k - 1];
            rows[at] = pinned[i];
            ++have;
        }
        break;
    }
    default:
        qsort(pinned, (size_t)p, sizeof(pinned[0]), CompareSeqOldestFirst);
        for (int i = 0; i < p; ++i) rows[out++] = pinned[i];
        for (int i = 0; i < u; ++i) rows[out++] = plain[i];
        break;
    }
}

static int CALLBACK CompareByRank(LPARAM left, LPARAM right, LPARAM sort)
{
    (void)sort;
    int a = ((Note *)left)->list_rank, b = ((Note *)right)->list_rank;
    return a < b ? -1 : a > b ? 1 : 0;
}

static void RefreshNoteList(void)
{
    if (!g_note_list) return;
    NotedMainMenuRefresh(g_main_menu);

    /* Keep every selected note selected across a refresh, not just the first,
     * so Ctrl+click and Shift+click selections survive the autosave refresh. */
    Note *selected_notes[MAX_NOTES];
    int selected_count = CollectSelectedNotes(selected_notes, MAX_NOTES);
    WCHAR query[256] = { 0 };
    if (g_search_edit) {
        GetWindowTextW(g_search_edit, query, (int)_countof(query));
    }
    g_list_refreshing = TRUE;
    RefreshSectionList();
    if (g_notebook_view && g_section_kind == SECTION_FOLDER) {
        Note *pages[MAX_NOTES];
        BranchPages(g_section_tag, pages, MAX_NOTES); /* settle the order */
        if (FolderKindOf(g_section_tag) == FK_BRANCH) {
            for (int i = 0; i < g_folder_count; ++i) {
                if (FolderIsInside(g_folders[i], g_section_tag)) {
                    BranchPages(g_folders[i], pages, MAX_NOTES);
                }
            }
        }
    }
    ListView_DeleteAllItems(g_note_list);

    /* Typing in the search box looks through every note, in every branch and
     * tag; the branch picked on the left only matters when it is empty. */
    BOOL searching = query[0] != L'\0';
    DWORD total_count = 0;
    for (Note *note = g_notes; note; note = note->next) {
        ++total_count;
        if (searching) {
            if (note->trashed_day) continue;
        } else if (!NoteInSection(note)) {
            continue;
        }
        WCHAR created[32];
        WCHAR modified[32];
        FormatNoteDate(note->created, created, _countof(created));
        FormatNoteDate(note->modified, modified, _countof(modified));
        WCHAR alarm_text[48];
        FormatAlarmText(note, alarm_text, _countof(alarm_text));
        if (!ContainsIgnoreCase(note->title, query) &&
            !ContainsIgnoreCase(created, query) &&
            !ContainsIgnoreCase(modified, query) &&
            !ContainsIgnoreCase(note->tags, query) &&
            !ContainsIgnoreCase(alarm_text, query) &&
            !NoteBodyContains(note, query)) {
            continue;
        }

        WCHAR friendly[80];
        FormatAlarmFriendly(note, friendly, _countof(friendly));
        WCHAR reminder[88] = L"";
        if (friendly[0]) {
            swprintf_s(reminder, _countof(reminder), L"\x23F0 %s", friendly);
        }
        /* In the notebook the middle column is a list of page titles, like
         * OneNote; a page with no title shows its first line. */
        WCHAR shown_title[MAX_NOTE_TITLE_CHARS * 2 + 8];
        WCHAR name[MAX_NOTE_TITLE_CHARS];
        if (g_notebook_view) {
            NoteTreeLabel(note, name, _countof(name));
            swprintf_s(shown_title, _countof(shown_title), L"%s%s%s",
                       (note->pins & PinBitForView()) ? L"\U0001F4CC " : L"",
                       friendly[0] ? L"\x23F0 " : L"", name);
            if (searching && note->folder[0]) {
                /* Say where a result lives. */
                wcscat_s(shown_title, _countof(shown_title), L"   \x00B7  ");
                wcscat_s(shown_title, _countof(shown_title), ShownName(note->folder));
            }
        } else {
            swprintf_s(shown_title, _countof(shown_title), L"%s%s",
                       note->locked ? L"\U0001F512 " : L"", TitleOrLocked(note));
        }

        LVITEMW item = { 0 };
        item.mask = LVIF_TEXT | LVIF_PARAM | LVIF_INDENT;
        item.iItem = ListView_GetItemCount(g_note_list);
        item.pszText = shown_title;
        item.lParam = (LPARAM)note;
        /* Sub-pages are indented under their page (the list's image is 1px
         * wide, so the indent is in pixels). */
        item.iIndent = g_notebook_view && SectionIsGroup()
                           ? 6 + note->page_level * 22 : 6;
        int row = ListView_InsertItem(g_note_list, &item);
        if (row >= 0) {
            ListView_SetItemText(g_note_list, row, 1, created);
            /* The notebook list has one date column: it shows the reminder
             * when there is one, otherwise the last change. */
            ListView_SetItemText(g_note_list, row, 2,
                                 g_notebook_view && reminder[0] ? reminder : modified);
            ListView_SetItemText(g_note_list, row, 3, note->tags);
            ListView_SetItemText(g_note_list, row, 4, reminder);
            for (int s = 0; s < selected_count; ++s) {
                if (selected_notes[s] == note) {
                    UINT state = s == 0 ? LVIS_SELECTED | LVIS_FOCUSED
                                        : LVIS_SELECTED;
                    ListView_SetItemState(g_note_list, row, state, state);
                    break;
                }
            }
        }
    }

    if (g_notebook_view) {
        /* Sort the way the list normally goes, then put the pinned notes where
         * the pin settings say, and show the result. */
        static Note *shown[MAX_NOTES];
        int shown_count = 0;
        int rows = ListView_GetItemCount(g_note_list);
        for (int row = 0; row < rows && shown_count < MAX_NOTES; ++row) {
            LVITEMW item = { 0 };
            item.mask = LVIF_PARAM;
            item.iItem = row;
            if (ListView_GetItem(g_note_list, &item) && item.lParam) {
                shown[shown_count++] = (Note *)item.lParam;
            }
        }
        qsort(shown, (size_t)shown_count, sizeof(shown[0]), CompareShownBase);
        if (!searching && g_sort_column < 0) {
            ApplyPinLayout(shown, shown_count, PinBitForView());
        }
        for (int i = 0; i < shown_count; ++i) shown[i]->list_rank = i;
        ListView_SortItems(g_note_list, CompareByRank, 0);
    } else if (g_sort_column >= 0) {
        ListView_SortItems(g_note_list, CompareNoteRows, 0);
    }
    g_list_refreshing = FALSE;
    /* A found note being written in may stop matching: it stays on the page all the same. */
    BOOL writing = searching && g_pane_note && !g_pane_note->trashed_day &&
                   (GetFocus() == g_pane_editor || GetFocus() == g_pane_title);
    if (searching && !writing && g_notebook_view && ListView_GetItemCount(g_note_list) > 0 &&
        ListView_GetSelectedCount(g_note_list) == 0) {
        /* Show the first result straight away. */
        ListView_SetItemState(g_note_list, 0, LVIS_SELECTED | LVIS_FOCUSED,
                              LVIS_SELECTED | LVIS_FOCUSED);
    }
    UpdatePaneFromSelection();
    if (g_notebook_view && !writing && g_pane_note && ListView_GetItemCount(g_note_list) == 0) {
        /* An empty branch or group (or a search with no result): there is no page to show, so the
         * pane must not keep showing the one that was open before. Typing there would change a page
         * that is not in this list. Add page makes the first one. */
        LoadNoteIntoPane(NULL, TRUE);
    }
    UpdatePaneReminder();

    if (g_manager) {
        WCHAR status[200];
        if (searching) {
            swprintf_s(status, _countof(status),
                       L"\U0001F50D %d note%s contain \"%.60s\" in all branches. "
                       L"Press Esc to clear the search.",
                       ListView_GetItemCount(g_note_list),
                       ListView_GetItemCount(g_note_list) == 1 ? L"" : L"s", query);
        } else if (g_status_message[0] && GetTickCount() - g_status_since < 8000) {
            wcscpy_s(status, _countof(status), g_status_message);
        } else {
            g_status_message[0] = L'\0';
            swprintf_s(status, _countof(status), L"%d of %lu notes. "
                       L"Double-click a note to open it.",
                       ListView_GetItemCount(g_note_list), total_count);
        }
        SetDlgItemTextW(g_manager, ID_MANAGER_STATUS, status);
    }
}

/* A message in the manager's status line for a few seconds, e.g. to confirm
 * when a reminder will go off. */
static void ShowStatusMessage(const WCHAR *text)
{
    text = Tr(text);
    /* a translation can be longer than the English: cut it rather than fail */
    wcsncpy_s(g_status_message, _countof(g_status_message), text, _TRUNCATE);
    g_status_since = GetTickCount();
    if (g_manager) {
        SetDlgItemTextW(g_manager, ID_MANAGER_STATUS, text);
        SetTimer(g_manager, ID_STATUS_TIMER, 8100, NULL);
    }
}

static int CALLBACK CompareNoteRows(LPARAM left_param, LPARAM right_param,
                                    LPARAM sort_param)
{
    (void)sort_param;
    Note *left = (Note *)left_param;
    Note *right = (Note *)right_param;
    int result = 0;
    if (g_notebook_view && SectionIsFlatList() && g_sort_column < 0) {
        /* The user's own order. Notes not placed yet (new ones) come first,
         * pinned first and then the most recently changed. */
        if (left->all_order != right->all_order) {
            return left->all_order < right->all_order ? -1 : 1;
        }
    }
    if (g_notebook_view && SectionIsOrdered()) {
        /* Pages in the user's order, sub-pages under their page. In a branch:
         * the branch's own general order, and for pages not placed yet the
         * pages of each group in the order of the groups. */
        if (SectionIsBranch()) {
            int lo = left->branch_order > 0 ? left->branch_order : INT_MAX;
            int ro = right->branch_order > 0 ? right->branch_order : INT_MAX;
            if (lo != ro) return lo < ro ? -1 : 1;
        }
        if (_wcsicmp(left->folder, right->folder) != 0) {
            int a = FindFolder(left->folder);
            int b = FindFolder(right->folder);
            if (a != b) return a < b ? -1 : 1;
        }
        return ComparePageOrder(&left, &right);
    }
    if (g_sort_column < 0) {
        /* Default order: most recently changed first (in the table view pinned
         * notes first; in the notebook the pin settings place them). */
        if (!g_notebook_view) {
            BOOL left_pinned = NoteIsPinned(left);
            BOOL right_pinned = NoteIsPinned(right);
            if (left_pinned != right_pinned) return left_pinned ? -1 : 1;
        }
        return -(int)CompareFileTime(&left->modified, &right->modified);
    }
    if (g_sort_column == 0 || g_sort_column == 3) {
        const WCHAR *left_text = g_sort_column == 0 ? left->title : left->tags;
        const WCHAR *right_text = g_sort_column == 0 ? right->title : right->tags;
        int comparison = CompareStringOrdinal(
            left_text, -1, right_text, -1, TRUE);
        result = comparison == CSTR_LESS_THAN ? -1
                 : comparison == CSTR_GREATER_THAN ? 1
                 : wcscmp(left_text, right_text);
    } else if (g_sort_column == 4) {
        result = (int)CompareFileTime(&left->alarm, &right->alarm);
        if (!left->alarm.dwLowDateTime && !left->alarm.dwHighDateTime) result = 1;
        if (!right->alarm.dwLowDateTime && !right->alarm.dwHighDateTime) result = -1;
        if (result == 0) result = wcscmp(left->title, right->title);
    } else {
        const FILETIME *left_time = g_sort_column == 1
                                        ? &left->created : &left->modified;
        const FILETIME *right_time = g_sort_column == 1
                                         ? &right->created : &right->modified;
        result = (int)CompareFileTime(left_time, right_time);
        if (result == 0) {
            int comparison = CompareStringOrdinal(
                left->title, -1, right->title, -1, TRUE);
            result = comparison == CSTR_LESS_THAN ? -1
                     : comparison == CSTR_GREATER_THAN ? 1
                     : wcscmp(left->title, right->title);
        }
    }
    return g_sort_ascending ? result : -result;
}

static void UpdateNoteSortHeader(void)
{
    HWND header = ListView_GetHeader(g_note_list);
    for (int column_index = 0; column_index < 5; ++column_index) {
        HDITEMW item = { 0 };
        item.mask = HDI_FORMAT;
        if (Header_GetItem(header, column_index, &item)) {
            item.fmt &= ~(HDF_SORTUP | HDF_SORTDOWN);
            if (column_index == g_sort_column) {
                item.fmt |= g_sort_ascending ? HDF_SORTUP : HDF_SORTDOWN;
            }
            Header_SetItem(header, column_index, &item);
        }
    }
}

static void SortNoteListByColumn(int column)
{
    if (column < 0 || column >= 5) return;
    if (g_sort_column == column) {
        g_sort_ascending = !g_sort_ascending;
    } else {
        g_sort_column = column;
        g_sort_ascending = TRUE;
    }
    ListView_SortItems(g_note_list, CompareNoteRows, 0);
    UpdateNoteSortHeader();
}

static void OpenSelectedNote(void)
{
    Note *note = GetSelectedNote();
    if (!note) return;
    if (note->sealed && (!UnlockLockedNotes(g_manager) || note->sealed)) return;

    if (note->hidden) {
        note->hidden = FALSE;
        MarkNoteModified(note);
        ScheduleSave();
        RefreshNoteList();
    }
    ShowWindow(note->window, SW_RESTORE);
    SetForegroundWindow(note->window);
    g_active_note = note;
    SetFocus(note->rolled ? note->window : note->editor);
}

static void SetSelectedCharacterFormat(Note *note, DWORD mask, DWORD effects)
{
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    format.dwMask = mask;
    format.dwEffects = effects;
    SendMessageW(note->editor, EM_SETCHARFORMAT, SCF_SELECTION,
                 (LPARAM)&format);
    ScheduleSave();
}

static void ToggleCharacterStyle(Note *note, DWORD mask, DWORD effect)
{
    CHARFORMAT2W current = { 0 };
    current.cbSize = sizeof(current);
    SendMessageW(note->editor, EM_GETCHARFORMAT, SCF_SELECTION,
                 (LPARAM)&current);
    SetSelectedCharacterFormat(note, mask,
                               (current.dwEffects & effect) ? 0 : effect);
}

static COLORREF HsvToColor(double hue, double saturation, double value)
{
    while (hue < 0.0) hue += 360.0;
    while (hue >= 360.0) hue -= 360.0;
    int sector = (int)(hue / 60.0);
    double fraction = hue / 60.0 - sector;
    double chroma = value * saturation;
    double secondary = chroma * ((sector & 1) ? 1.0 - fraction : fraction);
    double match = value - chroma;
    double red = 0.0, green = 0.0, blue = 0.0;
    switch (sector) {
    case 0: red = chroma; green = secondary; break;
    case 1: red = secondary; green = chroma; break;
    case 2: green = chroma; blue = secondary; break;
    case 3: green = secondary; blue = chroma; break;
    case 4: red = secondary; blue = chroma; break;
    default: red = chroma; blue = secondary; break;
    }
    return RGB((BYTE)((red + match) * 255.0 + 0.5),
               (BYTE)((green + match) * 255.0 + 0.5),
               (BYTE)((blue + match) * 255.0 + 0.5));
}

static void ColorToHsv(COLORREF color, double *hue, double *saturation,
                       double *value)
{
    double red = GetRValue(color) / 255.0;
    double green = GetGValue(color) / 255.0;
    double blue = GetBValue(color) / 255.0;
    double maximum = red > green ? red : green;
    if (blue > maximum) maximum = blue;
    double minimum = red < green ? red : green;
    if (blue < minimum) minimum = blue;
    double delta = maximum - minimum;

    *value = maximum;
    *saturation = maximum == 0.0 ? 0.0 : delta / maximum;
    if (delta == 0.0) {
        *hue = 0.0;
    } else if (maximum == red) {
        *hue = 60.0 * ((green - blue) / delta);
        if (*hue < 0.0) *hue += 360.0;
    } else if (maximum == green) {
        *hue = 60.0 * ((blue - red) / delta + 2.0);
    } else {
        *hue = 60.0 * ((red - green) / delta + 4.0);
    }
}

static COLORREF GetPickerColor(const ColorPicker *picker)
{
    return HsvToColor(picker->hue, picker->saturation, picker->value);
}

static void ApplyPickedColor(ColorPicker *picker)
{
    if (picker->for_note) {
        SetNoteColor(picker->note, GetPickerColor(picker));
        return;
    }

    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    if (picker->for_highlight) {
        format.dwMask = CFM_BACKCOLOR;
        format.crBackColor = GetPickerColor(picker);
    } else {
        format.dwMask = CFM_COLOR;
        format.crTextColor = GetPickerColor(picker);
    }
    SendMessageW(picker->note->editor, EM_SETCHARFORMAT, SCF_SELECTION,
                 (LPARAM)&format);
    RememberColor(picker->for_highlight ? RECENT_HIGHLIGHT : RECENT_TEXT, GetPickerColor(picker));
    ScheduleSave();
}

static void DrawHueRing(HDC dc)
{
    const int center = 85;
    const double radius = 72.0;
    double previous_x = center + radius;
    double previous_y = center;
    for (int degree = 0; degree < 360; ++degree) {
        double angle = (degree + 1) * 3.14159265358979323846 / 180.0;
        double next_x = center + cos(angle) * radius;
        double next_y = center + sin(angle) * radius;
        HPEN pen = CreatePen(PS_SOLID, 26,
                             HsvToColor((double)degree, 1.0, 1.0));
        if (pen) {
            HGDIOBJ old_pen = SelectObject(dc, pen);
            MoveToEx(dc, (int)previous_x, (int)previous_y, NULL);
            LineTo(dc, (int)next_x, (int)next_y);
            SelectObject(dc, old_pen);
            DeleteObject(pen);
        }
        previous_x = next_x;
        previous_y = next_y;
    }
}

static BOOL CreateHueBitmap(ColorPicker *picker)
{
    HDC dc = GetDC(picker->window);
    if (!dc) return FALSE;
    HDC memory_dc = CreateCompatibleDC(dc);
    HBITMAP bitmap = memory_dc ? CreateCompatibleBitmap(dc, 170, 170) : NULL;
    if (bitmap) {
        HGDIOBJ old_bitmap = SelectObject(memory_dc, bitmap);
        RECT bounds = { 0, 0, 170, 170 };
        FillRect(memory_dc, &bounds, (HBRUSH)(COLOR_WINDOW + 1));
        DrawHueRing(memory_dc);
        SelectObject(memory_dc, old_bitmap);
        picker->hue_bitmap = bitmap;
    }
    if (memory_dc) DeleteDC(memory_dc);
    ReleaseDC(picker->window, dc);
    return picker->hue_bitmap != NULL;
}

static void UpdateShadeGradient(ColorPicker *picker)
{
    const int width = 180;
    const int height = 142;
    if (!picker->shade_pixels) return;
    DWORD *pixel = picker->shade_pixels;
    for (int y = 0; y < height; ++y) {
        double value = 1.0 - (double)y / (height - 1);
        for (int x = 0; x < width; ++x) {
            double saturation = (double)x / (width - 1);
            COLORREF color = HsvToColor(picker->hue, saturation, value);
            *pixel++ = ((DWORD)GetRValue(color) << 16) |
                       ((DWORD)GetGValue(color) << 8) |
                       GetBValue(color);
        }
    }
}

static void InvalidatePickerShade(ColorPicker *picker)
{
    RECT shade = { 219, 51, 401, 195 };
    InvalidateRect(picker->window, &shade, FALSE);
}

static void FinishHueDrag(ColorPicker *picker)
{
    if (picker->shade_refresh_pending) {
        KillTimer(picker->window, ID_PICKER_SHADE_TIMER);
        picker->shade_refresh_pending = FALSE;
    }
    UpdateShadeGradient(picker);
    InvalidatePickerShade(picker);
}

static void DrawColorPicker(HWND window, ColorPicker *picker)
{
    PAINTSTRUCT paint;
    HDC dc = BeginPaint(window, &paint);
    RECT client;
    GetClientRect(window, &client);
    FillRect(dc, &client, (HBRUSH)(COLOR_WINDOW + 1));

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
    TextOutW(dc, 202, 14, Tr(L"Choose a hue"), (int)wcslen(Tr(L"Choose a hue")));
    TextOutW(dc, 219, 31, Tr(L"Choose a shade"), (int)wcslen(Tr(L"Choose a shade")));

    const int center_x = 112;
    const int center_y = 112;
    const double radius = 72.0;
    RECT hue_area = { center_x - 85, center_y - 85,
                      center_x + 85, center_y + 85 };
    if (picker->hue_bitmap && RectVisible(dc, &hue_area)) {
        HDC memory_dc = CreateCompatibleDC(dc);
        if (memory_dc) {
            HGDIOBJ old_bitmap = SelectObject(memory_dc, picker->hue_bitmap);
            BitBlt(dc, center_x - 85, center_y - 85, 170, 170,
                   memory_dc, 0, 0, SRCCOPY);
            SelectObject(memory_dc, old_bitmap);
            DeleteDC(memory_dc);
        }
    }

    if (RectVisible(dc, &hue_area)) {
        double hue_angle = picker->hue * 3.14159265358979323846 / 180.0;
        int hue_x = (int)(center_x + cos(hue_angle) * radius + 0.5);
        int hue_y = (int)(center_y + sin(hue_angle) * radius + 0.5);
        HPEN marker_pen = CreatePen(PS_SOLID, 2, RGB(0, 0, 0));
        HGDIOBJ old_pen = marker_pen ? SelectObject(dc, marker_pen) : NULL;
        HGDIOBJ old_brush = SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
        Ellipse(dc, hue_x - 8, hue_y - 8, hue_x + 8, hue_y + 8);
        if (old_brush) SelectObject(dc, old_brush);
        if (marker_pen) {
            SelectObject(dc, old_pen);
            DeleteObject(marker_pen);
        }
    }

    const int shade_x = 220;
    const int shade_y = 52;
    const int shade_width = 180;
    const int shade_height = 142;
    BITMAPINFO bitmap_info = { 0 };
    bitmap_info.bmiHeader.biSize = sizeof(bitmap_info.bmiHeader);
    bitmap_info.bmiHeader.biWidth = shade_width;
    bitmap_info.bmiHeader.biHeight = -shade_height;
    bitmap_info.bmiHeader.biPlanes = 1;
    bitmap_info.bmiHeader.biBitCount = 32;
    bitmap_info.bmiHeader.biCompression = BI_RGB;
    RECT shade_border = {
        shade_x - 1, shade_y - 1,
        shade_x + shade_width + 1, shade_y + shade_height + 1
    };
    if (RectVisible(dc, &shade_border)) {
        StretchDIBits(dc, shade_x, shade_y, shade_width, shade_height,
                      0, 0, shade_width, shade_height, picker->shade_pixels,
                      &bitmap_info, DIB_RGB_COLORS, SRCCOPY);
        FrameRect(dc, &shade_border, (HBRUSH)GetStockObject(GRAY_BRUSH));
        int shade_marker_x =
            shade_x + (int)(picker->saturation * (shade_width - 1) + 0.5);
        int shade_marker_y =
            shade_y + (int)((1.0 - picker->value) * (shade_height - 1) + 0.5);
        HPEN marker_pen = CreatePen(PS_SOLID, 2, RGB(255, 255, 255));
        HGDIOBJ old_pen = marker_pen ? SelectObject(dc, marker_pen) : NULL;
        HGDIOBJ old_brush = SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
        Ellipse(dc, shade_marker_x - 6, shade_marker_y - 6,
                shade_marker_x + 6, shade_marker_y + 6);
        if (old_brush) SelectObject(dc, old_brush);
        if (marker_pen) {
            SelectObject(dc, old_pen);
            DeleteObject(marker_pen);
        }
    }

    RECT preview = { 220, 207, 400, 231 };
    if (RectVisible(dc, &preview)) {
        HBRUSH preview_brush = CreateSolidBrush(GetPickerColor(picker));
        if (preview_brush) {
            FillRect(dc, &preview, preview_brush);
            DeleteObject(preview_brush);
        }
        FrameRect(dc, &preview, (HBRUSH)GetStockObject(GRAY_BRUSH));
        TextOutW(dc, 220, 190, Tr(L"Preview"), (int)wcslen(Tr(L"Preview")));
    }
    EndPaint(window, &paint);
}

static void UpdatePickerFromPoint(ColorPicker *picker, int x, int y)
{
    const int center_x = 112;
    const int center_y = 112;
    const int shade_x = 220;
    const int shade_y = 52;
    const int shade_width = 180;
    const int shade_height = 142;
    double old_hue = picker->hue;
    double old_saturation = picker->saturation;
    double old_value = picker->value;
    if (picker->dragging_hue) {
        double angle = atan2((double)(y - center_y),
                             (double)(x - center_x)) *
                       180.0 / 3.14159265358979323846;
        if (angle < 0.0) angle += 360.0;
        if (picker->hue != angle) {
            picker->hue = angle;
            if (!picker->shade_refresh_pending) {
                if (SetTimer(picker->window, ID_PICKER_SHADE_TIMER, 16, NULL)) {
                    picker->shade_refresh_pending = TRUE;
                } else {
                    UpdateShadeGradient(picker);
                    InvalidatePickerShade(picker);
                }
            }
        }
    } else if (picker->dragging_shade) {
        if (x < shade_x) x = shade_x;
        if (x >= shade_x + shade_width) x = shade_x + shade_width - 1;
        if (y < shade_y) y = shade_y;
        if (y >= shade_y + shade_height) y = shade_y + shade_height - 1;
        picker->saturation =
            (double)(x - shade_x) / (shade_width - 1);
        picker->value = 1.0 - (double)(y - shade_y) / (shade_height - 1);
    }

    if (picker->dragging_hue && picker->hue != old_hue) {
        int old_x = (int)(center_x + cos(old_hue *
            3.14159265358979323846 / 180.0) * 72.0 + 0.5);
        int old_y = (int)(center_y + sin(old_hue *
            3.14159265358979323846 / 180.0) * 72.0 + 0.5);
        int new_x = (int)(center_x + cos(picker->hue *
            3.14159265358979323846 / 180.0) * 72.0 + 0.5);
        int new_y = (int)(center_y + sin(picker->hue *
            3.14159265358979323846 / 180.0) * 72.0 + 0.5);
        RECT old_marker = { old_x - 9, old_y - 9, old_x + 10, old_y + 10 };
        RECT new_marker = { new_x - 9, new_y - 9, new_x + 10, new_y + 10 };
        RECT preview = { 219, 189, 401, 232 };
        InvalidateRect(picker->window, &old_marker, FALSE);
        InvalidateRect(picker->window, &new_marker, FALSE);
        InvalidateRect(picker->window, &preview, FALSE);
    } else if (picker->dragging_shade &&
               (picker->saturation != old_saturation ||
                picker->value != old_value)) {
        int old_x = shade_x +
            (int)(old_saturation * (shade_width - 1) + 0.5);
        int old_y = shade_y +
            (int)((1.0 - old_value) * (shade_height - 1) + 0.5);
        int new_x = shade_x +
            (int)(picker->saturation * (shade_width - 1) + 0.5);
        int new_y = shade_y +
            (int)((1.0 - picker->value) * (shade_height - 1) + 0.5);
        RECT old_marker = { old_x - 7, old_y - 7, old_x + 8, old_y + 8 };
        RECT new_marker = { new_x - 7, new_y - 7, new_x + 8, new_y + 8 };
        RECT preview = { 219, 189, 401, 232 };
        InvalidateRect(picker->window, &old_marker, FALSE);
        InvalidateRect(picker->window, &new_marker, FALSE);
        InvalidateRect(picker->window, &preview, FALSE);
    }
}

static LRESULT CALLBACK ColorPickerProc(HWND window, UINT message,
                                        WPARAM wparam, LPARAM lparam)
{
    ColorPicker *picker =
        (ColorPicker *)GetWindowLongPtrW(window, GWLP_USERDATA);
    switch (message) {
    case WM_CREATE: {
        CREATESTRUCTW *create = (CREATESTRUCTW *)lparam;
        picker = (ColorPicker *)create->lpCreateParams;
        picker->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)picker);
        picker->shade_pixels =
            (DWORD *)malloc(sizeof(DWORD) * 180 * 142);
        if (!picker->shade_pixels || !CreateHueBitmap(picker)) {
            free(picker->shade_pixels);
            picker->shade_pixels = NULL;
            if (picker->hue_bitmap) {
                DeleteObject(picker->hue_bitmap);
                picker->hue_bitmap = NULL;
            }
            return -1;
        }
        UpdateShadeGradient(picker);
        if (!CreateWindowExW(
                0, L"BUTTON", L"Apply",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                240, 244, 76, 26, window, (HMENU)(INT_PTR)IDOK,
                g_instance, NULL) ||
            !CreateWindowExW(
                0, L"BUTTON", L"Cancel",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                324, 244, 76, 26, window, (HMENU)(INT_PTR)IDCANCEL,
                g_instance, NULL)) {
            return -1;
        }
        return 0;
    }
    case WM_PAINT:
        if (picker) DrawColorPicker(window, picker);
        return 0;
    case WM_LBUTTONDOWN:
        if (!picker) break;
        if (LOWORD(lparam) >= 205 && LOWORD(lparam) <= 405 &&
            HIWORD(lparam) >= 37 && HIWORD(lparam) <= 209) {
            picker->dragging_shade = TRUE;
        } else {
            int dx = (int)LOWORD(lparam) - 112;
            int dy = (int)HIWORD(lparam) - 112;
            double radius = sqrt((double)dx * dx + (double)dy * dy);
            if (radius >= 55.0 && radius <= 91.0) {
                picker->dragging_hue = TRUE;
            }
        }
        if (picker->dragging_hue || picker->dragging_shade) {
            SetCapture(window);
            UpdatePickerFromPoint(picker, GET_X_LPARAM(lparam),
                                  GET_Y_LPARAM(lparam));
        }
        return 0;
    case WM_MOUSEMOVE:
        if (picker && (picker->dragging_hue || picker->dragging_shade)) {
            UpdatePickerFromPoint(picker, GET_X_LPARAM(lparam),
                                  GET_Y_LPARAM(lparam));
        }
        return 0;
    case WM_TIMER:
        if (picker && wparam == ID_PICKER_SHADE_TIMER) {
            KillTimer(window, ID_PICKER_SHADE_TIMER);
            picker->shade_refresh_pending = FALSE;
            UpdateShadeGradient(picker);
            InvalidatePickerShade(picker);
            return 0;
        }
        break;
    case WM_LBUTTONUP:
        if (picker) {
            BOOL was_dragging_hue = picker->dragging_hue;
            picker->dragging_hue = FALSE;
            picker->dragging_shade = FALSE;
            if (GetCapture() == window) ReleaseCapture();
            if (was_dragging_hue) FinishHueDrag(picker);
        }
        return 0;
    case WM_CAPTURECHANGED:
        if (picker && picker->dragging_hue) {
            picker->dragging_hue = FALSE;
            FinishHueDrag(picker);
        }
        if (picker) {
            picker->dragging_shade = FALSE;
        }
        return 0;
    case WM_COMMAND:
        if (!picker) break;
        if (LOWORD(wparam) == IDOK) {
            ApplyPickedColor(picker);
            DestroyWindow(window);
            return 0;
        }
        if (LOWORD(wparam) == IDCANCEL) {
            DestroyWindow(window);
            return 0;
        }
        break;
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        if (picker) {
            KillTimer(window, ID_PICKER_SHADE_TIMER);
            if (picker->hue_bitmap) {
                DeleteObject(picker->hue_bitmap);
                picker->hue_bitmap = NULL;
            }
            free(picker->shade_pixels);
            picker->shade_pixels = NULL;
        }
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

static void ChooseEditorColor(Note *note, BOOL for_highlight, BOOL for_note)
{
    static BOOL class_registered;
    if (!class_registered) {
        WNDCLASSEXW window_class = { 0 };
        window_class.cbSize = sizeof(window_class);
        window_class.lpfnWndProc = ColorPickerProc;
        window_class.hInstance = g_instance;
        window_class.hCursor = LoadCursorW(NULL, IDC_ARROW);
        window_class.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        window_class.lpszClassName = COLOR_PICKER_CLASS;
        if (!RegisterClassExW(&window_class) &&
            GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            MessageBoxW(note->window, L"Noted could not open the colour picker.",
                        APP_TITLE, MB_OK | MB_ICONERROR);
            return;
        }
        class_registered = TRUE;
    }

    CHARFORMAT2W current = { 0 };
    current.cbSize = sizeof(current);
    SendMessageW(note->editor, EM_GETCHARFORMAT, SCF_SELECTION,
                 (LPARAM)&current);
    COLORREF initial = for_note
        ? note->color
        : for_highlight
            ? ((current.dwEffects & CFE_AUTOBACKCOLOR)
                   ? RGB(255, 242, 153) : current.crBackColor)
            : ((current.dwEffects & CFE_AUTOCOLOR)
                   ? RGB(35, 35, 35) : current.crTextColor);
    /* While the page stands in for the note's editor, the main window is the one to hold still. */
    HWND owner = note->editor == g_pane_editor ? g_manager : note->window;
    ColorPicker picker = { 0 };
    picker.owner = owner;
    picker.note = note;
    picker.for_highlight = for_highlight;
    picker.for_note = for_note;
    ColorToHsv(initial, &picker.hue, &picker.saturation, &picker.value);
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    DWORD ex_style = WS_EX_DLGMODALFRAME;
    RECT bounds = { 0, 0, 430, 280 };
    AdjustWindowRectEx(&bounds, style, FALSE, ex_style);
    RECT owner_bounds;
    GetWindowRect(owner, &owner_bounds);
    int width = bounds.right - bounds.left;
    int height = bounds.bottom - bounds.top;
    int x = owner_bounds.left + (owner_bounds.right - owner_bounds.left - width) / 2;
    int y = owner_bounds.top + (owner_bounds.bottom - owner_bounds.top - height) / 2;
    picker.window = CreateWindowExW(
        ex_style, COLOR_PICKER_CLASS,
        for_note ? L"Note colour"
                 : for_highlight ? L"Highlight colour" : L"Text colour",
        style, x, y, width, height, owner, NULL, g_instance, &picker);
    if (!picker.window) {
        MessageBoxW(note->window, L"Noted could not open the colour picker.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return;
    }
    SetWindowLongPtrW(picker.window, GWLP_USERDATA, (LONG_PTR)&picker);

    HWND previous_focus = GetFocus();
    EnableWindow(owner, FALSE);
    ShowWindow(picker.window, SW_SHOW);
    SetForegroundWindow(picker.window);
    SetFocus(GetDlgItem(picker.window, IDOK));
    MSG message = { 0 };
    int message_result = 1;
    while (IsWindow(picker.window) &&
           (message_result = GetMessageW(&message, NULL, 0, 0)) > 0) {
        if (!IsDialogMessageW(picker.window, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    if (message_result == -1) {
        DestroyWindow(picker.window);
        MessageBoxW(note->window,
                    L"Noted encountered an error in the colour picker.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
    } else if (message_result == 0) {
        PostQuitMessage((int)message.wParam);
    }
    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
    if (previous_focus && IsWindow(previous_focus)) {
        SetFocus(previous_focus);
    } else {
        SetFocus(note->editor);
    }
}

static void ChooseTextColor(Note *note)
{
    ChooseEditorColor(note, FALSE, FALSE);
}

static void ChooseFontFace(Note *note)
{
    CHARFORMAT2W current = { 0 };
    current.cbSize = sizeof(current);
    SendMessageW(note->editor, EM_GETCHARFORMAT, SCF_SELECTION,
                 (LPARAM)&current);

    LOGFONTW font = { 0 };
    if (current.dwMask & CFM_FACE) {
        wcscpy_s(font.lfFaceName, LF_FACESIZE, current.szFaceName);
    } else {
        wcscpy_s(font.lfFaceName, LF_FACESIZE, L"Segoe UI");
    }
    HDC dc = GetDC(note->editor);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSY) : 96;
    if (dc) ReleaseDC(note->editor, dc);
    int height = current.yHeight > 0 ? current.yHeight : 240;
    font.lfHeight = -MulDiv(height, dpi, 1440);

    CHOOSEFONTW chooser = { 0 };
    chooser.lStructSize = sizeof(chooser);
    chooser.hwndOwner = note->editor == g_pane_editor ? g_manager : note->window;
    chooser.lpLogFont = &font;
    chooser.iPointSize = height / 2;
    chooser.Flags = CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT;
    if (ChooseFontW(&chooser)) {
        CHARFORMAT2W format = { 0 };
        format.cbSize = sizeof(format);
        format.dwMask = CFM_FACE;
        wcscpy_s(format.szFaceName, LF_FACESIZE, font.lfFaceName);
        SendMessageW(note->editor, EM_SETCHARFORMAT, SCF_SELECTION,
                     (LPARAM)&format);
        ScheduleSave();
    }
}

static void ApplyTextSize(Note *note, WORD points)
{
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    format.dwMask = CFM_SIZE;
    format.yHeight = (LONG)points * 20;
    SendMessageW(note->editor, EM_SETCHARFORMAT, SCF_SELECTION,
                 (LPARAM)&format);
    ScheduleSave();
}

static void ApplyHighlight(Note *note, COLORREF color, BOOL clear)
{
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    format.dwMask = CFM_BACKCOLOR;
    if (clear) {
        format.dwEffects = CFE_AUTOBACKCOLOR;
    } else {
        format.crBackColor = color;
        RememberColor(RECENT_HIGHLIGHT, color);
    }
    SendMessageW(note->editor, EM_SETCHARFORMAT, SCF_SELECTION,
                 (LPARAM)&format);
    ScheduleSave();
}

static void ApplyTextColor(Note *note, COLORREF color, BOOL automatic)
{
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    format.dwMask = CFM_COLOR;
    if (automatic) {
        format.dwEffects = CFE_AUTOCOLOR;
    } else {
        format.crTextColor = color;
    }
    SendMessageW(note->editor, EM_SETCHARFORMAT, SCF_SELECTION,
                 (LPARAM)&format);
    ScheduleSave();
}

/* A colour the user picked (not "None" or "Automatic"): apply it and remember it. */
static void ApplyChosenTextColor(Note *note, COLORREF color)
{
    ApplyTextColor(note, color, FALSE);
    RememberColor(RECENT_TEXT, color);
}

/* Heading 1-3 and Normal text, like the styles of OneNote and Word: the whole paragraph(s) of the selection get
 * the size and weight; the outline level marks them as headings. */
/* The size ordinary text is typed at in a new note (what Normal text and Clear formatting go back to): the text
 * box's own starting size, which follows Windows' message font (9.75 pt as Windows ships). Asked once, from a
 * fresh text box: a note's own box no longer knows it once text has been loaded into it. */
static LONG BodyTextSize(void)
{
    static LONG size;
    if (!size) {
        HWND probe = CreateWindowExW(0, L"RICHEDIT50W", L"", WS_POPUP | ES_MULTILINE, 0, 0, 10, 10, NULL, NULL,
                                     g_instance, NULL);
        CHARFORMAT2W format = { 0 };
        format.cbSize = sizeof(format);
        if (probe) {
            SendMessageW(probe, EM_GETCHARFORMAT, SCF_DEFAULT, (LPARAM)&format);
            DestroyWindow(probe);
        }
        size = format.yHeight >= 120 && format.yHeight <= 600 ? (format.yHeight + 5) / 10 * 10 : 200;
    }
    return size;
}

static void ApplyParagraphStyle(HWND editor, UINT command)
{
    CHARRANGE keep;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&keep);
    LONG first_line = (LONG)SendMessageW(editor, EM_EXLINEFROMCHAR, 0, keep.cpMin);
    LONG last_line = (LONG)SendMessageW(editor, EM_EXLINEFROMCHAR, 0, keep.cpMax > keep.cpMin ? keep.cpMax - 1 : keep.cpMax);
    LONG start = (LONG)SendMessageW(editor, EM_LINEINDEX, (WPARAM)first_line, 0);
    LONG end = (LONG)SendMessageW(editor, EM_LINEINDEX, (WPARAM)last_line, 0);
    end += (LONG)SendMessageW(editor, EM_LINELENGTH, (WPARAM)end, 0);
    /* a line of a wrapped paragraph: go out to the paragraph's own ends */
    WCHAR glyph = 0;
    TEXTRANGEW one = { { 0, 0 }, NULL };
    WCHAR buffer[2];
    for (one.lpstrText = buffer; start > 0; --start) {
        one.chrg.cpMin = start - 1;
        one.chrg.cpMax = start;
        if (SendMessageW(editor, EM_GETTEXTRANGE, 0, (LPARAM)&one) != 1) break;
        glyph = buffer[0];
        if (glyph == L'\r' || glyph == L'\n' || glyph == L'\v') break;
    }
    LONG total = (LONG)SendMessageW(editor, WM_GETTEXTLENGTH, 0, 0);
    for (; end < total; ++end) {
        one.chrg.cpMin = end;
        one.chrg.cpMax = end + 1;
        if (SendMessageW(editor, EM_GETTEXTRANGE, 0, (LPARAM)&one) != 1) break;
        if (buffer[0] == L'\r' || buffer[0] == L'\n' || buffer[0] == L'\v') break;
    }
    int level = command == IDM_STYLE_H1 ? 1 : command == IDM_STYLE_H2 ? 2 : command == IDM_STYLE_H3 ? 3 : 0;
    const LONG sizes[] = { BodyTextSize(), 400, 320, 260 };
    static const WORD before[] = { 0, 240, 180, 120 };
    CHARRANGE paragraph = { start, end };
    SendMessageW(editor, EM_HIDESELECTION, TRUE, 0);
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&paragraph);
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    format.dwMask = CFM_SIZE | CFM_BOLD;
    format.yHeight = sizes[level];
    format.dwEffects = level ? CFE_BOLD : 0;
    SendMessageW(editor, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&format);
    PARAFORMAT2 para = { 0 };
    para.cbSize = sizeof(para);
    para.dwMask = PFM_SPACEBEFORE | PFM_SPACEAFTER | PFM_OUTLINELEVEL;
    para.dySpaceBefore = before[level];
    para.dySpaceAfter = level ? 60 : 0;
    para.bOutlineLevel = (BYTE)(level ? (level - 1) * 2 : 1); /* even = heading level, 1 = body text */
    SendMessageW(editor, EM_SETPARAFORMAT, 0, (LPARAM)&para);
    if (keep.cpMin == keep.cpMax) { /* only the cursor: it stays where it was, and typing goes on in the new style */
        keep.cpMin = keep.cpMax = keep.cpMin < start ? start : keep.cpMin;
    }
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&keep);
    if (keep.cpMin == keep.cpMax) SendMessageW(editor, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&format);
    SendMessageW(editor, EM_HIDESELECTION, FALSE, 0);
}

/* Takes the look off the selected text: no bold, italic, underline, strike, colour or highlight, the normal font
 * and size (links keep working: their own formatting is put back when the note is next checked for links). */
static void ClearTextFormatting(HWND editor)
{
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    format.dwMask = CFM_BOLD | CFM_ITALIC | CFM_UNDERLINE | CFM_STRIKEOUT | CFM_COLOR | CFM_BACKCOLOR | CFM_SIZE |
                    CFM_FACE | CFM_SUPERSCRIPT;
    format.dwEffects = CFE_AUTOCOLOR | CFE_AUTOBACKCOLOR;
    format.yHeight = BodyTextSize();
    wcscpy_s(format.szFaceName, _countof(format.szFaceName), L"Segoe UI");
    SendMessageW(editor, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&format);
}

/* ---- Lists ----------------------------------------------------------------------------------------------
 * Bullets, and numbers counted 1. 2. 3. / 1) 2) 3) / a. b. c. / a) b) c) / A. B. C. / i. ii. iii. / I. II. III.
 * Every list keeps a gap after its mark and a hanging indent, so a long item wraps under its own text and not
 * under the number (as in Word and OneNote). Typing "1. ", "a) ", "i. ", "- ", "* " or "[] " at the start of a
 * line starts the matching list; Enter on an empty item ends it, and so does Backspace at the start of one. */

static BOOL IsNumbered(WORD numbering)
{
    return numbering == PFN_ARABIC || numbering == PFN_LCLETTER || numbering == PFN_UCLETTER ||
           numbering == PFN_LCROMAN || numbering == PFN_UCROMAN;
}

static int ListKindOf(const PARAFORMAT2 *paragraph)
{
    BOOL paren = paragraph->wNumberingStyle == PFNS_PAREN;
    switch (paragraph->wNumbering) {
    case PFN_BULLET: return LIST_BULLET;
    case PFN_ARABIC: return paren ? LIST_123_PAREN : LIST_123;
    case PFN_LCLETTER: return paren ? LIST_ABC_PAREN : LIST_ABC;
    case PFN_UCLETTER: return LIST_ABC_UPPER;
    case PFN_LCROMAN: return LIST_ROMAN;
    case PFN_UCROMAN: return LIST_ROMAN_UPPER;
    default: return LIST_OFF;
    }
}

/* The room between the mark and the text, in twips: enough for "viii." or "XIV." without crowding. */
static LONG ListGap(WORD numbering)
{
    return numbering == PFN_BULLET ? 360 : numbering == PFN_LCROMAN || numbering == PFN_UCROMAN ? 540 : 420;
}

/* Puts the kind of list (or none) on the selected paragraphs; start is the first number (0 = 1). */
static void SetListKind(HWND editor, int kind, WORD start)
{
    static const WORD numbering[] = { 0, PFN_BULLET, PFN_ARABIC, PFN_ARABIC, PFN_LCLETTER, PFN_LCLETTER,
                                      PFN_UCLETTER, PFN_LCROMAN, PFN_UCROMAN };
    PARAFORMAT2 format = { 0 };
    format.cbSize = sizeof(format);
    format.dwMask = PFM_NUMBERING | PFM_NUMBERINGSTYLE | PFM_NUMBERINGSTART | PFM_NUMBERINGTAB | PFM_OFFSET;
    if (kind <= LIST_OFF || kind > LIST_ROMAN_UPPER) {
        format.wNumbering = 0;
        format.dxOffset = 0;
    } else {
        format.wNumbering = numbering[kind];
        format.wNumberingStyle = kind == LIST_123_PAREN || kind == LIST_ABC_PAREN ? PFNS_PAREN : PFNS_PERIOD;
        format.wNumberingStart = start ? start : 1;
        format.wNumberingTab = (WORD)ListGap(format.wNumbering);
        format.dxOffset = ListGap(format.wNumbering);
    }
    SendMessageW(editor, EM_SETPARAFORMAT, 0, (LPARAM)&format);
}

/* The list kind on the menus and keys: the same kind again takes the list off. */
static void ToggleListKind(HWND editor, int kind)
{
    PARAFORMAT2 current = { 0 };
    current.cbSize = sizeof(current);
    SendMessageW(editor, EM_GETPARAFORMAT, 0, (LPARAM)&current);
    SetListKind(editor, ListKindOf(&current) == kind ? LIST_OFF : kind, 1);
}

/* 1. 2. 3. on the selected lines, or off again. */
static void ToggleNumberedList(HWND editor)
{
    PARAFORMAT2 current = { 0 };
    current.cbSize = sizeof(current);
    SendMessageW(editor, EM_GETPARAFORMAT, 0, (LPARAM)&current);
    SetListKind(editor, IsNumbered(current.wNumbering) ? LIST_OFF : LIST_123, 1);
}

/* The menu of list kinds (ribbon and right click), with the current kind ticked. */
static void AppendListKinds(HMENU menu, int current)
{
    static const WCHAR *const labels[] = {
        L"1.  2.  3.\tCtrl+/", L"1)  2)  3)", L"a.  b.  c.", L"a)  b)  c)", L"A.  B.  C.", L"i.  ii.  iii.",
        L"I.  II.  III.",
    };
    for (int i = 0; i < (int)_countof(labels); ++i) {
        AppendMenuW(menu, MF_STRING | (current == LIST_123 + i ? MF_CHECKED : 0), IDM_LIST_123 + (UINT)i, labels[i]);
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING | (current == LIST_OFF ? MF_GRAYED : 0), IDM_LIST_OFF, L"No list");
}

/* The start of the paragraph the position is in. */
static LONG ParagraphStart(HWND editor, LONG position)
{
    LONG line = (LONG)SendMessageW(editor, EM_EXLINEFROMCHAR, 0, position);
    LONG start = (LONG)SendMessageW(editor, EM_LINEINDEX, line, 0);
    while (start > 0 && line > 0 && CharAt(editor, start - 1) != L'\r') {
        start = (LONG)SendMessageW(editor, EM_LINEINDEX, --line, 0);
    }
    return start < 0 ? 0 : start;
}

/* One level in: 1. -> a. -> i. -> 1. (and I. -> A. -> 1.), as Word and OneNote count outlines. One level out takes
 * the kind of the item above at that level, so the outer list carries on as it was. */
static WORD DeeperNumbering(WORD numbering)
{
    switch (numbering) {
    case PFN_UCROMAN: return PFN_UCLETTER;
    case PFN_UCLETTER: return PFN_ARABIC;
    case PFN_ARABIC: return PFN_LCLETTER;
    case PFN_LCLETTER: return PFN_LCROMAN;
    default: return PFN_ARABIC;
    }
}

static WORD ShallowerNumbering(WORD numbering)
{
    switch (numbering) {
    case PFN_LCROMAN: return PFN_LCLETTER;
    case PFN_LCLETTER: return PFN_ARABIC;
    case PFN_UCLETTER: return PFN_UCROMAN;
    default: return PFN_ARABIC;
    }
}

/* The list mark of the nearest paragraph above `before` that sits at `indent` (FALSE when the list ends first). */
static BOOL ListAbove(HWND editor, LONG before, LONG indent, PARAFORMAT2 *found)
{
    CHARRANGE kept;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&kept);
    BOOL ok = FALSE;
    LONG position = before;
    for (int guard = 0; guard < 300 && position > 0; ++guard) {
        position = ParagraphStart(editor, position - 1);
        CHARRANGE at = { position, position };
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&at);
        PARAFORMAT2 paragraph = { 0 };
        paragraph.cbSize = sizeof(paragraph);
        SendMessageW(editor, EM_GETPARAFORMAT, 0, (LPARAM)&paragraph);
        if (!paragraph.wNumbering && paragraph.dxStartIndent <= indent) break;
        if (paragraph.wNumbering && paragraph.dxStartIndent == indent) {
            *found = paragraph;
            ok = TRUE;
            break;
        }
        if (paragraph.dxStartIndent < indent) break;
    }
    if (ok) {
        /* the number shown on it: the control counts on from the first item of an unbroken run of items */
        WORD base = found->wNumberingStart ? found->wNumberingStart : 1;
        int run = 1;
        while (position > 0 && run < 1000) {
            LONG previous = ParagraphStart(editor, position - 1);
            CHARRANGE at = { previous, previous };
            SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&at);
            PARAFORMAT2 paragraph = { 0 };
            paragraph.cbSize = sizeof(paragraph);
            SendMessageW(editor, EM_GETPARAFORMAT, 0, (LPARAM)&paragraph);
            if (paragraph.wNumbering != found->wNumbering || paragraph.dxStartIndent != indent) break;
            base = paragraph.wNumberingStart ? paragraph.wNumberingStart : 1;
            ++run;
            position = previous;
        }
        found->wNumberingStart = (WORD)(base + run - 1); /* now: the number of the item above */
    }
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&kept);
    return ok;
}

/* Indent (more = TRUE) or outdent the selected paragraphs by half an inch; a list item moves a level. */
static void IndentParagraphs(HWND editor, BOOL more)
{
    PARAFORMAT2 current = { 0 };
    current.cbSize = sizeof(current);
    SendMessageW(editor, EM_GETPARAFORMAT, 0, (LPARAM)&current);
    LONG step = 720;
    if (!more && current.dxStartIndent <= 0) return;
    PARAFORMAT2 format = { 0 };
    format.cbSize = sizeof(format);
    format.dwMask = PFM_OFFSETINDENT;
    format.dxStartIndent = more ? step : -(current.dxStartIndent < step ? current.dxStartIndent : step);
    if (IsNumbered(current.wNumbering)) {
        CHARRANGE selection;
        SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
        LONG target = current.dxStartIndent + format.dxStartIndent;
        PARAFORMAT2 above;
        format.dwMask |= PFM_NUMBERING | PFM_NUMBERINGSTYLE | PFM_NUMBERINGSTART | PFM_NUMBERINGTAB | PFM_OFFSET;
        if (ListAbove(editor, ParagraphStart(editor, selection.cpMin), target, &above) && IsNumbered(above.wNumbering)) {
            format.wNumbering = above.wNumbering;
            format.wNumberingStyle = above.wNumberingStyle;
            format.wNumberingStart = (WORD)(above.wNumberingStart + 1); /* carries on after it: 1. 2. (a. b.) 3. */
        } else {
            format.wNumbering = more ? DeeperNumbering(current.wNumbering) : ShallowerNumbering(current.wNumbering);
            format.wNumberingStyle = current.wNumberingStyle == PFNS_PAREN ? PFNS_PAREN : PFNS_PERIOD;
            format.wNumberingStart = 1;
        }
        format.wNumberingTab = (WORD)ListGap(format.wNumbering);
        format.dxOffset = ListGap(format.wNumbering);
    }
    SendMessageW(editor, EM_SETPARAFORMAT, 0, (LPARAM)&format);
}

/* The width of a to-do box and the space after it, in twips: the hanging indent that lines a long to-do's
 * second line up under its text. */
static LONG CheckboxIndent(HWND editor, LONG start)
{
    POINTL left = { 0, 0 }, right = { 0, 0 };
    SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&left, start);
    SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&right, start + 2);
    UINT dpi = GetDpiForWindow(editor);
    if (!dpi) dpi = 96;
    LONG pixels = right.y == left.y ? right.x - left.x : 0;
    return pixels > 0 && pixels < 200 ? MulDiv(pixels, 1440, (int)dpi) : 300;
}

static void SetParagraphOffset(HWND editor, LONG position, LONG offset)
{
    CHARRANGE kept, at = { position, position };
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&kept);
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&at);
    PARAFORMAT2 format = { 0 };
    format.cbSize = sizeof(format);
    format.dwMask = PFM_OFFSET;
    format.dxOffset = offset;
    SendMessageW(editor, EM_SETPARAFORMAT, 0, (LPARAM)&format);
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&kept);
}

/* Space typed after "1." "a)" "iv." "-" "*" "[]" at the start of a plain paragraph: the list starts there. */
static BOOL AutoListOnSpace(HWND editor)
{
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    if (selection.cpMin != selection.cpMax) return FALSE;
    PARAFORMAT2 paragraph = { 0 };
    paragraph.cbSize = sizeof(paragraph);
    SendMessageW(editor, EM_GETPARAFORMAT, 0, (LPARAM)&paragraph);
    if (paragraph.wNumbering || ((paragraph.dwMask & PFM_TABLE) && (paragraph.wEffects & PFE_TABLE))) return FALSE;
    LONG start = ParagraphStart(editor, selection.cpMin);
    LONG length = selection.cpMin - start;
    if (length < 1 || length > 5) return FALSE;
    WCHAR typed[8] = L"";
    TEXTRANGEW range = { { start, selection.cpMin }, typed };
    if (SendMessageW(editor, EM_GETTEXTRANGE, 0, (LPARAM)&range) != length) return FALSE;
    int kind = LIST_OFF;
    WORD first = 1;
    BOOL todo = FALSE;
    WCHAR last = typed[length - 1];
    if (length == 1 && (typed[0] == L'-' || typed[0] == L'*' || typed[0] == 0x2022)) {
        kind = LIST_BULLET;
    } else if (wcscmp(typed, L"[]") == 0 || wcscmp(typed, L"[ ]") == 0) {
        todo = TRUE;
    } else if (length >= 2 && (last == L'.' || last == L')')) {
        BOOL paren = last == L')';
        WCHAR body[8];
        wcsncpy_s(body, _countof(body), typed, (size_t)length - 1);
        size_t n = wcslen(body);
        BOOL digits = TRUE, lower_roman = TRUE, upper_roman = TRUE;
        for (size_t i = 0; i < n; ++i) {
            if (!iswdigit(body[i])) digits = FALSE;
            if (!wcschr(L"ivxl", body[i])) lower_roman = FALSE;
            if (!wcschr(L"IVXL", body[i])) upper_roman = FALSE;
        }
        static const struct { const WCHAR *text; WORD value; } romans[] = {
            { L"i", 1 }, { L"ii", 2 }, { L"iii", 3 }, { L"iv", 4 }, { L"v", 5 }, { L"vi", 6 }, { L"vii", 7 },
            { L"viii", 8 }, { L"ix", 9 }, { L"x", 10 },
        };
        WORD roman = 0;
        if (lower_roman || upper_roman) {
            for (size_t i = 0; i < _countof(romans); ++i) {
                if (_wcsicmp(body, romans[i].text) == 0) roman = romans[i].value;
            }
        }
        if (digits && n <= 3) {
            kind = paren ? LIST_123_PAREN : LIST_123;
            first = (WORD)_wtoi(body);
            if (!first) return FALSE;
        } else if (roman && (n > 1 || body[0] == L'i' || body[0] == L'I') && !paren) {
            /* "i." and "iv." count in roman numbers; "v." and "x." alone are the letters */
            kind = lower_roman ? LIST_ROMAN : LIST_ROMAN_UPPER;
            first = roman;
        } else if (n == 1 && body[0] >= L'a' && body[0] <= L'z') {
            kind = paren ? LIST_ABC_PAREN : LIST_ABC;
            first = (WORD)(body[0] - L'a' + 1);
        } else if (n == 1 && body[0] >= L'A' && body[0] <= L'Z' && !paren) {
            kind = LIST_ABC_UPPER;
            first = (WORD)(body[0] - L'A' + 1);
        }
    }
    if (!todo && kind == LIST_OFF) return FALSE;
    CHARRANGE typed_range = { start, selection.cpMin };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&typed_range);
    SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)(todo ? L"\x2610 " : L""));
    if (todo) {
        SetParagraphOffset(editor, start, CheckboxIndent(editor, start));
    } else {
        SetListKind(editor, kind, first);
    }
    return TRUE;
}

/* Enter at the end of a heading goes on in normal text. A heading is a whole line in bold in one of the
 * three heading sizes. */
static BOOL HeadingEnter(HWND editor)
{
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    if (selection.cpMin != selection.cpMax) return FALSE;
    PARAFORMAT2 paragraph = { 0 };
    paragraph.cbSize = sizeof(paragraph);
    SendMessageW(editor, EM_GETPARAFORMAT, 0, (LPARAM)&paragraph);
    if (paragraph.wNumbering || ((paragraph.dwMask & PFM_TABLE) && (paragraph.wEffects & PFE_TABLE))) return FALSE;
    WCHAR after = CharAt(editor, selection.cpMin);
    if (after != L'\r' && after != 0) return FALSE;
    CHARRANGE line = { ParagraphStart(editor, selection.cpMin), selection.cpMin };
    if (line.cpMin >= line.cpMax) return FALSE;
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    SendMessageW(editor, EM_HIDESELECTION, TRUE, 0);
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&line);
    SendMessageW(editor, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&format);
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&selection);
    SendMessageW(editor, EM_HIDESELECTION, FALSE, 0);
    /* the mask keeps a bit only when the whole line agrees on it */
    if (!(format.dwMask & CFM_BOLD) || !(format.dwEffects & CFE_BOLD) || !(format.dwMask & CFM_SIZE) ||
        (format.yHeight != 400 && format.yHeight != 320 && format.yHeight != 260)) return FALSE;
    SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)L"\r");
    ApplyParagraphStyle(editor, IDM_STYLE_NORMAL);
    return TRUE;
}

/* Enter on an empty list item or to-do ends the list; Enter in a to-do starts the next one. */
static BOOL ListEnter(HWND editor)
{
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    if (selection.cpMin != selection.cpMax) return FALSE;
    PARAFORMAT2 paragraph = { 0 };
    paragraph.cbSize = sizeof(paragraph);
    SendMessageW(editor, EM_GETPARAFORMAT, 0, (LPARAM)&paragraph);
    if ((paragraph.dwMask & PFM_TABLE) && (paragraph.wEffects & PFE_TABLE)) return FALSE;
    LONG start = ParagraphStart(editor, selection.cpMin);
    WCHAR after = CharAt(editor, selection.cpMin);
    BOOL at_end = after == L'\r' || after == 0;
    WCHAR box = CharAt(editor, start);
    if (box == CHECK_OFF || box == CHECK_ON) {
        LONG text_start = start + (CharAt(editor, start + 1) == L' ' ? 2 : 1);
        if (at_end && selection.cpMin <= text_start) {
            /* an empty to-do: the box goes, the line stays as plain text */
            CHARRANGE range = { start, text_start };
            SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&range);
            SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)L"");
            SetParagraphOffset(editor, start, 0);
            return TRUE;
        }
        if (selection.cpMin < text_start) return FALSE;
        SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)L"\r\x2610 ");
        /* the new to-do is not done yet: no line through it */
        CHARRANGE fresh;
        SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&fresh);
        CHARRANGE box_range = { fresh.cpMin - 2, fresh.cpMin };
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&box_range);
        CHARFORMAT2W plain = { 0 };
        plain.cbSize = sizeof(plain);
        plain.dwMask = CFM_STRIKEOUT;
        SendMessageW(editor, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&plain);
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&fresh);
        SendMessageW(editor, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&plain);
        return TRUE;
    }
    if (paragraph.wNumbering && at_end && selection.cpMin == start) {
        if (paragraph.dxStartIndent > 0) IndentParagraphs(editor, FALSE); /* a level out first, as in Word */
        else SetListKind(editor, LIST_OFF, 0);
        return TRUE;
    }
    return FALSE;
}

/* Backspace at the very start of a list item takes its number or bullet off (the text stays). */
static BOOL ListBackspace(HWND editor)
{
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    if (selection.cpMin != selection.cpMax) return FALSE;
    PARAFORMAT2 paragraph = { 0 };
    paragraph.cbSize = sizeof(paragraph);
    SendMessageW(editor, EM_GETPARAFORMAT, 0, (LPARAM)&paragraph);
    if (!paragraph.wNumbering || ParagraphStart(editor, selection.cpMin) != selection.cpMin) return FALSE;
    SetListKind(editor, LIST_OFF, 0);
    return TRUE;
}

/* The note text the keyboard is in: the notebook page or a note on the desktop (NULL if neither). */
static HWND FocusedNoteEditor(Note **owner)
{
    HWND focus = GetFocus();
    *owner = NULL;
    if (!focus) return NULL;
    if (focus == g_pane_editor && g_pane_note && NoteExists(g_pane_note)) {
        *owner = g_pane_note;
        return focus;
    }
    for (Note *note = g_notes; note; note = note->next) {
        if (note->editor == focus) {
            *owner = note;
            return focus;
        }
    }
    return NULL;
}

/* ---- Tables ----------------------------------------------------------------
 * A table as wide as the note, with thin grey borders. Tab and Shift+Tab move between the cells, Tab in the
 * last cell adds a row (the control does both). */
static void InsertTableAt(HWND editor, int columns, int rows)
{
    if (columns < 1 || rows < 1 || columns > 20 || rows > 60) return;
    /* what is selected stays: the table goes after it */
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    if (selection.cpMax != selection.cpMin) {
        CHARRANGE after = { selection.cpMax, selection.cpMax };
        if (selection.cpMax < 0) after.cpMin = after.cpMax = 0x7FFFFFFF; /* everything was selected */
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&after);
    }
    /* An empty table written the way an imported one is. Windows' own EM_INSERTTABLE is not used: it could draw
     * the rows as tables inside the first cell. */
    TableData empty = { 0 };
    empty.rows = rows;
    empty.cols = columns;
    if (!TableInsertData(editor, &empty, FALSE)) {
        MessageBoxW(GetAncestor(editor, GA_ROOT), L"Noted could not put the table into the note.", APP_TITLE,
                    MB_OK | MB_ICONERROR);
    }
}

/* Insert > Table: a grid to sweep over with the mouse (or the arrow keys) for the size, with the other ways to
 * a table listed under it. */
#define GRID_COLS 10
#define GRID_ROWS 8
#define GRID_CELL 20
#define GRID_PAD 8
#define GRID_LINE 24
enum { GRID_NONE, GRID_SIZE, GRID_IMPORT, GRID_THIS_TABLE };

typedef struct {
    int cols, rows;   /* the size under the pointer, 0 for none */
    int item;         /* the line under the pointer under the grid, or -1 */
    int items;        /* 1, or 2 when the cursor is in a table */
} GridPick;

static void GridItemRect(int item, int width, RECT *rect)
{
    int top = GRID_PAD + GRID_LINE + GRID_ROWS * GRID_CELL + GRID_PAD + item * GRID_LINE;
    SetRect(rect, 1, top, width - 1, top + GRID_LINE);
}

static LRESULT CALLBACK GridProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == WM_PAINT) {
        const GridPick *pick = (const GridPick *)GetWindowLongPtrW(window, GWLP_USERDATA);
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(window, &paint);
        RECT client;
        GetClientRect(window, &client);
        FillRect(dc, &client, GetSysColorBrush(COLOR_MENU));
        if (pick) {
            HGDIOBJ old_font = SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, GetSysColor(COLOR_MENUTEXT));
            WCHAR title[64] = L"";
            if (pick->cols) swprintf(title, _countof(title), L"%ls: %d \x00D7 %d", Tr(L"Insert table"), pick->cols, pick->rows);
            else wcscpy_s(title, _countof(title), Tr(L"Insert table"));
            RECT head = { GRID_PAD, GRID_PAD, client.right - GRID_PAD, GRID_PAD + GRID_LINE - 4 };
            DrawTextW(dc, title, -1, &head, DT_SINGLELINE | DT_VCENTER);
            HBRUSH on = CreateSolidBrush(RGB(189, 224, 254));
            for (int r = 0; r < GRID_ROWS; ++r) {
                for (int c = 0; c < GRID_COLS; ++c) {
                    RECT cell = { GRID_PAD + c * GRID_CELL, GRID_PAD + GRID_LINE + r * GRID_CELL, 0, 0 };
                    cell.right = cell.left + GRID_CELL - 3;
                    cell.bottom = cell.top + GRID_CELL - 3;
                    BOOL chosen = c < pick->cols && r < pick->rows;
                    FillRect(dc, &cell, chosen ? on : GetSysColorBrush(COLOR_WINDOW));
                    FrameRect(dc, &cell, GetSysColorBrush(chosen ? COLOR_HIGHLIGHT : COLOR_GRAYTEXT));
                }
            }
            DeleteObject(on);
            static const WCHAR *const labels[2] = { L"From an Excel or CSV file\x2026", L"This table\x2026" };
            for (int i = 0; i < pick->items; ++i) {
                RECT line;
                GridItemRect(i, client.right, &line);
                if (i == pick->item) FillRect(dc, &line, GetSysColorBrush(COLOR_HIGHLIGHT));
                SetTextColor(dc, GetSysColor(i == pick->item ? COLOR_HIGHLIGHTTEXT : COLOR_MENUTEXT));
                line.left += GRID_PAD;
                DrawTextW(dc, Tr(labels[i]), -1, &line, DT_SINGLELINE | DT_VCENTER);
            }
            SelectObject(dc, old_font);
        }
        EndPaint(window, &paint);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

/* Shows the grid at `at` until something is chosen (GRID_*), or it is dismissed (GRID_NONE). */
static int PickTableSize(HWND owner, POINT at, BOOL in_table, int *columns, int *rows)
{
    static BOOL registered;
    HINSTANCE instance = GetModuleHandleW(NULL);
    if (!registered) {
        WNDCLASSW wc = { 0 };
        wc.lpfnWndProc = GridProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.style = CS_DROPSHADOW;
        wc.lpszClassName = L"NotedTableGrid";
        registered = RegisterClassW(&wc) != 0;
    }
    GridPick pick = { 0, 0, -1, in_table ? 2 : 1 };
    int width = GRID_PAD * 2 + GRID_COLS * GRID_CELL;
    int height = GRID_PAD * 3 + GRID_LINE + GRID_ROWS * GRID_CELL + pick.items * GRID_LINE;
    MONITORINFO monitor = { sizeof(monitor) };
    if (GetMonitorInfoW(MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST), &monitor)) {
        if (at.x + width > monitor.rcWork.right) at.x = monitor.rcWork.right - width;
        if (at.y + height > monitor.rcWork.bottom) at.y = monitor.rcWork.bottom - height;
    }
    HWND grid = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"NotedTableGrid", L"", WS_POPUP | WS_BORDER,
                                at.x, at.y, width + 2, height + 2, owner, NULL, instance, NULL);
    if (!grid) return GRID_NONE;
    SetWindowLongPtrW(grid, GWLP_USERDATA, (LONG_PTR)&pick);
    ShowWindow(grid, SW_SHOW);
    SetFocus(grid);
    SetCapture(grid);
    int result = -1;
    MSG msg;
    while (result < 0 && GetCapture() == grid) {
        BOOL got = GetMessageW(&msg, NULL, 0, 0);
        if (got <= 0) {
            if (got == 0) PostQuitMessage((int)msg.wParam);
            break;
        }
        if (msg.message == WM_KEYDOWN) {
            if (msg.wParam == VK_ESCAPE) result = GRID_NONE;
            else if (msg.wParam == VK_RETURN && pick.item >= 0) result = pick.item == 0 ? GRID_IMPORT : GRID_THIS_TABLE;
            else if (msg.wParam == VK_RETURN) result = pick.cols ? GRID_SIZE : GRID_NONE;
            else if (msg.wParam == VK_LEFT || msg.wParam == VK_RIGHT || msg.wParam == VK_UP || msg.wParam == VK_DOWN) {
                pick.item = -1;
                if (!pick.cols) pick.cols = pick.rows = 1;
                else if (msg.wParam == VK_LEFT && pick.cols > 1) --pick.cols;
                else if (msg.wParam == VK_RIGHT && pick.cols < GRID_COLS) ++pick.cols;
                else if (msg.wParam == VK_UP && pick.rows > 1) --pick.rows;
                else if (msg.wParam == VK_DOWN && pick.rows < GRID_ROWS) ++pick.rows;
                InvalidateRect(grid, NULL, FALSE);
            }
        } else if (msg.hwnd == grid && (msg.message == WM_MOUSEMOVE || msg.message == WM_LBUTTONDOWN ||
                                        msg.message == WM_LBUTTONUP || msg.message == WM_RBUTTONDOWN)) {
            POINT p = { (short)LOWORD(msg.lParam), (short)HIWORD(msg.lParam) };
            RECT client;
            GetClientRect(grid, &client);
            if (!PtInRect(&client, p)) {
                if (msg.message == WM_LBUTTONDOWN || msg.message == WM_RBUTTONDOWN) result = GRID_NONE;
                continue;
            }
            int x = p.x - GRID_PAD, y = p.y - GRID_PAD - GRID_LINE, item = -1, c = 0, r = 0;
            if (x >= 0 && y >= 0 && x < GRID_COLS * GRID_CELL && y < GRID_ROWS * GRID_CELL) {
                c = x / GRID_CELL + 1;
                r = y / GRID_CELL + 1;
            }
            for (int i = 0; i < pick.items; ++i) {
                RECT line;
                GridItemRect(i, client.right, &line);
                if (PtInRect(&line, p)) item = i;
            }
            if (c != pick.cols || r != pick.rows || item != pick.item) {
                pick.cols = c;
                pick.rows = r;
                pick.item = item;
                InvalidateRect(grid, NULL, FALSE);
            }
            if (msg.message == WM_LBUTTONUP) {
                if (c) result = GRID_SIZE;
                else if (item >= 0) result = item == 0 ? GRID_IMPORT : GRID_THIS_TABLE;
            }
        } else {
            DispatchMessageW(&msg);
        }
    }
    *columns = pick.cols;
    *rows = pick.rows;
    if (GetCapture() == grid) ReleaseCapture();
    DestroyWindow(grid);
    return result < 0 ? GRID_NONE : result;
}

static void ShowTableMenu(HWND window, HWND editor, BOOL at_cursor)
{
    POINT at = { 0, 0 };
    if (at_cursor) GetCursorPos(&at);
    else NotedMainMenuGetAnchor(g_main_menu, &at);
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    BOOL in_table = TableAt(editor, selection.cpMin, NULL, NULL, NULL, NULL, NULL, NULL);
    SetForegroundWindow(window);
    int columns = 0, rows = 0;
    int choice = PickTableSize(window, at, in_table, &columns, &rows);
    if (choice == GRID_IMPORT) {
        RunTableCommand(window, editor, IDM_TABLE_IMPORT);
    } else if (choice == GRID_THIS_TABLE) {
        HMENU tools = CreatePopupMenu();
        if (tools && AppendTableCommands(tools, editor)) {
            UINT command = (UINT)TrackPopupMenu(tools, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN,
                                                at.x, at.y, 0, window, NULL);
            if (command) RunTableCommand(window, editor, command);
        }
        if (tools) DestroyMenu(tools);
    } else if (choice == GRID_SIZE) {
        SetFocus(editor);
        InsertTableAt(editor, columns, rows);
    }
}

/* ---- Find and replace in the open note (Ctrl+F, Ctrl+H) -------------------- */
static HWND g_find_dialog, g_find_editor;
static FINDREPLACEW g_find;
static WCHAR g_find_what[256], g_find_with[256];
static UINT g_find_message;

static void FindEditorChanged(HWND editor)
{
    if (editor == g_pane_editor) {
        MarkPaneEdited();
        return;
    }
    for (Note *note = g_notes; note; note = note->next) {
        if (note->editor == editor) {
            MarkNoteModified(note);
            break;
        }
    }
    ScheduleSave();
}

/* ---- Table tools: rows, columns, Excel and CSV (tables.c) ------------------ */
/* The commands for the table the cursor is in; FALSE (and nothing added) when it is not in one. */
/* A submenu of colours for cells or borders: the offered ones, Custom, then the ones used last. */
static HMENU TableColorMenu(HMENU menu, const WCHAR *title, const COLORREF *colors, UINT first, UINT custom, UINT recent)
{
    HMENU sub = CreatePopupMenu();
    if (!sub) return NULL;
    if (first == IDM_TABLE_FILL) AppendMenuW(sub, MF_STRING, IDM_TABLE_FILL_NONE, L"None");
    AppendMenuW(sub, MF_STRING, custom, L"&Custom...");
    AppendColorGrid(sub, colors, first, RECENT_TABLE, recent);
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)sub, title);
    return sub;
}

static BOOL RunTableStyle(HWND window, HWND editor, UINT command)
{
    int what = TABLE_STYLE_FILL, twips = 0;
    COLORREF color = CLR_NONE;
    BOOL border = command >= IDM_TABLE_BORDER && command < IDM_TABLE_LINE_NONE;
    if (command >= IDM_TABLE_LINE_NONE) {
        static const int widths[] = { 0, 15, 35, 60 };
        what = TABLE_STYLE_BORDER_WIDTH;
        twips = widths[command - IDM_TABLE_LINE_NONE];
    } else if (command != IDM_TABLE_FILL_NONE) {
        if (border) what = TABLE_STYLE_BORDER_COLOR;
        if (command == IDM_TABLE_FILL_CUSTOM || command == IDM_TABLE_BORDER_CUSTOM) {
            static COLORREF custom[16];
            CHOOSECOLORW choose = { 0 };
            choose.lStructSize = sizeof(choose);
            choose.hwndOwner = window;
            choose.lpCustColors = custom;
            choose.rgbResult = RecentColor(RECENT_TABLE, 0);
            choose.Flags = CC_FULLOPEN | CC_RGBINIT;
            if (!ChooseColorW(&choose)) return FALSE;
            color = choose.rgbResult;
        } else if (command >= IDM_TABLE_BORDER_RECENT) {
            color = RecentColor(RECENT_TABLE, (int)(command - IDM_TABLE_BORDER_RECENT));
        } else if (command >= IDM_TABLE_BORDER) {
            color = kInkColors[command - IDM_TABLE_BORDER];
        } else if (command >= IDM_TABLE_FILL_RECENT) {
            color = RecentColor(RECENT_TABLE, (int)(command - IDM_TABLE_FILL_RECENT));
        } else {
            color = kPaperColors[command - IDM_TABLE_FILL];
        }
    }
    SetFocus(editor);
    if (!TableStyle(editor, what, color, twips)) return FALSE;
    if (color != CLR_NONE) RememberColor(RECENT_TABLE, color);
    return TRUE;
}

/* ---- Small pictures for the table menu (our own, drawn here) ---- */
enum { ICON_TABLE, ICON_COL_LEFT, ICON_COL_RIGHT, ICON_ROW_ABOVE, ICON_ROW_BELOW, ICON_DEL_TABLE, ICON_DEL_COL,
       ICON_DEL_ROW, ICON_MERGE, ICON_SPLIT, ICON_SEL_TABLE, ICON_SEL_ROW, ICON_SEL_CELL, ICON_SHADING,
       ICON_SORT_UP, ICON_SORT_DOWN, ICON_COUNT };

static void IconBox(DWORD *p, int left, int top, int right, int bottom, DWORD color)
{
    for (int y = top; y < bottom; ++y) {
        for (int x = left; x < right; ++x) {
            if (x >= 0 && x < 16 && y >= 0 && y < 16) p[y * 16 + x] = color;
        }
    }
}

static HBITMAP TableIcon(int which)
{
    static HBITMAP made[ICON_COUNT];
    if (made[which]) return made[which];
    BITMAPINFO info = { 0 };
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = 16;
    info.bmiHeader.biHeight = -16; /* top down */
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    DWORD *p = NULL;
    HBITMAP bitmap = CreateDIBSection(NULL, &info, DIB_RGB_COLORS, (void **)&p, NULL, 0);
    if (!bitmap || !p) return NULL;
    const DWORD line = 0xFF5F6B78, blue = 0xFF2878DC, pale = 0xFF9CC3F0, red = 0xFFD23232;
    memset(p, 0, 16 * 16 * sizeof(DWORD));
    if (which == ICON_SORT_UP || which == ICON_SORT_DOWN) {
        for (int i = 0; i < 4; ++i) { /* four bars, growing or shrinking */
            const int length = which == ICON_SORT_UP ? 3 + i * 2 : 9 - i * 2;
            IconBox(p, 1, 2 + i * 3, 1 + length, 4 + i * 3, line);
        }
        IconBox(p, 12, 2, 14, 13, blue);
        for (int i = 0; i < 3; ++i) IconBox(p, 10 + i, 10 + i, 16 - i, 11 + i, blue);
    } else {
        /* the parts that are coloured, then the lines of a 3 x 3 grid over them */
        if (which == ICON_COL_LEFT) IconBox(p, 1, 1, 6, 15, blue);
        if (which == ICON_COL_RIGHT) IconBox(p, 10, 1, 15, 15, blue);
        if (which == ICON_ROW_ABOVE) IconBox(p, 1, 1, 15, 6, blue);
        if (which == ICON_ROW_BELOW) IconBox(p, 1, 10, 15, 15, blue);
        if (which == ICON_DEL_COL) IconBox(p, 5, 1, 11, 15, pale);
        if (which == ICON_DEL_ROW) IconBox(p, 1, 5, 15, 11, pale);
        if (which == ICON_SEL_TABLE) IconBox(p, 1, 1, 15, 15, pale);
        if (which == ICON_SEL_ROW) IconBox(p, 1, 5, 15, 11, blue);
        if (which == ICON_SEL_CELL) IconBox(p, 5, 5, 11, 11, blue);
        if (which == ICON_MERGE) IconBox(p, 1, 5, 15, 11, pale);
        if (which == ICON_SHADING) IconBox(p, 1, 1, 15, 15, 0xFFFFD932);
        const BOOL merge = which == ICON_MERGE, split = which == ICON_SPLIT;
        for (int i = 0; i < 4; ++i) {
            const int at = i == 3 ? 14 : i * 5;
            IconBox(p, 0, at, 15, at + 1, line);
            IconBox(p, at, 0, at + 1, 15, line);
        }
        if (merge) IconBox(p, 1, 6, 14, 10, pale);
        if (split) IconBox(p, 7, 6, 8, 10, red);
        if (which == ICON_DEL_TABLE || which == ICON_DEL_COL || which == ICON_DEL_ROW) {
            for (int i = 0; i < 7; ++i) {
                IconBox(p, 8 + i, 8 + i, 10 + i, 9 + i, red);
                IconBox(p, 14 - i, 8 + i, 16 - i, 9 + i, red);
            }
        }
    }
    made[which] = bitmap;
    return bitmap;
}

static void AppendTableItem(HMENU menu, UINT flags, UINT_PTR command, const WCHAR *text, int icon)
{
    AppendMenuW(menu, flags, command, text);
    if (icon < 0) return;
    MENUITEMINFOW item = { 0 };
    item.cbSize = (UINT)sizeof(item);
    item.fMask = MIIM_BITMAP;
    item.hbmpItem = TableIcon(icon);
    SetMenuItemInfoW(menu, (UINT)(GetMenuItemCount(menu) - 1), TRUE, &item);
}

static BOOL AppendTableCommands(HMENU menu, HWND editor)
{
    int row = 0, col = 0, last_row = 0, last_col = 0, cols = 0;
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    if (!TableAt(editor, selection.cpMin, NULL, NULL, NULL, NULL, NULL, &cols)) return FALSE;
    if (!TableSelected(editor, &row, &col, &last_row, &last_col)) return FALSE;
    HMENU merge = CreatePopupMenu(), borders = CreatePopupMenu(), excel = CreatePopupMenu(), lines = CreatePopupMenu();
    if (!merge || !borders || !excel || !lines) return FALSE;
    const UINT full = cols >= 63 ? MF_GRAYED : MF_STRING;
    const UINT one_row = row == last_row ? MF_STRING : MF_GRAYED, several_rows = row != last_row ? MF_STRING : MF_GRAYED;

    AppendTableItem(menu, MF_STRING, IDM_TABLE_NEW, L"Insert &table...", ICON_TABLE);
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendTableItem(menu, full, IDM_TABLE_COL_LEFT, L"Insert column &left", ICON_COL_LEFT);
    AppendTableItem(menu, full, IDM_TABLE_COL_RIGHT, L"Insert column &right", ICON_COL_RIGHT);
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendTableItem(menu, MF_STRING, IDM_TABLE_ROW_ABOVE, L"Insert row &above", ICON_ROW_ABOVE);
    AppendTableItem(menu, MF_STRING, IDM_TABLE_ROW_BELOW, L"Insert row &below", ICON_ROW_BELOW);
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendTableItem(menu, MF_STRING, IDM_TABLE_DELETE, L"&Delete table", ICON_DEL_TABLE);
    AppendTableItem(menu, one_row, IDM_TABLE_DELETE_COL, L"Delete colu&mns", ICON_DEL_COL);
    AppendTableItem(menu, MF_STRING, IDM_TABLE_DELETE_ROW, L"Delete r&ows", ICON_DEL_ROW);
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(merge, row == last_row && col < last_col ? MF_STRING : MF_GRAYED, IDM_TABLE_MERGE_SELECTED, L"The &selected cells");
    AppendMenuW(merge, MF_SEPARATOR, 0, NULL);
    AppendMenuW(merge, col <= 0 ? MF_GRAYED : MF_STRING, IDM_TABLE_MERGE_LEFT, L"Merge with the cell on the left");
    AppendMenuW(merge, col >= cols - 1 ? MF_GRAYED : MF_STRING, IDM_TABLE_MERGE, L"Merge with the cell on the right");
    AppendMenuW(merge, MF_STRING, IDM_TABLE_MERGE_UP, L"Merge with the cell above");
    AppendMenuW(merge, MF_STRING, IDM_TABLE_MERGE_DOWN, L"Merge with the cell below");
    AppendMenuW(merge, MF_SEPARATOR, 0, NULL);
    AppendMenuW(merge, MF_STRING, IDM_TABLE_UNMERGE, L"Unmerge cells above and below");
    AppendTableItem(menu, MF_POPUP, (UINT_PTR)merge, L"Mer&ge cells", ICON_MERGE);
    AppendTableItem(menu, MF_STRING, IDM_TABLE_SPLIT, L"S&plit cells...", ICON_SPLIT);
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendTableItem(menu, MF_STRING, IDM_TABLE_SELECT, L"&Select table", ICON_SEL_TABLE);
    AppendTableItem(menu, MF_STRING, IDM_TABLE_SELECT_ROW, L"Select rows", ICON_SEL_ROW);
    AppendTableItem(menu, MF_STRING, IDM_TABLE_SELECT_CELL, L"Select cell", ICON_SEL_CELL);
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, TableBordersHidden(editor) ? MF_CHECKED : MF_STRING, IDM_TABLE_HIDE_BORDERS, L"&Hide borders");
    HMENU shading = TableColorMenu(menu, L"Shading", kPaperColors, IDM_TABLE_FILL, IDM_TABLE_FILL_CUSTOM, IDM_TABLE_FILL_RECENT);
    if (shading) {
        MENUITEMINFOW item = { 0 };
        item.cbSize = (UINT)sizeof(item);
        item.fMask = MIIM_BITMAP;
        item.hbmpItem = TableIcon(ICON_SHADING);
        SetMenuItemInfoW(menu, (UINT)(GetMenuItemCount(menu) - 1), TRUE, &item);
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendTableItem(menu, MF_STRING, IDM_TABLE_SORT_UP, L"Sort ascending", ICON_SORT_UP);
    AppendTableItem(menu, MF_STRING, IDM_TABLE_SORT_DOWN, L"Sort descending", ICON_SORT_DOWN);
    AppendTableItem(menu, several_rows, IDM_TABLE_SORT_ROWS, L"Sort selected rows", -1);
    AppendMenuW(menu, TableHasHeader(editor) ? MF_CHECKED : MF_STRING, IDM_TABLE_HEADER, L"Header row");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    TableColorMenu(borders, L"Border colour", kInkColors, IDM_TABLE_BORDER, IDM_TABLE_BORDER_CUSTOM, IDM_TABLE_BORDER_RECENT);
    AppendMenuW(lines, MF_STRING, IDM_TABLE_LINE_NONE, L"None");
    AppendMenuW(lines, MF_STRING, IDM_TABLE_LINE_THIN, L"Thin");
    AppendMenuW(lines, MF_STRING, IDM_TABLE_LINE_MEDIUM, L"Medium");
    AppendMenuW(lines, MF_STRING, IDM_TABLE_LINE_THICK, L"Thick");
    AppendMenuW(borders, MF_POPUP, (UINT_PTR)lines, L"Border thickness");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)borders, L"&Borders");
    AppendMenuW(menu, MF_STRING, IDM_TABLE_FIT, L"&Fit table to page width");
    AppendMenuW(excel, MF_STRING, IDM_TABLE_COPY, L"&Copy table (to paste in Excel)");
    AppendMenuW(excel, MF_STRING, IDM_TABLE_SAVE_XLSX, L"Save as an &Excel file...");
    AppendMenuW(excel, MF_STRING, IDM_TABLE_SAVE_CSV, L"Save as a CS&V file...");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)excel, L"E&xcel and CSV");
    return TRUE;
}

/* The table put on the clipboard as Excel likes it: tab-separated text and an HTML table. */
static BOOL CopyTableData(HWND owner, const TableData *table, BOOL locked)
{
    WCHAR *tsv = TableToTsv(table);
    char *html = TableToClipboardHtml(table);
    BOOL ok = FALSE;
    if (tsv && OpenClipboard(owner)) {
        EmptyClipboard();
        if (locked) NoteLockMarkLockedCopy();
        size_t bytes = (wcslen(tsv) + 1) * sizeof(WCHAR);
        HGLOBAL text = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (text) {
            memcpy(GlobalLock(text), tsv, bytes);
            GlobalUnlock(text);
            ok = SetClipboardData(CF_UNICODETEXT, text) != NULL;
            if (!ok) GlobalFree(text);
        }
        UINT html_format = RegisterClipboardFormatW(L"HTML Format");
        if (html && html_format) {
            size_t length = strlen(html) + 1;
            HGLOBAL data = GlobalAlloc(GMEM_MOVEABLE, length);
            if (data) {
                memcpy(GlobalLock(data), html, length);
                GlobalUnlock(data);
                if (!SetClipboardData(html_format, data)) GlobalFree(data);
            }
        }
        CloseClipboard();
    }
    free(tsv);
    free(html);
    return ok;
}

static BOOL AskTableFile(HWND window, BOOL save, BOOL csv, WCHAR *path, size_t capacity)
{
    OPENFILENAMEW dialog = { 0 };
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = window;
    dialog.lpstrFile = path;
    dialog.nMaxFile = (DWORD)capacity;
    if (save) {
        dialog.lpstrFilter = csv ? L"CSV file (*.csv)\0*.csv\0\0" : L"Excel workbook (*.xlsx)\0*.xlsx\0\0";
        dialog.lpstrDefExt = csv ? L"csv" : L"xlsx";
        dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        return GetSaveFileNameW(&dialog);
    }
    dialog.lpstrFilter = L"Excel and CSV files (*.xlsx;*.csv;*.tsv;*.txt)\0*.xlsx;*.xlsm;*.csv;*.tsv;*.txt\0"
                         L"All files\0*.*\0\0";
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    return GetOpenFileNameW(&dialog);
}

/* Insert > Table > From an Excel or CSV file: the sheet becomes a table at the cursor (below the table the
 * cursor is in, if it is in one). */
static BOOL ImportTableFile(HWND window, HWND editor)
{
    WCHAR path[MAX_PATH * 2] = L"";
    if (!AskTableFile(window, FALSE, FALSE, path, _countof(path))) return FALSE;
    TableData table = { 0 };
    WCHAR *sheets = NULL;
    WCHAR error[400] = L"";
    HCURSOR old_cursor = SetCursor(LoadCursorW(NULL, IDC_WAIT));
    BOOL ok = TableLoadFile(path, 0, &table, &sheets, error, _countof(error));
    SetCursor(old_cursor);
    int sheet_count = 0;
    for (WCHAR *p = sheets; p && *p; ++p) sheet_count += *p == L'\n';
    if (sheets && sheets[0]) ++sheet_count;
    if (sheet_count > 1) {
        /* a workbook with several sheets: which one */
        HMENU menu = CreatePopupMenu();
        int index = 0;
        for (WCHAR *name = sheets, *next; menu && name && *name && index < 60; name = next, ++index) {
            next = wcschr(name, L'\n');
            if (next) *next++ = L'\0';
            AppendMenuW(menu, MF_STRING, 1 + index, name);
            if (!next) break;
        }
        POINT at;
        GetCursorPos(&at);
        SetForegroundWindow(window);
        int pick = menu ? (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, at.x, at.y, 0,
                                              window, NULL)
                        : 0;
        if (menu) DestroyMenu(menu);
        TableFree(&table);
        ok = pick > 0 && TableLoadFile(path, pick - 1, &table, NULL, error, _countof(error));
        if (pick <= 0) {
            free(sheets);
            return FALSE;
        }
    }
    free(sheets);
    if (!ok) {
        MessageBoxW(window, error[0] ? error : L"Noted could not read a table from that file.", APP_TITLE,
                    MB_OK | MB_ICONINFORMATION);
        TableFree(&table);
        return FALSE;
    }
    if (table.rows >= 2000 || table.cols >= 63) {
        MessageBoxW(window, L"The sheet is very large: Noted brings in the first 2,000 rows and 63 columns.",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
    }
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    LONG table_end = 0;
    if (TableAt(editor, selection.cpMin, NULL, &table_end, NULL, NULL, NULL, NULL)) {
        CHARRANGE after = { table_end, table_end }; /* not inside the table the cursor is in */
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&after);
    }
    SetFocus(editor);
    old_cursor = SetCursor(LoadCursorW(NULL, IDC_WAIT));
    ok = TableInsertData(editor, &table, table.rows > 1);
    SetCursor(old_cursor);
    TableFree(&table);
    if (!ok) MessageBoxW(window, L"Noted could not put the table into the note.", APP_TITLE, MB_OK | MB_ICONERROR);
    return ok;
}

/* Runs a table command on `editor`; TRUE when the note changed (it is marked as changed). */
static BOOL RunTableCommand(HWND window, HWND editor, UINT command)
{
    if (!editor) return FALSE;
    BOOL changed = FALSE;
    if (command == IDM_TABLE_FIT) {
        RECT area;
        /* in the notebook the command runs on the note's hidden editor: the page the user sees is the pane */
        HWND shown = editor;
        GetClientRect(shown, &area);
        if (area.right - area.left <= 0 && g_pane_editor) {
            shown = g_pane_editor;
            GetClientRect(shown, &area);
        }
        HDC dc = GetDC(shown);
        int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
        if (dc) ReleaseDC(shown, dc);
        long target = (long)((long long)(area.right - area.left) * 1440 / (dpi > 0 ? dpi : 96)) - 700;
        SetFocus(editor);
        if (!TableFitWidth(editor, target)) {
            MessageBoxW(window, L"Noted could not resize this table.", APP_TITLE, MB_OK | MB_ICONINFORMATION);
            return FALSE;
        }
        FindEditorChanged(editor);
        return TRUE;
    }
    if (command >= IDM_TABLE_ROW_ABOVE && command <= IDM_TABLE_HIDE_BORDERS) {
        if (command == IDM_TABLE_DELETE &&
            MessageBoxW(window, L"Delete this table and everything in it?\n\n(Ctrl+Z brings it back.)", APP_TITLE,
                        MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
            return FALSE;
        }
        SetFocus(editor);
        BOOL done = FALSE;
        switch (command) {
        case IDM_TABLE_ROW_ABOVE: done = TableEdit(editor, TABLE_ROW_ABOVE); break;
        case IDM_TABLE_ROW_BELOW: done = TableEdit(editor, TABLE_ROW_BELOW); break;
        case IDM_TABLE_COL_LEFT: done = TableEdit(editor, TABLE_COL_LEFT); break;
        case IDM_TABLE_COL_RIGHT: done = TableEdit(editor, TABLE_COL_RIGHT); break;
        case IDM_TABLE_DELETE: done = TableEdit(editor, TABLE_DELETE); break;
        case IDM_TABLE_DELETE_ROW: done = TableDeleteSelected(editor, FALSE); break;
        case IDM_TABLE_DELETE_COL: done = TableDeleteSelected(editor, TRUE); break;
        case IDM_TABLE_SELECT: TableEdit(editor, TABLE_SELECT); return FALSE;
        case IDM_TABLE_SELECT_ROW: TableEdit(editor, TABLE_SELECT_ROW); return FALSE;
        case IDM_TABLE_SELECT_CELL: TableEdit(editor, TABLE_SELECT_CELL); return FALSE;
        case IDM_TABLE_MERGE_SELECTED: done = TableMergeSelected(editor); break;
        case IDM_TABLE_MERGE: done = TableEdit(editor, TABLE_MERGE_CELL); break;
        case IDM_TABLE_MERGE_LEFT: done = TableEdit(editor, TABLE_MERGE_LEFT); break;
        case IDM_TABLE_MERGE_UP: done = TableEdit(editor, TABLE_MERGE_UP); break;
        case IDM_TABLE_MERGE_DOWN: done = TableEdit(editor, TABLE_MERGE_DOWN); break;
        case IDM_TABLE_UNMERGE: done = TableEdit(editor, TABLE_UNMERGE); break;
        case IDM_TABLE_SORT_UP: done = TableSort(editor, FALSE, FALSE); break;
        case IDM_TABLE_SORT_DOWN: done = TableSort(editor, TRUE, FALSE); break;
        case IDM_TABLE_SORT_ROWS: done = TableSort(editor, FALSE, TRUE); break;
        case IDM_TABLE_HEADER: done = TableToggleHeader(editor); break;
        case IDM_TABLE_HIDE_BORDERS:
            done = TableStyle(editor, TABLE_STYLE_BORDER_WIDTH, CLR_NONE, TableBordersHidden(editor) ? 15 : 0);
            break;
        case IDM_TABLE_SPLIT: {
            WCHAR text[16] = L"2";
            if (!PromptForText(window, L"Split the cell into how many? (2 to 10)", text, _countof(text))) return FALSE;
            const int pieces = _wtoi(text);
            SetFocus(editor);
            done = pieces >= 2 && pieces <= 10 && TableEdit(editor, TABLE_SPLIT_BASE + pieces);
            break;
        }
        case IDM_TABLE_NEW: {
            POINT at;
            GetCursorPos(&at);
            int columns = 0, rows = 0;
            const int choice = PickTableSize(window, at, FALSE, &columns, &rows);
            if (choice == GRID_IMPORT) return RunTableCommand(window, editor, IDM_TABLE_IMPORT);
            if (choice != GRID_SIZE) return FALSE;
            SetFocus(editor);
            InsertTableAt(editor, columns, rows);
            done = TRUE;
            break;
        }
        }
        if (!done) {
            const WCHAR *why = L"Noted could not change this table (tables with merged cells or tables inside tables "
                               L"can only be changed by typing).";
            if (command == IDM_TABLE_UNMERGE) why = L"This cell is not merged with the one above or below.";
            else if (command >= IDM_TABLE_MERGE_SELECTED && command <= IDM_TABLE_MERGE_DOWN) {
                why = L"These cells cannot be merged. There has to be a cell on that side; above or below, it must "
                      L"also have the same width.";
            } else if (command == IDM_TABLE_SPLIT) {
                why = L"This cell cannot be split that way. Give a number from 2 to 10; the cell must be wide enough "
                      L"and not merged.";
            } else if (command >= IDM_TABLE_SORT_UP && command <= IDM_TABLE_SORT_ROWS) {
                why = L"A table with merged cells cannot be sorted.";
            }
            MessageBoxW(window, why, APP_TITLE, MB_OK | MB_ICONINFORMATION);
            return FALSE;
        }
        changed = TRUE;
    } else if (command >= IDM_TABLE_FILL_NONE && command <= IDM_TABLE_LINE_THICK) {
        changed = RunTableStyle(window, editor, command);
    } else if (command == IDM_TABLE_IMPORT) {
        changed = ImportTableFile(window, editor);
    } else {
        CHARRANGE selection;
        SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
        TableData table = { 0 };
        if (!TableRead(editor, selection.cpMin, &table)) {
            MessageBoxW(window, L"Click in a table first.", APP_TITLE, MB_OK | MB_ICONINFORMATION);
            return FALSE;
        }
        if (command == IDM_TABLE_COPY) {
            if (CopyTableData(window, &table, ShowsLockedNote(window))) ShowStatusMessage(L"\U0001F4CB Table copied: paste it into Excel.");
        } else {
            WCHAR path[MAX_PATH * 2] = L"Table";
            BOOL csv = command == IDM_TABLE_SAVE_CSV;
            if (AskTableFile(window, TRUE, csv, path, _countof(path))) {
                WCHAR separator[8] = L",";
                if (csv) GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_SLIST, separator, _countof(separator));
                BOOL saved = csv ? TableSaveCsv(&table, path, separator[0] == L';' ? L';' : L',')
                                 : TableSaveXlsx(&table, path, table.rows > 1);
                if (saved) {
                    ShowStatusMessage(csv ? L"\U0001F4BE Table saved as a CSV file."
                                          : L"\U0001F4BE Table saved as an Excel file.");
                } else {
                    MessageBoxW(window, L"Noted could not save the table there.", APP_TITLE, MB_OK | MB_ICONERROR);
                }
            }
        }
        TableFree(&table);
    }
    if (changed) FindEditorChanged(editor);
    return changed;
}

static BOOL FindInEditor(HWND editor, const WCHAR *what, DWORD flags, BOOL from_start)
{
    if (!what[0]) return FALSE;
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    BOOL down = (flags & FR_DOWN) != 0;
    DWORD search = (down ? FR_DOWN : 0) | (flags & (FR_MATCHCASE | FR_WHOLEWORD));
    FINDTEXTEXW find = { { 0, 0 }, what, { 0, 0 } };
    LONG length = (LONG)SendMessageW(editor, WM_GETTEXTLENGTH, 0, 0);
    if (from_start) {
        find.chrg.cpMin = 0;
        find.chrg.cpMax = -1;
    } else if (down) {
        find.chrg.cpMin = selection.cpMax;
        find.chrg.cpMax = -1;
    } else {
        find.chrg.cpMin = selection.cpMin;
        find.chrg.cpMax = 0;
    }
    LRESULT at = SendMessageW(editor, EM_FINDTEXTEXW, search, (LPARAM)&find);
    if (at < 0 && !from_start) { /* go round: from the other end */
        find.chrg.cpMin = down ? 0 : length;
        find.chrg.cpMax = down ? -1 : 0;
        at = SendMessageW(editor, EM_FINDTEXTEXW, search, (LPARAM)&find);
    }
    if (at < 0) return FALSE;
    SendMessageW(editor, EM_HIDESELECTION, FALSE, 0);
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&find.chrgText);
    SendMessageW(editor, EM_SCROLLCARET, 0, 0);
    return TRUE;
}

static BOOL SelectionMatches(HWND editor, const WCHAR *what, DWORD flags)
{
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    LONG length = selection.cpMax - selection.cpMin;
    if (length <= 0 || length != (LONG)wcslen(what) || length >= 256) return FALSE;
    WCHAR text[256] = L"";
    TEXTRANGEW range = { selection, text };
    SendMessageW(editor, EM_GETTEXTRANGE, 0, (LPARAM)&range);
    return (flags & FR_MATCHCASE) ? wcscmp(text, what) == 0 : _wcsicmp(text, what) == 0;
}

static LRESULT CALLBACK FindOwnerProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam, UINT_PTR id,
                                      DWORD_PTR data)
{
    (void)data;
    if (message != g_find_message || !g_find_message) return DefSubclassProc(window, message, wparam, lparam);
    FINDREPLACEW *find = (FINDREPLACEW *)lparam;
    HWND editor = g_find_editor;
    if (find->Flags & FR_DIALOGTERM) {
        g_find_dialog = NULL;
        g_find_editor = NULL;
        RemoveWindowSubclass(window, FindOwnerProc, id);
        if (editor && IsWindow(editor)) SetFocus(editor);
        return 0;
    }
    if (!editor || !IsWindow(editor)) return 0;
    WCHAR message_text[400];
    if (find->Flags & FR_FINDNEXT) {
        if (!FindInEditor(editor, g_find_what, find->Flags, FALSE)) {
            swprintf_s(message_text, _countof(message_text), L"\x201C%s\x201D is not in this note.", g_find_what);
            MessageBoxW(g_find_dialog, message_text, L"Find", MB_OK | MB_ICONINFORMATION);
        }
    } else if (find->Flags & FR_REPLACE) {
        if (SelectionMatches(editor, g_find_what, find->Flags | FR_DOWN)) {
            SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)g_find_with);
            FindEditorChanged(editor);
        }
        if (!FindInEditor(editor, g_find_what, find->Flags | FR_DOWN, FALSE)) {
            swprintf_s(message_text, _countof(message_text), L"No more \x201C%s\x201D in this note.", g_find_what);
            MessageBoxW(g_find_dialog, message_text, L"Replace", MB_OK | MB_ICONINFORMATION);
        }
    } else if (find->Flags & FR_REPLACEALL) {
        int count = 0;
        CHARRANGE start = { 0, 0 };
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&start);
        DWORD search = FR_DOWN | (find->Flags & (FR_MATCHCASE | FR_WHOLEWORD));
        LONG from = 0;
        SendMessageW(editor, WM_SETREDRAW, FALSE, 0);
        for (;;) {
            FINDTEXTEXW one = { { from, -1 }, g_find_what, { 0, 0 } };
            if (SendMessageW(editor, EM_FINDTEXTEXW, search, (LPARAM)&one) < 0) break;
            SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&one.chrgText);
            SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)g_find_with);
            from = one.chrgText.cpMin + (LONG)wcslen(g_find_with);
            if (++count > 100000) break;
        }
        SendMessageW(editor, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(editor, NULL, TRUE);
        if (count) FindEditorChanged(editor);
        swprintf_s(message_text, _countof(message_text), count == 1 ? L"Replaced 1 time." : L"Replaced %d times.",
                   count);
        if (count == 0) swprintf_s(message_text, _countof(message_text), L"\x201C%s\x201D is not in this note.", g_find_what);
        MessageBoxW(g_find_dialog, message_text, L"Replace", MB_OK | MB_ICONINFORMATION);
    }
    return 0;
}

static void OpenFindInNote(HWND editor, BOOL replace)
{
    if (!editor) return;
    if (!g_find_message) g_find_message = RegisterWindowMessageW(FINDMSGSTRINGW);
    if (g_find_dialog) {
        DestroyWindow(g_find_dialog); /* sends FR_DIALOGTERM: the old one is tidied up */
        g_find_dialog = NULL;
    }
    HWND owner = GetAncestor(editor, GA_ROOT);
    /* the selected word (or the last search) is what to look for */
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    if (selection.cpMax > selection.cpMin && selection.cpMax - selection.cpMin < 255) {
        WCHAR text[256] = L"";
        TEXTRANGEW range = { selection, text };
        SendMessageW(editor, EM_GETTEXTRANGE, 0, (LPARAM)&range);
        if (!wcspbrk(text, L"\r\n\v")) wcscpy_s(g_find_what, _countof(g_find_what), text);
    } else if (g_search_edit && GetWindowTextLengthW(g_search_edit) > 0) {
        /* what was searched for in all the notes is what to find in this one */
        WCHAR text[256] = L"";
        GetWindowTextW(g_search_edit, text, (int)_countof(text));
        WCHAR *start = text;
        while (*start == L' ') ++start;
        if (*start) wcscpy_s(g_find_what, _countof(g_find_what), start);
    }
    ZeroMemory(&g_find, sizeof(g_find));
    g_find.lStructSize = sizeof(g_find);
    g_find.hwndOwner = owner;
    g_find.Flags = FR_DOWN;
    g_find.lpstrFindWhat = g_find_what;
    g_find.wFindWhatLen = (WORD)_countof(g_find_what);
    g_find.lpstrReplaceWith = g_find_with;
    g_find.wReplaceWithLen = (WORD)_countof(g_find_with);
    g_find_editor = editor;
    SetWindowSubclass(owner, FindOwnerProc, 77, 0);
    g_find_dialog = replace ? ReplaceTextW(&g_find) : FindTextW(&g_find);
    if (!g_find_dialog) {
        RemoveWindowSubclass(owner, FindOwnerProc, 77);
        g_find_editor = NULL;
    }
}

/* ---- Printing (Ctrl+P); "Microsoft Print to PDF" makes a PDF of the note ---- */
static DWORD CALLBACK PrintStreamOut(DWORD_PTR cookie, LPBYTE buffer, LONG count, LONG *done)
{
    BYTE **state = (BYTE **)cookie; /* [0] data, [1] used (as size_t), [2] capacity */
    size_t used = (size_t)state[1], capacity = (size_t)state[2];
    if (used + (size_t)count > capacity) {
        size_t grown = (capacity ? capacity * 2 : 65536) + (size_t)count;
        BYTE *bigger = (BYTE *)realloc(state[0], grown);
        if (!bigger) return 1;
        state[0] = bigger;
        state[2] = (BYTE *)grown;
    }
    memcpy(state[0] + used, buffer, (size_t)count);
    state[1] = (BYTE *)(used + (size_t)count);
    *done = count;
    return 0;
}

static DWORD CALLBACK PrintStreamIn(DWORD_PTR cookie, LPBYTE buffer, LONG count, LONG *done)
{
    BYTE **state = (BYTE **)cookie; /* [0] data, [1] read so far, [2] size */
    size_t read = (size_t)state[1], size = (size_t)state[2];
    size_t take = size - read < (size_t)count ? size - read : (size_t)count;
    memcpy(buffer, state[0] + read, take);
    state[1] = (BYTE *)(read + take);
    *done = (LONG)take;
    return 0;
}

static void PrintNoteEditor(HWND owner, HWND editor, const WCHAR *title)
{
    if (!editor) return;
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    PRINTDLGW dialog = { 0 };
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.Flags = PD_RETURNDC | PD_USEDEVMODECOPIESANDCOLLATE | PD_NOPAGENUMS |
                   (selection.cpMax > selection.cpMin ? 0 : PD_NOSELECTION);
    if (!PrintDlgW(&dialog)) {
        DWORD error = CommDlgExtendedError();
        if (error) { /* not a Cancel: say why nothing happened */
            WCHAR text[160];
            swprintf_s(text, _countof(text), error == 0x1008 /* PDERR_NODEFAULTPRN */ ? L"No printer is set up on this PC." :
                       L"Noted could not open the Print window (error %lu).", (unsigned long)error);
            MessageBoxW(owner, text, APP_TITLE, MB_OK | MB_ICONINFORMATION);
        }
        return;
    }
    HDC printer = dialog.hDC;
    BOOL only_selection = (dialog.Flags & PD_SELECTION) != 0;
    if (dialog.hDevMode) GlobalFree(dialog.hDevMode);
    if (dialog.hDevNames) GlobalFree(dialog.hDevNames);
    if (!printer) return;

    /* A copy of the note in a hidden editor: light text (a dark note) is printed in black on the white paper. */
    BYTE *state[3] = { NULL, NULL, NULL };
    EDITSTREAM out = { (DWORD_PTR)state, 0, PrintStreamOut };
    SendMessageW(editor, EM_STREAMOUT, SF_RTF | (only_selection ? SFF_SELECTION : 0), (LPARAM)&out);
    HWND copy = CreateWindowExW(0, L"RICHEDIT50W", L"", WS_POPUP | ES_MULTILINE, 0, 0, 800, 600, NULL, NULL,
                                g_instance, NULL);
    if (!copy || !state[0]) {
        if (copy) DestroyWindow(copy);
        free(state[0]);
        DeleteDC(printer);
        MessageBoxW(owner, L"Noted could not prepare the note for printing.", APP_TITLE, MB_OK | MB_ICONERROR);
        return;
    }
    SendMessageW(copy, EM_EXLIMITTEXT, 0, 0x7FFFFFFF);
    BYTE *in_state[3] = { state[0], NULL, state[1] };
    EDITSTREAM in = { (DWORD_PTR)in_state, 0, PrintStreamIn };
    SendMessageW(copy, EM_STREAMIN, SF_RTF, (LPARAM)&in);
    free(state[0]);
    LONG length = (LONG)SendMessageW(copy, WM_GETTEXTLENGTH, 0, 0);
    for (LONG i = 0; i < length;) {
        CHARRANGE one = { i, i + 1 };
        SendMessageW(copy, EM_EXSETSEL, 0, (LPARAM)&one);
        CHARFORMAT2W format = { 0 };
        format.cbSize = sizeof(format);
        SendMessageW(copy, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&format);
        LONG run_end = i + 1;
        COLORREF c = format.crTextColor;
        BOOL light = !(format.dwEffects & CFE_AUTOCOLOR) &&
                     (GetRValue(c) * 299 + GetGValue(c) * 587 + GetBValue(c) * 114) / 1000 > 200;
        if (light) {
            /* the whole run of the same colour at once */
            for (; run_end < length; ++run_end) {
                CHARRANGE next = { run_end, run_end + 1 };
                CHARFORMAT2W probe = { 0 };
                probe.cbSize = sizeof(probe);
                SendMessageW(copy, EM_EXSETSEL, 0, (LPARAM)&next);
                SendMessageW(copy, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&probe);
                if ((probe.dwEffects & CFE_AUTOCOLOR) || probe.crTextColor != c) break;
            }
            CHARRANGE run = { i, run_end };
            SendMessageW(copy, EM_EXSETSEL, 0, (LPARAM)&run);
            CHARFORMAT2W black = { 0 };
            black.cbSize = sizeof(black);
            black.dwMask = CFM_COLOR;
            black.dwEffects = CFE_AUTOCOLOR;
            SendMessageW(copy, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&black);
        }
        i = run_end;
    }

    int dpi_x = GetDeviceCaps(printer, LOGPIXELSX), dpi_y = GetDeviceCaps(printer, LOGPIXELSY);
    int page_w = GetDeviceCaps(printer, PHYSICALWIDTH), page_h = GetDeviceCaps(printer, PHYSICALHEIGHT);
    int off_x = GetDeviceCaps(printer, PHYSICALOFFSETX), off_y = GetDeviceCaps(printer, PHYSICALOFFSETY);
    if (dpi_x <= 0 || dpi_y <= 0) dpi_x = dpi_y = 600;
    /* in twips, measured from the printable area's corner; 2 cm margins */
    LONG margin = 1134;
    RECT page = { 0, 0, MulDiv(page_w, 1440, dpi_x), MulDiv(page_h, 1440, dpi_y) };
    RECT area = { margin - MulDiv(off_x, 1440, dpi_x), margin - MulDiv(off_y, 1440, dpi_y),
                  page.right - margin - MulDiv(off_x, 1440, dpi_x), page.bottom - margin - MulDiv(off_y, 1440, dpi_y) };
    DOCINFOW doc = { sizeof(doc), title && title[0] ? title : L"Note", NULL, NULL, 0 };
    BOOL ok = StartDocW(printer, &doc) > 0;
    LONG at = 0;
    int pages = 0;
    HFONT title_font = CreateFontW(-MulDiv(16, dpi_y, 72), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                   OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                                   L"Segoe UI");
    while (ok && (at < length || pages == 0) && pages < 2000) {
        if (StartPage(printer) <= 0) {
            ok = FALSE;
            break;
        }
        FORMATRANGE range = { 0 };
        range.hdc = range.hdcTarget = printer;
        range.rcPage = page;
        range.rc = area;
        if (pages == 0 && title && title[0] && title_font) {
            /* the note's title on the first page, with a line under it */
            HGDIOBJ old = SelectObject(printer, title_font);
            int x = MulDiv(area.left, dpi_x, 1440), y = MulDiv(area.top, dpi_y, 1440);
            RECT title_box = { x, y, MulDiv(area.right, dpi_x, 1440), y + MulDiv(40, dpi_y, 72) };
            DrawTextW(printer, title, -1, &title_box, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS |
                                                       DT_NOPREFIX | DT_CALCRECT);
            title_box.right = MulDiv(area.right, dpi_x, 1440);
            DrawTextW(printer, title, -1, &title_box, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            SelectObject(printer, old);
            int rule_y = title_box.bottom + MulDiv(4, dpi_y, 72);
            HPEN pen = CreatePen(PS_SOLID, MulDiv(1, dpi_y, 144) + 1, RGB(170, 170, 170));
            HGDIOBJ old_pen = SelectObject(printer, pen);
            MoveToEx(printer, x, rule_y, NULL);
            LineTo(printer, title_box.right, rule_y);
            SelectObject(printer, old_pen);
            DeleteObject(pen);
            range.rc.top = MulDiv(rule_y + MulDiv(10, dpi_y, 72), 1440, dpi_y);
        }
        range.chrg.cpMin = at;
        range.chrg.cpMax = -1;
        LONG next = (LONG)SendMessageW(copy, EM_FORMATRANGE, TRUE, (LPARAM)&range);
        if (EndPage(printer) <= 0) ok = FALSE;
        ++pages;
        if (next <= at) break; /* nothing more fits (or nothing left) */
        at = next;
    }
    SendMessageW(copy, EM_FORMATRANGE, FALSE, 0); /* frees the control's cached printer data */
    if (title_font) DeleteObject(title_font);
    if (ok) EndDoc(printer);
    else AbortDoc(printer);
    DeleteDC(printer);
    DestroyWindow(copy);
    if (!ok) MessageBoxW(owner, L"Noted could not print the note.", APP_TITLE, MB_OK | MB_ICONERROR);
    else ShowStatusMessage(L"\U0001F5A8 Note sent to the printer.");
}

static void ApplyParagraphCommand(Note *note, UINT command)
{
    PARAFORMAT2 format = { 0 };
    format.cbSize = sizeof(format);
    if (command == IDM_NUMBERED) {
        ToggleNumberedList(note->editor);
        ScheduleSave();
        return;
    }
    if (command >= IDM_LIST_123 && command <= IDM_LIST_OFF) {
        if (command == IDM_LIST_OFF) SetListKind(note->editor, LIST_OFF, 0);
        else SetListKind(note->editor, LIST_123 + (int)(command - IDM_LIST_123), 1);
        ScheduleSave();
        return;
    }
    if (command == IDM_INDENT || command == IDM_OUTDENT) {
        IndentParagraphs(note->editor, command == IDM_INDENT);
        ScheduleSave();
        return;
    }
    if (command >= IDM_STYLE_NORMAL && command <= IDM_STYLE_H3) {
        ApplyParagraphStyle(note->editor, command);
        ScheduleSave();
        return;
    }
    if (command == IDM_CLEAR_FORMAT) {
        ClearTextFormatting(note->editor);
        ScheduleSave();
        return;
    }
    if (command == IDM_BULLETS) {
        ToggleListKind(note->editor, LIST_BULLET);
        ScheduleSave();
        return;
    } else {
        format.dwMask = PFM_ALIGNMENT;
        format.wAlignment = command == IDM_ALIGN_CENTER ? PFA_CENTER :
                            command == IDM_ALIGN_RIGHT ? PFA_RIGHT : PFA_LEFT;
    }
    SendMessageW(note->editor, EM_SETPARAFORMAT, 0, (LPARAM)&format);
    ScheduleSave();
}

static void ReplaceSelection(Note *note, const WCHAR *text)
{
    ClearLinkHover(note);
    SendMessageW(note->editor, EM_REPLACESEL, TRUE, (LPARAM)text);
    ScheduleSave();
}

static void RemoveNoteLinksOverlapping(Note *note, LONG start, LONG end)
{
    CHARRANGE selection;
    SendMessageW(note->editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    note->updating_links = TRUE;
    NoteLink **current = &note->links;
    while (*current) {
        NoteLink *link = *current;
        if (link->start < end && link->end > start) {
            SetLinkFormatting(note, link->start, link->end, FALSE);
            *current = link->next;
            link->next = NULL;
            FreeNoteLinks(link);
        } else {
            current = &link->next;
        }
    }
    SendMessageW(note->editor, EM_EXSETSEL, 0, (LPARAM)&selection);
    note->updating_links = FALSE;
}

static void InsertLink(Note *note)
{
    BOOL in_pane = g_insert_in_pane && note == g_pane_note;
    HWND source = in_pane ? g_pane_editor : note->editor;
    CHARRANGE selection;
    SendMessageW(source, EM_EXGETSEL, 0, (LPARAM)&selection);
    WCHAR label[2048] = L"";
    LONG selection_length = selection.cpMax - selection.cpMin;
    if (selection_length > 0) {
        if (selection_length >= (LONG)_countof(label)) {
            MessageBoxW(note->window, L"The selected link text is too long.",
                        APP_TITLE, MB_OK | MB_ICONINFORMATION);
            return;
        }
        TEXTRANGEW text_range = { selection, label };
        SendMessageW(source, EM_GETTEXTRANGE, 0,
                     (LPARAM)&text_range);
    } else if (!PromptForText(note->window, L"Link text", label,
                              _countof(label))) {
        return;
    }

    WCHAR link[MAX_LINK_TARGET_CHARS + 1] = L"";
    if (!PromptForText(note->window, L"Link address", link,
                       _countof(link))) {
        return;
    }
    BOOL has_scheme = wcsstr(link, L"://") != NULL ||
                      wcsncmp(link, L"mailto:", 7) == 0;
    BOOL local_path = (iswalpha(link[0]) && link[1] == L':') ||
                      (link[0] == L'\\' && link[1] == L'\\');
    if (!has_scheme && !local_path) {
        WCHAR normalized[_countof(link)];
        swprintf(normalized, _countof(normalized), L"https://%s", link);
        wcscpy_s(link, _countof(link), normalized);
    }
    if ((!local_path && wcschr(link, L' ')) ||
        wcslen(link) > MAX_PATH * 4) {
        MessageBoxW(note->window, L"Enter a valid web, email, or file link.",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
        return;
    }

    size_t target_length = wcslen(link);
    WCHAR *target = (WCHAR *)calloc(target_length + 1, sizeof(WCHAR));
    NoteLink *new_link = (NoteLink *)calloc(1, sizeof(*new_link));
    if (!target || !new_link) {
        free(target);
        free(new_link);
        MessageBoxW(note->window, L"Not enough memory to insert the link.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return;
    }
    wcscpy_s(target, target_length + 1, link);

    if (in_pane) {
        /* The words go into the page (one undo step), the link is recorded on the note. */
        if (!NoteExists(note) || note != g_pane_note) {
            free(target);
            free(new_link);
            return;
        }
        SetFocus(g_pane_editor);
        SendMessageW(g_pane_editor, EM_EXSETSEL, 0, (LPARAM)&selection);
        SendMessageW(g_pane_editor, EM_REPLACESEL, TRUE, (LPARAM)label);
        CHARRANGE typed;
        SendMessageW(g_pane_editor, EM_EXGETSEL, 0, (LPARAM)&typed);
        SyncPaneForLinks();
        new_link->start = selection.cpMin;
        new_link->end = typed.cpMax;
        new_link->target = target;
        SuspendEditorUndo(note->editor, TRUE);
        RemoveNoteLinksOverlapping(note, new_link->start, new_link->end);
        SuspendEditorUndo(note->editor, FALSE);
        new_link->next = note->links;
        note->links = new_link;
        ShowAsLink(note, note->editor, new_link->start, new_link->end);
        ShowAsLink(note, g_pane_editor, new_link->start, new_link->end);
        MarkNoteModified(note);
        ScheduleSave();
        return;
    }

    SetFocus(note->editor);
    SendMessageW(note->editor, EM_EXSETSEL, 0, (LPARAM)&selection);
    ReplaceSelection(note, label);
    CHARRANGE inserted = {
        selection.cpMin, selection.cpMin + (LONG)wcslen(label)
    };
    LONG text_length = 0;
    WCHAR *text = GetEditorText(note, &text_length);
    size_t label_length = wcslen(label);
    BOOL inserted_ok = text && inserted.cpMin >= 0 &&
                       inserted.cpMax <= text_length &&
                       wmemcmp(text + inserted.cpMin, label, label_length) == 0;
    free(text);
    if (!inserted_ok) {
        free(target);
        free(new_link);
        MessageBoxW(note->window, L"Noted could not insert the link text.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return;
    }
    RemoveNoteLinksOverlapping(note, inserted.cpMin, inserted.cpMax);
    new_link->start = inserted.cpMin;
    new_link->end = inserted.cpMax;
    new_link->target = target;
    new_link->next = note->links;
    note->links = new_link;
    SetLinkFormatting(note, inserted.cpMin, inserted.cpMax, TRUE);
    CHARRANGE end = { inserted.cpMax, inserted.cpMax };
    SendMessageW(note->editor, EM_EXSETSEL, 0, (LPARAM)&end);
    MarkNoteModified(note);
    ScheduleSave();
}

static void InsertFilePath(Note *note)
{
    WCHAR path[32768] = L"";
    OPENFILENAMEW dialog = { 0 };
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = note->window;
    dialog.lpstrFile = path;
    dialog.nMaxFile = (DWORD)_countof(path);
    dialog.lpstrFilter = L"All files\0*.*\0\0";
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST |
                   OFN_NOCHANGEDIR | OFN_DONTADDTORECENT;
    if (GetOpenFileNameW(&dialog)) {
        if (g_insert_in_pane && NoteExists(note) && note == g_pane_note) {
            SendMessageW(g_pane_editor, EM_REPLACESEL, TRUE, (LPARAM)path);
            MarkPaneEdited();
        } else {
            ReplaceSelection(note, path);
        }
    }
}

static BOOL IsPictureFile(const WCHAR *path)
{
    const WCHAR *dot = wcsrchr(path, L'.');
    if (!dot) return FALSE;
    static const WCHAR *kinds[] = { L".png", L".jpg", L".jpeg", L".gif", L".bmp", L".tif", L".tiff", L".dib" };
    for (size_t i = 0; i < _countof(kinds); ++i) {
        if (_wcsicmp(dot, kinds[i]) == 0) return TRUE;
    }
    return FALSE;
}

/* Put a picture file into an editor, at the caret. It is shown at its own size, or
 * shrunk to fit the width of `view` (the editor the user is looking at), and
 * never asks anything. `editor` is where the picture goes (it can be a hidden
 * editor whose width is zero, which is why the size comes from `view`). */
static BOOL InsertPictureInto(HWND editor, HWND view, HWND owner, const WCHAR *path)
{
    GpImage *image = NULL;
    UINT pixel_width = 0;
    UINT pixel_height = 0;
    REAL resolution_x = 96.0f;
    REAL resolution_y = 96.0f;
    if (GdipLoadImageFromFile(path, &image) != 0 || !image ||
        GdipGetImageWidth(image, &pixel_width) != 0 ||
        GdipGetImageHeight(image, &pixel_height) != 0) {
        if (image) GdipDisposeImage(image);
        MessageBoxW(owner, L"Noted could not read this picture. Try PNG, JPEG, GIF, BMP, or TIFF.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return FALSE;
    }
    if (pixel_width == 0 || pixel_height == 0 ||
        (ULONGLONG)pixel_width * pixel_height > 100000000ULL) {
        GdipDisposeImage(image);
        MessageBoxW(owner, L"This picture is too large to insert safely.", APP_TITLE,
                    MB_OK | MB_ICONWARNING);
        return FALSE;
    }
    GdipGetImageHorizontalResolution(image, &resolution_x);
    GdipGetImageVerticalResolution(image, &resolution_y);
    GdipDisposeImage(image);
    if (resolution_x <= 0.0f) resolution_x = 96.0f;
    if (resolution_y <= 0.0f) resolution_y = 96.0f;

    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, NULL);
    LARGE_INTEGER file_size;
    if (file == INVALID_HANDLE_VALUE || !GetFileSizeEx(file, &file_size) || file_size.QuadPart <= 0 ||
        file_size.QuadPart > MAX_IMAGE_BYTES) {
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
        MessageBoxW(owner, L"The picture could not be opened or is larger than 32 MB.", APP_TITLE,
                    MB_OK | MB_ICONERROR);
        return FALSE;
    }
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, (SIZE_T)file_size.QuadPart);
    if (!memory) {
        CloseHandle(file);
        MessageBoxW(owner, L"Not enough memory to insert the picture.", APP_TITLE, MB_OK | MB_ICONERROR);
        return FALSE;
    }
    BYTE *data = (BYTE *)GlobalLock(memory);
    DWORD bytes_read = 0;
    BOOL read_ok = data && ReadFile(file, data, (DWORD)file_size.QuadPart, &bytes_read, NULL) &&
                   bytes_read == (DWORD)file_size.QuadPart;
    if (data) GlobalUnlock(memory);
    CloseHandle(file);
    if (!read_ok) {
        GlobalFree(memory);
        MessageBoxW(owner, L"Noted could not read the picture file.", APP_TITLE, MB_OK | MB_ICONERROR);
        return FALSE;
    }
    IStream *stream = NULL;
    if (CreateStreamOnHGlobal(memory, TRUE, &stream) != S_OK) {
        GlobalFree(memory);
        MessageBoxW(owner, L"Noted could not prepare the picture.", APP_TITLE, MB_OK | MB_ICONERROR);
        return FALSE;
    }

    HDC dc = GetDC(view);
    int dpi_x = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc) ReleaseDC(view, dc);
    if (dpi_x <= 0) dpi_x = 96;
    RECT client = { 0, 0, 0, 0 };
    GetClientRect(view, &client);
    int available = client.right - 40; /* room for the margins and the scroll bar */
    if (available < 120) available = 600; /* a hidden or tiny editor: a sensible width */
    double natural = (double)pixel_width * 96.0 / resolution_x; /* pixels at its own size */
    double shown = natural < (double)available ? natural : (double)available;
    /* a picture taller than the view can never be seen whole (the text scrolls by lines): keep it inside */
    int available_height = client.bottom - 70;
    if (available_height >= 100 && shown * (double)pixel_height / (double)pixel_width > available_height) {
        shown = (double)available_height * (double)pixel_width / (double)pixel_height;
    }
    if (shown < 16.0) shown = 16.0;
    double width = shown * 2540.0 / dpi_x;
    double height = width * (double)pixel_height / (double)pixel_width;
    if (width > LONG_MAX || height > LONG_MAX) {
        stream->lpVtbl->Release(stream);
        MessageBoxW(owner, L"This picture's dimensions are too large to insert.", APP_TITLE,
                    MB_OK | MB_ICONWARNING);
        return FALSE;
    }

    const WCHAR *filename = wcsrchr(path, L'\\');
    filename = filename ? filename + 1 : path;
    RICHEDIT_IMAGE_PARAMETERS parameters = { 0 };
    parameters.xWidth = (LONG)width;
    parameters.yHeight = (LONG)height;
    parameters.Type = TA_BASELINE;
    parameters.pwszAlternateText = filename;
    parameters.pIStream = stream;
    CHARRANGE at;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&at);
    LRESULT result = SendMessageW(editor, EM_INSERTIMAGE, 0, (LPARAM)&parameters);
    stream->lpVtbl->Release(stream);
    if (result != S_OK) {
        MessageBoxW(owner, L"Noted could not insert this picture. Try PNG, JPEG, GIF, BMP, or TIFF.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return FALSE;
    }
    return !TakeBackIfTooBig(editor, owner, at.cpMin);
}

static void InsertPicture(Note *note)
{
    static WCHAR last_folder[MAX_PATH];
    if (!last_folder[0]) {
        /* Start where pictures usually are. */
        if (FAILED(SHGetFolderPathW(NULL, CSIDL_MYPICTURES, NULL, 0, last_folder))) last_folder[0] = L'\0';
    }
    WCHAR path[32768] = L"";
    OPENFILENAMEW dialog = { 0 };
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = note->window;
    dialog.lpstrFile = path;
    dialog.nMaxFile = (DWORD)_countof(path);
    dialog.lpstrInitialDir = last_folder[0] ? last_folder : NULL;
    dialog.lpstrFilter =
        L"Pictures\0*.png;*.jpg;*.jpeg;*.gif;*.bmp;*.tif;*.tiff\0"
        L"All files\0*.*\0\0";
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_DONTADDTORECENT;
    if (!GetOpenFileNameW(&dialog)) return;
    wcsncpy_s(last_folder, _countof(last_folder), path, _TRUNCATE);
    WCHAR *slash = wcsrchr(last_folder, L'\\');
    if (slash) *slash = L'\0';

    /* In the notebook the picture is put into the hidden editor of the note, but the
     * size is worked out from the editor on screen. */
    HWND view = (g_notebook_view && note == g_pane_note && g_pane_editor) ? g_pane_editor : note->editor;
    BOOL in_pane = g_insert_in_pane && NoteExists(note) && note == g_pane_note;
    HWND target = in_pane ? g_pane_editor : note->editor;
    if (ShapesFileIsAnimated(path) && PlaceGif(note, view, path)) return;
    if (InsertPictureInto(target, view, note->window, path)) {
        if (in_pane) MarkPaneEdited();
        MarkNoteModified(note);
        ScheduleSave();
    }
}

/* Files dropped on an editor: every picture goes in where it was dropped. Returns
 * TRUE when it handled the drop. */
static BOOL InsertDroppedPictures(HWND editor, HWND owner, HDROP drop, LONG position)
{
    UINT count = DragQueryFileW(drop, 0xFFFFFFFFu, NULL, 0);
    BOOL any = FALSE;
    if (position >= 0) {
        CHARRANGE at = { position, position };
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&at);
    }
    for (UINT i = 0; i < count; ++i) {
        WCHAR path[MAX_PATH];
        if (DragQueryFileW(drop, i, path, (UINT)_countof(path)) == 0 || !IsPictureFile(path)) continue;
        if (ShapesFileIsAnimated(path)) {
            Note *owner_note = editor == g_pane_editor ? g_pane_note : NULL;
            for (Note *each = g_notes; !owner_note && each; each = each->next) {
                if (each->editor == editor) owner_note = each;
            }
            if (owner_note && !owner_note->sealed && PlaceGif(owner_note, editor, path)) {
                any = TRUE;
                continue;
            }
        }
        if (InsertPictureInto(editor, editor, owner, path)) {
            any = TRUE;
            SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)L"\r");
        }
    }
    return any;
}

static NoteLink *FindNoteLinkAtPosition(Note *note, LONG position)
{
    for (NoteLink *link = note->links; link; link = link->next) {
        if (position >= link->start && position < link->end) return link;
    }
    return NULL;
}

/* A link in a note can come from somewhere else (an imported file, pasted text, a
 * restored backup), so clicking it must never run a program by itself. */
static BOOL LinkPointsToProgram(const WCHAR *target)
{
    WCHAR name[MAX_PATH * 4 + 8];
    BOOL url = _wcsnicmp(target, L"file:", 5) == 0;
    wcsncpy_s(name, _countof(name), target, _TRUNCATE);
    if (url) UrlUnescapeW(name, NULL, NULL, URL_UNESCAPE_INPLACE); /* "%65xe" is "exe" */
    if (LinkEndsAsProgram(name)) return TRUE;
    if (!url) return FALSE; /* in a path, '#' is part of the name */
    /* an address may also carry a query or a fragment behind the name */
    wcsncpy_s(name, _countof(name), target, _TRUNCATE);
    name[wcscspn(name, L"?#")] = L'\0';
    UrlUnescapeW(name, NULL, NULL, URL_UNESCAPE_INPLACE);
    return LinkEndsAsProgram(name);
}

/* Files that came attached to imported pages are kept in "attachments", beside notes.dat. A note links to one
 * as noted-attachment:<name>, so the link still works when the folder is moved to another computer. */
#define ATTACHMENT_LINK L"noted-attachment:"

static BOOL AttachmentsFolder(WCHAR *path, size_t capacity)
{
    if (!g_data_path[0] && !GetDataPath()) return FALSE;
    wcscpy_s(path, capacity, g_data_path);
    WCHAR *slash = wcsrchr(path, L'\\');
    if (!slash) return FALSE;
    slash[1] = L'\0';
    wcscat_s(path, capacity, L"attachments");
    return TRUE;
}

/* A kept file never changes, so the backups share one folder of them: only what is missing is copied. */
/* Copies what is missing and what has been edited since; returns how many could not be copied. */
/* `skip_sealed` leaves out a file that has an encrypted twin beside it: it is a locked note's. */
static int CopyNewFiles(const WCHAR *from, const WCHAR *to, BOOL skip_sealed)
{
    int failed = 0;
    WCHAR mask[MAX_PATH * 2], source[MAX_PATH * 2], target[MAX_PATH * 2];
    WIN32_FIND_DATAW found;
    swprintf_s(mask, _countof(mask), L"%s\\*", from);
    HANDLE find = FindFirstFileW(mask, &found);
    if (find == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? 0 : 1;
    }
    CreateDirectoryW(to, NULL);
    do {
        if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        swprintf_s(source, _countof(source), L"%s\\%s", from, found.cFileName);
        swprintf_s(target, _countof(target), L"%s\\%s", to, found.cFileName);
        WCHAR twin[MAX_PATH * 2];
        swprintf_s(twin, _countof(twin), L"%s\\*~%s.locked", from, found.cFileName);
        WIN32_FIND_DATAW locked;
        HANDLE sealed = skip_sealed ? FindFirstFileW(twin, &locked) : INVALID_HANDLE_VALUE;
        if (sealed != INVALID_HANDLE_VALUE) {
            FindClose(sealed);
            continue;
        }
        WIN32_FILE_ATTRIBUTE_DATA kept;
        if (GetFileAttributesExW(target, GetFileExInfoStandard, &kept) &&
            CompareFileTime(&found.ftLastWriteTime, &kept.ftLastWriteTime) <= 0) {
            continue;
        }
        /* aside first: a copy cut short must not pass for the whole file */
        WCHAR part[MAX_PATH * 2];
        swprintf_s(part, _countof(part), L"%s.part", target);
        if (!CopyFileW(source, part, FALSE) || !MoveFileExW(part, target, MOVEFILE_REPLACE_EXISTING)) {
            DeleteFileW(part);
            ++failed;
        }
    } while (FindNextFileW(find, &found));
    FindClose(find);
    return failed;
}

/* The attached files that lie beside a copy of the notes (a backup folder, a USB stick) come back with it. */
static int BringAttachments(const WCHAR *copy)
{
    WCHAR beside[MAX_PATH * 2], folder[MAX_PATH];
    wcscpy_s(beside, _countof(beside), copy);
    WCHAR *slash = wcsrchr(beside, L'\\');
    if (!slash || !AttachmentsFolder(folder, _countof(folder))) return 1;
    slash[1] = L'\0';
    wcscat_s(beside, _countof(beside), L"attachments");
    /* in a copy, a readable file beside an encrypted one is there because an unlocked note uses it */
    return CopyNewFiles(beside, folder, FALSE);
}

/* CopyNewFiles leaves out a file with an encrypted twin; one that a note without a lock also uses is
 * copied here. It reads the notes, so it runs on the main thread. */
static int CopySharedFiles(const WCHAR *from, const WCHAR *to)
{
    int failed = 0;
    for (Note *note = g_notes; note; note = note->next) {
        if (note->locked) continue;
        for (const NoteLink *link = note->links; link; link = link->next) {
            const WCHAR *name = LinkedFile(link);
            if (!name) continue;
            WCHAR source[MAX_PATH * 2], target[MAX_PATH * 2], twin[MAX_PATH * 2];
            swprintf_s(source, _countof(source), L"%s\\%s", from, name);
            swprintf_s(twin, _countof(twin), L"%s\\*~%s.locked", from, name);
            WIN32_FIND_DATAW locked;
            HANDLE sealed = FindFirstFileW(twin, &locked);
            if (sealed == INVALID_HANDLE_VALUE) continue;
            FindClose(sealed);
            WIN32_FILE_ATTRIBUTE_DATA have, kept;
            if (!GetFileAttributesExW(source, GetFileExInfoStandard, &have)) continue;
            swprintf_s(target, _countof(target), L"%s\\%s", to, name);
            if (GetFileAttributesExW(target, GetFileExInfoStandard, &kept) &&
                CompareFileTime(&have.ftLastWriteTime, &kept.ftLastWriteTime) <= 0) {
                continue;
            }
            CreateDirectoryW(to, NULL);
            if (!NotesCopyFile(source, target)) ++failed;
        }
    }
    return failed;
}

/* Opens the kept copy; a program or script is only shown in its folder, never run. */
static void OpenAttachment(Note *note, HWND owner, const WCHAR *name)
{
    WCHAR folder[MAX_PATH], path[MAX_PATH * 2], command[MAX_PATH * 2 + 16];
    if (!name[0] || wcspbrk(name, L"\\/:*?\"<>|") || wcscmp(name, L"..") == 0 || wcscmp(name, L".") == 0 ||
        wcslen(name) >= MAX_PATH || !AttachmentsFolder(folder, _countof(folder))) return;
    swprintf_s(path, _countof(path), L"%s\\%s", folder, name);
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) RestoreSealedFiles(note);
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) {
        MessageBoxW(owner, L"That attached file is not in Noted's attachments folder any more.",
                    APP_TITLE, MB_OK | MB_ICONWARNING);
        return;
    }
    BOOL program = LinkPointsToProgram(path);
    /* anything that is not a plain document, picture, sound or film is asked about first */
    if (!program && !LinkOpensAsData(name)) {
        WCHAR question[MAX_PATH + 200];
        swprintf_s(question, _countof(question), L"%s\n\n%s\n\n%s", Tr(L"Open this attached file?"), name,
                   Tr(L"Only open it if you know where it comes from."));
        if (MessageBoxW(owner, question, APP_TITLE, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return;
    }
    if (program) {
        swprintf_s(command, _countof(command), L"/select,\"%s\"", path);
        ShellExecuteW(owner, L"open", L"explorer.exe", command, NULL, SW_SHOWNORMAL);
    } else if ((INT_PTR)ShellExecuteW(owner, L"open", path, NULL, NULL, SW_SHOWNORMAL) <= 32) {
        MessageBoxW(owner, L"Windows could not open this file.", APP_TITLE, MB_OK | MB_ICONERROR);
    }
}

static void OpenLinkAtRange(Note *note, CHARRANGE range)
{
    WCHAR *target = NULL;
    NoteLink *mapped_link = FindNoteLinkAtPosition(note, range.cpMin);
    if (mapped_link) {
        size_t length = wcslen(mapped_link->target);
        if (length <= MAX_LINK_TARGET_CHARS) {
            target = (WCHAR *)calloc(length + 1, sizeof(WCHAR));
            if (target) wcscpy_s(target, length + 1, mapped_link->target);
        }
    }
    if (mapped_link && !target) {
        MessageBoxW(note->window, L"Not enough memory to open the link.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return;
    }
    if (!target) {
        LONG length = range.cpMax - range.cpMin;
        if (length <= 0 || length > MAX_PATH * 4) return;
        target = (WCHAR *)calloc((size_t)length + 1, sizeof(WCHAR));
        if (!target) {
            MessageBoxW(note->window, L"Not enough memory to open the link.",
                        APP_TITLE, MB_OK | MB_ICONERROR);
            return;
        }
        TEXTRANGEW text_range = { range, target };
        SendMessageW(note->editor, EM_GETTEXTRANGE, 0, (LPARAM)&text_range);
    }

    {
        /* "www.x.org" and e-mail addresses as the editor links them, and links pasted from Word */
        size_t room = wcslen(target) + 16;
        WCHAR *complete = (WCHAR *)calloc(room, sizeof(WCHAR));
        if (complete) {
            LinkCompleteAddress(target, complete, room);
            free(target);
            target = complete;
        }
    }
    if (_wcsnicmp(target, ATTACHMENT_LINK, wcslen(ATTACHMENT_LINK)) == 0) {
        OpenAttachment(note, note->window, target + wcslen(ATTACHMENT_LINK));
        free(target);
        return;
    }
    BOOL web = _wcsnicmp(target, L"https://", 8) == 0 || _wcsnicmp(target, L"http://", 7) == 0;
    BOOL mail = _wcsnicmp(target, L"mailto:", 7) == 0;
    BOOL local = _wcsnicmp(target, L"file://", 7) == 0 ||
                 (iswalpha(target[0]) && target[1] == L':') ||
                 (target[0] == L'\\' && target[1] == L'\\');
    BOOL network = (target[0] == L'\\' && target[1] == L'\\') ||
                   (_wcsnicmp(target, L"file://", 7) == 0 && target[7] != L'/') ||
                   (_wcsnicmp(target, L"file:////", 9) == 0);
    BOOL allowed = web || mail || local;
    if (mail) {
        /* mailto: can ask the mail program to attach a file from this computer. */
        WCHAR lower[MAX_PATH * 4 + 8];
        wcsncpy_s(lower, _countof(lower), target, _TRUNCATE);
        _wcslwr_s(lower, _countof(lower));
        if (wcsstr(lower, L"attach")) allowed = FALSE;
    }
    if (allowed && local) {
        if (LinkPointsToProgram(target)) {
            MessageBoxW(note->window,
                        L"This link points to a program or script. Noted does not run "
                        L"programs from links in notes.",
                        APP_TITLE, MB_OK | MB_ICONWARNING);
            free(target);
            return;
        }
        WCHAR question[MAX_PATH * 4 + 200];
        swprintf_s(question, _countof(question),
                   L"%s\n\n%s\n\nOnly open it if you know where this link comes from.",
                   network ? L"Open this file on a network location?" : L"Open this file or folder?",
                   target);
        if (MessageBoxW(note->window, question, APP_TITLE,
                        MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
            free(target);
            return;
        }
    }
    if (allowed) {
        HINSTANCE result = ShellExecuteW(note->window, L"open", target,
                                         NULL, NULL, SW_SHOWNORMAL);
        if ((INT_PTR)result <= 32) {
            MessageBoxW(note->window, L"Windows could not open this link.",
                        APP_TITLE, MB_OK | MB_ICONERROR);
        }
    } else {
        MessageBoxW(note->window,
                    L"Only web links, email links (without attachments) and local "
                    L"file paths can be opened.",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
    }
    free(target);
}

static void ChangeSelectionCase(Note *note, UINT command)
{
    ClearLinkHover(note);
    CHARRANGE range;
    SendMessageW(note->editor, EM_EXGETSEL, 0, (LPARAM)&range);
    LONG length = range.cpMax - range.cpMin;
    if (length <= 0 || length > MAX_TEXT_CHARS) {
        MessageBoxW(note->window, L"Select some text first.",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
        return;
    }

    WCHAR *text = (WCHAR *)calloc((size_t)length + 1, sizeof(WCHAR));
    if (!text) {
        MessageBoxW(note->window, L"Not enough memory to change the text.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return;
    }
    length = TableTextRange(note->editor, range.cpMin, range.cpMax, text);
    if (command == IDM_CASE_UPPER) {
        CharUpperBuffW(text, (DWORD)length);
    } else if (command == IDM_CASE_LOWER) {
        CharLowerBuffW(text, (DWORD)length);
    } else {
        BOOL start_word = TRUE;
        for (LONG i = 0; i < length; ++i) {
            if (iswalnum(text[i])) {
                text[i] = start_word ? (WCHAR)towupper(text[i])
                                     : (WCHAR)towlower(text[i]);
                start_word = FALSE;
            } else {
                start_word = TRUE;
            }
        }
    }
    /* Over several lines or table cells, each run of text is replaced on its own: replacing it all at once
     * would take the table's cells out with it. */
    for (LONG at = 0; at < length;) {
        LONG stop = at;
        while (stop < length && text[stop] != L'\r' && text[stop] != L'\t' && text[stop] != L'\v') ++stop;
        if (stop > at) {
            CHARRANGE run = { range.cpMin + at, range.cpMin + stop };
            SendMessageW(note->editor, EM_EXSETSEL, 0, (LPARAM)&run);
            const WCHAR next = text[stop];
            text[stop] = L'\0';
            SendMessageW(note->editor, EM_REPLACESEL, TRUE, (LPARAM)(text + at));
            text[stop] = next;
        }
        at = stop + 1;
    }
    SendMessageW(note->editor, EM_EXSETSEL, 0, (LPARAM)&range);
    free(text);
    ScheduleSave();
}

static void HandleEditorCommand(Note *note, UINT command)
{
    if (!note || !note->editor) return;
    ClearLinkHover(note);
    if (command == IDM_EMOJI_PICKER) {
        OpenEmojiPicker(note, note->editor);
        return;
    }
    if (command != IDM_COPY && command != IDM_SELECT_ALL) {
        MarkNoteModified(note);
    }
    if (command >= IDM_SWATCH_TEXT && command < IDM_SWATCH_TEXT + COLOR_GRID) {
        ApplyChosenTextColor(note, kInkColors[command - IDM_SWATCH_TEXT]);
        return;
    }
    if (command >= IDM_SWATCH_HIGHLIGHT && command < IDM_SWATCH_HIGHLIGHT + COLOR_GRID) {
        ApplyHighlight(note, kPaperColors[command - IDM_SWATCH_HIGHLIGHT], FALSE);
        return;
    }
    if (command >= IDM_TABLE_ROW_ABOVE && command <= IDM_TABLE_IMPORT) {
        HWND window = note->window && IsWindowVisible(note->window) ? note->window : g_manager;
        if (RunTableCommand(window, note->editor, command)) ScheduleSave();
        return;
    }
    switch (command) {
    case IDM_CUT:
        SendMessageW(note->editor, WM_CUT, 0, 0);
        break;
    case IDM_COPY:
        SendMessageW(note->editor, WM_COPY, 0, 0);
        break;
    case IDM_PASTE:
        SendMessageW(note->editor, WM_PASTE, 0, 0);
        break;
    case IDM_PASTE_PLAIN:
        PastePlainAtCursor(note);
        break;
    case IDM_SELECT_ALL:
        SendMessageW(note->editor, EM_SETSEL, 0, -1);
        break;
    case IDM_INSERT_LINK:
        InsertLink(note);
        break;
    case IDM_WIKI_WRAP:
        WikiWrapSelection(note->editor);
        break;
    case IDM_INSERT_PICTURE:
        InsertPicture(note);
        break;
    case IDM_INSERT_FILE:
        InsertFilePath(note);
        break;
    case IDM_INSERT_SEPARATOR: {
        /* A divider is a paragraph holding one U+2500; DrawRules paints it as a line across
         * the whole note. It always starts on a line of its own. */
        TableLeave(note->editor); /* a divider goes under a table, never into one of its cells */
        CHARRANGE at;
        SendMessageW(note->editor, EM_EXGETSEL, 0, (LPARAM)&at);
        BOOL break_first = FALSE;
        if (at.cpMin > 0) {
            WCHAR before[2] = { 0 };
            CHARRANGE one = { at.cpMin - 1, at.cpMin };
            TEXTRANGEW range = { one, before };
            SendMessageW(note->editor, EM_GETTEXTRANGE, 0, (LPARAM)&range);
            break_first = before[0] != L'\r' && before[0] != L'\n';
        }
        ReplaceSelection(note, break_first ? L"\r\u2500\r" : L"\u2500\r");
        {
            /* the divider paragraph is plain: left aligned, no bullet or number */
            CHARRANGE after;
            SendMessageW(note->editor, EM_EXGETSEL, 0, (LPARAM)&after);
            CHARRANGE rule = { after.cpMax - 2, after.cpMax - 1 };
            SendMessageW(note->editor, EM_EXSETSEL, 0, (LPARAM)&rule);
            PARAFORMAT2 plain = { 0 };
            plain.cbSize = sizeof(plain);
            plain.dwMask = PFM_ALIGNMENT | PFM_NUMBERING;
            plain.wAlignment = PFA_LEFT;
            SuspendEditorUndo(note->editor, TRUE); /* one Ctrl+Z takes the whole divider back */
            SendMessageW(note->editor, EM_SETPARAFORMAT, 0, (LPARAM)&plain);
            SuspendEditorUndo(note->editor, FALSE);
            SendMessageW(note->editor, EM_EXSETSEL, 0, (LPARAM)&after);
        }
        InvalidateRect(note->editor, NULL, TRUE);
        break;
    }
    case IDM_FONT:
        ChooseFontFace(note);
        break;
    case IDM_TEXT_COLOR:
        ChooseTextColor(note);
        break;
    case IDM_TEXT_BLACK:
        ApplyChosenTextColor(note, RGB(0, 0, 0));
        break;
    case IDM_TEXT_NONE:
        ApplyTextColor(note, RGB(0, 0, 0), FALSE);
        break;
    case IDM_TEXT_RED:
        ApplyChosenTextColor(note, RGB(210, 35, 35));
        break;
    case IDM_TEXT_ORANGE:
        ApplyChosenTextColor(note, RGB(230, 110, 0));
        break;
    case IDM_TEXT_GREEN:
        ApplyChosenTextColor(note, RGB(0, 130, 55));
        break;
    case IDM_TEXT_BLUE:
        ApplyChosenTextColor(note, RGB(35, 90, 200));
        break;
    case IDM_TEXT_PURPLE:
        ApplyChosenTextColor(note, RGB(135, 45, 170));
        break;
    case IDM_TEXT_AUTOMATIC:
        ApplyTextColor(note, 0, TRUE);
        break;
    case IDM_TEXT_WHEEL:
        ChooseEditorColor(note, FALSE, FALSE);
        break;
    case IDM_BOLD:
        ToggleCharacterStyle(note, CFM_BOLD, CFE_BOLD);
        break;
    case IDM_ITALIC:
        ToggleCharacterStyle(note, CFM_ITALIC, CFE_ITALIC);
        break;
    case IDM_UNDERLINE:
        ToggleCharacterStyle(note, CFM_UNDERLINE, CFE_UNDERLINE);
        break;
    case IDM_STRIKEOUT:
        ToggleCharacterStyle(note, CFM_STRIKEOUT, CFE_STRIKEOUT);
        break;
    case IDM_CASE_UPPER:
    case IDM_CASE_LOWER:
    case IDM_CASE_TITLE:
        ChangeSelectionCase(note, command);
        break;
    case IDM_TEXT_RECENT:
    case IDM_TEXT_RECENT + 1:
    case IDM_TEXT_RECENT + 2:
    case IDM_TEXT_RECENT + 3:
    case IDM_TEXT_RECENT + 4:
        ApplyChosenTextColor(note, RecentColor(RECENT_TEXT, (int)(command - IDM_TEXT_RECENT)));
        break;
    case IDM_HIGHLIGHT_RECENT:
    case IDM_HIGHLIGHT_RECENT + 1:
    case IDM_HIGHLIGHT_RECENT + 2:
    case IDM_HIGHLIGHT_RECENT + 3:
    case IDM_HIGHLIGHT_RECENT + 4:
        ApplyHighlight(note, RecentColor(RECENT_HIGHLIGHT, (int)(command - IDM_HIGHLIGHT_RECENT)), FALSE);
        break;
    case IDM_HIGHLIGHT_NONE:
        ApplyHighlight(note, 0, TRUE);
        break;
    case IDM_HIGHLIGHT_YELLOW:
        ApplyHighlight(note, RGB(255, 242, 153), FALSE);
        break;
    case IDM_HIGHLIGHT_GREEN:
        ApplyHighlight(note, RGB(190, 235, 180), FALSE);
        break;
    case IDM_HIGHLIGHT_BLUE:
        ApplyHighlight(note, RGB(180, 220, 250), FALSE);
        break;
    case IDM_HIGHLIGHT_PINK:
        ApplyHighlight(note, RGB(255, 195, 215), FALSE);
        break;
    case IDM_HIGHLIGHT_ORANGE:
        ApplyHighlight(note, RGB(255, 165, 70), FALSE);
        break;
    case IDM_HIGHLIGHT_RED:
        ApplyHighlight(note, RGB(255, 125, 125), FALSE);
        break;
    case IDM_HIGHLIGHT_PURPLE:
        ApplyHighlight(note, RGB(205, 160, 240), FALSE);
        break;
    case IDM_HIGHLIGHT_CYAN:
        ApplyHighlight(note, RGB(100, 235, 235), FALSE);
        break;
    case IDM_HIGHLIGHT_WHEEL:
        ChooseEditorColor(note, TRUE, FALSE);
        break;
    case IDM_ALIGN_LEFT:
    case IDM_ALIGN_CENTER:
    case IDM_ALIGN_RIGHT:
    case IDM_BULLETS:
    case IDM_NUMBERED:
    case IDM_LIST_123:
    case IDM_LIST_123_PAREN:
    case IDM_LIST_ABC:
    case IDM_LIST_ABC_PAREN:
    case IDM_LIST_ABC_UPPER:
    case IDM_LIST_ROMAN:
    case IDM_LIST_ROMAN_UPPER:
    case IDM_LIST_OFF:
    case IDM_INDENT:
    case IDM_OUTDENT:
    case IDM_STYLE_NORMAL:
    case IDM_STYLE_H1:
    case IDM_STYLE_H2:
    case IDM_STYLE_H3:
    case IDM_CLEAR_FORMAT:
        ApplyParagraphCommand(note, command);
        break;
    default:
        for (size_t i = 0; i < _countof(g_size_commands); ++i) {
            if (command == g_size_commands[i]) {
                ApplyTextSize(note, g_size_points[i]);
                return;
            }
        }
        break;
    }
}

/* ---- Version history --------------------------------------------------------
 * Noted keeps earlier versions of each note in %APPDATA%\Noted\History, one
 * small file per note. A version is saved when a note has changed and at least
 * five minutes have passed since the last one (the first time Noted runs it
 * also saves each note as it is). Up to 30 versions per note are kept. Locked
 * notes never get a history, so no readable copy of them is left on disk.
 * Notes > Version history shows them and goes back to one; the version being
 * left is saved first, so a restore can itself be undone.
 */
#define HISTORY_MAGIC 0x54534857u /* "WHST" */
#define HISTORY_MAX_VERSIONS 30
#define HISTORY_MIN_SECONDS 300
#define HISTORY_MAX_BYTES (4u * 1024u * 1024u)
#define HISTORY_FILE_BUDGET (24u * 1024u * 1024u)
#define ID_HISTORY_TIMER 10
#define HISTORY_CLASS L"NotedHistoryWindow"
#define ID_HISTORY_LIST 5001
#define ID_HISTORY_PREVIEW 5002
#define ID_HISTORY_RESTORE 5003
#define ID_HISTORY_CLOSE 5004

#pragma pack(push, 1)
typedef struct {
    FILETIME time;
    DWORD length;
    DWORD reserved;
} HistoryRecord;
#pragma pack(pop)

typedef struct {
    FILETIME time;
    DWORD length;
    BYTE *data;
} HistoryVersion;

static ULONGLONG HistoryTicks(FILETIME value)
{
    return ((ULONGLONG)value.dwHighDateTime << 32) | value.dwLowDateTime;
}

static BOOL HistoryPath(const Note *note, WCHAR *path, size_t capacity)
{
    WCHAR folder[MAX_PATH];
    if (!NotedDataRoot(folder, MAX_PATH)) return FALSE;
    wcscat_s(folder, MAX_PATH, L"\\History");
    CreateDirectoryW(folder, NULL);
    swprintf_s(path, capacity, L"%s\\%08lX%08lX.hist", folder,
               (unsigned long)note->created.dwHighDateTime,
               (unsigned long)note->created.dwLowDateTime);
    return TRUE;
}

/* A version is the note's text (RTF) followed by this mark and the shapes drawn on the note, so going
 * back to a version brings its drawings and floating pictures back too. Versions saved by older builds
 * have no mark: restoring one leaves the shapes as they are. */
#define HISTORY_SHAPES_MARK "\r\n%%NOTED-SHAPES%%\r\n"

/* How many bytes of a version are the text; `shapes` points at the shapes part, or NULL if it has none. */
static size_t HistoryTextLength(const BYTE *data, size_t length, const char **shapes)
{
    const size_t mark = sizeof(HISTORY_SHAPES_MARK) - 1;
    if (shapes) *shapes = NULL;
    for (size_t i = 0; length >= mark && i + mark <= length; ++i) {
        if (data[i] == '\r' && memcmp(data + i, HISTORY_SHAPES_MARK, mark) == 0) {
            if (shapes) *shapes = (const char *)data + i + mark;
            return i;
        }
    }
    return length;
}

static void HistoryFree(HistoryVersion *versions, int count)
{
    if (!versions) return;
    for (int i = 0; i < count; ++i) free(versions[i].data);
    free(versions);
}

/* Oldest first. Returns the number of versions read (0 when none). */
static int HistoryLoad(const Note *note, HistoryVersion **out)
{
    *out = NULL;
    WCHAR path[MAX_PATH];
    if (!HistoryPath(note, path, _countof(path))) return 0;
    FILE *file = _wfopen(path, L"rb");
    if (!file) return 0;
    DWORD magic = 0;
    int count = 0;
    HistoryVersion *versions = (HistoryVersion *)calloc(HISTORY_MAX_VERSIONS + 4,
                                                        sizeof(*versions));
    if (!versions || fread(&magic, sizeof(magic), 1, file) != 1 ||
        magic != HISTORY_MAGIC) {
        fclose(file);
        free(versions);
        return 0;
    }
    HistoryRecord record;
    while (count < HISTORY_MAX_VERSIONS + 2 &&
           fread(&record, sizeof(record), 1, file) == 1 &&
           record.length > 0 && record.length <= HISTORY_MAX_BYTES) {
        BYTE *data = (BYTE *)malloc(record.length);
        if (!data || fread(data, 1, record.length, file) != record.length) {
            free(data);
            break;
        }
        versions[count].time = record.time;
        versions[count].length = record.length;
        versions[count].data = data;
        ++count;
    }
    fclose(file);
    if (count == 0) {
        free(versions);
        return 0;
    }
    *out = versions;
    return count;
}

/* Write the newest `keep` versions back (used to trim an overgrown file). */
static void HistoryRewrite(const Note *note, const HistoryVersion *versions,
                           int count)
{
    WCHAR path[MAX_PATH];
    if (!HistoryPath(note, path, _countof(path))) return;
    WCHAR temporary[MAX_PATH];
    swprintf_s(temporary, _countof(temporary), L"%s.tmp", path);
    FILE *file = _wfopen(temporary, L"wb");
    if (!file) return;
    DWORD magic = HISTORY_MAGIC;
    BOOL ok = fwrite(&magic, sizeof(magic), 1, file) == 1;
    for (int i = 0; ok && i < count; ++i) {
        HistoryRecord record = { versions[i].time, versions[i].length, 0 };
        ok = fwrite(&record, sizeof(record), 1, file) == 1 &&
             fwrite(versions[i].data, 1, versions[i].length, file) ==
                 versions[i].length;
    }
    if (!NotesCloseDurably(file)) ok = FALSE;
    if (ok) {
        NotesReplaceFile(temporary, path);
    } else {
        DeleteFileW(temporary);
    }
}

static void HistoryDeleteFor(const Note *note)
{
    WCHAR path[MAX_PATH];
    if (HistoryPath(note, path, _countof(path))) EraseFile(path);
}

/* A locked note's earlier versions go, also those filed under the time it had before being renumbered. */
static void HistoryDeleteLocked(Note *note)
{
    FILETIME kept = note->created;
    ULARGE_INTEGER time;
    time.LowPart = kept.dwLowDateTime;
    time.HighPart = kept.dwHighDateTime;
    for (int back = 0; back <= RENUMBER_REACH; ++back) {
        ULARGE_INTEGER older;
        older.QuadPart = time.QuadPart - (ULONGLONG)back;
        note->created.dwLowDateTime = older.LowPart;
        note->created.dwHighDateTime = older.HighPart;
        HistoryDeleteFor(note);
    }
    note->created = kept;
}

/* Append one version stamped `stamp`, then trim old ones if needed. */
static BOOL HistoryAppend(Note *note, const BYTE *rtf, size_t length,
                          FILETIME stamp)
{
    if (!note || !rtf || length == 0 || length > HISTORY_MAX_BYTES) return FALSE;
    WCHAR path[MAX_PATH];
    if (!HistoryPath(note, path, _countof(path))) return FALSE;
    NotesRepairHistory(path, HISTORY_MAGIC, HISTORY_MAX_BYTES);
    BOOL fresh = GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES;
    FILE *file = _wfopen(path, L"ab");
    if (!file) return FALSE;
    BOOL ok = TRUE;
    if (fresh) {
        DWORD magic = HISTORY_MAGIC;
        ok = fwrite(&magic, sizeof(magic), 1, file) == 1;
    }
    BYTE *joined = NULL;
    if (ok && !note->locked) {
        char *shape_text = ShapesSerialize(note->shapes);
        /* a version saved without its drawings would take them away when restored */
        if (!shape_text) ok = FALSE;
        size_t shape_length = shape_text ? strlen(shape_text) : 0;
        const size_t mark = sizeof(HISTORY_SHAPES_MARK) - 1;
        if (length + mark + shape_length <= HISTORY_MAX_BYTES) {
            joined = (BYTE *)malloc(length + mark + shape_length);
            if (joined) {
                memcpy(joined, rtf, length);
                memcpy(joined + length, HISTORY_SHAPES_MARK, mark);
                if (shape_length) memcpy(joined + length + mark, shape_text, shape_length);
                rtf = joined;
                length += mark + shape_length;
            }
        }
        free(shape_text);
    }
    HistoryRecord record = { stamp, (DWORD)length, 0 };
    ok = ok && fwrite(&record, sizeof(record), 1, file) == 1 &&
         fwrite(rtf, 1, length, file) == length;
    free(joined);
    long size = ftell(file);
    ok = fclose(file) == 0 && ok;
    if (!ok) return FALSE;
    if (size > (long)HISTORY_FILE_BUDGET) {
        HistoryVersion *versions = NULL;
        int count = HistoryLoad(note, &versions);
        int skip = 0;
        long total = 0;
        for (int i = count - 1; i >= 0; --i) total += (long)versions[i].length;
        while (skip < count - 1 && (count - skip > HISTORY_MAX_VERSIONS ||
                                    total > (long)HISTORY_FILE_BUDGET / 2)) {
            total -= (long)versions[skip].length;
            ++skip;
        }
        HistoryRewrite(note, versions + skip, count - skip);
        HistoryFree(versions, count);
    } else {
        /* Count the versions by reading only their headers. */
        int count = 0;
        FILE *scan = _wfopen(path, L"rb");
        if (scan) {
            DWORD magic = 0;
            HistoryRecord header;
            if (fread(&magic, sizeof(magic), 1, scan) == 1 && magic == HISTORY_MAGIC) {
                while (fread(&header, sizeof(header), 1, scan) == 1 &&
                       header.length > 0 && header.length <= HISTORY_MAX_BYTES) {
                    ++count;
                    if (fseek(scan, (long)header.length, SEEK_CUR) != 0) break;
                }
            }
            fclose(scan);
        }
        if (count > HISTORY_MAX_VERSIONS) {
            HistoryVersion *versions = NULL;
            int loaded = HistoryLoad(note, &versions);
            if (loaded > HISTORY_MAX_VERSIONS) {
                HistoryRewrite(note, versions + (loaded - HISTORY_MAX_VERSIONS),
                               HISTORY_MAX_VERSIONS);
            }
            HistoryFree(versions, loaded);
        }
    }
    return TRUE;
}

/* Called while saving: keep a version when the note changed and enough time
 * has passed since the last one. */
static void HistoryMaybeSnapshot(Note *note, const BYTE *rtf, size_t length)
{
    if (!note || note->locked || note->sealed || note->trashed_day) return;
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    if (HistoryTicks(note->history_time) == 0) {
        /* A note made in this session: its first few seconds are not worth a
         * version. The clock starts now. */
        note->history_time = now;
        return;
    }
    if (HistoryTicks(note->modified) <= HistoryTicks(note->history_time)) return;
    if (HistoryTicks(now) - HistoryTicks(note->history_time) <
        (ULONGLONG)HISTORY_MIN_SECONDS * 10000000ULL) {
        return;
    }
    HistoryAppend(note, rtf, length, now);
    note->history_time = now;
}

static FILETIME g_history_session_start;

/* Shortly after start: give every note without a history its first version.
 * Only notes that existed before this run: one made in the first seconds is
 * still being typed. */
static void HistoryEnsureBaselines(void)
{
    if (g_manager) KillTimer(g_manager, ID_HISTORY_TIMER);
    for (Note *note = g_notes; note; note = note->next) {
        if (note->locked || note->sealed || note->trashed_day || !note->editor) continue;
        if (HistoryTicks(note->created) >= HistoryTicks(g_history_session_start)) continue;
        WCHAR path[MAX_PATH];
        if (!HistoryPath(note, path, _countof(path)) ||
            GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
            continue;
        }
        MemoryStream content = { 0 };
        if (GetEditorRtf(note->editor, &content)) {
            HistoryAppend(note, content.data, content.length, note->modified);
        }
        free(content.data);
    }
}

/* ---- The history window ------------------------------------------------------ */
typedef struct {
    Note *note;
    HistoryVersion *versions;
    int count;
    HWND window;
    HWND list;
    HWND preview;
    BOOL done;
} HistoryDialog;

static void FormatVersionLabel(const HistoryVersion *version, WCHAR *text,
                               size_t capacity)
{
    FILETIME local;
    SYSTEMTIME time;
    text[0] = L'\0';
    if (!FileTimeToLocalFileTime(&version->time, &local) ||
        !FileTimeToSystemTime(&local, &time)) {
        return;
    }
    swprintf_s(text, capacity, L"%04u-%02u-%02u  %02u:%02u    %lu KB", time.wYear,
               time.wMonth, time.wDay, time.wHour, time.wMinute,
               (unsigned long)((version->length + 1023) / 1024));
}

static void HistoryShowSelected(HistoryDialog *dialog)
{
    int row = (int)SendMessageW(dialog->list, LB_GETCURSEL, 0, 0);
    if (row < 0) return;
    int index = (int)SendMessageW(dialog->list, LB_GETITEMDATA, (WPARAM)row, 0);
    if (index < 0 || index >= dialog->count) return;
    SetEditorRtf(dialog->preview, dialog->versions[index].data,
                 HistoryTextLength(dialog->versions[index].data, dialog->versions[index].length, NULL));
    SendMessageW(dialog->preview, EM_SETBKGNDCOLOR, FALSE,
                 dialog->note ? dialog->note->color : RGB(255, 255, 255));
}

static void HistoryRestoreSelected(HistoryDialog *dialog)
{
    Note *note = dialog->note;
    int row = (int)SendMessageW(dialog->list, LB_GETCURSEL, 0, 0);
    if (row < 0 || !NoteExists(note) || !note->editor) return;
    int index = (int)SendMessageW(dialog->list, LB_GETITEMDATA, (WPARAM)row, 0);
    if (index < 0 || index >= dialog->count) return;

    FlushPaneToNote();
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    /* Keep how the note is now, so this restore can be undone. */
    MemoryStream current = { 0 };
    BOOL kept = GetEditorRtf(note->editor, &current) && HistoryAppend(note, current.data, current.length, now);
    free(current.data);
    if (!kept && MessageBoxW(dialog->window,
                             L"Noted could not keep a copy of the note as it is now. Go back to the older "
                             L"version anyway? What the note says now will be lost.",
                             APP_TITLE, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
        return;
    }
    const char *version_shapes = NULL;
    size_t text_length = HistoryTextLength(dialog->versions[index].data, dialog->versions[index].length,
                                           &version_shapes);
    SetEditorRtf(note->editor, dialog->versions[index].data, text_length);
    if (version_shapes) {
        /* the drawings of that version (the text is a copy: the data ends with its own terminating line) */
        size_t shape_bytes = dialog->versions[index].length - (text_length + sizeof(HISTORY_SHAPES_MARK) - 1);
        char *copy = (char *)malloc(shape_bytes + 1);
        if (copy) {
            memcpy(copy, version_shapes, shape_bytes);
            copy[shape_bytes] = '\0';
            ShapesLoadText(&note->shapes, copy);
            free(copy);
        }
        InvalidateRect(note->editor, NULL, FALSE);
    }
    note->history_time = now;
    MarkNoteModified(note);
    ScheduleSave();
    if (note == g_pane_note) LoadNoteIntoPane(note, TRUE);
    RefreshNoteList();
    WikiRestyleAllSoon();
    ShowStatusMessage(L"\U0001F552 Went back to an earlier version.");
    DestroyWindow(dialog->window);
}

static LRESULT CALLBACK HistoryProc(HWND window, UINT message, WPARAM wparam,
                                    LPARAM lparam)
{
    HistoryDialog *dialog = (HistoryDialog *)GetWindowLongPtrW(window, GWLP_USERDATA);
    switch (message) {
    case WM_CREATE: {
        dialog = (HistoryDialog *)((CREATESTRUCTW *)lparam)->lpCreateParams;
        dialog->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)dialog);
        dialog->list = CreateWindowExW(
            WS_EX_CLIENTEDGE, L"LISTBOX", L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY |
                LBS_NOINTEGRALHEIGHT,
            0, 0, 10, 10, window, (HMENU)(INT_PTR)ID_HISTORY_LIST, g_instance, NULL);
        dialog->preview = CreateWindowExW(
            WS_EX_CLIENTEDGE, L"RICHEDIT50W", L"",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY |
                ES_AUTOVSCROLL,
            0, 0, 10, 10, window, (HMENU)(INT_PTR)ID_HISTORY_PREVIEW, g_instance, NULL);
        HWND restore = CreateWindowExW(
            0, L"BUTTON", L"Go back to this version", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
            0, 0, 10, 10, window, (HMENU)(INT_PTR)ID_HISTORY_RESTORE, g_instance, NULL);
        HWND close = CreateWindowExW(
            0, L"BUTTON", L"Close", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            0, 0, 10, 10, window, (HMENU)(INT_PTR)ID_HISTORY_CLOSE, g_instance, NULL);
        if (!dialog->list || !dialog->preview || !restore || !close) return -1;
        HWND controls[] = { dialog->list, restore, close };
        for (size_t i = 0; i < _countof(controls); ++i) {
            if (g_font_ui) SendMessageW(controls[i], WM_SETFONT, (WPARAM)g_font_ui, TRUE);
        }
        /* Newest first. */
        for (int i = dialog->count - 1; i >= 0; --i) {
            WCHAR label[80];
            FormatVersionLabel(&dialog->versions[i], label, _countof(label));
            int row = (int)SendMessageW(dialog->list, LB_ADDSTRING, 0, (LPARAM)label);
            SendMessageW(dialog->list, LB_SETITEMDATA, (WPARAM)row, (LPARAM)i);
        }
        SendMessageW(dialog->list, LB_SETCURSEL, 0, 0);
        HistoryShowSelected(dialog);
        return 0;
    }
    case WM_SIZE: {
        int width = LOWORD(lparam);
        int height = HIWORD(lparam);
        const int pad = 12;
        const int list_width = 230;
        const int button_height = 30;
        MoveWindow(dialog->list, pad, pad, list_width, height - 3 * pad - button_height, TRUE);
        MoveWindow(dialog->preview, 2 * pad + list_width, pad,
                   width - 3 * pad - list_width, height - 3 * pad - button_height, TRUE);
        MoveWindow(GetDlgItem(window, ID_HISTORY_RESTORE), width - 2 * pad - 270,
                   height - pad - button_height, 180, button_height, TRUE);
        MoveWindow(GetDlgItem(window, ID_HISTORY_CLOSE), width - pad - 80,
                   height - pad - button_height, 80, button_height, TRUE);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wparam) == ID_HISTORY_LIST && HIWORD(wparam) == LBN_SELCHANGE) {
            HistoryShowSelected(dialog);
        } else if (LOWORD(wparam) == ID_HISTORY_RESTORE) {
            HistoryRestoreSelected(dialog);
        } else if (LOWORD(wparam) == ID_HISTORY_CLOSE) {
            DestroyWindow(window);
        }
        return 0;
    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)lparam)->ptMinTrackSize.x = 520;
        ((MINMAXINFO *)lparam)->ptMinTrackSize.y = 300;
        return 0;
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        if (dialog) dialog->done = TRUE;
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

static void ShowVersionHistory(HWND owner, Note *note)
{
    if (!note || !NoteExists(note)) return;
    if (note->sealed || note->locked) {
        MessageBoxW(owner, L"Locked notes keep no version history.", APP_TITLE,
                    MB_OK | MB_ICONINFORMATION);
        return;
    }
    FlushPaneToNote();
    HistoryDialog dialog = { 0 };
    dialog.note = note;
    dialog.count = HistoryLoad(note, &dialog.versions);
    if (dialog.count == 0) {
        MessageBoxW(owner,
                    L"There are no earlier versions of this note yet.\n\n"
                    L"Noted saves one a few minutes after you change a note.",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
        return;
    }
    static BOOL registered;
    if (!registered) {
        WNDCLASSEXW window_class = { 0 };
        window_class.cbSize = sizeof(window_class);
        window_class.lpfnWndProc = HistoryProc;
        window_class.hInstance = g_instance;
        window_class.hCursor = LoadCursorW(NULL, IDC_ARROW);
        window_class.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        window_class.lpszClassName = HISTORY_CLASS;
        if (!RegisterClassExW(&window_class) &&
            GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            HistoryFree(dialog.versions, dialog.count);
            return;
        }
        registered = TRUE;
    }
    WCHAR title[MAX_NOTE_TITLE_CHARS + 24];
    swprintf_s(title, _countof(title), L"Earlier versions: %s", note->title);
    RECT bounds;
    GetWindowRect(owner ? owner : GetDesktopWindow(), &bounds);
    int width = 860, height = 520;
    int x = bounds.left + ((bounds.right - bounds.left) - width) / 2;
    int y = bounds.top + ((bounds.bottom - bounds.top) - height) / 2;
    HWND window = CreateWindowExW(
        WS_EX_DLGMODALFRAME, HISTORY_CLASS, title,
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_VISIBLE, x, y,
        width, height, owner, NULL, g_instance, &dialog);
    if (!window) {
        HistoryFree(dialog.versions, dialog.count);
        return;
    }
    if (owner) EnableWindow(owner, FALSE);
    MSG message = { 0 };
    while (!dialog.done && GetMessageW(&message, NULL, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (owner) {
        EnableWindow(owner, TRUE);
        SetForegroundWindow(owner);
    }
    HistoryFree(dialog.versions, dialog.count);
}


/* ---- Trash -----------------------------------------------------------------
 * Deleting a note moves it to the Trash for 30 days instead of destroying it.
 * It disappears from every list and from the desktop, is listed under Trash
 * in the tree, and can be restored (or deleted for good) from there.
 */
static void HistoryDeleteFor(const Note *note);

static void ShowTrashStatus(const WCHAR *prefix, int count, const WCHAR *suffix)
{
    WCHAR message[200];
    swprintf_s(message, _countof(message), L"\U0001F5D1 %s %d note%s%s", prefix, count,
               count == 1 ? L"" : L"s", suffix);
    ShowStatusMessage(message);
}

static BOOL MayDeleteLocked(void);
static void TrashNotes(Note **notes, int count)
{
    int moved = 0;
    FlushPaneToNote();
    /* A locked note is not kept in the Trash: deleting it removes every copy. */
    static Note *locked[MAX_NOTES];
    int locked_count = 0;
    for (int i = 0; i < count && locked_count < MAX_NOTES; ++i) {
        if (NoteExists(notes[i]) && notes[i]->locked && !notes[i]->trashed_day) locked[locked_count++] = notes[i];
    }
    for (int i = 0; i < count; ++i) {
        Note *note = notes[i];
        if (!NoteExists(note) || note->trashed_day || note->locked) continue;
        if (note->taskbar_mode && IsIconic(note->window)) ShowWindow(note->window, SW_RESTORE);
        note->trashed_day = TodayDays();
        note->hidden = TRUE;
        ShowWindow(note->window, SW_HIDE);
        MarkNoteModified(note);
        ++moved;
    }
    if (locked_count && MessageBoxW(g_manager, L"Locked notes are not kept in the Trash. Delete them for good, from "
                                               L"every backup too? This cannot be undone.",
                                    APP_TITLE, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES &&
        MayDeleteLocked()) {
        DestroyNotesForGood(locked, locked_count);
        PlaySoundEvent(SND_EMPTY_TRASH);
    }
    if (!moved) return;
    PlaySoundEvent(SND_TRASH);
    if (g_pane_note && NoteExists(g_pane_note) && g_pane_note->trashed_day &&
        g_section_kind != SECTION_TRASH) {
        LoadNoteIntoPane(NULL, TRUE);
    }
    ScheduleSave();
    RefreshNoteList();
    if (g_notebook_view && !GetSelectedNote() && ListView_GetItemCount(g_note_list) > 0) {
        ListView_SetItemState(g_note_list, 0, LVIS_SELECTED | LVIS_FOCUSED,
                              LVIS_SELECTED | LVIS_FOCUSED);
    }
    WikiRestyleAllSoon();
    ShowTrashStatus(Tr(L"Moved"), moved, Tr(L" to the Trash (kept 30 days). Open Trash on the left to restore."));
}

static void RestoreNotes(Note **notes, int count)
{
    int restored = 0;
    Note *first = NULL;
    for (int i = 0; i < count; ++i) {
        Note *note = notes[i];
        if (!NoteExists(note) || !note->trashed_day) continue;
        note->trashed_day = 0;
        if (note->folder[0]) AddFolder(note->folder); /* its branch comes back too */
        MarkNoteModified(note);
        if (!first) first = note;
        ++restored;
    }
    if (!restored) return;
    PlaySoundEvent(SND_RESTORE);
    ScheduleSave();
    g_section_kind = SECTION_ALL;
    g_section_tag[0] = L'\0';
    g_section_note = NULL;
    RefreshNoteList();
    WikiRestyleAllSoon();
    if (first) NavigateToNote(first);
    ShowTrashStatus(Tr(L"Restored"), restored, L".");
}

/* Really remove notes, with their version history. No questions asked. */
static void PurgeLockedRemains(const FILETIME *created, int count);
static void ReportUncleaned(HWND owner);

/* The files the locked notes being deleted link to (their encrypted ones are found by their names). */
typedef struct {
    WCHAR (*names)[MAX_PATH];
    int count, capacity;
} DoomedFiles;

static void CollectLockedFiles(DoomedFiles *doomed, const Note *note)
{
    for (const NoteLink *link = note->links; link; link = link->next) {
        const WCHAR *name = LinkedFile(link);
        if (!name) continue;
        if (doomed->count == doomed->capacity) {
            int more = doomed->capacity * 2 + 16;
            void *bigger = realloc(doomed->names, (size_t)more * sizeof(doomed->names[0]));
            if (!bigger) return;
            doomed->names = (WCHAR (*)[MAX_PATH])bigger;
            doomed->capacity = more;
        }
        wcscpy_s(doomed->names[doomed->count++], MAX_PATH, name);
    }
}

/* Once those notes are gone: what no remaining note needs is erased. */
static void QueueLockedFiles(DoomedFiles *doomed)
{
    WCHAR folder[MAX_PATH], kept[MAX_PATH], path[MAX_PATH * 2];
    if (AttachmentsFolder(folder, _countof(folder))) {
        BOOL backups = BackupAttachments(kept, _countof(kept));
        for (int i = 0; i < doomed->count; ++i) {
            if (FileStillNeeded(NULL, doomed->names[i])) continue;
            swprintf_s(path, _countof(path), L"%s\\%s", folder, doomed->names[i]);
            QueueErase(path);
            if (backups) {
                swprintf_s(path, _countof(path), L"%s\\%s", kept, doomed->names[i]);
                QueueErase(path);
            }
        }
    }
    free(doomed->names);
}

static void DestroyNotesForGood(Note **notes, int count)
{
    FlushPaneToNote();
    static FILETIME locked[MAX_NOTES];
    int locked_count = 0;
    DoomedFiles doomed = { 0 };
    for (int i = 0; i < count; ++i) {
        if (!NoteExists(notes[i])) continue;
        if (notes[i]->locked) {
            HistoryDeleteLocked(notes[i]);
            CollectLockedFiles(&doomed, notes[i]);
            if (locked_count < MAX_NOTES) locked[locked_count++] = notes[i]->created;
        } else {
            HistoryDeleteFor(notes[i]);
            QueueAttachments(notes[i]);
        }
        DestroyWindow(notes[i]->window);
    }
    QueueLockedFiles(&doomed);
    /* what the AI read from pictures is a copy of their words: it goes with any note deleted for good */
    AiUiForgetPictures();
    if (!locked_count) return;
    /* the notes file first, then every other copy; without it the notes are still there next time */
    if (!SaveAllNotes(g_manager, TRUE)) return;
    PurgeLockedRemains(locked, locked_count);
    ReportUncleaned(g_manager);
}

static void DeleteForever(Note **notes, int count, HWND owner)
{
    if (count <= 0) return;
    BOOL any_locked = FALSE;
    for (int i = 0; i < count; ++i) {
        if (NoteExists(notes[i]) && notes[i]->locked) any_locked = TRUE;
    }
    WCHAR text[320];
    swprintf_s(text, _countof(text),
               L"Delete %d note%s for good?\n\nThis cannot be undone.", count,
               count == 1 ? L"" : L"s");
    if (any_locked) {
        wcscat_s(text, _countof(text), L"\n\n");
        wcscat_s(text, _countof(text), Tr(L"Locked notes are also removed from every backup."));
    }
    if (MessageBoxW(owner, text, APP_TITLE,
                    MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
        return;
    }
    if (any_locked && !MayDeleteLocked()) return;
    DestroyNotesForGood(notes, count);
    PlaySoundEvent(SND_EMPTY_TRASH);
}

static void EmptyTrash(HWND owner)
{
    static Note *trashed[MAX_NOTES];
    int count = 0;
    for (Note *note = g_notes; note && count < MAX_NOTES; note = note->next) {
        if (note->trashed_day) trashed[count++] = note;
    }
    if (count == 0) {
        ShowStatusMessage(L"\U0001F5D1 The Trash is empty.");
        return;
    }
    DeleteForever(trashed, count, owner);
}

/* Notes that have been in the Trash longer than 30 days go for good. */
static void PurgeOldTrash(void)
{
    static Note *old_notes[MAX_NOTES];
    int count = 0;
    DWORD today = TodayDays();
    for (Note *note = g_notes; note && count < MAX_NOTES; note = note->next) {
        if (note->trashed_day && today > note->trashed_day + TRASH_KEEP_DAYS) {
            old_notes[count++] = note;
        }
    }
    if (count > 0) {
        g_loading = TRUE; /* no saving or refreshing for each one */
        DestroyNotesForGood(old_notes, count);
        g_loading = FALSE;
        ScheduleSave();
    }
}

/* Delete from anywhere: into the Trash, or for good when already in it. */
static void DeleteNote(Note *note, HWND owner)
{
    if (!note) return;
    if (!owner) owner = note->window;
    if (note->trashed_day) {
        DeleteForever(&note, 1, owner);
    } else {
        TrashNotes(&note, 1);
    }
}

static BOOL IsEditorLinkAtPosition(HWND editor, LONG position)
{
    if (position < 0) return FALSE;
    CHARRANGE original;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&original);
    CHARRANGE character = { position, position + 1 };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&character);
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    SendMessageW(editor, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&format);
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&original);
    return (format.dwEffects & CFE_LINK) != 0;
}

static BOOL ClipboardHasNoteContent(void)
{
    return IsClipboardFormatAvailable(CF_UNICODETEXT) ||
           IsClipboardFormatAvailable(CF_TEXT) ||
           IsClipboardFormatAvailable(CF_BITMAP) ||
           IsClipboardFormatAvailable(CF_DIB);
}

static void CopyNoteToClipboard(Note *note)
{
    if (!note || !note->editor) return;

    CHARRANGE selection;
    SendMessageW(note->editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    CHARRANGE entire_note = { 0, -1 };
    SendMessageW(note->editor, EM_EXSETSEL, 0, (LPARAM)&entire_note);
    SendMessageW(note->editor, WM_COPY, 0, 0);
    SendMessageW(note->editor, EM_EXSETSEL, 0, (LPARAM)&selection);
    if (!ClipboardHasNoteContent()) {
        MessageBoxW(note->window, L"The note is empty or could not be copied.",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
    }
}

static WCHAR *ReadClipboardPlainText(HWND owner)
{
    if (!OpenClipboard(owner)) {
        MessageBoxW(owner, L"Noted could not open the clipboard.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return NULL;
    }

    WCHAR *result = NULL;
    HANDLE data = GetClipboardData(CF_UNICODETEXT);
    if (data) {
        SIZE_T bytes = GlobalSize(data);
        const WCHAR *source = (const WCHAR *)GlobalLock(data);
        if (source) {
            size_t capacity = bytes / sizeof(WCHAR);
            const WCHAR *end = wmemchr(source, L'\0', capacity);
            if (end) {
                size_t length = (size_t)(end - source);
                if (length <= MAX_TEXT_CHARS) {
                    result = (WCHAR *)calloc(length + 1, sizeof(WCHAR));
                    if (result) {
                        memcpy(result, source, length * sizeof(WCHAR));
                    }
                }
            }
            GlobalUnlock(data);
        }
    } else {
        data = GetClipboardData(CF_TEXT);
        if (data) {
            SIZE_T bytes = GlobalSize(data);
            const char *source = (const char *)GlobalLock(data);
            if (source) {
                const char *end = (const char *)memchr(source, '\0', bytes);
                if (end) {
                    size_t byte_length = (size_t)(end - source);
                    if (byte_length <= INT_MAX) {
                        int source_length = (int)byte_length;
                        int length = MultiByteToWideChar(
                            CP_ACP, 0, source, source_length, NULL, 0);
                        if (length >= 0 && length <= MAX_TEXT_CHARS) {
                            result = (WCHAR *)calloc((size_t)length + 1,
                                                     sizeof(WCHAR));
                            if (result && length > 0 &&
                                MultiByteToWideChar(CP_ACP, 0, source,
                                                    source_length, result,
                                                    length) != length) {
                                free(result);
                                result = NULL;
                            }
                        }
                    }
                }
                GlobalUnlock(data);
            }
        }
    }
    CloseClipboard();

    if (!result) {
        MessageBoxW(owner,
                    L"The clipboard has no readable text or the text is too large.",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
    }
    return result;
}

static void MoveEditorToEndForAppend(Note *note)
{
    LONG length = (LONG)SendMessageW(note->editor, WM_GETTEXTLENGTH, 0, 0);
    SendMessageW(note->editor, EM_SETSEL, (WPARAM)-1, (LPARAM)-1);
    if (length <= 0) return;

    WCHAR last_character[2] = { 0 };
    TEXTRANGEW range = { 0 };
    range.chrg.cpMin = length - 1;
    range.chrg.cpMax = length;
    range.lpstrText = last_character;
    SendMessageW(note->editor, EM_GETTEXTRANGE, 0, (LPARAM)&range);
    if (last_character[0] != L'\r' && last_character[0] != L'\n') {
        SendMessageW(note->editor, EM_REPLACESEL, TRUE,
                     (LPARAM)L"\r\n");
    }
}

/* Paste as plain text while writing in a note: at the cursor, over the selection, like Ctrl+V.
 * (PasteNoteInto is for the list of notes, and adds to the end.) */
static void PastePlainAtCursor(Note *note)
{
    if (!note || !note->editor) return;
    WCHAR *text = ReadClipboardPlainText(note->window);
    if (!text) return;
    if (text[0]) {
        SendMessageW(note->editor, EM_REPLACESEL, TRUE, (LPARAM)text);
        MarkNoteModified(note);
        ScheduleSave();
    }
    free(text);
}

static void PasteNoteInto(Note *note, BOOL plain_text)
{
    if (!note || !note->editor) return;
    if (!ClipboardHasNoteContent()) {
        MessageBoxW(note->window, L"Copy a note before pasting it.",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
        return;
    }

    WCHAR *text = plain_text ? ReadClipboardPlainText(note->window) : NULL;
    if (plain_text && !text) return;
    if (plain_text && !text[0]) {
        free(text);
        return;
    }

    MoveEditorToEndForAppend(note);
    if (plain_text) {
        SendMessageW(note->editor, EM_REPLACESEL, TRUE, (LPARAM)text);
        free(text);
    } else {
        SendMessageW(note->editor, WM_PASTE, 0, 0);
    }
    MarkNoteModified(note);
    ScheduleSave();
    g_active_note = note;
}

/* Right-click in the Trash: restore, delete for good, or empty it. */
static void ShowTrashMenu(Note *clicked, POINT point)
{
    Note *chosen[MAX_NOTES];
    int count = 0;
    if (g_note_list) count = CollectSelectedNotes(chosen, MAX_NOTES);
    BOOL clicked_selected = FALSE;
    for (int i = 0; i < count; ++i) {
        if (chosen[i] == clicked) clicked_selected = TRUE;
    }
    if (clicked && !clicked_selected) {
        chosen[0] = clicked; /* a right-click on a note acts on that note */
        count = 1;
    }
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    UINT flags = count > 0 ? MF_STRING : (MF_STRING | MF_GRAYED);
    AppendMenuW(menu, flags, ID_TRASH_RESTORE, L"\U0001F504  &Restore");
    AppendMenuW(menu, flags, ID_TRASH_DELETE, L"Delete for &good...");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, ID_TRASH_EMPTY, L"&Empty Trash...");
    UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, point.x,
                                  point.y, 0, g_manager, NULL);
    DestroyMenu(menu);
    if (command == ID_TRASH_RESTORE) RestoreNotes(chosen, count);
    else if (command == ID_TRASH_DELETE) DeleteForever(chosen, count, g_manager);
    else if (command == ID_TRASH_EMPTY) EmptyTrash(g_manager);
}
static void ShowNoteListContextMenu(Note *note, POINT point)
{
    HMENU menu = CreatePopupMenu();
    if (!menu) {
        MessageBoxW(g_manager, L"Noted could not create the note menu.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return;
    }

    if (g_notebook_view && g_section_kind == SECTION_TRASH) {
        DestroyMenu(menu);
        ShowTrashMenu(note, point);
        return;
    }
    Note *selected_notes[MAX_NOTES];
    int selected_count = CollectSelectedNotes(selected_notes, MAX_NOTES);
    /* Page tools when looking at a branch's pages. */
    BOOL page_tools = g_notebook_view && SectionIsGroup() && note &&
                      selected_count <= 1;
    AppendMenuW(menu, MF_STRING, ID_MANAGER_NEW,
                page_tools ? L"&Add page" : L"&New Note");
    if (page_tools) {
        AppendMenuW(menu, MF_STRING, 3980, L"Add &sub-page");
        AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
        AppendMenuW(menu, MF_STRING | (note->page_level >= 2 ? MF_GRAYED : 0), 3981,
                    L"Make sub-page\tTab");
        AppendMenuW(menu, MF_STRING | (note->page_level == 0 ? MF_GRAYED : 0), 3982,
                    L"Make main page\tShift+Tab");
        AppendMenuW(menu, MF_STRING, 3983, L"Move &up\tAlt+Up");
        AppendMenuW(menu, MF_STRING, 3984, L"Move &down\tAlt+Down");
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    HMENU bulk_colors = NULL;
    if (selected_count > 0) {
        bulk_colors = CreatePopupMenu();
        if (bulk_colors) {
            AppendColorGrid(bulk_colors, kPaperColors, IDM_SWATCH_NOTE, -1, 0);
        }
        AppendMenuW(menu, MF_STRING, IDM_BULK_SHOW, L"&Show selected");
        AppendMenuW(menu, MF_STRING, IDM_BULK_HIDE, L"&Hide selected");
        if (bulk_colors) {
            AppendMenuW(menu, MF_POPUP, (UINT_PTR)bulk_colors,
                        L"Colour selected");
        }
        AppendMenuW(menu, MF_STRING, IDM_BULK_TAGS, L"&Tags for selected...");
        AppendMenuW(menu, MF_STRING, IDM_BULK_DELETE, L"Delete s&elected...");
        AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    }
    if (note && selected_count <= 1) {
        AppendMenuW(menu, MF_STRING, ID_MANAGER_RENAME, L"&Rename...");
        AppendMenuW(menu, MF_STRING, IDM_DELETE_NOTE, L"&Delete note...");
        AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
        AppendMenuW(menu, MF_STRING, ID_MANAGER_CUT_NOTE, L"Cu&t note");
        AppendMenuW(menu, MF_STRING, ID_MANAGER_COPY_NOTE, L"&Copy note");
        AppendMenuW(menu, MF_STRING, ID_MANAGER_PASTE_NOTE, L"&Paste note");
        AppendMenuW(menu, MF_STRING, ID_MANAGER_PASTE_PLAIN,
                    L"Paste note as &plain text\tCtrl+Shift+V");
        AppendMenuW(menu, MF_STRING, ID_MANAGER_COPY_LINK, L"Copy &link to page");
        if (!ClipboardHasNoteContent()) {
            EnableMenuItem(menu, ID_MANAGER_PASTE_NOTE,
                           MF_BYCOMMAND | MF_GRAYED);
        }
        if (!IsClipboardFormatAvailable(CF_UNICODETEXT) &&
            !IsClipboardFormatAvailable(CF_TEXT)) {
            EnableMenuItem(menu, ID_MANAGER_PASTE_PLAIN,
                           MF_BYCOMMAND | MF_GRAYED);
        }
        HMENU note_menu = BuildNoteMenu(note);
        if (note_menu) {
            AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
            AppendMenuW(menu, MF_POPUP, (UINT_PTR)note_menu,
                        L"Note s&ettings");
        }
    }

    UINT command = TrackPopupMenu(
        menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
        point.x, point.y, 0, g_manager, NULL);
    DestroyMenu(menu);

    switch (command) {
    case 3980:
        AddSubPage();
        return;
    case 3981:
    case 3982:
        IndentPage(note, command == 3981 ? 1 : -1);
        return;
    case 3983:
    case 3984:
        MovePage(note, command == 3983 ? -1 : 1);
        return;
    default:
        break;
    }

    if (command && note && selected_count <= 1 &&
        command != ID_MANAGER_NEW && command != ID_MANAGER_RENAME &&
        command != ID_MANAGER_COPY_NOTE && command != ID_MANAGER_PASTE_NOTE &&
        command != ID_MANAGER_CUT_NOTE && command != ID_MANAGER_COPY_LINK &&
        command != ID_MANAGER_PASTE_PLAIN && command != IDM_DELETE_NOTE &&
        IsNoteLevelCommand(command)) {
        RunNoteMenuCommand(note, command);
        return;
    }
    if (command >= IDM_SWATCH_NOTE && command < IDM_SWATCH_NOTE + COLOR_GRID) {
        for (int i = 0; i < selected_count; ++i) SetNoteColor(selected_notes[i], kPaperColors[command - IDM_SWATCH_NOTE]);
    }
    switch (command) {
    case IDM_BULK_SHOW:
        BulkSetHidden(selected_notes, selected_count, FALSE);
        break;
    case IDM_BULK_HIDE:
        BulkSetHidden(selected_notes, selected_count, TRUE);
        break;
    case IDM_BULK_TAGS:
        BulkSetTags(selected_notes, selected_count, g_manager);
        break;
    case IDM_BULK_DELETE:
        BulkDelete(selected_notes, selected_count, g_manager);
        break;
    case IDM_COLOR_CREAM:
    case IDM_COLOR_BLUE:
    case IDM_COLOR_GREEN:
    case IDM_COLOR_PINK:
    case IDM_COLOR_DARK: {
        COLORREF color = command == IDM_COLOR_CREAM ? DEFAULT_NOTE_COLOR
                         : command == IDM_COLOR_BLUE ? RGB(214, 235, 255)
                         : command == IDM_COLOR_GREEN ? RGB(220, 245, 220)
                         : command == IDM_COLOR_PINK ? RGB(255, 225, 235)
                                                     : RGB(45, 47, 53);
        for (int i = 0; i < selected_count; ++i) {
            SetNoteColor(selected_notes[i], color);
        }
        break;
    }
    case ID_MANAGER_NEW:
        if (g_notebook_view) CreateNoteInManager();
        else CreateNote(NULL);
        break;
    case ID_MANAGER_RENAME:
        if (note) RenameNote(note, g_manager);
        break;
    case IDM_DELETE_NOTE:
        if (note) DeleteNote(note, g_manager);
        break;
    case ID_MANAGER_CUT_NOTE:
        if (note) {
            /* Cut: the note's text goes to the clipboard and the note to the Trash, so
             * it can be pasted somewhere else and is not lost if the clipboard is. */
            FlushPaneToNote();
            CopyNoteToClipboard(note);
            if (ClipboardHasNoteContent()) {
                DeleteNote(note, g_manager);
                ShowStatusMessage(L"\x2702 Cut: the note is on the clipboard and in the Trash (restore it there if you change your mind).");
            }
        }
        break;
    case ID_MANAGER_COPY_LINK:
        if (note && note->sealed && !note->title[0]) {
            ShowStatusMessage(L"Unlock this note to copy a link to it.");
        } else if (note && OpenClipboard(g_manager)) {
            /* A link to the page, as it is written inside notes: [[Title]]. */
            WCHAR link[MAX_NOTE_TITLE_CHARS + 8];
            swprintf_s(link, _countof(link), L"[[%s]]", note->title);
            size_t bytes = (wcslen(link) + 1) * sizeof(WCHAR);
            HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
            void *target = memory ? GlobalLock(memory) : NULL;
            if (target) {
                memcpy(target, link, bytes);
                GlobalUnlock(memory);
                EmptyClipboard();
                if (note->locked) NoteLockMarkLockedCopy(); /* its title is hidden while it is locked */
                if (SetClipboardData(CF_UNICODETEXT, memory)) memory = NULL; /* the clipboard owns it now */
                ShowStatusMessage(L"\U0001F517 Link copied: paste it into a note to link to this page.");
            }
            if (memory) GlobalFree(memory);
            CloseClipboard();
        }
        break;
    case ID_MANAGER_COPY_NOTE:
        if (note) {
            FlushPaneToNote();
            CopyNoteToClipboard(note);
        }
        break;
    case ID_MANAGER_PASTE_NOTE:
        if (note) PasteNoteInto(note, FALSE);
        break;
    case ID_MANAGER_PASTE_PLAIN:
        if (note) PasteNoteInto(note, TRUE);
        break;
    default:
        break;
    }
}

static LRESULT CALLBACK EditorSubclassProc(HWND editor, UINT message,
                                           WPARAM wparam, LPARAM lparam,
                                           UINT_PTR subclass_id,
                                           DWORD_PTR reference_data)
{
    (void)subclass_id;
    Note *note = (Note *)reference_data;
    if (note && message == WM_SETFOCUS) return FocusEditorInPlace(editor, wparam, lparam);
    if (note && !note->sealed) {
        LRESULT used = 0;
        BOOL changed = FALSE;
        if (message == WM_PAINT && !ShapesDragging() && ShapesLowestBottom(note->shapes) > note->room_bottom)
            note->room_bottom = ShapesLowestBottom(note->shapes);
        if (message == WM_LBUTTONDBLCLK && PictureDoubleClick(note, editor, lparam)) return 0;
        if (ShapesMessageSaying(editor, &note->shapes, message, wparam, lparam, &used, &changed)) {
            if (changed) {
                ShapesWrapApply(editor, note->shapes);
                ShapesChanged(note, editor);
            }
            if (message == WM_LBUTTONUP && !ShapesDragging()) {
                DropTextCache();
                RedrawWindow(editor, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW); /* one clean frame */
            }
            return used;
        }
        if (message == WM_COPY || message == WM_CUT || message == WM_PASTE) {
            LRESULT done = ClipboardWithLinks(note, editor, message, wparam, lparam, &note->shapes,
                                              &changed);
            if (changed) ShapesChanged(note, editor);
            return done;
        }
        ShapesClipboardHook(editor, &note->shapes, message, wparam, lparam, FALSE, &changed);
        if (changed && message == WM_TIMER) ShapesChanged(note, editor);
    }
    if (note && WikiEditorMessage(editor, message, wparam)) return 0;
    if (note && !note->sealed) {
        int format_key = EditorFormatKey(editor, message, wparam);
        if (format_key == 1) {
            MarkNoteModified(note);
            ScheduleSave();
        }
        if (format_key) return 0;
    }
    if (note && message == WM_SETCURSOR && CheckboxCursor(editor, lparam)) return TRUE;
    if (note && message == WM_SETCURSOR && WikiSetCursor(editor, lparam)) return TRUE;
    if (message == WM_PAINT && ShapesDragging() && note &&
        PaintEditorBuffered(editor, note->shapes, FALSE)) {
        return 0;
    }
    if (message == WM_PAINT) {
        if (g_text_cache) DropTextCache();
        LRESULT painted = DefSubclassProc(editor, message, wparam, lparam);
        DrawRules(editor);
        ShapesPaint(editor, note ? note->shapes : NULL);
        return painted;
    }
    if (message == WM_LBUTTONUP && note && !note->sealed) {
        WCHAR wiki_title[MAX_NOTE_TITLE_CHARS];
        if (WikiClickedLink(editor, lparam, wiki_title, _countof(wiki_title))) {
            LRESULT result = DefSubclassProc(editor, message, wparam, lparam);
            WikiOpen(note, wiki_title);
            return result;
        }
    }
    if (note &&
        (message == WM_CHAR || message == WM_PASTE || message == WM_CUT ||
         message == WM_CLEAR || message == EM_REPLACESEL ||
         message == EM_UNDO || message == EM_REDO ||
         message == WM_IME_CHAR || message == WM_IME_COMPOSITION ||
         (message == WM_KEYDOWN && wparam == VK_DELETE))) {
        ClearLinkHover(note);
    }
    if (note && InsertKeyClipboard(editor, message, wparam)) return 0;
    if (note && message == WM_CHAR && (wparam >= 32 || wparam == L'' || wparam == L'	')) {
        PlainAfterLink(note, editor);
    }
    if (note && message == WM_CHAR && (wparam == L' ' || wparam == L'\r' || wparam == L'\t')) {
        LRESULT typed = DefSubclassProc(editor, message, wparam, lparam);
        LinkTypedAddress(note, editor);
        return typed;
    }
    if (message == WM_MOUSEMOVE && note) {
        if (!note->tracking_mouse_leave) {
            TRACKMOUSEEVENT tracking = { 0 };
            tracking.cbSize = sizeof(tracking);
            tracking.dwFlags = TME_LEAVE;
            tracking.hwndTrack = editor;
            if (!TrackMouseEvent(&tracking)) {
                ClearLinkHover(note);
                MessageBoxW(note->window,
                            L"Noted could not track the link hover state.",
                            APP_TITLE, MB_OK | MB_ICONERROR);
                return DefSubclassProc(editor, message, wparam, lparam);
            }
            note->tracking_mouse_leave = TRUE;
        }
        POINT point = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        LRESULT position = SendMessageW(editor, EM_CHARFROMPOS, 0,
                                        (LPARAM)&point);
        NoteLink *link = position >= 0 &&
                         GetKeyState(VK_LBUTTON) >= 0
                             ? FindNoteLinkAtPosition(note, (LONG)position)
                             : NULL;
        SetLinkHover(note, link);
        LRESULT result = DefSubclassProc(editor, message, wparam, lparam);
        if (note->hovered_link) {
            SetCursor(LoadCursorW(NULL, IDC_HAND));
        }
        return result;
    }
    if (message == WM_MOUSELEAVE && note) {
        note->tracking_mouse_leave = FALSE;
        ClearLinkHover(note);
    }
    if (message == WM_MOUSEWHEEL && note) {
        /* No native scrollbar, so scroll by lines ourselves. */
        EnsureRoomForShapes(note, editor);
        ScrollEditorByWheel(editor, wparam);
        SyncPencilScrollbar(note, FALSE);
        return 0;
    }
    if (note && !note->sealed &&
        (message == WM_LBUTTONDOWN || message == WM_MOUSEMOVE || message == WM_LBUTTONUP || message == WM_SETCURSOR || message == WM_CAPTURECHANGED)) {
        BOOL moved = FALSE;
        if (MergedBorderDrag(editor, message, lparam, &moved)) {
            if (moved) MarkNoteModified(note);
            return 0;
        }
    }
    if (message == WM_LBUTTONDOWN && note) {
        /* A click on a checklist box toggles it instead of placing the caret. */
        POINT click = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        LRESULT hit = SendMessageW(editor, EM_CHARFROMPOS, 0, (LPARAM)&click);
        if (hit >= 0) {
            WCHAR glyph = CharAt(editor, (LONG)hit);
            if (glyph == CHECK_OFF || glyph == CHECK_ON) {
                POINT left = { 0, 0 }, right = { 0, 0 };
                SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&left, hit);
                SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&right, hit + 1);
                if (click.x >= left.x - 3 && click.x <= right.x + 4 &&
                    right.y == left.y) {
                    ToggleChecklistItem(note, (LONG)hit);
                    return 0;
                }
            }
        }
    }
    if (message == WM_LBUTTONDOWN && note) {
        note->caption_click_pending = FALSE;
        POINT point = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        LRESULT position = SendMessageW(editor, EM_CHARFROMPOS, 0,
                                        (LPARAM)&point);
        note->pending_link_click =
            position >= 0 &&
            (FindNoteLinkAtPosition(note, (LONG)position) != NULL ||
             IsEditorLinkAtPosition(editor, (LONG)position));
        note->pending_link_position = (LONG)position;
        if (!note->pending_link_click) SetNoteMenuVisible(note, FALSE);
    }
    if (message == WM_LBUTTONUP && note && note->pending_link_click) {
        POINT point = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        LRESULT position = SendMessageW(editor, EM_CHARFROMPOS, 0,
                                        (LPARAM)&point);
        BOOL open_custom_link =
            position == note->pending_link_position &&
            FindNoteLinkAtPosition(note, (LONG)position) != NULL;
        LONG link_position = (LONG)position;
        note->pending_link_click = FALSE;
        LRESULT result = DefSubclassProc(editor, message, wparam, lparam);
        SetNoteMenuVisible(note, FALSE);
        if (open_custom_link) {
            CHARRANGE range = { link_position, link_position + 1 };
            OpenLinkAtRange(note, range);
        }
        return result;
    }
    if (message == WM_SETCURSOR && note && LOWORD(lparam) == HTCLIENT) {
        if (note->hovered_link) {
            SetCursor(LoadCursorW(NULL, IDC_HAND));
            return TRUE;
        }
    }
    if (message == WM_CONTEXTMENU && note) {
        SetFocus(editor);
        g_active_note = note;
        POINT point = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        BOOL from_keyboard = point.x == -1 && point.y == -1;
        if (from_keyboard) {
            GetCaretPos(&point);
            ClientToScreen(editor, &point);
        }
        if (!from_keyboard && !note->sealed && ShowPictureContextMenu(note, editor, point)) return 0;
        if (!from_keyboard && !note->sealed) PlaceCaretInClickedTable(editor, point);

        HMENU menu = CreateEditorContextMenu(note);
        if (menu) {
            UINT command = TrackPopupMenu(
                menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                point.x, point.y, 0, note->window, NULL);
            DestroyMenu(menu);
            if (command) HandleEditorCommand(note, command);
        }
        return 0;
    }

    if (message == WM_NCDESTROY) {
        RemoveWindowSubclass(editor, EditorSubclassProc, 1);
    }
    LRESULT result = DefSubclassProc(editor, message, wparam, lparam);
    return result;
}

/* ---- Settings, backups, start with Windows, hotkeys ------------------- */
static BOOL g_hotkeys_enabled = TRUE;
static int g_theme_setting = 0; /* 0 follow Windows, 1 light, 2 dark */
static BOOL g_dark;
static BOOL g_alarm_dialog_open;

static BOOL GetNotedFolder(WCHAR *path, size_t capacity)
{
    return NotedDataRoot(path, capacity);
}

static BOOL GetSettingsPath(WCHAR *path, size_t capacity)
{
    if (!GetNotedFolder(path, capacity)) return FALSE;
    wcscat_s(path, capacity, L"\\settings.ini");
    return TRUE;
}

static BOOL SystemPrefersDark(void)
{
    DWORD light = 1;
    DWORD size = sizeof(light);
    if (RegGetValueW(HKEY_CURRENT_USER,
                     L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\"
                     L"Personalize",
                     L"AppsUseLightTheme", RRF_RT_REG_DWORD, NULL, &light,
                     &size) != ERROR_SUCCESS) {
        return FALSE;
    }
    return light == 0;
}

static void UpdateDarkMode(void)
{
    g_dark = g_theme_setting == 2 ||
             (g_theme_setting == 0 && SystemPrefersDark());
}

/* ---- Sounds and the Settings window ----------------------------------------- */
static BOOL g_sounds_on = TRUE;
/* per sound: 0 = off, 1 = main version, 2 = alternative version */
static int g_sound_mode[SND_COUNT] = { 1, 1, 1, 1, 1, 1 };

static const struct {
    const WCHAR *key;
    const WCHAR *file;
    const WCHAR *label;
    const WCHAR *when;
} kSoundInfo[SND_COUNT] = {
    { L"NewNote", L"new_note.wav", L"New note", L"A new page is created" },
    { L"Trash", L"trash.wav", L"Move to the Trash", L"A note is deleted into the Trash" },
    { L"Restore", L"restore.wav", L"Restore", L"A note comes back from the Trash" },
    { L"EmptyTrash", L"empty_trash.wav", L"Delete for good", L"Notes are deleted for good" },
    { L"Reminder", L"reminder.wav", L"Reminder", L"A reminder goes off" },
    { L"Lock", L"lock.wav", L"Lock", L"Notes are locked" },
};

static void LoadSoundSettings(const WCHAR *path)
{
    g_pin_mode = (int)GetPrivateProfileIntW(L"Pins", L"Mode", 1, path);
    if (g_pin_mode < 0 || g_pin_mode > 3) g_pin_mode = 1;
    g_sounds_on = GetPrivateProfileIntW(L"Sounds", L"Enabled", 1, path) != 0;
    g_code_language = (int)GetPrivateProfileIntW(L"Noted", L"CodeLanguage", 0, path);
    if (g_code_language < 0 || g_code_language >= CodeLanguageCount()) g_code_language = 0;
    for (int i = 0; i < SND_COUNT; ++i) {
        int mode = (int)GetPrivateProfileIntW(L"Sounds", kSoundInfo[i].key, 1, path);
        g_sound_mode[i] = mode < 0 || mode > 2 ? 1 : mode;
    }
}

static void SaveSoundSettings(const WCHAR *path)
{
    WritePrivateProfileStringW(L"Sounds", L"Enabled", g_sounds_on ? L"1" : L"0", path);
    {
        WCHAR language[8];
        swprintf_s(language, _countof(language), L"%d", g_code_language);
        WritePrivateProfileStringW(L"Noted", L"CodeLanguage", language, path);
    }
    {
        WCHAR mode[4];
        swprintf_s(mode, _countof(mode), L"%d", g_pin_mode);
        WritePrivateProfileStringW(L"Pins", L"Mode", mode, path);
    }
    for (int i = 0; i < SND_COUNT; ++i) {
        WCHAR value[4];
        swprintf_s(value, _countof(value), L"%d", g_sound_mode[i]);
        WritePrivateProfileStringW(L"Sounds", kSoundInfo[i].key, value, path);
    }
}

/* Play one version of a sound, whatever the settings say (the Play buttons). */
static BOOL PlaySoundFile(int id, BOOL alternative)
{
    if (id < 0 || id >= SND_COUNT) return FALSE;
    /* The sounds are inside the program; the sounds folder is only a fallback. */
    {
        HRSRC found = FindResourceW(NULL, MAKEINTRESOURCEW((alternative ? IDR_SOUND_ALT : IDR_SOUND_MAIN) + id),
                                    RT_RCDATA);
        HGLOBAL loaded = found ? LoadResource(NULL, found) : NULL;
        const void *data = loaded ? LockResource(loaded) : NULL;
        if (data) return PlaySoundW((LPCWSTR)data, NULL, SND_MEMORY | SND_ASYNC | SND_NODEFAULT) != 0;
    }
    WCHAR path[MAX_PATH];
    if (!GetModuleFileNameW(NULL, path, MAX_PATH)) return FALSE;
    WCHAR *slash = wcsrchr(path, L'\\');
    if (!slash) return FALSE;
    *slash = L'\0';
    WCHAR full[MAX_PATH + 64];
    swprintf_s(full, _countof(full), L"%s\\sounds\\%s%s", path,
               alternative ? L"alternatives\\" : L"", kSoundInfo[id].file);
    if (GetFileAttributesW(full) == INVALID_FILE_ATTRIBUTES) return FALSE;
    return PlaySoundW(full, NULL, SND_FILENAME | SND_ASYNC | SND_NODEFAULT) != 0;
}

static BOOL SoundWanted(int id)
{
    return g_sounds_on && id >= 0 && id < SND_COUNT && g_sound_mode[id] != 0;
}

static BOOL PlaySoundEvent(int id)
{
    if (!SoundWanted(id) || g_loading || g_shutting_down) return FALSE;
    return PlaySoundFile(id, g_sound_mode[id] == 2);
}

/* Dark mode for the Settings window (defined with the other dark-mode code). */
static BOOL DarkDialogErase(HWND window, HDC dc);
static void SaveSettings(void);
static void ApplyThemeEverywhere(void);
static LRESULT DarkDialogColor(UINT message, HDC dc);
static void DarkDialogControls(HWND window);

#define SETTINGS_CLASS L"NotedSettingsWindow"
#define ID_SET_CATEGORY 4101
#define ID_SET_MASTER 4102
#define ID_SET_CLOSE 4103
#define ID_SET_LANGUAGE 4106
#define ID_SET_THEME 4107
#define ID_SET_MODE 4110 /* + sound */
#define ID_SET_PLAY 4130 /* + sound */

typedef struct {
    HWND window;
    HWND mode[SND_COUNT];
    HWND play[SND_COUNT];
    HWND master;
    HWND audio_page[64];
    int audio_count;
    HWND pin_page[16];
    int pin_count;
    HWND pin_radio[4];
    HWND desk_page[8];
    int desk_count;
    HWND desk_check;
    HWND alarm_check;
    HWND look_page[8];
    int look_count;
    HWND update_page[UPDATE_PAGE_CONTROLS];
    int update_count;
    HWND ai_page[AI_PAGE_CONTROLS];
    int ai_count;
    HWND language;
    HWND theme;
    BOOL reopen;  /* the theme changed: the window is made again in the new colours */
    BOOL restart; /* the language changed: Noted closes and opens again */
    BOOL done;
} SettingsDialog;
#define ID_SET_PINMODE 4150 /* + mode */
#define ID_SET_PINLABEL 4160 /* + mode: the text beside a radio */
#define ID_SET_TASKBAR 4104
#define ID_SET_ALARM 4105

static void SettingsEnableRows(SettingsDialog *dialog)
{
    for (int i = 0; i < SND_COUNT; ++i) {
        EnableWindow(dialog->mode[i], g_sounds_on);
        EnableWindow(dialog->play[i], g_sound_mode[i] != 0);
    }
}

static LRESULT CALLBACK SettingsProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    SettingsDialog *dialog = (SettingsDialog *)GetWindowLongPtrW(window, GWLP_USERDATA);
    switch (message) {
    case WM_CREATE: {
        dialog = (SettingsDialog *)((CREATESTRUCTW *)lparam)->lpCreateParams;
        dialog->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)dialog);
        HWND categories = CreateWindowExW(
            WS_EX_CLIENTEDGE, L"LISTBOX", L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
            12, 12, 166, 440, window, (HMENU)(INT_PTR)ID_SET_CATEGORY, g_instance, NULL);
        SendMessageW(categories, LB_ADDSTRING, 0, (LPARAM)Tr(L"\U0001F3A8  Appearance"));
        SendMessageW(categories, LB_ADDSTRING, 0, (LPARAM)Tr(L"\U0001F50A  Audio"));
        SendMessageW(categories, LB_ADDSTRING, 0, (LPARAM)Tr(L"\U0001F4CC  Pinned notes"));
        SendMessageW(categories, LB_ADDSTRING, 0, (LPARAM)Tr(L"\U0001F5D2  Desktop notes"));
        SendMessageW(categories, LB_ADDSTRING, 0, (LPARAM)Tr(L"\U0001F504  Updates"));
        SendMessageW(categories, LB_ADDSTRING, 0, (LPARAM)Tr(L"\U0001F4AC  Ask your notes"));
        SendMessageW(categories, LB_SETCURSEL, 0, 0);
        HWND title = CreateWindowExW(0, L"STATIC", L"Audio",
                                     WS_CHILD | WS_VISIBLE, 182, 14, 400, 28, window,
                                     NULL, g_instance, NULL);
        HWND hint = CreateWindowExW(
            0, L"STATIC",
            L"Short sounds for a few moments. Each has a main and an alternative version.",
            WS_CHILD | WS_VISIBLE, 182, 41, 530, 31, window, NULL, g_instance, NULL);
        dialog->master = CreateWindowExW(
            0, L"BUTTON", L"Play sounds", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
            182, 72, 200, 24, window, (HMENU)(INT_PTR)ID_SET_MASTER, g_instance, NULL);
        SendMessageW(dialog->master, BM_SETCHECK, g_sounds_on ? BST_CHECKED : BST_UNCHECKED, 0);
        HWND fonts[8 + 3 * SND_COUNT];
        int font_count = 0;
        fonts[font_count++] = categories;
        fonts[font_count++] = hint;
        fonts[font_count++] = dialog->master;
        if (g_font_title) SendMessageW(title, WM_SETFONT, (WPARAM)g_font_title, TRUE);
        else fonts[font_count++] = title;
        for (int i = 0; i < SND_COUNT; ++i) {
            int y = 112 + i * 52;
            HWND name = CreateWindowExW(0, L"STATIC", kSoundInfo[i].label,
                                        WS_CHILD | WS_VISIBLE, 182, y, 210, 20, window, NULL,
                                        g_instance, NULL);
            HWND when = CreateWindowExW(0, L"STATIC", kSoundInfo[i].when,
                                        WS_CHILD | WS_VISIBLE | SS_LEFTNOWORDWRAP, 182, y + 20,
                                        300, 20, window, NULL, g_instance, NULL);
            dialog->mode[i] = CreateWindowExW(
                0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST,
                500, y + 4, 130, 120, window, (HMENU)(INT_PTR)(ID_SET_MODE + i), g_instance,
                NULL);
            SendMessageW(dialog->mode[i], CB_ADDSTRING, 0, (LPARAM)Tr(L"Off"));
            SendMessageW(dialog->mode[i], CB_ADDSTRING, 0, (LPARAM)Tr(L"Main"));
            SendMessageW(dialog->mode[i], CB_ADDSTRING, 0, (LPARAM)Tr(L"Alternative"));
            SendMessageW(dialog->mode[i], CB_SETCURSEL, (WPARAM)g_sound_mode[i], 0);
            dialog->play[i] = CreateWindowExW(
                0, L"BUTTON", L"\x25B6 Play", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                642, y + 3, 70, 28, window, (HMENU)(INT_PTR)(ID_SET_PLAY + i), g_instance, NULL);
            fonts[font_count++] = name;
            fonts[font_count++] = when;
            fonts[font_count++] = dialog->mode[i];
            if (font_count >= (int)_countof(fonts) - 1) break;
        }
        /* Everything made so far belongs to the Audio page. */
        for (HWND child = GetWindow(window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
            if (child != categories && dialog->audio_count < 64) {
                dialog->audio_page[dialog->audio_count++] = child;
            }
        }
        HWND close = CreateWindowExW(
            0, L"BUTTON", L"Close", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
            632, 430, 80, 30, window, (HMENU)(INT_PTR)ID_SET_CLOSE, g_instance, NULL);
        {
            /* The Pinned notes page (shown when its category is picked). */
            HWND pin_title = CreateWindowExW(0, L"STATIC", L"Pinned notes", WS_CHILD, 182, 14,
                                             400, 26, window, NULL, g_instance, NULL);
            HWND pin_text = CreateWindowExW(
                0, L"STATIC",
                L"Pin a note from the Pin button (or the right-click menu) and it is held in "
                L"place in the list you pinned it from: its group, its branch, or the other "
                L"lists. A pinned note cannot be dragged until you unpin it. Each list keeps "
                L"its own pins. Where do pinned notes sit?",
                WS_CHILD, 182, 42, 530, 76, window, NULL, g_instance, NULL);
            static const WCHAR *kModes[4] = {
                L"The newest pins on top and the oldest at the bottom",
                L"Always on top (in the order they were pinned)",
                L"Always at the bottom",
                L"Custom: each stays at the row where you pinned it"
            };
            if (g_font_title) SendMessageW(pin_title, WM_SETFONT, (WPARAM)g_font_title, TRUE);
            dialog->pin_page[dialog->pin_count++] = pin_title;
            dialog->pin_page[dialog->pin_count++] = pin_text;
            for (int i = 0; i < 4; ++i) {
                /* The radio has no text of its own (the dark theme would draw it in
                 * dark ink); its label is a separate text that also selects it. */
                dialog->pin_radio[i] = CreateWindowExW(
                    0, L"BUTTON", L"",
                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTORADIOBUTTON | (i == 0 ? WS_GROUP : 0), 182,
                    128 + i * 34, 22, 26, window, (HMENU)(INT_PTR)(ID_SET_PINMODE + i),
                    g_instance, NULL);
                HWND label = CreateWindowExW(
                    0, L"STATIC", kModes[i], WS_CHILD | WS_VISIBLE | SS_NOTIFY | SS_CENTERIMAGE,
                    208, 128 + i * 34, 500, 26, window, (HMENU)(INT_PTR)(ID_SET_PINLABEL + i),
                    g_instance, NULL);
                if (g_font_ui) SendMessageW(label, WM_SETFONT, (WPARAM)g_font_ui, TRUE);
                dialog->pin_page[dialog->pin_count++] = label;
                SendMessageW(dialog->pin_radio[i], BM_SETCHECK,
                             i == g_pin_mode ? BST_CHECKED : BST_UNCHECKED, 0);
                dialog->pin_page[dialog->pin_count++] = dialog->pin_radio[i];
            }
            if (g_font_ui) {
                SendMessageW(pin_text, WM_SETFONT, (WPARAM)g_font_ui, TRUE);
                for (int i = 0; i < 4; ++i) {
                    SendMessageW(dialog->pin_radio[i], WM_SETFONT, (WPARAM)g_font_ui, TRUE);
                }
            }
        }
        if (g_font_ui) {
            for (int i = 0; i < font_count; ++i) SendMessageW(fonts[i], WM_SETFONT, (WPARAM)g_font_ui, TRUE);
            for (int i = 0; i < SND_COUNT; ++i) SendMessageW(dialog->play[i], WM_SETFONT, (WPARAM)g_font_ui, TRUE);
            SendMessageW(close, WM_SETFONT, (WPARAM)g_font_ui, TRUE);
        }
        {
            /* The Desktop notes page. */
            HWND desk_title = CreateWindowExW(0, L"STATIC", L"Desktop notes", WS_CHILD, 182, 14, 400, 28,
                                              window, NULL, g_instance, NULL);
            HWND desk_text = CreateWindowExW(
                0, L"STATIC",
                L"Notes you have popped out onto the desktop are small windows with no taskbar "
                L"button of their own, so they never crowd the taskbar. Turn this on to give each "
                L"note a taskbar button (Windows groups them under the Noted icon).",
                WS_CHILD, 182, 42, 530, 76, window, NULL, g_instance, NULL);
            dialog->desk_check = CreateWindowExW(
                0, L"BUTTON", L"Show every note on the desktop in the taskbar",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 182, 128, 520, 26, window,
                (HMENU)(INT_PTR)ID_SET_TASKBAR, g_instance, NULL);
            SendMessageW(dialog->desk_check, BM_SETCHECK, g_notes_in_taskbar ? BST_CHECKED : BST_UNCHECKED, 0);
            if (g_font_title) SendMessageW(desk_title, WM_SETFONT, (WPARAM)g_font_title, TRUE);
            if (g_font_ui) {
                SendMessageW(desk_text, WM_SETFONT, (WPARAM)g_font_ui, TRUE);
                SendMessageW(dialog->desk_check, WM_SETFONT, (WPARAM)g_font_ui, TRUE);
            }
            dialog->alarm_check = CreateWindowExW(
                0, L"BUTTON", L"When a reminder goes off, bring the note to the front and shake it",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 182, 170, 520, 26, window,
                (HMENU)(INT_PTR)ID_SET_ALARM, g_instance, NULL);
            SendMessageW(dialog->alarm_check, BM_SETCHECK, g_alarm_shake ? BST_CHECKED : BST_UNCHECKED, 0);
            if (g_font_ui) SendMessageW(dialog->alarm_check, WM_SETFONT, (WPARAM)g_font_ui, TRUE);
            dialog->desk_page[dialog->desk_count++] = dialog->alarm_check;
            dialog->desk_page[dialog->desk_count++] = desk_title;
            dialog->desk_page[dialog->desk_count++] = desk_text;
            dialog->desk_page[dialog->desk_count++] = dialog->desk_check;
        }
        {
            /* The Appearance page, the first one. */
            HWND look_title = CreateWindowExW(0, L"STATIC", L"Appearance", WS_CHILD | WS_VISIBLE, 182, 14, 400, 28,
                                              window, NULL, g_instance, NULL);
            HWND language_label = CreateWindowExW(0, L"STATIC", L"Language", WS_CHILD | WS_VISIBLE, 182, 76, 210, 20,
                                                  window, NULL, g_instance, NULL);
            HWND language_text = CreateWindowExW(0, L"STATIC", L"The language of Noted's menus and buttons.",
                                                 WS_CHILD | WS_VISIBLE, 182, 98, 530, 20, window, NULL, g_instance, NULL);
            dialog->language = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST,
                                               182, 124, 240, 300, window, (HMENU)(INT_PTR)ID_SET_LANGUAGE, g_instance, NULL);
            for (int i = 0; i < LANG_COUNT; ++i) {
                SendMessageW(dialog->language, CB_ADDSTRING, 0, (LPARAM)I18nLanguageName(i));
            }
            SendMessageW(dialog->language, CB_SETCURSEL, (WPARAM)I18nLanguage(), 0);
            HWND theme_label = CreateWindowExW(0, L"STATIC", L"Dark mode", WS_CHILD | WS_VISIBLE, 182, 190, 210, 20,
                                               window, NULL, g_instance, NULL);
            HWND theme_text = CreateWindowExW(0, L"STATIC", L"Light, dark, or the same as Windows.",
                                              WS_CHILD | WS_VISIBLE, 182, 212, 530, 20, window, NULL, g_instance, NULL);
            dialog->theme = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST,
                                            182, 238, 240, 200, window, (HMENU)(INT_PTR)ID_SET_THEME, g_instance, NULL);
            SendMessageW(dialog->theme, CB_ADDSTRING, 0, (LPARAM)Tr(L"Same as Windows"));
            SendMessageW(dialog->theme, CB_ADDSTRING, 0, (LPARAM)Tr(L"Light mode"));
            SendMessageW(dialog->theme, CB_ADDSTRING, 0, (LPARAM)Tr(L"Dark mode"));
            SendMessageW(dialog->theme, CB_SETCURSEL, (WPARAM)g_theme_setting, 0);
            HWND all[] = { look_title, language_label, language_text, dialog->language,
                           theme_label, theme_text, dialog->theme };
            for (int i = 0; i < (int)_countof(all); ++i) {
                HFONT font = i == 0 ? g_font_title : g_font_ui;
                if (font) SendMessageW(all[i], WM_SETFONT, (WPARAM)font, TRUE);
                dialog->look_page[dialog->look_count++] = all[i];
            }
        }
        dialog->update_count = UpdateUiCreatePage(window, g_instance, g_font_title, g_font_ui, dialog->update_page);
        dialog->ai_count = AiUiCreatePage(window, dialog->ai_page);
        SettingsEnableRows(dialog);
        DarkDialogControls(window);
        for (int i = 0; i < dialog->audio_count; ++i) ShowWindow(dialog->audio_page[i], SW_HIDE);
        /* The Pinned notes page starts hidden (made visible first so it is themed too). */
        for (int i = 0; i < dialog->pin_count; ++i) ShowWindow(dialog->pin_page[i], SW_HIDE);
        for (int i = 0; i < dialog->desk_count; ++i) ShowWindow(dialog->desk_page[i], SW_HIDE);
        return 0;
    }
    case WM_ERASEBKGND:
        if (DarkDialogErase(window, (HDC)wparam)) return 1;
        break;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORLISTBOX: {
        LRESULT brush = DarkDialogColor(message, (HDC)wparam);
        if (brush) return brush;
        break;
    }
    case WM_COMMAND: {
        int id = LOWORD(wparam);
        if (id == ID_SET_MASTER && HIWORD(wparam) == BN_CLICKED) {
            g_sounds_on = SendMessageW(dialog->master, BM_GETCHECK, 0, 0) == BST_CHECKED;
            WCHAR path[MAX_PATH];
            if (GetSettingsPath(path, MAX_PATH)) SaveSoundSettings(path);
            SettingsEnableRows(dialog);
        } else if (id >= ID_SET_MODE && id < ID_SET_MODE + SND_COUNT &&
                   HIWORD(wparam) == CBN_SELCHANGE) {
            int sound = id - ID_SET_MODE;
            int mode = (int)SendMessageW(dialog->mode[sound], CB_GETCURSEL, 0, 0);
            if (mode >= 0 && mode <= 2) g_sound_mode[sound] = mode;
            WCHAR path[MAX_PATH];
            if (GetSettingsPath(path, MAX_PATH)) SaveSoundSettings(path);
            SettingsEnableRows(dialog);
            if (g_sound_mode[sound] != 0) PlaySoundFile(sound, g_sound_mode[sound] == 2);
        } else if (id >= ID_SET_PLAY && id < ID_SET_PLAY + SND_COUNT) {
            int sound = id - ID_SET_PLAY;
            if (g_sound_mode[sound] != 0) PlaySoundFile(sound, g_sound_mode[sound] == 2);
        } else if (id == ID_SET_CATEGORY && HIWORD(wparam) == LBN_SELCHANGE) {
            int page = (int)SendMessageW((HWND)lparam, LB_GETCURSEL, 0, 0);
            for (int i = 0; i < dialog->look_count; ++i) {
                ShowWindow(dialog->look_page[i], page == 0 ? SW_SHOW : SW_HIDE);
            }
            for (int i = 0; i < dialog->update_count; ++i) {
                ShowWindow(dialog->update_page[i], page == 4 ? SW_SHOW : SW_HIDE);
            }
            for (int i = 0; i < dialog->audio_count; ++i) {
                ShowWindow(dialog->audio_page[i], page == 1 ? SW_SHOW : SW_HIDE);
            }
            for (int i = 0; i < dialog->pin_count; ++i) {
                ShowWindow(dialog->pin_page[i], page == 2 ? SW_SHOW : SW_HIDE);
            }
            for (int i = 0; i < dialog->desk_count; ++i) {
                ShowWindow(dialog->desk_page[i], page == 3 ? SW_SHOW : SW_HIDE);
            }
            for (int i = 0; i < dialog->ai_count; ++i) {
                ShowWindow(dialog->ai_page[i], page == 5 ? SW_SHOW : SW_HIDE);
            }
            if (page == 5) AiUiPageShown();
        } else if (id == ID_SET_LANGUAGE && HIWORD(wparam) == CBN_SELCHANGE) {
            if (SaveAppLanguage(window, (int)SendMessageW(dialog->language, CB_GETCURSEL, 0, 0))) {
                dialog->restart = TRUE;
                DestroyWindow(window);
            } else {
                SendMessageW(dialog->language, CB_SETCURSEL, (WPARAM)I18nLanguage(), 0);
            }
        } else if (id == ID_SET_THEME && HIWORD(wparam) == CBN_SELCHANGE) {
            int chosen = (int)SendMessageW(dialog->theme, CB_GETCURSEL, 0, 0);
            if (chosen >= 0 && chosen <= 2 && chosen != g_theme_setting) {
                g_theme_setting = chosen;
                SaveSettings();
                UpdateDarkMode();
                ApplyThemeEverywhere();
                dialog->reopen = TRUE;
                DestroyWindow(window);
            }
        } else if (id >= ID_SET_PINLABEL && id < ID_SET_PINLABEL + 4 && HIWORD(wparam) == STN_CLICKED) {
            SendMessageW(dialog->pin_radio[id - ID_SET_PINLABEL], BM_CLICK, 0, 0);
        } else if (id >= ID_SET_PINMODE && id < ID_SET_PINMODE + 4 && HIWORD(wparam) == BN_CLICKED) {
            g_pin_mode = id - ID_SET_PINMODE;
            WCHAR path[MAX_PATH];
            if (GetSettingsPath(path, MAX_PATH)) {
                WCHAR value[4];
                swprintf_s(value, _countof(value), L"%d", g_pin_mode);
                WritePrivateProfileStringW(L"Pins", L"Mode", value, path);
            }
            RefreshNoteList(); /* the lists show it straight away */
        } else if (id == ID_SET_TASKBAR && HIWORD(wparam) == BN_CLICKED) {
            g_notes_in_taskbar = SendMessageW(dialog->desk_check, BM_GETCHECK, 0, 0) == BST_CHECKED;
            WCHAR path[MAX_PATH];
            if (GetSettingsPath(path, MAX_PATH)) {
                WritePrivateProfileStringW(L"Noted", L"NotesInTaskbar", g_notes_in_taskbar ? L"1" : L"0", path);
            }
            ApplyNotesTaskbarSetting();
        } else if (id == ID_SET_ALARM && HIWORD(wparam) == BN_CLICKED) {
            g_alarm_shake = SendMessageW(dialog->alarm_check, BM_GETCHECK, 0, 0) == BST_CHECKED;
            WCHAR path[MAX_PATH];
            if (GetSettingsPath(path, MAX_PATH)) {
                WritePrivateProfileStringW(L"Noted", L"AlarmShake", g_alarm_shake ? L"1" : L"0", path);
            }
        } else if (id == ID_UPDATE_MODE || id == ID_UPDATE_NOW) {
            UpdateUiSettingsCommand(id, HIWORD(wparam));
        } else if ((id == ID_AI_USE || id == ID_AI_GET || id == ID_AI_REMOVE) && HIWORD(wparam) == BN_CLICKED) {
            AiUiSettingsCommand(id);
        } else if (id == ID_SET_CLOSE) {
            DestroyWindow(window);
        }
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        if (dialog) dialog->done = TRUE;
        AiUiSettingsClosed();
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

static int g_settings_page; /* the page Settings opens on */

static void ShowSettingsDialog(HWND owner)
{
    static BOOL registered;
    if (!registered) {
        WNDCLASSEXW window_class = { 0 };
        window_class.cbSize = sizeof(window_class);
        window_class.lpfnWndProc = SettingsProc;
        window_class.hInstance = g_instance;
        window_class.hCursor = LoadCursorW(NULL, IDC_ARROW);
        window_class.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        window_class.lpszClassName = SETTINGS_CLASS;
        if (!RegisterClassExW(&window_class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            return;
        }
        registered = TRUE;
    }
    SettingsDialog dialog = { 0 };
    RECT frame = { 0, 0, 730, 480 };
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    AdjustWindowRectEx(&frame, style, FALSE, WS_EX_DLGMODALFRAME);
    int width = frame.right - frame.left, height = frame.bottom - frame.top;
    RECT bounds;
    GetWindowRect(owner ? owner : GetDesktopWindow(), &bounds);
    int x = bounds.left + ((bounds.right - bounds.left) - width) / 2;
    int y = bounds.top + ((bounds.bottom - bounds.top) - height) / 2;
    HWND window = CreateWindowExW(WS_EX_DLGMODALFRAME, SETTINGS_CLASS, L"Noted settings", style,
                                  x, y, width, height, owner, NULL, g_instance, &dialog);
    if (!window) return;
    if (owner) EnableWindow(owner, FALSE);
    if (g_settings_page) {
        HWND categories = GetDlgItem(window, ID_SET_CATEGORY);
        SendMessageW(categories, LB_SETCURSEL, (WPARAM)g_settings_page, 0);
        SendMessageW(window, WM_COMMAND, MAKEWPARAM(ID_SET_CATEGORY, LBN_SELCHANGE), (LPARAM)categories);
        g_settings_page = 0;
    }
    MSG message = { 0 };
    while (!dialog.done && GetMessageW(&message, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(window, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    if (owner) {
        EnableWindow(owner, TRUE);
        SetForegroundWindow(owner);
    }
    if (dialog.restart) PostMessageW(owner, WM_COMMAND, IDM_EXIT, 0);
    else if (dialog.reopen) ShowSettingsDialog(owner);
}

static void LoadSettings(void)
{
    WCHAR path[MAX_PATH];
    if (GetSettingsPath(path, MAX_PATH)) {
        g_hotkeys_enabled =
            GetPrivateProfileIntW(L"Noted", L"Hotkeys", 1, path) != 0;
        g_notebook_view =
            GetPrivateProfileIntW(L"Noted", L"Notebook", 1, path) != 0;
        g_theme_setting = (int)GetPrivateProfileIntW(L"Noted", L"Theme", 0, path);
        if (g_theme_setting < 0 || g_theme_setting > 2) g_theme_setting = 0;
        g_live_spell = GetPrivateProfileIntW(L"Noted", L"LiveSpelling", 1, path) != 0;
        GetPrivateProfileStringW(L"Noted", L"SpellLanguage", L"", g_spell_language,
                                 (DWORD)_countof(g_spell_language), path);
        LoadSoundSettings(path);
        LoadRecentColors(path);
        g_notes_in_taskbar = GetPrivateProfileIntW(L"Noted", L"NotesInTaskbar", 0, path) != 0;
        g_alarm_shake = GetPrivateProfileIntW(L"Noted", L"AlarmShake", 1, path) != 0;
        g_show_sections = GetPrivateProfileIntW(L"Noted", L"ShowSections", 1, path) != 0;
        g_show_pages = GetPrivateProfileIntW(L"Noted", L"ShowPages", 1, path) != 0;
    }
    UpdateDarkMode();
}

static void SettingsPath(WCHAR *path)
{
    if (!GetSettingsPath(path, MAX_PATH)) path[0] = L'\0';
}

/* The spelling language, settled on first use (the user's own if Windows
 * can check it, otherwise English). */
static const WCHAR *SpellLanguage(void)
{
    static BOOL settled;
    if (!settled) {
        WCHAR chosen[SPELL_LANGUAGE_CHARS];
        SpellDefaultLanguage(g_spell_language, chosen, _countof(chosen));
        wcscpy_s(g_spell_language, _countof(g_spell_language), chosen);
        settled = TRUE;
    }
    return g_spell_language;
}

static void SaveSettings(void)
{
    WCHAR path[MAX_PATH];
    if (!GetSettingsPath(path, MAX_PATH)) return;
    WritePrivateProfileStringW(L"Noted", L"Hotkeys",
                               g_hotkeys_enabled ? L"1" : L"0", path);
    WritePrivateProfileStringW(L"Noted", L"Notebook",
                               g_notebook_view ? L"1" : L"0", path);
    WCHAR theme[8];
    swprintf_s(theme, _countof(theme), L"%d", g_theme_setting);
    WritePrivateProfileStringW(L"Noted", L"Theme", theme, path);
    WritePrivateProfileStringW(L"Noted", L"LiveSpelling", g_live_spell ? L"1" : L"0",
                               path);
    if (g_spell_language[0]) {
        WritePrivateProfileStringW(L"Noted", L"SpellLanguage", g_spell_language, path);
    }
    SaveSoundSettings(path);
    WritePrivateProfileStringW(L"Noted", L"NotesInTaskbar", g_notes_in_taskbar ? L"1" : L"0", path);
    WritePrivateProfileStringW(L"Noted", L"AlarmShake", g_alarm_shake ? L"1" : L"0", path);
    WritePrivateProfileStringW(L"Noted", L"ShowSections", g_show_sections ? L"1" : L"0", path);
    WritePrivateProfileStringW(L"Noted", L"ShowPages", g_show_pages ? L"1" : L"0", path);
}

#define RUN_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"

static BOOL IsStartupEnabled(void)
{
    return RegGetValueW(HKEY_CURRENT_USER, RUN_KEY, L"Noted", RRF_RT_REG_SZ,
                        NULL, NULL, NULL) == ERROR_SUCCESS;
}

static void SetStartupEnabled(HWND owner, BOOL enabled)
{
    LONG status;
    if (enabled) {
        WCHAR exe[MAX_PATH];
        WCHAR command[MAX_PATH + 32];
        if (!GetModuleFileNameW(NULL, exe, MAX_PATH)) return;
        swprintf_s(command, _countof(command), L"\"%s\" --background", exe);
        status = RegSetKeyValueW(HKEY_CURRENT_USER, RUN_KEY, L"Noted",
                                 REG_SZ, command,
                                 (DWORD)((wcslen(command) + 1) * sizeof(WCHAR)));
    } else {
        status = RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN_KEY, L"Noted");
        if (status == ERROR_FILE_NOT_FOUND) status = ERROR_SUCCESS;
    }
    if (status != ERROR_SUCCESS) {
        MessageBoxW(owner, L"Noted could not change the start-with-Windows "
                           L"setting.", APP_TITLE, MB_OK | MB_ICONERROR);
    }
}

static void ApplyHotkeys(void)
{
    if (!g_manager) return;
    UnregisterHotKey(g_manager, ID_HOTKEY_NEW);
    UnregisterHotKey(g_manager, ID_HOTKEY_TOGGLE);
    if (g_hotkeys_enabled) {
        /* Ctrl+Alt+N: new note. Ctrl+Alt+H: show or hide all notes. A key
         * another program already owns is simply left unregistered. */
        RegisterHotKey(g_manager, ID_HOTKEY_NEW,
                       MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'N');
        RegisterHotKey(g_manager, ID_HOTKEY_TOGGLE,
                       MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'H');
    }
}

static BOOL GetBackupFolder(WCHAR *path, size_t capacity)
{
    if (!GetNotedFolder(path, capacity)) return FALSE;
    wcscat_s(path, capacity, L"\\Backups");
    CreateDirectoryW(path, NULL);
    return TRUE;
}

/* TRUE when the file may mention `name`: it does, or it cannot be looked through. */
static BOOL CopyMentions(const WCHAR *path, const WCHAR *name)
{
    if (!FileExists(path)) return FALSE;
    size_t size = 0, bytes = wcslen(name) * sizeof(WCHAR);
    BYTE *data = ReadWholeFile(path, &size);
    if (!data) return TRUE;
    BOOL found = FALSE;
    for (size_t i = 0; !found && i + bytes <= size; ++i) found = memcmp(data + i, name, bytes) == 0;
    free(data);
    return found;
}

typedef struct {
    const WCHAR *name;
    BOOL used;
} Mention;

static void FindMention(const WCHAR *path, void *data)
{
    Mention *mention = (Mention *)data;
    if (!mention->used) mention->used = CopyMentions(path, mention->name);
}

/* Backups\attachments keeps a file only while the notes, or some kept copy of them, link to it. The
 * encrypted files of locked notes are left alone: what mentions them cannot be read. */
static void SweepBackupAttachments(void)
{
    WCHAR kept[MAX_PATH], live[MAX_PATH], pattern[MAX_PATH * 2], path[MAX_PATH * 2];
    if (!BackupAttachments(kept, _countof(kept)) || !AttachmentsFolder(live, _countof(live))) return;
    swprintf_s(pattern, _countof(pattern), L"%s\\*", kept);
    WIN32_FIND_DATAW found;
    HANDLE find = FindFirstFileW(pattern, &found);
    if (find == INVALID_HANDLE_VALUE) return;
    do {
        if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        size_t length = wcslen(found.cFileName);
        if (length > 7 && _wcsicmp(found.cFileName + length - 7, L".locked") == 0) continue;
        swprintf_s(path, _countof(path), L"%s\\%s", live, found.cFileName);
        if (FileExists(path)) continue;
        Mention mention = { found.cFileName, FALSE };
        ForOldCopies(FindMention, &mention);
        if (!mention.used) FindMention(g_data_path, &mention);
        if (mention.used) continue;
        swprintf_s(path, _countof(path), L"%s\\%s", kept, found.cFileName);
        EraseFile(path);
    } while (FindNextFileW(find, &found));
    FindClose(find);
}

static void PruneBackups(const WCHAR *folder, int keep)
{
    WCHAR pattern[MAX_PATH];
    swprintf_s(pattern, _countof(pattern), L"%s\\notes-*.dat", folder);
    WCHAR names[256][40];
    int count = 0;
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW(pattern, &data);
    if (find == INVALID_HANDLE_VALUE) return;
    do {
        if (count < 256 && wcslen(data.cFileName) < 40) {
            wcscpy_s(names[count++], 40, data.cFileName);
        }
    } while (FindNextFileW(find, &data));
    FindClose(find);
    /* Names sort chronologically; delete the oldest beyond `keep`. */
    for (int i = 0; i < count; ++i) {
        for (int j = i + 1; j < count; ++j) {
            if (wcscmp(names[j], names[i]) > 0) {
                WCHAR swap[40];
                wcscpy_s(swap, 40, names[i]);
                wcscpy_s(names[i], 40, names[j]);
                wcscpy_s(names[j], 40, swap);
            }
        }
    }
    for (int i = keep; i < count; ++i) {
        WCHAR path[MAX_PATH];
        swprintf_s(path, _countof(path), L"%s\\%s", folder, names[i]);
        EraseFile(path);
        size_t length = wcslen(path);
        if (length > 4) {
            wcscpy_s(path + length - 4, 5, L".shp"); /* its shapes, kept beside it */
            EraseFile(path);
            wcscpy_s(path + length - 4, 5, L".ini"); /* and its lock settings */
            EraseFile(path);
            wcscpy_s(path + length - 4, 5, L".brn"); /* and its branches and groups */
            EraseFile(path);
        }
    }
}

#define WM_NOTED_BACKUP_DONE (WM_APP + 47)
static HANDLE g_attach_thread;
static WCHAR g_backup_missing[200]; /* what the last backup could not copy, "" when complete */
typedef struct {
    WCHAR from[MAX_PATH], to[MAX_PATH * 2];
} AttachJob;

static DWORD WINAPI CopyAttachmentsWorker(LPVOID parameter)
{
    AttachJob *job = (AttachJob *)parameter;
    int failed = CopyNewFiles(job->from, job->to, TRUE);
    free(job);
    PostMessageW(g_manager, WM_NOTED_BACKUP_DONE, (WPARAM)failed, 0);
    return 0;
}

static void WaitForAttachmentCopy(void)
{
    if (!g_attach_thread) return;
    WaitForSingleObject(g_attach_thread, INFINITE);
    CloseHandle(g_attach_thread);
    g_attach_thread = NULL;
}

static void LackInBackup(const WCHAR *what)
{
    if (g_backup_missing[0]) wcscat_s(g_backup_missing, _countof(g_backup_missing), L", ");
    wcscat_s(g_backup_missing, _countof(g_backup_missing), Tr(what));
}

static BOOL CreateBackup(void)
{
    g_backup_missing[0] = L'\0';
    if (!g_data_path[0] && !GetDataPath()) return FALSE;
    if (GetFileAttributesW(g_data_path) == INVALID_FILE_ATTRIBUTES) return FALSE;
    WCHAR folder[MAX_PATH];
    if (!GetBackupFolder(folder, _countof(folder))) return FALSE;
    SYSTEMTIME now;
    GetLocalTime(&now);
    WCHAR destination[MAX_PATH];
    swprintf_s(destination, _countof(destination),
               L"%s\\notes-%04u%02u%02u-%02u%02u%02u.dat", folder, now.wYear,
               now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
    BOOL ok = CopyFileW(g_data_path, destination, FALSE);
    if (ok) {
        /* the shapes of the notes (shapes.txt) are kept beside the backup with the same name */
        WCHAR shapes[MAX_PATH], kept[MAX_PATH];
        ShapesFilePath(shapes, _countof(shapes));
        wcscpy_s(kept, _countof(kept), destination);
        size_t length = wcslen(kept);
        if (length > 4) wcscpy_s(kept + length - 4, 5, L".shp");
        if (GetFileAttributesW(shapes) != INVALID_FILE_ATTRIBUTES && !CopyFileW(shapes, kept, FALSE)) LackInBackup(L"drawings");
        /* and the list of branches and groups (colours, order, the empty ones) */
        WCHAR folders[MAX_PATH];
        if (length > 4 && GetFoldersPath(folders, _countof(folders))) {
            wcscpy_s(kept + length - 4, 5, L".brn");
            if (GetFileAttributesW(folders) != INVALID_FILE_ATTRIBUTES && !CopyFileW(folders, kept, FALSE)) LackInBackup(L"branches and groups");
        }
        WCHAR settings[MAX_PATH];
        if (length > 4 && GetSettingsPath(settings, _countof(settings))) {
            wcscpy_s(kept + length - 4, 5, L".ini");
            DeleteFileW(kept);
            if (!NotesKeepLockSettings(settings, kept) && (NoteLockHasPassword(settings) || NoteLockHasOld(settings))) {
                LackInBackup(L"password settings");
            }
        }
        WCHAR attached[MAX_PATH], attached_copy[MAX_PATH * 2];
        if (AttachmentsFolder(attached, _countof(attached))) {
            swprintf_s(attached_copy, _countof(attached_copy), L"%s\\attachments", folder);
            WaitForAttachmentCopy();
            AttachJob *job = (AttachJob *)calloc(1, sizeof(AttachJob));
            if (job) {
                wcscpy_s(job->from, _countof(job->from), attached);
                wcscpy_s(job->to, _countof(job->to), attached_copy);
                if (CopySharedFiles(job->from, job->to)) LackInBackup(L"attached files");
                if (GetFileAttributesW(attached) != INVALID_FILE_ATTRIBUTES && g_manager) {
                    ShowStatusMessage(L"Backing up the attached files...");
                    g_attach_thread = CreateThread(NULL, 0, CopyAttachmentsWorker, job, 0, NULL);
                }
                if (!g_attach_thread) {
                    if (CopyNewFiles(job->from, job->to, TRUE)) LackInBackup(L"attached files");
                    free(job);
                }
            } else {
                LackInBackup(L"attached files");
            }
        }
        PruneBackups(folder, 30);
        SweepBackupAttachments();
    }
    return ok;
}

/* One automatic backup per day, taken from the last good notes file. */
static void MaybeDailyBackup(void)
{
    static int last_day = 0;
    SYSTEMTIME now;
    GetLocalTime(&now);
    int today = (int)now.wYear * 10000 + (int)now.wMonth * 100 + (int)now.wDay;
    if (today == last_day) return;
    last_day = today;
    WCHAR folder[MAX_PATH];
    if (!GetBackupFolder(folder, _countof(folder))) return;
    WCHAR pattern[MAX_PATH];
    swprintf_s(pattern, _countof(pattern), L"%s\\notes-%04u%02u%02u-*.dat",
               folder, now.wYear, now.wMonth, now.wDay);
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW(pattern, &data);
    if (find != INVALID_HANDLE_VALUE) {
        FindClose(find);
        return;
    }
    CreateBackup();
    if (g_backup_missing[0]) ShowStatusMessage(L"Today's backup is not complete. Use Back up now to see why.");
}

static void RestoreFromBackup(HWND owner)
{
    WCHAR folder[MAX_PATH];
    if (!GetBackupFolder(folder, _countof(folder))) return;
    WCHAR chosen[MAX_PATH] = { 0 };
    OPENFILENAMEW dialog = { 0 };
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrFilter = L"Noted backups (*.dat)\0*.dat\0All files\0*.*\0";
    dialog.lpstrFile = chosen;
    dialog.nMaxFile = MAX_PATH;
    dialog.lpstrInitialDir = folder;
    dialog.lpstrTitle = L"Restore notes from a backup";
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    if (!GetOpenFileNameW(&dialog)) return;

    if (NotesFileCheck(chosen, NULL, NULL) != NOTES_OK) {
        MessageBoxW(owner, L"That file is not a Noted backup that can be read completely, so nothing was changed.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return;
    }
    if (MessageBoxW(owner,
                    L"Replace all current notes with this backup?\n\n"
                    L"Your current notes are backed up first, so you can "
                    L"restore them again.",
                    APP_TITLE, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) !=
        IDYES) {
        return;
    }
    if (g_dirty && !SaveAllNotes(owner, TRUE)) return;
    static FILETIME locked[MAX_NOTES];
    int locked_count = 0;
    for (Note *note = g_notes; note && locked_count < MAX_NOTES; note = note->next) {
        if (note->locked) locked[locked_count++] = note->created;
    }
    if (locked_count && !NoteLockIsOpen() &&
        !AskLockPassword(owner, L"Type your Noted password, so that notes locked now stay locked in the backup.")) {
        return;
    }
    WCHAR root[MAX_PATH];
    if (!GetNotedFolder(root, _countof(root))) return;
    /* The chosen backup is copied aside first: backing up the current notes may prune the oldest one. */
    static const WCHAR *kinds[] = { L"dat", L"shp", L"ini", L"brn" };
    WCHAR staged[4][MAX_PATH];
    BOOL have[4] = { FALSE, FALSE, FALSE, FALSE }, partial = FALSE;
    for (int i = 0; i < 4; ++i) {
        WCHAR from[MAX_PATH];
        wcscpy_s(from, _countof(from), chosen);
        size_t length = wcslen(from);
        swprintf_s(staged[i], MAX_PATH, L"%s\\restore.%s", root, kinds[i]);
        DeleteFileW(staged[i]);
        if (i > 0) {
            if (length <= 4) continue;
            swprintf_s(from + length - 4, 5, L".%s", kinds[i]);
        }
        if (GetFileAttributesW(from) != INVALID_FILE_ATTRIBUTES) {
            have[i] = NotesCopyFile(from, staged[i]);
            if (!have[i]) partial = TRUE;
        }
    }
    BOOL ready = have[0] && NotesFileCheck(staged[0], NULL, NULL) == NOTES_OK &&
                 (!locked_count || ScrubOneBackup(staged[0], locked, locked_count)) &&
                 (GetFileAttributesW(g_data_path) == INVALID_FILE_ATTRIBUTES ||
                  (CreateBackup() && !g_backup_missing[0])) &&
                 NotesReplaceFile(staged[0], g_data_path);
    if (!ready) {
        MessageBoxW(owner, L"Noted could not restore that backup. Your notes were not changed.", APP_TITLE,
                    MB_OK | MB_ICONERROR);
    } else {
        /* the shapes that belong to that backup (older backups have none: then the shapes stay) */
        WCHAR shapes[MAX_PATH], settings[MAX_PATH];
        ShapesFilePath(shapes, _countof(shapes));
        if (have[1] && !NotesReplaceFile(staged[1], shapes)) partial = TRUE;
        if (have[2] && GetSettingsPath(settings, _countof(settings))) NotesBringBackLockSettings(staged[2], settings);
        WaitForAttachmentCopy();
        if (BringAttachments(chosen)) partial = TRUE;
        if (partial) {
            MessageBoxW(owner, L"The notes are restored, but some drawings, settings or attached files could not "
                               L"be brought back. The backup still holds them.", APP_TITLE, MB_OK | MB_ICONWARNING);
        }
    }
    for (int i = 0; i < 4; ++i) {
        if (i != 3) DeleteFileW(staged[i]);
    }
    if (!ready) return;
    g_loading = TRUE;
    g_active_note = NULL;
    while (g_notes) {
        DestroyWindow(g_notes->window);
    }
    g_loading = FALSE;
    g_dropped_count = 0;
    /* The list of branches that belongs to the backup, read afresh with its notes. Older backups have
     * none: then the list stays as it is. It is put in place only now, when closing the old notes can
     * no longer write over it. */
    WCHAR folders[MAX_PATH];
    if (have[3] && GetFoldersPath(folders, _countof(folders)) && NotesReplaceFile(staged[3], folders)) {
        g_folder_count = 0;
        g_folders_loaded = FALSE;
        g_folders_ready = FALSE;
        g_section_kind = SECTION_ALL;
        g_section_tag[0] = L'\0';
        g_section_note = NULL;
    }
    DeleteFileW(staged[3]);
    if (!LoadNotes(owner) || !LoadShapesFile()) {
        g_load_failed = TRUE;
        g_dirty = FALSE;
        PostMessageW(g_manager, WM_NOTED_EXIT, 0, 0);
    }
}

/* ---- Per-note opacity, tags -------------------------------------------- */
static void ApplyNoteOpacity(Note *note)
{
    if (!note || !note->window) return;
    int percent = note->opacity > 0 ? note->opacity : 100;
    LONG_PTR style = GetWindowLongPtrW(note->window, GWL_EXSTYLE);
    if (percent >= 100) {
        if (style & WS_EX_LAYERED) {
            SetWindowLongPtrW(note->window, GWL_EXSTYLE, style & ~WS_EX_LAYERED);
            RedrawWindow(note->window, NULL, NULL,
                         RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
        }
        return;
    }
    if (!(style & WS_EX_LAYERED)) {
        SetWindowLongPtrW(note->window, GWL_EXSTYLE, style | WS_EX_LAYERED);
    }
    SetLayeredWindowAttributes(note->window, 0, (BYTE)(percent * 255 / 100),
                               LWA_ALPHA);
}

static void SetNoteOpacity(Note *note, int percent)
{
    if (!note) return;
    note->opacity = percent;
    ApplyNoteOpacity(note);
    MarkNoteModified(note);
    ScheduleSave();
}

static void EditNoteTags(Note *note, HWND owner)
{
    if (!note) return;
    WCHAR text[MAX_NOTE_TAGS_CHARS];
    wcscpy_s(text, _countof(text), note->tags[0] ? note->tags : L"");
    if (!PromptForText(owner, L"Tags: Animal, or Animal/Wild for a sub-branch (- clears)",
                       text,
                       _countof(text))) {
        return;
    }
    if (wcscmp(text, L"-") == 0) text[0] = L'\0';
    wcscpy_s(note->tags, _countof(note->tags), text);
    MarkNoteModified(note);
    ScheduleSave();
    RefreshNoteList();
}

/* ---- Reminders ----------------------------------------------------------- */
#define FILETIME_SECOND 10000000ULL
#define FILETIME_DAY (86400ULL * FILETIME_SECOND)

static ULONGLONG FileTimeValue(FILETIME value)
{
    return ((ULONGLONG)value.dwHighDateTime << 32) | value.dwLowDateTime;
}

static FILETIME FileTimeFromValue(ULONGLONG value)
{
    FILETIME result;
    result.dwLowDateTime = (DWORD)(value & 0xFFFFFFFFu);
    result.dwHighDateTime = (DWORD)(value >> 32);
    return result;
}

static BOOL NoteHasAlarm(const Note *note)
{
    return note->alarm.dwLowDateTime || note->alarm.dwHighDateTime;
}

static void SetNoteAlarm(Note *note, ULONGLONG when, int repeat)
{
    note->alarm = FileTimeFromValue(when);
    note->alarm_repeat = when ? repeat : ALARM_REPEAT_NONE;
    MarkNoteModified(note);
    ScheduleSave();
    SetNoteWindowTitle(note);
    RefreshNoteList();
}

static ULONGLONG NowValue(void)
{
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    return FileTimeValue(now);
}

/* Local wall-clock time to a UTC FILETIME value; 0 when invalid. */
static ULONGLONG LocalTimeToValue(int year, int month, int day, int hour,
                                  int minute)
{
    SYSTEMTIME local = { 0 };
    local.wYear = (WORD)year;
    local.wMonth = (WORD)month;
    local.wDay = (WORD)day;
    local.wHour = (WORD)hour;
    local.wMinute = (WORD)minute;
    FILETIME as_local, utc;
    if (!SystemTimeToFileTime(&local, &as_local) ||
        !LocalFileTimeToFileTime(&as_local, &utc)) {
        return 0;
    }
    return FileTimeValue(utc);
}

/* ---- Repeating reminders and the picker ------------------------------------- */
static void FillReminderColors(ReminderColors *colors);

static void ValueToLocalTime(ULONGLONG utc, SYSTEMTIME *local)
{
    FILETIME as_utc = FileTimeFromValue(utc), as_local;
    FileTimeToLocalFileTime(&as_utc, &as_local);
    FileTimeToSystemTime(&as_local, local);
}

static int ReminderDaysInMonth(int year, int month)
{
    static const int days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (month == 2 && ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0)) return 29;
    return days[(month + 11) % 12];
}

static void ReminderAddDays(int *year, int *month, int *day, int delta)
{
    SYSTEMTIME st = { 0 };
    st.wYear = (WORD)*year;
    st.wMonth = (WORD)*month;
    st.wDay = (WORD)*day;
    FILETIME ft;
    if (!SystemTimeToFileTime(&st, &ft)) return;
    ULONGLONG v = FileTimeValue(ft) + (ULONGLONG)((LONGLONG)delta * (LONGLONG)FILETIME_DAY);
    ft = FileTimeFromValue(v);
    if (!FileTimeToSystemTime(&ft, &st)) return;
    *year = st.wYear;
    *month = st.wMonth;
    *day = st.wDay;
}

static int ReminderWeekday(int year, int month, int day) /* 0 = Sunday */
{
    SYSTEMTIME st = { 0 }, back;
    st.wYear = (WORD)year;
    st.wMonth = (WORD)month;
    st.wDay = (WORD)day;
    FILETIME ft;
    if (!SystemTimeToFileTime(&st, &ft) || !FileTimeToSystemTime(&ft, &back)) return 0;
    return back.wDayOfWeek;
}

/* The next time after `when` for a repeating reminder (in wall-clock time, so
 * 09:00 stays 09:00 when the clocks change). 0 for a reminder that does not repeat. */
static ULONGLONG AlarmStep(ULONGLONG when, int repeat)
{
    SYSTEMTIME st;
    ValueToLocalTime(when, &st);
    int y = st.wYear, m = st.wMonth, d = st.wDay;
    switch (ALARM_KIND(repeat)) {
    case ALARM_REPEAT_DAILY:
        ReminderAddDays(&y, &m, &d, 1);
        break;
    case ALARM_REPEAT_WEEKLY:
        ReminderAddDays(&y, &m, &d, 7);
        break;
    case ALARM_REPEAT_DAYS: {
        int mask = ALARM_MASK(repeat);
        if (!mask) {
            ReminderAddDays(&y, &m, &d, 7);
            break;
        }
        for (int i = 0; i < 7; ++i) {
            ReminderAddDays(&y, &m, &d, 1);
            if (mask & (1 << ReminderWeekday(y, m, d))) break;
        }
        break;
    }
    case ALARM_REPEAT_MONTHLY: {
        int anchor = ALARM_ANCHOR_DAY(repeat) ? ALARM_ANCHOR_DAY(repeat) : d;
        if (++m > 12) {
            m = 1;
            ++y;
        }
        d = anchor < ReminderDaysInMonth(y, m) ? anchor : ReminderDaysInMonth(y, m);
        break;
    }
    case ALARM_REPEAT_YEARLY: {
        int anchor = ALARM_ANCHOR_DAY(repeat) ? ALARM_ANCHOR_DAY(repeat) : d;
        if (ALARM_ANCHOR_MONTH(repeat)) m = ALARM_ANCHOR_MONTH(repeat);
        ++y;
        d = anchor < ReminderDaysInMonth(y, m) ? anchor : ReminderDaysInMonth(y, m);
        break;
    }
    default:
        return 0;
    }
    return LocalTimeToValue(y, m, d, st.wHour, st.wMinute);
}

/* The first time after `now` in the series that goes through `when`. */
static ULONGLONG AlarmAdvance(ULONGLONG when, int repeat, ULONGLONG now)
{
    for (int guard = 0; guard < 5000; ++guard) {
        when = AlarmStep(when, repeat);
        if (when == 0 || when > now) return when;
    }
    return 0;
}

static int RepeatFromChoice(const ReminderChoice *choice)
{
    switch (choice->kind) {
    case REMINDER_DAILY:
        return ALARM_REPEAT_DAILY;
    case REMINDER_WEEKLY: {
        int weekday = ReminderWeekday(choice->when.wYear, choice->when.wMonth, choice->when.wDay);
        if (choice->weekdays == (1 << weekday)) return ALARM_REPEAT_WEEKLY;
        return ALARM_REPEAT_DAYS | ((choice->weekdays & 0x7F) << 8);
    }
    case REMINDER_MONTHLY:
        return ALARM_REPEAT_MONTHLY | (choice->when.wDay << 16);
    case REMINDER_YEARLY:
        return ALARM_REPEAT_YEARLY | (choice->when.wDay << 16) | (choice->when.wMonth << 21);
    default:
        return ALARM_REPEAT_NONE;
    }
}

/* Open the picker for a note and apply what was chosen. preset_kind (or -1) is
 * the repeat to start from. Returns TRUE when the reminder was set or removed. */
static BOOL ChooseReminder(Note *note, HWND owner, int preset_kind)
{
    ReminderChoice choice = { 0 };
    BOOL has = NoteHasAlarm(note);
    if (has) {
        ValueToLocalTime(FileTimeValue(note->alarm), &choice.when);
        switch (ALARM_KIND(note->alarm_repeat)) {
        case ALARM_REPEAT_DAILY:
            choice.kind = REMINDER_DAILY;
            break;
        case ALARM_REPEAT_WEEKLY:
            choice.kind = REMINDER_WEEKLY;
            choice.weekdays = 1 << ReminderWeekday(choice.when.wYear, choice.when.wMonth, choice.when.wDay);
            break;
        case ALARM_REPEAT_DAYS:
            choice.kind = REMINDER_WEEKLY;
            choice.weekdays = ALARM_MASK(note->alarm_repeat);
            break;
        case ALARM_REPEAT_MONTHLY:
            choice.kind = REMINDER_MONTHLY;
            break;
        case ALARM_REPEAT_YEARLY:
            choice.kind = REMINDER_YEARLY;
            break;
        default:
            choice.kind = REMINDER_ONCE;
            break;
        }
    }
    if (preset_kind >= 0) choice.kind = preset_kind;
    ReminderColors colors;
    FillReminderColors(&colors);
    int answer = ShowReminderPicker(owner, note->sealed && !note->title[0] ? Tr(L"Locked note") : note->title,
                                    &colors, has, &choice);
    if (answer == REMINDER_CLEAR) {
        SetNoteAlarm(note, 0, ALARM_REPEAT_NONE);
        return TRUE;
    }
    if (answer != REMINDER_SET) return FALSE;
    int repeat = RepeatFromChoice(&choice);
    ULONGLONG when = LocalTimeToValue(choice.when.wYear, choice.when.wMonth, choice.when.wDay,
                                      choice.when.wHour, choice.when.wMinute);
    ULONGLONG now = NowValue();
    if (when && repeat != ALARM_REPEAT_NONE && when <= now) when = AlarmAdvance(when, repeat, now);
    if (!when || when <= now) return FALSE;
    SetNoteAlarm(note, when, repeat);
    return TRUE;
}

static void SetReminderCustom(Note *note, HWND owner)
{
    ChooseReminder(note, owner, -1);
}
static void SetReminderTomorrow(Note *note)
{
    SYSTEMTIME local;
    GetLocalTime(&local);
    ULONGLONG today = LocalTimeToValue(local.wYear, local.wMonth, local.wDay,
                                       9, 0);
    if (today) SetNoteAlarm(note, today + FILETIME_DAY, note->alarm_repeat);
}

static BOOL NoteExists(const Note *wanted)
{
    for (Note *note = g_notes; note; note = note->next) {
        if (note == wanted) return TRUE;
    }
    return FALSE;
}

/* A Windows notification (the tray icon's balloon, shown as a toast on current Windows). */
static void ShowAlarmToast(const Note *note)
{
    if (!g_tray_icon_installed || !g_manager) return;
    NOTIFYICONDATAW icon = { 0 };
    icon.cbSize = sizeof(icon);
    icon.hWnd = g_manager;
    icon.uID = ID_TRAY_ICON;
    icon.uFlags = NIF_INFO;
    icon.dwInfoFlags = NIIF_INFO;
    wcscpy_s(icon.szInfoTitle, _countof(icon.szInfoTitle), Tr(L"Noted reminder"));
    wcsncpy_s(icon.szInfo, _countof(icon.szInfo), note->title[0] ? note->title : Tr(L"A note needs your attention"),
              _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &icon);
}

/* A short shake of the note's window to catch the eye. */
static void ShakeNoteWindow(HWND window)
{
    RECT home;
    if (!GetWindowRect(window, &home)) return;
    for (int i = 0; i < 16; ++i) {
        int amount = (16 - i) * 1;
        int dx = (i % 2 == 0 ? 1 : -1) * (6 + amount);
        SetWindowPos(window, NULL, home.left + dx, home.top, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        Sleep(22);
    }
    SetWindowPos(window, NULL, home.left, home.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static void FireAlarm(Note *note)
{
    g_alarm_dialog_open = TRUE;
    if (note->hidden) {
        note->hidden = FALSE;
        MarkNoteModified(note);
        ScheduleSave();
    }
    if (IsIconic(note->window)) ShowWindow(note->window, SW_RESTORE);
    else ShowWindow(note->window, SW_SHOW);
    SetWindowPos(note->window, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE);
    if (!note->topmost) {
        SetWindowPos(note->window, HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    FLASHWINFO flash = { sizeof(flash), note->window, FLASHW_ALL, 3, 0 };
    FlashWindowEx(&flash);
    ShowAlarmToast(note);
    if (g_alarm_shake) {
        /* In front of everything, then a shake. */
        SetWindowPos(note->window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        SetForegroundWindow(note->window);
        if (!note->topmost) {
            SetWindowPos(note->window, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        }
        ShakeNoteWindow(note->window);
    }
    if (!PlaySoundEvent(SND_REMINDER) && SoundWanted(SND_REMINDER)) {
        MessageBeep(MB_ICONINFORMATION); /* the sound file is missing */
    }

    WCHAR text[MAX_NOTE_TITLE_CHARS + 160];
    swprintf_s(text, _countof(text),
               L"Reminder: %s\n\nYes: snooze 10 minutes\nNo: snooze 1 hour\n"
               L"Cancel: dismiss",
               TitleOrLocked(note));
    int answer = MessageBoxW(note->window, text, L"Noted reminder",
                             MB_YESNOCANCEL | MB_ICONINFORMATION |
                                 MB_SETFOREGROUND | MB_TOPMOST);
    g_alarm_dialog_open = FALSE;
    if (!NoteExists(note)) return;

    ULONGLONG now = NowValue();
    if (answer == IDYES) {
        SetNoteAlarm(note, now + 10 * 60 * FILETIME_SECOND, note->alarm_repeat);
    } else if (answer == IDNO) {
        SetNoteAlarm(note, now + 60 * 60 * FILETIME_SECOND, note->alarm_repeat);
    } else if (note->alarm_repeat != ALARM_REPEAT_NONE) {
        ULONGLONG next = AlarmAdvance(FileTimeValue(note->alarm), note->alarm_repeat, now);
        SetNoteAlarm(note, next, next ? note->alarm_repeat : ALARM_REPEAT_NONE);
    } else {
        SetNoteAlarm(note, 0, ALARM_REPEAT_NONE);
    }
}

static void CheckAlarms(void)
{
    if (g_alarm_dialog_open || g_shutting_down || g_loading) return;
    ULONGLONG now = NowValue();
    for (Note *note = g_notes; note; note = note->next) {
        if (!note->trashed_day && NoteHasAlarm(note) && FileTimeValue(note->alarm) <= now) {
            FireAlarm(note);
            return;
        }
    }
}

/* ---- Export, import and email --------------------------------------------- */
static void SanitizeFileName(WCHAR *name)
{
    for (WCHAR *c = name; *c; ++c) {
        if (wcschr(L"\\/:*?\"<>|", *c)) *c = L'_';
    }
}

static BOOL WriteWholeFile(const WCHAR *path, const void *data, size_t length)
{
    FILE *file = _wfopen(path, L"wb");
    if (!file) return FALSE;
    BOOL ok = length == 0 || fwrite(data, 1, length, file) == length;
    if (fclose(file) != 0) ok = FALSE;
    return ok;
}

static void ExportNote(Note *note, HWND owner)
{
    if (!note || !note->editor) return;
    if (note->sealed) {
        MessageBoxW(owner, L"This note is locked. Unlock it (Review tab) first.",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (ShapesAny(note->shapes) &&
        MessageBoxW(owner,
                    L"This note has drawn shapes or floating pictures. A .rtf or .txt file cannot hold them, so "
                    L"only the text and the pictures in the text will be exported.\n\nExport anyway?",
                    APP_TITLE, MB_YESNO | MB_ICONINFORMATION) != IDYES) {
        return;
    }
    WCHAR path[MAX_PATH];
    NoteShownTitle(note, path, _countof(path)); /* a page with no title: its first line, as in the list */
    SanitizeFileName(path);
    OPENFILENAMEW dialog = { 0 };
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrFilter = L"Rich text (*.rtf)\0*.rtf\0Plain text (*.txt)\0*.txt\0";
    dialog.lpstrFile = path;
    dialog.nMaxFile = MAX_PATH;
    dialog.lpstrDefExt = L"rtf";
    dialog.lpstrTitle = L"Export note";
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    if (!GetSaveFileNameW(&dialog)) return;

    BOOL plain = dialog.nFilterIndex == 2;
    const WCHAR *dot = wcsrchr(path, L'.');
    if (dot && _wcsicmp(dot, L".txt") == 0) plain = TRUE;
    if (dot && _wcsicmp(dot, L".rtf") == 0) plain = FALSE;

    BOOL ok = FALSE;
    if (plain) {
        int length = GetWindowTextLengthW(note->editor);
        WCHAR *text = (WCHAR *)calloc((size_t)length + 1, sizeof(WCHAR));
        if (text) {
            GetWindowTextW(note->editor, text, length + 1);
            int bytes = WideCharToMultiByte(CP_UTF8, 0, text, length, NULL, 0,
                                            NULL, NULL);
            char *utf8 = (char *)malloc((size_t)bytes + 3);
            if (utf8) {
                memcpy(utf8, "\xEF\xBB\xBF", 3);
                WideCharToMultiByte(CP_UTF8, 0, text, length, utf8 + 3, bytes,
                                    NULL, NULL);
                ok = WriteWholeFile(path, utf8, (size_t)bytes + 3);
                free(utf8);
            }
            free(text);
        }
    } else {
        MemoryStream content = { 0 };
        if (GetEditorRtf(note->editor, &content)) {
            ok = WriteWholeFile(path, content.data, content.length);
        }
        free(content.data);
    }
    if (!ok) {
        MessageBoxW(owner, L"Noted could not export the note.", APP_TITLE,
                    MB_OK | MB_ICONERROR);
    }
}

static void ImportNote(HWND owner)
{
    WCHAR path[MAX_PATH] = { 0 };
    OPENFILENAMEW dialog = { 0 };
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrFilter =
        L"Notes (*.rtf;*.txt)\0*.rtf;*.txt\0All files\0*.*\0";
    dialog.lpstrFile = path;
    dialog.nMaxFile = MAX_PATH;
    dialog.lpstrTitle = L"Import note";
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    if (!GetOpenFileNameW(&dialog)) return;

    FILE *file = _wfopen(path, L"rb");
    if (!file) {
        MessageBoxW(owner, L"Noted could not open that file.", APP_TITLE,
                    MB_OK | MB_ICONERROR);
        return;
    }
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    fseek(file, 0, SEEK_SET);
    BYTE *data = NULL;
    if (size > 0 && (unsigned long)size <= MAX_NOTE_BYTES) {
        data = (BYTE *)malloc((size_t)size + 2);
    }
    BOOL read_ok = data && fread(data, 1, (size_t)size, file) == (size_t)size;
    fclose(file);
    if (!read_ok) {
        free(data);
        MessageBoxW(owner, L"That file is empty or too large to import.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return;
    }
    data[size] = 0;
    data[size + 1] = 0;

    const WCHAR *dot = wcsrchr(path, L'.');
    BOOL rtf = size > 5 && memcmp(data, "{\\rtf", 5) == 0;
    Note *note = CreateNote(NULL);
    if (note && note->editor) {
        if (rtf) {
            SetEditorRtf(note->editor, data, (size_t)size);
        } else {
            WCHAR *text = NULL;
            if (size >= 2 && data[0] == 0xFF && data[1] == 0xFE) {
                text = (WCHAR *)calloc((size_t)size / 2 + 1, sizeof(WCHAR));
                if (text) memcpy(text, data + 2, (size_t)(size - 2));
            } else {
                const char *source = (const char *)data;
                int skip = (size >= 3 && data[0] == 0xEF && data[1] == 0xBB &&
                            data[2] == 0xBF) ? 3 : 0;
                int length = MultiByteToWideChar(CP_UTF8, 0, source + skip,
                                                 (int)size - skip, NULL, 0);
                text = (WCHAR *)calloc((size_t)length + 1, sizeof(WCHAR));
                if (text) {
                    MultiByteToWideChar(CP_UTF8, 0, source + skip,
                                        (int)size - skip, text, length);
                }
            }
            if (text) {
                SetWindowTextW(note->editor, text);
                free(text);
            }
        }
        GETTEXTLENGTHEX query = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
        if (SendMessageW(note->editor, EM_GETTEXTLENGTHEX, (WPARAM)&query, 0) > MAX_TEXT_CHARS) {
            DestroyWindow(note->window); /* longer than a note can be */
            RefreshNoteList();
            MessageBoxW(owner, L"That file is empty or too large to import.", APP_TITLE, MB_OK | MB_ICONERROR);
            free(data);
            return;
        }
        const WCHAR *name = wcsrchr(path, L'\\');
        name = name ? name + 1 : path;
        WCHAR title[MAX_NOTE_TITLE_CHARS];
        wcsncpy_s(title, _countof(title), name, _TRUNCATE);
        WCHAR *extension = wcsrchr(title, L'.');
        if (extension && dot) *extension = L'\0';
        if (title[0]) wcscpy_s(note->title, _countof(note->title), title);
        SetNoteWindowTitle(note);
        MarkNoteModified(note);
        ScheduleSave();
        RefreshNoteList();
    }
    free(data);
}

/* File > Import from OneNote: the notebooks of OneNote for Windows come in as notes. Each notebook becomes a
 * branch, each section (with its section groups) a group in it, each page a note in that group, with its
 * sub-pages indented as in OneNote. OneNote itself is not changed. */
static void NavigateToNote(Note *target);
/* where the n-th occurrence of a line's words starts in an editor, -1 = not there */
static long FindNthText(void *context, const WCHAR *text, int n)
{
    HWND editor = (HWND)context;
    FINDTEXTEXW find = { { 0, -1 }, (LPWSTR)text, { 0, 0 } };
    for (;;) {
        LONG at = (LONG)SendMessageW(editor, EM_FINDTEXTEXW, FR_DOWN | FR_MATCHCASE, (LPARAM)&find);
        if (at < 0) return -1;
        if (n-- == 0) return at;
        find.chrg.cpMin = find.chrgText.cpMax > at ? find.chrgText.cpMax : at + 1;
    }
}

/* A page's arrows, boxes and handwriting, as shapes on its note. Returns how many were made. */
static int OneNoteDrawings(OneNoteApp *one, const WCHAR *page_id, Note *note, const char *rtf, int *missed)
{
    *missed = 0;
    WCHAR folder[MAX_PATH], file[MAX_PATH];
    if (!GetTempPathW(_countof(folder), folder) ||
        swprintf_s(file, _countof(file), L"%sNoted-onenote-%lu.xps", folder, GetCurrentProcessId()) < 0) {
        return 0;
    }
    DeleteFileW(file);
    if (!OneNoteExportXps(one, page_id, file)) return 0;

    /* the note's pictures, in order: where each is in the text and how big it is shown */
    OneNoteInkPicture pictures[128];
    int count = 0;
    GETTEXTLENGTHEX query = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    LONG length = (LONG)SendMessageW(note->editor, EM_GETTEXTLENGTHEX, (WPARAM)&query, 0);
    WCHAR *text = length > 0 ? (WCHAR *)calloc((size_t)length + 2, sizeof(WCHAR)) : NULL;
    if (text) {
        GETTEXTEX raw = { (DWORD)((length + 1) * sizeof(WCHAR)), GT_RAWTEXT, 1200, NULL, NULL };
        SendMessageW(note->editor, EM_GETTEXTEX, (WPARAM)&raw, (LPARAM)text);
        const char *picture = rtf;
        for (LONG cp = 0; cp < length && count < 128; ++cp) {
            if (text[cp] != 0xFFFC) continue;
            picture = picture ? strstr(picture, "\\pict") : NULL;
            const char *w = picture ? strstr(picture, "\\picwgoal") : NULL;
            const char *h = picture ? strstr(picture, "\\pichgoal") : NULL;
            pictures[count].cp = cp;
            pictures[count].width = w ? atoi(w + 9) : 0;
            pictures[count].height = h ? atoi(h + 9) : 0;
            ++count;
            if (picture) picture += 5;
        }
        free(text);
    }

    int shapes = 0;
    char *lines = OneNoteInkShapes(file, pictures, count, FindNthText, note->editor, &shapes, missed);
    DeleteFileW(file);
    for (char *line = lines; line && *line;) {
        char *end = strchr(line, '\n');
        if (end) *end = '\0';
        ShapesParse(&note->shapes, line);
        line = end ? end + 1 : NULL;
    }
    free(lines);
    if (shapes && !*missed) { /* the line saying the drawings stayed behind is no longer true */
        const WCHAR *said = Tr(L"(This page had handwriting or drawings from OneNote: they stay in OneNote.)");
        long at = FindNthText(note->editor, said, 0);
        if (at >= 0) {
            CHARRANGE range = { at, at + (LONG)wcslen(said) + 1 };
            g_loading = TRUE;
            SendMessageW(note->editor, EM_EXSETSEL, 0, (LPARAM)&range);
            SendMessageW(note->editor, EM_REPLACESEL, FALSE, (LPARAM)L"");
            g_loading = FALSE;
        }
    }
    return shapes;
}

static int g_attachments_kept;

static BOOL SameContent(const WCHAR *a, const WCHAR *b)
{
    FILE *x = _wfopen(a, L"rb"), *y = _wfopen(b, L"rb");
    BOOL same = x && y;
    while (same) {
        char one[4096], two[4096];
        size_t n = fread(one, 1, sizeof(one), x), k = fread(two, 1, sizeof(two), y);
        same = n == k && memcmp(one, two, n) == 0;
        if (n < sizeof(one)) break;
    }
    if (x) fclose(x);
    if (y) fclose(y);
    return same;
}

/* OneNoteKeepFile: a copy under the page's name for it; "name (2)" when another file has that name. */
static BOOL KeepAttachment(const WCHAR *source, const WCHAR *name, WCHAR *kept, size_t capacity)
{
    WCHAR folder[MAX_PATH], clean[120];
    if (GetFileAttributesW(source) == INVALID_FILE_ATTRIBUTES || !AttachmentsFolder(folder, _countof(folder))) {
        return FALSE;
    }
    CreateDirectoryW(folder, NULL);
    const WCHAR *last = name;
    for (const WCHAR *p = name; *p; ++p) {
        if (*p == L'\\' || *p == L'/') last = p + 1;
    }
    wcsncpy_s(clean, _countof(clean), last, _TRUNCATE);
    for (WCHAR *p = clean; *p; ++p) {
        if (*p < 32 || wcschr(L":*?\"<>|{}", *p)) *p = L'_';
    }
    for (size_t n = wcslen(clean); n && (clean[n - 1] == L' ' || clean[n - 1] == L'.'); --n) clean[n - 1] = L'\0';
    if (!clean[0]) wcscpy_s(clean, _countof(clean), L"file");
    WCHAR *dot = wcsrchr(clean, L'.');
    int stem = dot && dot != clean ? (int)(dot - clean) : (int)wcslen(clean);
    for (int n = 1; n < 100; ++n) {
        WCHAR path[MAX_PATH * 2];
        if (n == 1) wcscpy_s(kept, capacity, clean);
        else swprintf_s(kept, capacity, L"%.*s (%d)%s", stem, clean, n, clean + stem);
        swprintf_s(path, _countof(path), L"%s\\%s", folder, kept);
        if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES ? CopyFileW(source, path, TRUE)
                                                              : SameContent(source, path)) {
            ++g_attachments_kept;
            return TRUE;
        }
    }
    return FALSE;
}

static void ImportFromOneNote(HWND owner)
{
    HCURSOR old_cursor = SetCursor(LoadCursorW(NULL, IDC_WAIT));
    ShowStatusMessage(L"Asking OneNote for its notebooks\x2026");
    OneNoteApp *one = OneNoteOpen();
    WCHAR *xml = one ? OneNoteGetHierarchy(one) : NULL;
    SetCursor(old_cursor);
    if (!one || !xml) {
        MessageBoxW(owner, one ? L"OneNote did not give its list of notebooks. Open OneNote, wait until your notebooks "
                                 L"have finished syncing, then try again."
                               : L"Noted reads your notebooks through OneNote for Windows (the OneNote app of "
                                 L"Microsoft 365 or Office), which is not installed on this PC.\n\nInstall it (it is "
                                 L"free), sign in so that your notebooks appear in it, then try again.",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
        free(xml);
        OneNoteClose(one);
        return;
    }
    OneNoteList list;
    BOOL parsed = OneNoteParseHierarchy(xml, &list);
    free(xml);
    if (!parsed || list.count == 0) {
        MessageBoxW(owner, list.locked_sections ? L"The only sections OneNote has are locked with a password. Unlock "
                                                  L"them in OneNote, then try again."
                                                : L"OneNote has no pages to bring in.",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
        if (parsed) OneNoteFreeList(&list);
        OneNoteClose(one);
        return;
    }
    /* which notebook */
    HMENU menu = CreatePopupMenu();
    if (!menu) {
        OneNoteFreeList(&list);
        OneNoteClose(one);
        return;
    }
    WCHAR label[200];
    swprintf_s(label, _countof(label), L"All notebooks  (%d pages)", list.count);
    AppendMenuW(menu, MF_STRING, 1000, label);
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    for (int i = 0; i < list.notebook_count; ++i) {
        int pages = 0;
        for (int k = 0; k < list.count; ++k) pages += wcscmp(list.pages[k].notebook, list.notebooks[i]) == 0;
        swprintf_s(label, _countof(label), L"%s  (%d page%s)", list.notebooks[i], pages, pages == 1 ? L"" : L"s");
        AppendMenuW(menu, MF_STRING | (pages ? 0 : MF_GRAYED), 1 + i, label);
    }
    POINT at;
    GetCursorPos(&at);
    SetForegroundWindow(owner);
    int pick = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, at.x, at.y, 0, owner, NULL);
    DestroyMenu(menu);
    if (!pick) {
        OneNoteFreeList(&list);
        OneNoteClose(one);
        return;
    }
    const WCHAR *only = pick == 1000 ? NULL : list.notebooks[pick - 1];
    int wanted = 0;
    for (int k = 0; k < list.count; ++k) wanted += !only || wcscmp(list.pages[k].notebook, only) == 0;
    int existing = 0;
    for (Note *note = g_notes; note; note = note->next) ++existing;
    int room = MAX_NOTES - existing;
    WCHAR question[1024];
    swprintf_s(question, _countof(question),
               L"Bring %d page%s from OneNote into Noted?\n\nEach notebook becomes a branch and each section a group "
               L"in it; sub-pages stay under their page. Text, headings, lists, to-dos, tables, links, pictures, "
               L"drawings and attached files come along. OneNote itself is not changed.%s",
               wanted, wanted == 1 ? L"" : L"s",
               wanted > room ? Tr(L"\n\nNoted holds up to 500 notes: only the first pages that fit will come in.") : L"");
    if (room <= 0) {
        MessageBoxW(owner, L"Noted already holds 500 notes, as many as it can. Delete some (and empty the Trash) first.",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
        OneNoteFreeList(&list);
        OneNoteClose(one);
        return;
    }
    if (MessageBoxW(owner, question, APP_TITLE, MB_OKCANCEL | MB_ICONQUESTION) != IDOK) {
        OneNoteFreeList(&list);
        OneNoteClose(one);
        return;
    }
    /* each notebook's branch: its name, or "name (OneNote)" when a branch of that name is there already */
    WCHAR branches[64][MAX_FOLDER_CHARS];
    for (int i = 0; i < list.notebook_count; ++i) {
        WCHAR name[MAX_FOLDER_CHARS];
        wcsncpy_s(name, _countof(name), list.notebooks[i], _TRUNCATE);
        CleanFolderName(name);
        if (!name[0]) wcscpy_s(name, _countof(name), L"OneNote");
        wcsncpy_s(branches[i], MAX_FOLDER_CHARS, name, _TRUNCATE);
        for (int n = 1; FindFolder(branches[i]) >= 0 && n < 100; ++n) {
            swprintf_s(branches[i], MAX_FOLDER_CHARS, n == 1 ? L"%.100s (OneNote)" : L"%.100s (OneNote %d)", name, n);
        }
    }
    int done = 0, failed = 0, ink = 0, files = 0, drawn = 0;
    int protected_sections = list.locked_sections;
    g_attachments_kept = 0;
    OneNoteSetFileKeeper(KeepAttachment);
    Note *first_note = NULL;
    old_cursor = SetCursor(LoadCursorW(NULL, IDC_WAIT));
    for (int k = 0; k < list.count && done < room; ++k) {
        const OneNotePageInfo *page = &list.pages[k];
        if (only && wcscmp(page->notebook, only) != 0) continue;
        int book = 0;
        while (book < list.notebook_count - 1 && wcscmp(list.notebooks[book], page->notebook) != 0) ++book;
        WCHAR status[160];
        swprintf_s(status, _countof(status), L"\U0001F4E5 Bringing in from OneNote: %d of %d pages\x2026", done + failed + 1,
                   wanted);
        ShowStatusMessage(status);
        if (g_manager) UpdateWindow(g_manager);
        WCHAR *page_xml = OneNoteGetPage(one, page->id);
        WCHAR title[MAX_NOTE_TITLE_CHARS] = L"";
        int page_ink = 0, page_files = 0;
        char *rtf = page_xml ? OneNotePageToRtf(page_xml, title, _countof(title), &page_ink, &page_files) : NULL;
        free(page_xml);
        if (!rtf || strlen(rtf) > MAX_NOTE_BYTES) {
            free(rtf);
            ++failed;
            continue;
        }
        Note *note = CreateNote(NULL);
        if (!note || !note->editor) {
            free(rtf);
            ++failed;
            break; /* no room for more notes */
        }
        HideNote(note);
        g_loading = TRUE; /* the editor's change notices must not stamp the note with today's date */
        SetEditorRtf(note->editor, (BYTE *)rtf, strlen(rtf));
        g_loading = FALSE;
        if (page_ink) {
            int missed = 0;
            int shapes = OneNoteDrawings(one, page->id, note, rtf, &missed);
            if (shapes) {
                drawn += shapes;
                page_ink = missed;
            }
        }
        free(rtf);
        const WCHAR *name = page->name[0] ? page->name : title;
        wcsncpy_s(note->title, _countof(note->title), name[0] ? name : L"Untitled page", _TRUNCATE);
        WCHAR group[MAX_FOLDER_CHARS];
        wcsncpy_s(group, _countof(group), page->section, _TRUNCATE);
        CleanFolderName(group);
        if (!group[0]) wcscpy_s(group, _countof(group), L"Pages");
        WCHAR folder[MAX_FOLDER_CHARS];
        swprintf_s(folder, _countof(folder), L"%s/%s", branches[book], group);
        AddFolder(folder);
        wcscpy_s(note->folder, _countof(note->folder), folder);
        note->page_order = NextPageOrder(folder);
        note->page_level = page->level;
        if (page->created.dwLowDateTime || page->created.dwHighDateTime) note->created = page->created;
        MakeCreatedUnique(note);
        if (page->modified.dwLowDateTime || page->modified.dwHighDateTime) note->modified = page->modified;
        else MarkNoteModified(note);
        SetNoteWindowTitle(note);
        if (!first_note) first_note = note;
        ink += page_ink;
        files += page_files;
        ++done;
    }
    SetCursor(old_cursor);
    OneNoteSetFileKeeper(NULL);
    OneNoteFreeList(&list);
    OneNoteClose(one);
    if (done) {
        SaveFolders();
        ScheduleSave();
        RefreshNoteList();
    }
    WCHAR report[700];
    int length = swprintf_s(report, _countof(report), L"%d page%s came in from OneNote.", done, done == 1 ? L"" : L"s");
    if (drawn) length += swprintf_s(report + length, _countof(report) - length, L"\nDrawing strokes brought over: %d.", drawn);
    if (failed) length += swprintf_s(report + length, _countof(report) - length, L"\n%d could not be read.", failed);
    if (done < wanted - failed) {
        length += swprintf_s(report + length, _countof(report) - length,
                             L"\n%d did not fit: Noted holds up to 500 notes.", wanted - failed - done);
    }
    if (ink) {
        length += swprintf_s(report + length, _countof(report) - length,
                             L"\nHandwriting and drawings (%d) stay in OneNote: the pages say where they were.", ink);
    }
    if (g_attachments_kept) {
        length += swprintf_s(report + length, _countof(report) - length, L"\nAttached files kept in Noted: %d.",
                             g_attachments_kept);
    }
    if (files) {
        length += swprintf_s(report + length, _countof(report) - length,
                             L"\nAttached files (%d) stay in OneNote: the pages say where they were.", files);
    }
    if (protected_sections) {
        swprintf_s(report + length, _countof(report) - length, L"\nPassword-protected sections not read: %d.",
                   protected_sections);
    }
    ShowStatusMessage(done ? L"\U0001F4E5 OneNote pages brought in." : L"Nothing came in from OneNote.");
    MessageBoxW(owner, report, APP_TITLE, MB_OK | (done ? MB_ICONINFORMATION : MB_ICONWARNING));
    if (first_note && NoteExists(first_note)) NavigateToNote(first_note);
}

static void EmailNote(Note *note)
{
    if (!note || !note->editor) return;
    if (note->sealed) {
        MessageBoxW(g_manager, L"This note is locked. Unlock it (Review tab) first.",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (ShapesAny(note->shapes) &&
        MessageBoxW(g_manager,
                    L"This note has drawn shapes or floating pictures. An email draft carries only its text.\n\n"
                    L"Create the draft anyway?",
                    APP_TITLE, MB_YESNO | MB_ICONINFORMATION) != IDYES) {
        return;
    }
    int length = GetWindowTextLengthW(note->editor);
    if (length > 1500) length = 1500;
    WCHAR *text = (WCHAR *)calloc((size_t)length + 1, sizeof(WCHAR));
    if (!text) return;
    GetWindowTextW(note->editor, text, length + 1);

    /* Build a mailto: URL with UTF-8 percent-encoding. */
    size_t capacity = (size_t)length * 9 + 512;
    WCHAR *url = (WCHAR *)calloc(capacity, sizeof(WCHAR));
    if (url) {
        wcscpy_s(url, capacity, L"mailto:?subject=");
        const WCHAR *parts[2] = { note->title, text };
        for (int part = 0; part < 2; ++part) {
            if (part == 1) wcscat_s(url, capacity, L"&body=");
            int bytes = WideCharToMultiByte(CP_UTF8, 0, parts[part], -1, NULL,
                                            0, NULL, NULL);
            char *utf8 = (char *)malloc((size_t)bytes);
            if (!utf8) continue;
            WideCharToMultiByte(CP_UTF8, 0, parts[part], -1, utf8, bytes, NULL,
                                NULL);
            for (int i = 0; i < bytes - 1; ++i) {
                WCHAR piece[8];
                unsigned char c = (unsigned char)utf8[i];
                if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                    (c >= '0' && c <= '9') || c == '-' || c == '_' ||
                    c == '.') {
                    piece[0] = c;
                    piece[1] = 0;
                } else {
                    swprintf_s(piece, _countof(piece), L"%%%02X", c);
                }
                wcscat_s(url, capacity, piece);
            }
            free(utf8);
        }
        ShellExecuteW(note->window, L"open", url, NULL, NULL, SW_SHOWNORMAL);
        free(url);
    }
    free(text);
}

/* ---- Checklists ------------------------------------------------------------ */
#define CHECK_OFF L'\x2610'
#define CHECK_ON L'\x2611'

static WCHAR CharAt(HWND editor, LONG index)
{
    WCHAR buffer[4] = { 0 };
    TEXTRANGEW range;
    range.chrg.cpMin = index;
    range.chrg.cpMax = index + 1;
    range.lpstrText = buffer;
    SendMessageW(editor, EM_GETTEXTRANGE, 0, (LPARAM)&range);
    return buffer[0];
}

static void SetLineStrike(HWND editor, LONG from, LONG to, BOOL strike)
{
    if (to <= from) return;
    CHARRANGE saved;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&saved);
    CHARRANGE range = { from, to };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&range);
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    format.dwMask = CFM_STRIKEOUT | CFM_COLOR;
    format.dwEffects = strike ? CFE_STRIKEOUT : 0;
    if (strike) {
        format.crTextColor = RGB(120, 120, 120);
    } else {
        format.dwEffects |= CFE_AUTOCOLOR;
    }
    SendMessageW(editor, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&format);
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&saved);
}

/* Flip the checkbox glyph at `index` and strike through the line's text. */
static void ToggleChecklistItemOn(HWND editor, LONG index);

static void ToggleChecklistItem(Note *note, LONG index)
{
    ToggleChecklistItemOn(note->editor, index);
}

static void ToggleChecklistItemOn(HWND editor, LONG index)
{
    WCHAR glyph = CharAt(editor, index);
    if (glyph != CHECK_OFF && glyph != CHECK_ON) return;
    BOOL now_checked = glyph == CHECK_OFF;
    LONG line = (LONG)SendMessageW(editor, EM_EXLINEFROMCHAR, 0, index);
    LONG line_start = (LONG)SendMessageW(editor, EM_LINEINDEX, line, 0);
    LONG line_length = (LONG)SendMessageW(editor, EM_LINELENGTH, line_start, 0);

    CHARRANGE saved;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&saved);
    CHARRANGE glyph_range = { index, index + 1 };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&glyph_range);
    WCHAR replacement[2] = { now_checked ? CHECK_ON : CHECK_OFF, 0 };
    SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)replacement);
    SetLineStrike(editor, index + 2, line_start + line_length, now_checked);
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&saved);
}

static void ToggleChecklistLinesOn(HWND editor);
static LONG CheckboxIndent(HWND editor, LONG start);
static void SetParagraphOffset(HWND editor, LONG position, LONG offset);

static void ToggleChecklistOnSelection(Note *note)
{
    ToggleChecklistLinesOn(note->editor);
    MarkNoteModified(note);
    ScheduleSave();
}

static void ToggleChecklistLinesOn(HWND editor)
{
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    LONG last_char = selection.cpMax > selection.cpMin ? selection.cpMax - 1
                                                       : selection.cpMax;
    LONG first_line = (LONG)SendMessageW(editor, EM_EXLINEFROMCHAR, 0,
                                         selection.cpMin);
    LONG last_line = (LONG)SendMessageW(editor, EM_EXLINEFROMCHAR, 0, last_char);
    for (LONG line = last_line; line >= first_line; --line) {
        LONG start = (LONG)SendMessageW(editor, EM_LINEINDEX, line, 0);
        if (start < 0) continue;
        /* only where a paragraph starts: a long line that wraps gets one box, not one per screen line */
        if (start > 0 && CharAt(editor, start - 1) != L'\r') continue;
        WCHAR first = CharAt(editor, start);
        CHARRANGE range = { start, start };
        if (first == CHECK_OFF || first == CHECK_ON) {
            LONG length = (LONG)SendMessageW(editor, EM_LINELENGTH, start, 0);
            SetLineStrike(editor, start, start + length, FALSE);
            range.cpMax = start + (CharAt(editor, start + 1) == L' ' ? 2 : 1);
            SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&range);
            SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)L"");
            SetParagraphOffset(editor, start, 0);
        } else {
            SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&range);
            SendMessageW(editor, EM_REPLACESEL, TRUE,
                         (LPARAM)L"\x2610 ");
            /* a long to-do wraps under its words, not under the box */
            SetParagraphOffset(editor, start, CheckboxIndent(editor, start));
        }
    }
}

/* ---- Bulk actions in the manager ------------------------------------------- */
static int CollectSelectedNotes(Note **notes, int capacity)
{
    int count = 0;
    int index = -1;
    while (count < capacity &&
           (index = ListView_GetNextItem(g_note_list, index, LVNI_SELECTED)) >= 0) {
        LVITEMW item = { 0 };
        item.mask = LVIF_PARAM;
        item.iItem = index;
        if (ListView_GetItem(g_note_list, &item) && item.lParam) {
            notes[count++] = (Note *)item.lParam;
        }
    }
    return count;
}

static void BulkSetHidden(Note **notes, int count, BOOL hidden)
{
    for (int i = 0; i < count; ++i) {
        Note *note = notes[i];
        if (note->sealed && !hidden) continue; /* locked: stays off the desktop */
        if (note->taskbar_mode && IsIconic(note->window)) {
            ShowWindow(note->window, SW_RESTORE);
        }
        note->hidden = hidden;
        ShowWindow(note->window, hidden ? SW_HIDE : SW_SHOWNOACTIVATE);
        MarkNoteModified(note);
    }
    ScheduleSave();
    RefreshNoteList();
}

static void BulkDelete(Note **notes, int count, HWND owner)
{
    if (count <= 0) return;
    BOOL all_trashed = TRUE;
    for (int i = 0; i < count; ++i) {
        if (!notes[i]->trashed_day) all_trashed = FALSE;
    }
    if (all_trashed) {
        DeleteForever(notes, count, owner); /* already in the Trash */
    } else {
        TrashNotes(notes, count);
    }
}

static void BulkSetTags(Note **notes, int count, HWND owner)
{
    if (count <= 0) return;
    WCHAR text[MAX_NOTE_TAGS_CHARS];
    wcscpy_s(text, _countof(text), notes[0]->tags[0] ? notes[0]->tags : L"");
    if (!PromptForText(owner, L"Tags for selected notes, e.g. Animal/Wild (- clears)",
                       text,
                       _countof(text))) {
        return;
    }
    if (wcscmp(text, L"-") == 0) text[0] = L'\0';
    for (int i = 0; i < count; ++i) {
        wcscpy_s(notes[i]->tags, _countof(notes[i]->tags), text);
        MarkNoteModified(notes[i]);
    }
    ScheduleSave();
    RefreshNoteList();
}

/* ---- Menu state --------------------------------------------------------------- */
static void UpdateMenuChecks(Note *note, HMENU menu)
{
    CheckMenuItem(menu, IDM_TOGGLE_STARTUP,
                  MF_BYCOMMAND | (IsStartupEnabled() ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(menu, IDM_TOGGLE_HOTKEYS,
                  MF_BYCOMMAND | (g_hotkeys_enabled ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(menu, IDM_TOGGLE_DARK,
                  MF_BYCOMMAND | (g_dark ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(menu, IDM_VIEW_NOTEBOOK,
                  MF_BYCOMMAND | (g_notebook_view ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(menu, IDM_VIEW_LIST,
                  MF_BYCOMMAND | (g_notebook_view ? MF_UNCHECKED : MF_CHECKED));
    if (!note) return;
    CheckMenuItem(menu, IDM_PIN_NOTE,
                  MF_BYCOMMAND | (NoteIsPinned(note) ? MF_CHECKED : MF_UNCHECKED));
    int percent = note->opacity > 0 ? note->opacity : 100;
    for (int i = 0; i < 7; ++i) {
        int value = 100 - i * 10;
        CheckMenuItem(menu, IDM_OPACITY_100 + i,
                      MF_BYCOMMAND | (value == percent ? MF_CHECKED : MF_UNCHECKED));
    }
    CheckMenuItem(menu, IDM_REMIND_DAILY,
                  MF_BYCOMMAND | (ALARM_KIND(note->alarm_repeat) == ALARM_REPEAT_DAILY
                                      ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(menu, IDM_REMIND_WEEKLY,
                  MF_BYCOMMAND | (ALARM_KIND(note->alarm_repeat) == ALARM_REPEAT_WEEKLY ||
                                          ALARM_KIND(note->alarm_repeat) == ALARM_REPEAT_DAYS
                                      ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(menu, IDM_ALWAYS_ON_TOP,
                  MF_BYCOMMAND | (note->topmost ? MF_CHECKED : MF_UNCHECKED));
    EnableMenuItem(menu, IDM_REMIND_CLEAR,
                   MF_BYCOMMAND | (NoteHasAlarm(note) ? MF_ENABLED : MF_GRAYED));
}

/* ---- Dark mode ------------------------------------------------------------- */
static HBRUSH g_dark_brush;   /* manager window background (any theme) */
static HBRUSH g_panel_brush;  /* list, edit and pane background */

typedef struct {
    COLORREF window;
    COLORREF panel;
    COLORREF text;
    COLORREF muted;
    COLORREF accent;
    COLORREF accent_tint;
} Palette;

static Palette CurrentPalette(void)
{
    Palette palette;
    if (g_dark) {
        palette.window = RGB(27, 28, 31);
        palette.panel = RGB(37, 38, 43);
        palette.text = RGB(236, 236, 238);
        palette.muted = RGB(150, 152, 160);
        palette.accent = RGB(110, 170, 235);
        palette.accent_tint = RGB(36, 54, 80);
    } else {
        palette.window = RGB(243, 244, 246);
        palette.panel = RGB(255, 255, 255);
        palette.text = RGB(27, 28, 31);
        palette.muted = RGB(104, 108, 118);
        palette.accent = RGB(16, 92, 176);
        palette.accent_tint = RGB(226, 238, 250);
    }
    return palette;
}

static void FillReminderColors(ReminderColors *colors)
{
    Palette palette = CurrentPalette();
    colors->dark = g_dark;
    colors->window = palette.window;
    colors->panel = palette.panel;
    colors->text = palette.text;
    colors->muted = palette.muted;
    colors->accent = palette.accent;
    colors->accent_tint = palette.accent_tint;
}

/* Where an emoji goes: the editor that had the cursor, and its note. */
static Note *g_emoji_note;
static HWND g_emoji_editor;

/* Put one emoji picture into an editor at the cursor, about as tall as a line of text. */
static BOOL InsertEmojiPicture(HWND editor, int index)
{
    const void *data = NULL;
    DWORD size = 0;
    if (!EmojiPng(index, &data, &size)) return FALSE;
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!memory) return FALSE;
    void *target = GlobalLock(memory);
    if (!target) {
        GlobalFree(memory);
        return FALSE;
    }
    memcpy(target, data, size);
    GlobalUnlock(memory);
    IStream *stream = NULL;
    if (CreateStreamOnHGlobal(memory, TRUE, &stream) != S_OK || !stream) {
        GlobalFree(memory);
        return FALSE;
    }
    HDC dc = GetDC(editor);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc) ReleaseDC(editor, dc);
    if (dpi <= 0) dpi = 96;
    LONG side = (LONG)(22.0 * 2540.0 / dpi); /* 22 px at 96 dpi, in 0.01 mm */
    RICHEDIT_IMAGE_PARAMETERS parameters = { 0 };
    parameters.xWidth = side;
    parameters.yHeight = side;
    parameters.Type = TA_BASELINE;
    parameters.pwszAlternateText = EmojiName(index);
    parameters.pIStream = stream;
    CHARRANGE before;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&before);
    LRESULT result = SendMessageW(editor, EM_INSERTIMAGE, 0, (LPARAM)&parameters);
    stream->lpVtbl->Release(stream);
    if (result == S_OK) {
        /* The cursor stays in front of a picture; move it after, so the next emoji follows. */
        CHARRANGE after = { before.cpMin + 1, before.cpMin + 1 };
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&after);
    }
    return result == S_OK;
}

static void EmojiChosen(void *context, int index)
{
    (void)context;
    HWND editor = g_emoji_editor;
    Note *note = g_emoji_note;
    if (!editor || !IsWindow(editor)) return;
    if (index == EMOJI_PANEL) {
        OpenEmojiPanel(editor);
        return;
    }
    SetFocus(editor);
    if (!InsertEmojiPicture(editor, index)) return;
    if (editor == g_pane_editor) {
        MarkPaneEdited();
    } else if (note && NoteExists(note)) {
        MarkNoteModified(note);
        ScheduleSave();
    }
}

static void OpenEmojiPicker(Note *note, HWND editor)
{
    if (!editor) return;
    g_emoji_note = note;
    g_emoji_editor = editor;
    ReminderColors colors;
    FillReminderColors(&colors);
    POINT at;
    GetCursorPos(&at);
    ShowEmojiPicker(GetAncestor(editor, GA_ROOT), at, &colors, EmojiChosen, NULL);
}

/* The code window: pick a language, type or paste, and the code goes into the note as a
 * coloured block on its own lines. Selected text is the starting code, and is replaced. */
static void OpenCodeDialog(Note *note, HWND editor)
{
    if (!note || !editor) return;
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    WCHAR *initial = NULL;
    LONG chosen = selection.cpMax - selection.cpMin;
    if (chosen > 0 && chosen < 200000) {
        initial = (WCHAR *)calloc((size_t)chosen + 1, sizeof(WCHAR));
        if (initial) {
            TEXTRANGEW range = { selection, initial };
            SendMessageW(editor, EM_GETTEXTRANGE, 0, (LPARAM)&range);
        }
    }
    ReminderColors colors;
    FillReminderColors(&colors);
    BOOL dark_code = IsDarkColor(note->color);
    int language = g_code_language;
    WCHAR *code = ShowCodeDialog(GetAncestor(editor, GA_ROOT), &colors, dark_code, initial, &language);
    free(initial);
    if (language != g_code_language) {
        g_code_language = language;
        WCHAR path[MAX_PATH];
        if (GetSettingsPath(path, _countof(path))) {
            WCHAR text[8];
            swprintf_s(text, _countof(text), L"%d", language);
            WritePrivateProfileStringW(L"Noted", L"CodeLanguage", text, path);
        }
    }
    if (!code) return;
    /* The page may show another note by now (a link in another window). */
    if (!IsWindow(editor) || !NoteExists(note) || note->sealed || (editor == g_pane_editor && note != g_pane_note)) {
        free(code);
        return;
    }
    SetFocus(editor);
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&selection);

    /* the block starts on its own line */
    BOOL need_break = FALSE;
    if (selection.cpMin > 0) {
        WCHAR before[2] = { 0 };
        CHARRANGE one = { selection.cpMin - 1, selection.cpMin };
        TEXTRANGEW range = { one, before };
        SendMessageW(editor, EM_GETTEXTRANGE, 0, (LPARAM)&range);
        need_break = before[0] != L'\r' && before[0] != L'\n';
    }
    size_t length = wcslen(code);
    WCHAR *text = (WCHAR *)calloc(length + 4, sizeof(WCHAR));
    if (!text) {
        free(code);
        return;
    }
    if (need_break) wcscat_s(text, length + 4, L"\r");
    wcscat_s(text, length + 4, code);
    wcscat_s(text, length + 4, L"\r");
    SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)text);
    CHARRANGE after;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&after);
    LONG code_end = after.cpMax - 1; /* before the closing line break */
    SuspendEditorUndo(editor, TRUE); /* one Ctrl+Z takes the whole block back */
    HighlightCode(editor, code_end - (LONG)length, code_end, language, dark_code);
    SuspendEditorUndo(editor, FALSE);
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&after);
    free(text);
    free(code);
    if (editor == g_pane_editor) {
        MarkPaneEdited();
    } else {
        MarkNoteModified(note);
        ScheduleSave();
    }
}

static BOOL IsDarkColor(COLORREF color)
{
    int luminance = (GetRValue(color) * 299 + GetGValue(color) * 587 +
                     GetBValue(color) * 114) / 1000;
    return luminance < 120;
}

static COLORREF ScaleColor(COLORREF color, int percent)
{
    int red = GetRValue(color) * percent / 100;
    int green = GetGValue(color) * percent / 100;
    int blue = GetBValue(color) * percent / 100;
    return RGB(red > 255 ? 255 : red, green > 255 ? 255 : green,
               blue > 255 ? 255 : blue);
}

/* Colour the title bar to match the window: the manager follows the app
 * palette, a note follows its own colour (slightly deeper). */
static void ApplyTitleBarTheme(HWND window)
{
    WCHAR class_name[40] = L"";
    GetClassNameW(window, class_name, _countof(class_name));
    COLORREF caption;
    if (wcscmp(class_name, NOTE_CLASS) == 0) {
        Note *note = (Note *)GetWindowLongPtrW(window, GWLP_USERDATA);
        caption = ScaleColor(note ? note->color : DEFAULT_NOTE_COLOR, 94);
    } else {
        caption = CurrentPalette().window;
    }
    BOOL dark = IsDarkColor(caption);
    COLORREF text = dark ? RGB(240, 240, 240) : RGB(32, 32, 32);
    DwmSetWindowAttribute(window, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */,
                          &dark, sizeof(dark));
    DwmSetWindowAttribute(window, 35 /* DWMWA_CAPTION_COLOR */, &caption,
                          sizeof(caption));
    DwmSetWindowAttribute(window, 34 /* DWMWA_BORDER_COLOR */, &caption,
                          sizeof(caption));
    DwmSetWindowAttribute(window, 36 /* DWMWA_TEXT_COLOR */, &text,
                          sizeof(text));
}

/* The Settings window follows the theme: dark background, light text, dark
 * controls and title bar. (Does nothing in the light theme.) */
static BOOL DarkDialogErase(HWND window, HDC dc)
{
    if (!g_dark) return FALSE;
    RECT area;
    GetClientRect(window, &area);
    HBRUSH brush = CreateSolidBrush(CurrentPalette().window);
    FillRect(dc, &area, brush);
    DeleteObject(brush);
    return TRUE;
}

static LRESULT DarkDialogColor(UINT message, HDC dc)
{
    if (!g_dark || !g_dark_brush || !g_panel_brush) return 0;
    Palette palette = CurrentPalette();
    SetTextColor(dc, palette.text);
    if (message == WM_CTLCOLORLISTBOX) {
        SetBkColor(dc, palette.panel);
        return (LRESULT)g_panel_brush;
    }
    SetBkColor(dc, palette.window);
    return (LRESULT)g_dark_brush;
}

static BOOL CALLBACK DarkenChild(HWND child, LPARAM unused)
{
    (void)unused;
    SetWindowTheme(child, L"DarkMode_Explorer", NULL);
    return TRUE;
}

static void DarkDialogControls(HWND window)
{
    ApplyTitleBarTheme(window);
    if (g_dark) EnumChildWindows(window, DarkenChild, 0);
}

/* Light text on dark notes, automatic text colour on light ones. */
static void ApplyEditorTextTone(Note *note)
{
    if (note && note->editor) ApplyToneTo(note->editor, note->color);
}

static void ApplyManagerTheme(void)
{
    if (!g_manager) return;
    ApplyTitleBarTheme(g_manager);
    NotedMainMenuSetDark(g_main_menu, g_dark);
    Palette palette = CurrentPalette();
    if (g_dark_brush) DeleteObject(g_dark_brush);
    if (g_panel_brush) DeleteObject(g_panel_brush);
    g_dark_brush = CreateSolidBrush(palette.window);
    g_panel_brush = CreateSolidBrush(palette.panel);
    if (g_note_list) {
        ListView_SetExtendedListViewStyle(
            g_note_list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
        SetWindowTheme(g_note_list, g_dark ? L"DarkMode_Explorer" : NULL, NULL);
        HWND header = ListView_GetHeader(g_note_list);
        if (header) {
            SetWindowTheme(header, g_dark ? L"DarkMode_Explorer" : L"Explorer",
                           NULL);
        }
        ListView_SetBkColor(g_note_list, palette.panel);
        ListView_SetTextBkColor(g_note_list, palette.panel);
        ListView_SetTextColor(g_note_list, palette.text);
    }
    if (g_search_edit) {
        SetWindowTheme(g_search_edit, g_dark ? L"DarkMode_CFD" : L"Explorer",
                       NULL);
    }
    if (g_pane_title) {
        SetWindowTheme(g_pane_title, g_dark ? L"DarkMode_CFD" : L"Explorer",
                       NULL);
    }
    if (g_pane_tagbox) {
        SetWindowTheme(g_pane_tagbox, g_dark ? L"DarkMode_CFD" : L"Explorer",
                       NULL);
    }
    if (g_pane_branch) {
        SetWindowTheme(g_pane_branch, g_dark ? L"DarkMode_CFD" : L"Explorer",
                       NULL);
    }
    if (g_add_page) {
        SetWindowTheme(g_add_page, g_dark ? L"DarkMode_Explorer" : L"Explorer", NULL);
    }
    HWND buttons[] = { g_pane_popout, g_pane_pin, g_pane_code, g_pane_copy,
                       g_pane_tags };
    for (size_t i = 0; i < _countof(buttons); ++i) {
        if (buttons[i]) {
            SetWindowTheme(buttons[i], g_dark ? L"DarkMode_Explorer" : L"Explorer",
                           NULL);
        }
    }
    if (g_section_list) {
        SetWindowTheme(g_section_list, g_dark ? L"DarkMode_Explorer" : L"Explorer",
                       NULL);
        TreeView_SetBkColor(g_section_list, palette.window);
        TreeView_SetTextColor(g_section_list, palette.text);
        InvalidateRect(g_section_list, NULL, TRUE);
    }
    RedrawWindow(g_manager, NULL, NULL,
                 RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
}

static void ApplyThemeEverywhere(void)
{
    ApplyManagerTheme();
    for (Note *note = g_notes; note; note = note->next) {
        if (note->window) {
            ApplyTitleBarTheme(note->window);
            RedrawWindow(note->window, NULL, NULL,
                         RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
        }
    }
}

/* Problem reports. Noted sends nothing by itself: the person reads what the report says,
 * and only then does their browser open GitHub with it filled in. They press Submit there. */
static void OfferProblemReport(HWND owner, BOOL after_crash)
{
    WCHAR report[3200], message[4000];
    CrashReportText(report, _countof(report), TRUE);
    BOOL has_crash = CrashReportPending();
    if (after_crash && !has_crash) return;
    swprintf_s(message, _countof(message),
               has_crash
                   ? L"Noted closed unexpectedly last time.\n\nA small technical report was saved. It has no notes, titles or file names in it, only what went wrong and where:\n\n%s\nDo you want to send it? Your browser opens GitHub with the report filled in. Nothing is sent until you press Submit there, and you need a free GitHub account.\n\nIf you choose No, the report is deleted."
                   : L"This opens GitHub in your browser with a bug report started for you. It only has these details, and no notes:\n\n%s\nNothing is sent until you press Submit on GitHub, and you need a free GitHub account.\n\nOpen it now?",
               report);
    if (MessageBoxW(owner, message, APP_TITLE,
                    MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND) != IDYES) {
        if (has_crash) CrashReportDiscard();
        return;
    }
    if (CrashReportOpenBug(TRUE)) {
        CrashReportDiscard();
    } else {
        MessageBoxW(owner, L"Noted could not open your web browser. You can report the problem at github.com/Apofisy/Noted/issues",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
    }
}

static void HandleCommand(HWND owner, UINT command)
{
    Note *current = g_active_note;
    if (current && current->window != owner) {
        current = NULL;
    }
    if (!current && owner != g_manager) {
        current = (Note *)GetWindowLongPtrW(owner, GWLP_USERDATA);
    }
    if (!current && g_command_note) current = g_command_note;

    if (command >= IDM_SWATCH_NOTE && command < IDM_SWATCH_NOTE + COLOR_GRID) {
        SetNoteColor(current, kPaperColors[command - IDM_SWATCH_NOTE]);
        return;
    }

    switch (command) {
    case IDM_NEW_NOTE:
        if (owner == g_manager && g_notebook_view) CreateNoteInManager();
        else CreateNote(NULL);
        break;
    case IDM_VIEW_NOTEBOOK:
        SetManagerViewMode(TRUE);
        break;
    case IDM_VIEW_LIST:
        SetManagerViewMode(FALSE);
        break;
    case IDM_FIND_IN_NOTE:
    case IDM_REPLACE_IN_NOTE:
    case IDM_PRINT_NOTE:
    case IDM_INSERT_TABLE: {
        Note *typing = NULL;
        HWND editor = FocusedNoteEditor(&typing);
        if (!editor && owner != g_manager && current && NoteExists(current) && current->window == owner) {
            typing = current; /* the menu of a note on the desktop */
            editor = current->editor;
        } else if (!editor && command != IDM_FIND_IN_NOTE && owner == g_manager) {
            /* from the ribbon: the open page (or the one selected note) */
            typing = RibbonTextNote();
            editor = RibbonTextEditor();
        }
        if (!editor || !typing) {
            if (command == IDM_FIND_IN_NOTE && g_search_edit) {
                if (!IsWindowVisible(g_manager)) ShowManagerFromTray();
                SetFocus(g_search_edit);
                SendMessageW(g_search_edit, EM_SETSEL, 0, -1);
            }
            break;
        }
        if (command == IDM_PRINT_NOTE) {
            if (editor == g_pane_editor) FlushPaneToNote();
            WCHAR shown[MAX_NOTE_TITLE_CHARS + 8];
            NoteShownTitle(typing, shown, _countof(shown));
            PrintNoteEditor(GetAncestor(editor, GA_ROOT), editor, shown);
        } else if (command == IDM_INSERT_TABLE) {
            if (typing->sealed) break;
            ShowTableMenu(GetAncestor(editor, GA_ROOT), editor, owner != g_manager);
            FindEditorChanged(editor);
        } else if (!typing->sealed || command == IDM_FIND_IN_NOTE) {
            OpenFindInNote(editor, command == IDM_REPLACE_IN_NOTE && !typing->sealed);
        }
        break;
    }
    case IDM_FOCUS_SEARCH:
        if (g_search_edit) {
            if (!IsWindowVisible(g_manager)) ShowManagerFromTray();
            SetFocus(g_search_edit);
            SendMessageW(g_search_edit, EM_SETSEL, 0, -1);
        }
        break;
    case IDM_CODE_BLOCK:
        if (owner == g_manager && g_pane_editor && GetFocus() == g_pane_editor &&
            g_pane_note) {
            OpenCodeDialog(g_pane_note, g_pane_editor);
        } else if (current) {
            OpenCodeDialog(current, current->editor);
        }
        break;
    case IDM_PIN_NOTE:
        if (current) {
            if (owner == g_manager) {
                TogglePinnedTag(current); /* in the list that is open */
            } else {
                /* From the desktop note there is no list: pin or unpin it in all of them. */
                if (current->pins) {
                    current->pins = 0;
                } else {
                    current->pins = PIN_FLAT | PIN_GROUP | PIN_BRANCH;
                    current->pin_seq = NextPinSeq();
                    current->pin_slot = 0;
                }
                ScheduleSave();
            }
            RefreshNoteList();
        }
        break;
    case IDM_SAVE:
        KillTimer(g_manager, ID_SAVE_TIMER);
        SaveAllNotes(owner, TRUE);
        break;
    case IDM_EXIT:
        if (!g_restart_wanted) UpdateUiUserExit();
        if (g_manager) SendMessageW(g_manager, WM_NOTED_EXIT, 0, 0);
        break;
    /* The accelerator table sends the clipboard and undo shortcuts here for
     * every window. In a note they go to its editor; in the manager they go to
     * whichever text box has the keyboard focus (the pane, title or search). */
    case IDM_UNDO:
    case IDM_REDO:
    case IDM_CUT:
    case IDM_COPY:
    case IDM_PASTE:
    case IDM_PASTE_PLAIN:
    case IDM_SELECT_ALL: {
        HWND target = current ? current->editor : NULL;
        if (!target && owner == g_manager) {
            HWND focus = GetFocus();
            if (focus && (focus == g_pane_editor || focus == g_pane_title ||
                          focus == g_search_edit)) {
                target = focus;
            }
        }
        if (!target) break;
        switch (command) {
        case IDM_UNDO:
        case IDM_REDO: {
            /* A shape change that was the last thing done is undone first; otherwise the text. */
            Note *shape_note = current && target == current->editor ? current
                               : (target == g_pane_editor ? g_pane_note : NULL);
            if (shape_note && NoteExists(shape_note) &&
                ShapesUndo(shape_note->shapes, command == IDM_REDO, target)) {
                ShapesChanged(shape_note, target);
                break;
            }
            SendMessageW(target, command == IDM_UNDO ? EM_UNDO : EM_REDO, 0, 0);
            break;
        }
        case IDM_CUT:
            SendMessageW(target, WM_CUT, 0, 0);
            break;
        case IDM_COPY:
            SendMessageW(target, WM_COPY, 0, 0);
            break;
        case IDM_PASTE:
            SendMessageW(target, WM_PASTE, 0, 0);
            break;
        case IDM_PASTE_PLAIN:
            if (current) {
                PastePlainAtCursor(current);
            } else if (target == g_pane_editor) {
                SendMessageW(target, EM_PASTESPECIAL, CF_UNICODETEXT, 0);
            } else {
                SendMessageW(target, WM_PASTE, 0, 0);
            }
            break;
        default:
            SendMessageW(target, EM_SETSEL, 0, -1);
            break;
        }
        break;
    }
    case IDM_CLOSE_NOTE:
        HideNote(current);
        break;
    case IDM_DELETE_NOTE:
        DeleteNote(current, owner);
        break;
    case IDM_RENAME_NOTE:
        RenameNote(current, owner);
        break;
    case IDM_ALWAYS_ON_TOP:
        if (current) {
            current->topmost = !current->topmost;
            CheckMenuItem(current->menu, IDM_ALWAYS_ON_TOP,
                          MF_BYCOMMAND |
                          (current->topmost ? MF_CHECKED : MF_UNCHECKED));
            SetWindowPos(current->window,
                         current->topmost ? HWND_TOPMOST : HWND_NOTOPMOST,
                         0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            MarkNoteModified(current);
            ScheduleSave();
            RefreshNoteButtons(current);
        }
        break;
    case IDM_ROLL_UP:
        if (current) {
            SetNoteRolled(current, !current->rolled);
            RefreshNoteButtons(current);
        }
        break;
    case IDM_COLOR_CREAM:
        SetNoteColor(current, DEFAULT_NOTE_COLOR);
        break;
    case IDM_COLOR_NONE:
        SetNoteColor(current, DEFAULT_NOTE_COLOR);
        break;
    case IDM_COLOR_BLUE:
        SetNoteColor(current, RGB(214, 235, 255));
        break;
    case IDM_COLOR_GREEN:
        SetNoteColor(current, RGB(220, 245, 220));
        break;
    case IDM_COLOR_PINK:
        SetNoteColor(current, RGB(255, 225, 235));
        break;
    case IDM_COLOR_CUSTOM:
        if (current) ChooseEditorColor(current, FALSE, TRUE);
        break;
    case IDM_SHOW_ALL:
        for (Note *item = g_notes; item; item = item->next) {
            if (item->sealed || item->trashed_day) continue; /* locked and deleted notes stay off the desktop */
            if (item->hidden) MarkNoteModified(item);
            item->hidden = FALSE;
            ShowWindow(item->window, SW_SHOWNOACTIVATE);
        }
        ScheduleSave();
        break;
    case IDM_HIDE_ALL:
        for (Note *item = g_notes; item; item = item->next) {
            if (item->trashed_day) continue;
            if (!item->hidden) MarkNoteModified(item);
            item->hidden = TRUE;
            ShowWindow(item->window, SW_HIDE);
        }
        ScheduleSave();
        break;
    case IDM_BACKUP_NOW:
        if (g_dirty) SaveAllNotes(owner, TRUE);
        BOOL made = CreateBackup();
        if (made && g_backup_missing[0]) {
            WCHAR incomplete[320];
            swprintf_s(incomplete, _countof(incomplete),
                       L"The notes were backed up, but these could not be copied: %s", g_backup_missing);
            MessageBoxW(owner, incomplete, APP_TITLE, MB_OK | MB_ICONWARNING);
        } else if (made) {
            MessageBoxW(owner, L"Backup created in the Backups folder.",
                        APP_TITLE, MB_OK | MB_ICONINFORMATION);
        } else {
            MessageBoxW(owner, L"Noted could not create a backup.", APP_TITLE,
                        MB_OK | MB_ICONERROR);
        }
        break;
    case IDM_RESTORE_BACKUP:
        RestoreFromBackup(g_manager ? g_manager : owner);
        break;
    case IDM_OPEN_BACKUPS: {
        WCHAR folder[MAX_PATH];
        if (GetBackupFolder(folder, _countof(folder))) {
            ShellExecuteW(owner, L"open", folder, NULL, NULL, SW_SHOWNORMAL);
        }
        break;
    }
    case IDM_TOGGLE_STARTUP:
        SetStartupEnabled(owner, !IsStartupEnabled());
        break;
    case IDM_TOGGLE_HOTKEYS:
        g_hotkeys_enabled = !g_hotkeys_enabled;
        SaveSettings();
        ApplyHotkeys();
        break;
    case IDM_TOGGLE_DARK:
        g_theme_setting = g_dark ? 1 : 2;
        SaveSettings();
        UpdateDarkMode();
        ApplyThemeEverywhere();
        break;
    case IDM_EXPORT_NOTE:
        ExportNote(current, owner);
        break;
    case IDM_IMPORT_NOTE:
        ImportNote(owner);
        break;
    case IDM_IMPORT_ONENOTE:
        ImportFromOneNote(owner);
        break;
    case IDM_EMAIL_NOTE:
        EmailNote(current);
        break;
    case IDM_TAGS:
        EditNoteTags(current, owner);
        break;
    case IDM_HISTORY:
        ShowVersionHistory(owner, current);
        break;
    case IDM_CHECKLIST:
        if (owner == g_manager && g_pane_editor && GetFocus() == g_pane_editor) {
            ToggleChecklistLinesOn(g_pane_editor);
        } else if (current) {
            ToggleChecklistOnSelection(current);
        }
        break;
    case IDM_OPACITY_100:
    case IDM_OPACITY_90:
    case IDM_OPACITY_80:
    case IDM_OPACITY_70:
    case IDM_OPACITY_60:
    case IDM_OPACITY_50:
    case IDM_OPACITY_40:
        SetNoteOpacity(current, 100 - (int)(command - IDM_OPACITY_100) * 10);
        break;
    case IDM_REMIND_10M:
        if (current) {
            SetNoteAlarm(current, NowValue() + 10 * 60 * FILETIME_SECOND,
                         current->alarm_repeat);
        }
        break;
    case IDM_REMIND_1H:
        if (current) {
            SetNoteAlarm(current, NowValue() + 60 * 60 * FILETIME_SECOND,
                         current->alarm_repeat);
        }
        break;
    case IDM_REMIND_TOMORROW:
        if (current) SetReminderTomorrow(current);
        break;
    case IDM_REMIND_CUSTOM:
        if (current) SetReminderCustom(current, owner);
        break;
    case IDM_REMIND_DAILY:
    case IDM_REMIND_WEEKLY:
        if (current) {
            int want = command == IDM_REMIND_DAILY ? ALARM_REPEAT_DAILY : ALARM_REPEAT_WEEKLY;
            int kind = ALARM_KIND(current->alarm_repeat);
            BOOL already = kind == want || (want == ALARM_REPEAT_WEEKLY && kind == ALARM_REPEAT_DAYS);
            if (NoteHasAlarm(current) && already) {
                /* A second click turns the repeat off. */
                current->alarm_repeat = ALARM_REPEAT_NONE;
                MarkNoteModified(current);
                ScheduleSave();
                RefreshNoteList();
            } else {
                /* Choose the day and the time (the picker starts on this repeat). */
                ChooseReminder(current, owner,
                               want == ALARM_REPEAT_DAILY ? REMINDER_DAILY : REMINDER_WEEKLY);
            }
        }
        break;
    case IDM_REMIND_CLEAR:
        if (current) SetNoteAlarm(current, 0, ALARM_REPEAT_NONE);
        break;
    case IDM_COLOR_DARK:
        SetNoteColor(current, RGB(45, 47, 53));
        break;
    case IDM_LEARN_NOTED:
        /* The website is updated on its own, so what this shows can improve without a new Noted. */
        if ((INT_PTR)ShellExecuteW(owner, L"open", L"https://apofisy.github.io/Noted/help/introducing-noted.html",
                                   NULL, NULL, SW_SHOWNORMAL) <= 32) {
            MessageBoxW(owner, L"Noted could not open your web browser. You can find the introduction at apofisy.github.io/Noted",
                        APP_TITLE, MB_OK | MB_ICONINFORMATION);
        }
        break;
    case IDM_REPORT_PROBLEM:
        OfferProblemReport(owner, FALSE);
        break;
    case IDM_SUGGEST_IDEA:
        if (!CrashReportOpenIdea()) {
            MessageBoxW(owner, L"Noted could not open your web browser. You can report the problem at github.com/Apofisy/Noted/issues",
                        APP_TITLE, MB_OK | MB_ICONINFORMATION);
        }
        break;
    case IDM_ABOUT: {
        WCHAR about[1024];
        /* the version goes in as a value, so that the text around it can be translated */
        swprintf_s(about, _countof(about),
                    L"Noted %s\nA desktop sticky-notes and notebook app written in C.\n"
                    L"Made by - Apofisy -\n"
                    L"Built with AI: the code was written by Claude (Anthropic).\n\n"
                    L"Global hotkeys (when switched on under File):\n"
                    L"  Ctrl+Alt+N  new note\n"
                    L"  Ctrl+Alt+H  show or hide all notes",
                    NOTED_VERSION_TEXT);
        MessageBoxW(owner, about, APP_TITLE, MB_OK | MB_ICONINFORMATION);
        break;
    }
    default:
        break;
    }
}

/* ---- Pencil scrollbar -------------------------------------------------
 * A custom scrollbar drawn as a pencil that "writes" a line down the right
 * edge of the note. The RichEdit has no native scrollbar; this window reads
 * its scroll position and drives it through EM_GETSCROLLPOS/EM_SETSCROLLPOS.
 */
typedef struct {
    INT X;
    INT Y;
} PencilPoint;

#define PENCIL_MIN_LENGTH 64

#define PENCIL_BOTTOM_PADDING 4

/* Height in pixels of the last visual line, estimated from the distance to
 * the line before it, or from the default font when there is only one. */
static int EstimateLastLineHeight(Note *note, int lines, int last_top)
{
    if (lines >= 2) {
        POINT previous = { 0, 0 };
        LRESULT index = SendMessageW(note->editor, EM_LINEINDEX,
                                     (WPARAM)(lines - 2), 0);
        SendMessageW(note->editor, EM_POSFROMCHAR, (WPARAM)&previous,
                     (LPARAM)index);
        int pos_delta = last_top - previous.y;
        if (pos_delta > 0) return pos_delta;
    }
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    SendMessageW(note->editor, EM_GETCHARFORMAT, SCF_DEFAULT,
                 (LPARAM)&format);
    HDC screen = GetDC(NULL);
    int dpi = screen ? GetDeviceCaps(screen, LOGPIXELSY) : 96;
    if (screen) ReleaseDC(NULL, screen);
    int height = MulDiv((int)format.yHeight, dpi, 1440) * 12 / 10;
    return height > 8 ? height : 16;
}

/* Largest useful scroll position: the last line sits at the bottom edge. */
static int ComputeMaxScroll(Note *note, int lines, int absolute_last_top,
                            int last_top_in_view, int page, int picture_height)
{
    int line_height = EstimateLastLineHeight(note, lines, last_top_in_view);
    if (picture_height > line_height) line_height = picture_height; /* a picture on the last line */
    int content = absolute_last_top + line_height + PENCIL_BOTTOM_PADDING;
    int max = content - page;
    return max > 0 ? max : 0;
}

static void PencilGeometry(const Note *note, int bar_height,
                           int *top, int *length)
{
    int page = note->scroll_page > 0 ? note->scroll_page : bar_height;
    int total = page + (note->scroll_max > 0 ? note->scroll_max : 0);
    int len = total > 0 ? (int)((long long)bar_height * page / total) : 0;
    if (len < PENCIL_MIN_LENGTH) len = PENCIL_MIN_LENGTH;
    if (len > bar_height) len = bar_height;
    int pos = note->scroll_pos;
    if (pos < 0) pos = 0;
    if (pos > note->scroll_max) pos = note->scroll_max;
    int span = bar_height - len;
    *length = len;
    *top = note->scroll_max > 0
               ? (int)((long long)span * pos / note->scroll_max) : 0;
}

/* Place the pencil window against the right edge of the note at its current
 * animated width. It overlays the editor, so growing never reflows text. */
static void PositionPencilBar(Note *note)
{
    if (!note || !note->scrollbar || !note->window) return;
    RECT client;
    if (!GetClientRect(note->window, &client)) return;
    int width = note->scroll_width;
    if (width < PENCIL_BAR_MIN_WIDTH) width = PENCIL_BAR_MIN_WIDTH;
    if (width > PENCIL_BAR_WIDTH) width = PENCIL_BAR_WIDTH;
    note->scroll_width = width;
    int x = client.right - width;
    if (x < 0) x = 0;
    SetWindowPos(note->scrollbar, HWND_TOP, x, 0, client.right - x,
                 client.bottom - client.top, SWP_NOACTIVATE);
}

static void SyncPencilScrollbar(Note *note, BOOL force)
{
    if (!note || !note->scrollbar || !note->editor || note->rolled ||
        note->scroll_dragging) {
        return;
    }
    RECT client;
    if (!GetClientRect(note->editor, &client)) return;
    int page = client.bottom - client.top;

    POINT scroll = { 0, 0 };
    SendMessageW(note->editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    int pos = scroll.y;

    int lines = (int)SendMessageW(note->editor, EM_GETLINECOUNT, 0, 0);
    if (lines < 1) lines = 1;
    POINT last = { 0, 0 };
    LRESULT index = SendMessageW(note->editor, EM_LINEINDEX,
                                 (WPARAM)(lines - 1), 0);
    SendMessageW(note->editor, EM_POSFROMCHAR, (WPARAM)&last, (LPARAM)index);
    int absolute = last.y + pos;

    BOOL content_changed = force || lines != note->scroll_lines ||
                           absolute != note->scroll_abs ||
                           page != note->scroll_page;
    int max = note->scroll_max;
    /* The editor knows how tall its content is, pictures included. The last line's text height
     * alone misses a tall picture on the last line, so the larger of the two is used. */
    SCROLLINFO range = { sizeof(range), SIF_RANGE | SIF_PAGE, 0, 0, 0, 0, 0 };
    int native_max = 0;
    /* nPage stays 0 until the editor has really filled the range in (without a native scrollbar it
     * usually never does), and the untouched 0..100 must not be read as 100 pixels of note. */
    if (GetScrollInfo(note->editor, SB_VERT, &range) && range.nPage > 0 && range.nMax > 0) {
        native_max = range.nMax - (int)range.nPage + 1;
        if (native_max < 0) native_max = 0;
    }
    GETTEXTLENGTHEX length_query = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    LONG text_length = (LONG)SendMessageW(note->editor, EM_GETTEXTLENGTHEX, (WPARAM)&length_query, 0);
    if (content_changed || native_max != note->scroll_native || text_length != note->scroll_length) {
        note->scroll_length = text_length;
        /* The height of the tallest picture on the last line (pictures are objects in the text). */
        int picture_height = 0;
        IRichEditOle *objects = NULL;
        if (SendMessageW(note->editor, EM_GETOLEINTERFACE, 0, (LPARAM)&objects) && objects) {
            LONG object_count = objects->lpVtbl->GetObjectCount(objects);
            HDC screen = GetDC(NULL);
            int dpi = screen ? GetDeviceCaps(screen, LOGPIXELSY) : 96;
            if (screen) ReleaseDC(NULL, screen);
            for (LONG i = 0; i < object_count; ++i) {
                REOBJECT object = { 0 };
                object.cbStruct = sizeof(object);
                if (FAILED(objects->lpVtbl->GetObject(objects, i, &object, REO_GETOBJ_NO_INTERFACES))) continue;
                if (object.cp < (LONG)index) continue;
                int h = MulDiv((int)object.sizel.cy, dpi, 2540);
                if (h > picture_height) picture_height = h;
            }
            objects->lpVtbl->Release(objects);
        }
        max = ComputeMaxScroll(note, lines, absolute, last.y, page, picture_height);
        if (native_max > 0 && native_max + PENCIL_BOTTOM_PADDING > max) max = native_max + PENCIL_BOTTOM_PADDING;
        int real_end = pos + EditorLastLineBottom(note->editor, last.y) + 8 - page;
        if (real_end > max) max = real_end;
        /* Ask the editor where its real end is: scroll as far as it allows, read where it stopped,
         * and go back. This counts pictures however they were put into the note. */
        static BOOL measuring;
        if (!measuring) {
            measuring = TRUE;
            POINT keep = { 0, pos };
            POINT reached = { 0, 0 };
            SendMessageW(note->editor, WM_SETREDRAW, FALSE, 0);
            /* "scroll to the bottom" stops exactly where the wheel and the keys stop; setting a
             * huge position instead would be allowed to go a little further than they can */
            SendMessageW(note->editor, WM_VSCROLL, MAKEWPARAM(SB_BOTTOM, 0), 0);
            SendMessageW(note->editor, EM_GETSCROLLPOS, 0, (LPARAM)&reached);
            SendMessageW(note->editor, EM_SETSCROLLPOS, 0, (LPARAM)&keep);
            SendMessageW(note->editor, WM_SETREDRAW, TRUE, 0);
            /* Anything that changed while redrawing was off (text re-wrapped after a resize) was
             * never marked for painting: without this the old layout stays on screen. */
            InvalidateRect(note->editor, NULL, FALSE);
            if (reached.y > max + 24) max = reached.y; /* a picture the estimate did not see: the editor knows the end */
            measuring = FALSE;
        }
        note->scroll_lines = lines;
        note->scroll_abs = absolute;
        note->scroll_native = native_max;
        content_changed = TRUE;
    }
    if (pos > max) {
        /* Wheel or keyboard scrolled past the end: pull the view back. */
        POINT target = { 0, max };
        SendMessageW(note->editor, EM_SETSCROLLPOS, 0, (LPARAM)&target);
        pos = max;
    }

    /* Show the pencil strip only while there is something to scroll. The
     * editor stays full width; a right margin keeps text clear of the pencil.
     * More margin never removes an overflow, so this cannot flip-flop. */
    BOOL needed = max > 0;
    if (needed != note->scroll_active) {
        note->scroll_active = needed;
        SendMessageW(note->editor, EM_SETMARGINS, EC_RIGHTMARGIN,
                     MAKELONG(0, needed ? PENCIL_BAR_MIN_WIDTH : 0));
        if (needed) {
            if (note->scroll_width < PENCIL_BAR_MIN_WIDTH) {
                note->scroll_width = PENCIL_BAR_MIN_WIDTH;
            }
            PositionPencilBar(note);
        }
        ShowWindow(note->scrollbar, needed ? SW_SHOWNA : SW_HIDE);
        note->scroll_lines = 0; /* force a fresh measurement next tick */
    }

    if (content_changed || pos != note->scroll_pos || max != note->scroll_max ||
        page != note->scroll_page || note->color != note->scroll_color) {
        note->scroll_pos = pos;
        note->scroll_max = max;
        note->scroll_page = page;
        note->scroll_color = note->color;
        InvalidateRect(note->scrollbar, NULL, FALSE);
    }
}

static void PencilFill(GpGraphics *graphics, ARGB color,
                       int x, int y, int width, int height)
{
    if (width <= 0 || height <= 0) return;
    GpSolidFill *fill = NULL;
    if (GdipCreateSolidFill(color, &fill) != Ok || !fill) return;
    GdipFillRectangleI(graphics, (GpBrush *)fill, x, y, width, height);
    GdipDeleteBrush((GpBrush *)fill);
}

static void PencilPolygon(GpGraphics *graphics, ARGB color,
                          const PencilPoint *points, int count)
{
    GpSolidFill *fill = NULL;
    if (GdipCreateSolidFill(color, &fill) != Ok || !fill) return;
    GdipFillPolygonI(graphics, (GpBrush *)fill, points, count,
                     FillModeAlternate);
    GdipDeleteBrush((GpBrush *)fill);
}

static void PencilLine(GpGraphics *graphics, ARGB color, REAL width,
                       int x1, int y1, int x2, int y2)
{
    GpPen *pen = NULL;
    if (GdipCreatePen1(color, width, UnitPixel, &pen) != Ok || !pen) return;
    GdipDrawLineI(graphics, pen, x1, y1, x2, y2);
    GdipDeletePen(pen);
}

static void DrawPencil(GpGraphics *graphics, int cx, int top, int length,
                       int hw, BOOL lit)
{
    int bottom = top + length;
    int eraser_h = hw * 3 / 2;
    int ferrule_h = hw;
    int cone_h = (hw * 13 + 3) / 6;
    int eraser_end = top + eraser_h;
    int ferrule_end = eraser_end + ferrule_h;
    int cone_top = bottom - cone_h;
    int round = hw >= 5 ? 3 : 1;
    int lead_h = hw >= 5 ? 5 : 3;

    ARGB yellow = lit ? 0xFFFFD84A : 0xFFF5C21B;
    ARGB yellow_dark = lit ? 0xFFE9B422 : 0xFFD9A410;
    ARGB yellow_light = 0xFFFFEB99;

    /* Rounded eraser: a rectangle with the two top corners clipped. */
    PencilPoint eraser_shape[] = {
        { cx - hw, eraser_end }, { cx - hw, top + round },
        { cx - hw + round, top }, { cx + hw - round, top },
        { cx + hw, top + round }, { cx + hw, eraser_end }
    };
    PencilPolygon(graphics, 0xFFE98A96, eraser_shape, 6);
    if (hw >= 5) PencilFill(graphics, 0xFFF3B3BB, cx - hw + 1, top + 3, 2, 5);

    PencilFill(graphics, 0xFFC9CED4, cx - hw, eraser_end, 2 * hw,
               ferrule_end - eraser_end);
    if (hw >= 5) {
        PencilFill(graphics, 0xFF8E949B, cx - hw, eraser_end + 2, 2 * hw, 1);
        PencilFill(graphics, 0xFF8E949B, cx - hw, eraser_end + 4, 2 * hw, 1);
    } else {
        PencilFill(graphics, 0xFF8E949B, cx - hw, eraser_end + 1, 2 * hw, 1);
    }

    PencilFill(graphics, yellow, cx - hw, ferrule_end, 2 * hw,
               cone_top - ferrule_end);
    PencilFill(graphics, yellow_dark, cx + 1, ferrule_end, hw - 1,
               cone_top - ferrule_end);
    PencilFill(graphics, yellow_light, cx - hw + 1, ferrule_end, 2,
               cone_top - ferrule_end);

    PencilPoint cone[] = {
        { cx - hw, cone_top }, { cx + hw, cone_top }, { cx, bottom }
    };
    PencilPolygon(graphics, 0xFFEBCB9C, cone, 3);
    PencilPoint cone_shade[] = {
        { cx + 1, cone_top }, { cx + hw, cone_top }, { cx, bottom }
    };
    PencilPolygon(graphics, 0xFFD7AE78, cone_shade, 3);
    int lead_half = hw >= 5 ? 2 : 1;
    PencilPoint lead[] = {
        { cx - lead_half, bottom - lead_h }, { cx + lead_half, bottom - lead_h },
        { cx, bottom }
    };
    PencilPolygon(graphics, 0xFF3A3D42, lead, 3);
}

static void PaintPencilScrollbar(HWND window, Note *note, HDC dc)
{
    RECT client;
    GetClientRect(window, &client);
    int width = client.right - client.left;
    int height = client.bottom - client.top;

    HDC memory = CreateCompatibleDC(dc);
    HBITMAP bitmap = memory ? CreateCompatibleBitmap(dc, width, height) : NULL;
    if (memory && bitmap) {
        HGDIOBJ old = SelectObject(memory, bitmap);
        HBRUSH background = CreateSolidBrush(note ? note->color : RGB(255, 255, 255));
        FillRect(memory, &client, background);
        DeleteObject(background);

        GpGraphics *graphics = NULL;
        if (note && GdipCreateFromHDC(memory, &graphics) == Ok && graphics) {
            GdipSetSmoothingMode(graphics, SmoothingModeAntiAlias);
            int cx = width / 2;
            if (note->scroll_max > 0) {
                int top, length;
                PencilGeometry(note, height, &top, &length);
                if (top > 2) PencilLine(graphics, 0x22000000, 1.0f, cx, 2, cx, top);
                if (top + length < height - 2) {
                    PencilLine(graphics, 0x99444444, 1.5f, cx, top + length, cx, height - 2);
                }
                int hw = 3 + (width - PENCIL_BAR_MIN_WIDTH) * 3 /
                                 (PENCIL_BAR_WIDTH - PENCIL_BAR_MIN_WIDTH);
                if (hw < 3) hw = 3;
                if (hw > 6) hw = 6;
                DrawPencil(graphics, cx, top, length, hw,
                           note->scroll_over_thumb || note->scroll_dragging);
            }
            GdipDeleteGraphics(graphics);
        }
        BitBlt(dc, 0, 0, width, height, memory, 0, 0, SRCCOPY);
        SelectObject(memory, old);
    }
    if (bitmap) DeleteObject(bitmap);
    if (memory) DeleteDC(memory);
}

static void DragPencilTo(Note *note, int mouse_y)
{
    RECT client;
    if (!GetClientRect(note->scrollbar, &client)) return;
    int height = client.bottom - client.top;
    int top, length;
    PencilGeometry(note, height, &top, &length);
    int span = height - length;
    int new_top = mouse_y - note->scroll_drag_offset;
    if (new_top < 0) new_top = 0;
    if (new_top > span) new_top = span;
    int pos = span > 0
                  ? (int)((long long)new_top * note->scroll_max / span) : 0;
    POINT target = { 0, pos };
    note->scroll_pos = pos;
    /* The pencil first, so it follows the hand even when the text takes a moment (a big picture). */
    InvalidateRect(note->scrollbar, NULL, FALSE);
    UpdateWindow(note->scrollbar);
    SendMessageW(note->editor, EM_SETSCROLLPOS, 0, (LPARAM)&target);
    /* Painted now: Windows leaves a repaint until no mouse movement is waiting, so while the pencil
     * was being dragged it stood still and only caught up with the hand once the mouse stopped. */
    InvalidateRect(note->scrollbar, NULL, FALSE);
    UpdateWindow(note->editor);
    UpdateWindow(note->scrollbar); /* last: painting the text can touch the strip the pencil is on */
}

static LRESULT CALLBACK PencilScrollProc(HWND window, UINT message,
                                         WPARAM wparam, LPARAM lparam)
{
    if (message == WM_NCCREATE) {
        SetWindowLongPtrW(window, GWLP_USERDATA,
                          (LONG_PTR)((CREATESTRUCTW *)lparam)->lpCreateParams);
        return DefWindowProcW(window, message, wparam, lparam);
    }
    Note *note = (Note *)GetWindowLongPtrW(window, GWLP_USERDATA);

    switch (message) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(window, &paint);
        PaintPencilScrollbar(window, note, dc);
        EndPaint(window, &paint);
        return 0;
    }
    case WM_PRINTCLIENT:
        PaintPencilScrollbar(window, note, (HDC)wparam);
        return 0;
    case WM_LBUTTONDOWN:
        if (note && note->scroll_max > 0) {
            RECT client;
            GetClientRect(window, &client);
            int y = GET_Y_LPARAM(lparam);
            int top, length;
            PencilGeometry(note, client.bottom - client.top, &top, &length);
            if (y >= top && y < top + length) {
                note->scroll_drag_offset = y - top;
                note->scroll_dragging = TRUE;
                SetCapture(window);
                DragPencilTo(note, y);
            } else {
                /* Clicking the track pages up or down, repeating while held. */
                note->scroll_page_dir = y < top ? -1 : 1;
                note->scroll_page_y = y;
                SendMessageW(note->editor, EM_SCROLL,
                             note->scroll_page_dir < 0 ? SB_PAGEUP : SB_PAGEDOWN,
                             0);
                SetCapture(window);
                SetTimer(window, PENCIL_PAGE_TIMER, 400, NULL);
            }
        }
        return 0;
    case WM_MOUSEMOVE:
        if (note) {
            if (!note->scroll_tracking_leave) {
                TRACKMOUSEEVENT tracking = { 0 };
                tracking.cbSize = sizeof(tracking);
                tracking.dwFlags = TME_LEAVE;
                tracking.hwndTrack = window;
                if (TrackMouseEvent(&tracking)) {
                    note->scroll_tracking_leave = TRUE;
                }
            }
            if (!note->scroll_hot) {
                note->scroll_hot = TRUE;
                SetTimer(window, PENCIL_ANIM_TIMER, 16, NULL);
            }
            if (note->scroll_dragging) {
                DragPencilTo(note, GET_Y_LPARAM(lparam));
            } else {
                RECT client;
                GetClientRect(window, &client);
                int top, length;
                PencilGeometry(note, client.bottom - client.top, &top, &length);
                int y = GET_Y_LPARAM(lparam);
                BOOL over = note->scroll_max > 0 && y >= top && y < top + length;
                if (over != note->scroll_over_thumb) {
                    note->scroll_over_thumb = over;
                    InvalidateRect(window, NULL, FALSE);
                }
            }
        }
        return 0;
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
        if (note && note->scroll_page_dir) {
            note->scroll_page_dir = 0;
            KillTimer(window, PENCIL_PAGE_TIMER);
            if (message == WM_LBUTTONUP) ReleaseCapture();
            return 0;
        }
        if (note && note->scroll_dragging) {
            note->scroll_dragging = FALSE;
            if (message == WM_LBUTTONUP) ReleaseCapture();
            POINT cursor;
            RECT bounds;
            GetCursorPos(&cursor);
            GetWindowRect(window, &bounds);
            if (!PtInRect(&bounds, cursor)) {
                note->scroll_hot = FALSE;
                note->scroll_over_thumb = FALSE;
                SetTimer(window, PENCIL_ANIM_TIMER, 16, NULL);
            }
            InvalidateRect(window, NULL, FALSE);
        }
        return 0;
    case WM_MOUSELEAVE:
        if (note) {
            note->scroll_tracking_leave = FALSE;
            if (!note->scroll_dragging) {
                note->scroll_hot = FALSE;
                note->scroll_over_thumb = FALSE;
                SetTimer(window, PENCIL_ANIM_TIMER, 16, NULL);
                InvalidateRect(window, NULL, FALSE);
            }
        }
        return 0;
    case WM_TIMER:
        if (note && wparam == PENCIL_PAGE_TIMER && note->scroll_page_dir) {
            RECT client;
            GetClientRect(window, &client);
            int top, length;
            PencilGeometry(note, client.bottom - client.top, &top, &length);
            BOOL reached = note->scroll_page_dir < 0
                               ? note->scroll_page_y >= top
                               : note->scroll_page_y < top + length;
            if (reached) {
                note->scroll_page_dir = 0;
                KillTimer(window, PENCIL_PAGE_TIMER);
            } else {
                SetTimer(window, PENCIL_PAGE_TIMER, 70, NULL);
                SendMessageW(note->editor, EM_SCROLL,
                             note->scroll_page_dir < 0 ? SB_PAGEUP : SB_PAGEDOWN,
                             0);
            }
            return 0;
        }
        if (note && wparam == PENCIL_ANIM_TIMER) {
            int target = (note->scroll_hot || note->scroll_dragging)
                             ? PENCIL_BAR_WIDTH : PENCIL_BAR_MIN_WIDTH;
            if (note->scroll_width < target) {
                note->scroll_width += PENCIL_ANIM_STEP;
                if (note->scroll_width > target) note->scroll_width = target;
            } else if (note->scroll_width > target) {
                note->scroll_width -= PENCIL_ANIM_STEP;
                if (note->scroll_width < target) note->scroll_width = target;
            }
            PositionPencilBar(note);
            InvalidateRect(window, NULL, FALSE);
            if (note->scroll_width == target) {
                KillTimer(window, PENCIL_ANIM_TIMER);
            }
        }
        return 0;
    case WM_MOUSEWHEEL:
        if (note && note->editor) {
            return SendMessageW(note->editor, message, wparam, lparam);
        }
        return 0;
    default:
        break;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

/* ---- Title-bar buttons: roll up and pin -------------------------------
 * Windows draws the title bar itself, so the buttons live in a small
 * transparent window owned by the note and kept over the title bar, just
 * left of the close button. It follows the note when it moves or resizes.
 */
#define TITLE_BUTTON_MINIMIZE 1
#define TITLE_BUTTON_PIN 2

static BOOL GetCloseButtonRect(HWND window, RECT *close)
{
    TITLEBARINFOEX info = { 0 };
    info.cbSize = sizeof(info);
    SendMessageW(window, WM_GETTITLEBARINFOEX, 0, (LPARAM)&info);
    *close = info.rgrect[5];
    return close->right > close->left && close->bottom > close->top;
}

static void DrawTitleButton(GpGraphics *graphics, int x, int width, int height,
                            int kind, BOOL hot, BOOL pressed, BOOL on,
                            BOOL dark)
{
    int cx = x + width / 2;
    int cy = height / 2;
    ARGB glyph = dark ? 0xFFEDEDED : 0xFF3C4043;
    ARGB needle = dark ? 0xFFC8CCD0 : 0xFF5F6368;
    ARGB idle_head = dark ? 0xFFA0A4AA : 0xFF80868B;
    ARGB press_tint = dark ? 0x40FFFFFF : 0x38000000;
    ARGB hover_tint = dark ? 0x26FFFFFF : 0x1C000000;
    /* Alpha 1 keeps the whole button clickable while looking transparent. */
    PencilFill(graphics, 0x01000000, x, 0, width, height);
    if (pressed) {
        PencilFill(graphics, press_tint, x, 0, width, height);
    } else if (hot) {
        PencilFill(graphics, hover_tint, x, 0, width, height);
    }
    if (kind == TITLE_BUTTON_MINIMIZE) {
        /* Minimize: a short bar on the baseline, like a window's own button. */
        PencilLine(graphics, glyph, 1.4f, cx - 5, cy + 3, cx + 5, cy + 3);
    } else {
        /* Push pin: round head and needle; red while the note is pinned. */
        ARGB head = on ? 0xFFD93025 : idle_head;
        PencilLine(graphics, needle, 1.4f, cx, cy + 1, cx, cy + 6);
        GpSolidFill *fill = NULL;
        if (GdipCreateSolidFill(head, &fill) == Ok && fill) {
            GdipFillEllipseI(graphics, (GpBrush *)fill, cx - 4, cy - 6, 9, 9);
            GdipDeleteBrush((GpBrush *)fill);
        }
        PencilFill(graphics, 0x66FFFFFF, cx - 2, cy - 4, 2, 2);
    }
}

/* Draw both buttons into a premultiplied-alpha bitmap and hand it to the
 * layered window. */
static void RenderTitleButtons(Note *note, int left, int top,
                               int width, int height)
{
    if (!note->title_buttons || width <= 0 || height <= 0) return;
    int button_width = width / 2;

    BITMAPINFO info = { 0 };
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void *bits = NULL;
    HDC screen = GetDC(NULL);
    HDC memory = CreateCompatibleDC(screen);
    HBITMAP section = memory
        ? CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, NULL, 0)
        : NULL;
    if (memory && section && bits) {
        memset(bits, 0, (size_t)width * (size_t)height * 4);
        GpBitmap *bitmap = NULL;
        GpGraphics *graphics = NULL;
        if (GdipCreateBitmapFromScan0(width, height, width * 4,
                                      PixelFormat32bppPARGB, (BYTE *)bits,
                                      &bitmap) == Ok && bitmap &&
            GdipGetImageGraphicsContext((GpImage *)bitmap, &graphics) == Ok &&
            graphics) {
            GdipSetSmoothingMode(graphics, SmoothingModeAntiAlias);
            DrawTitleButton(graphics, 0, button_width, height,
                            TITLE_BUTTON_MINIMIZE,
                            note->title_button_hot == TITLE_BUTTON_MINIMIZE,
                            note->title_button_pressed == TITLE_BUTTON_MINIMIZE,
                            note->rolled, IsDarkColor(note->color));
            DrawTitleButton(graphics, button_width, button_width, height,
                            TITLE_BUTTON_PIN,
                            note->title_button_hot == TITLE_BUTTON_PIN,
                            note->title_button_pressed == TITLE_BUTTON_PIN,
                            note->topmost, IsDarkColor(note->color));
            GdipDeleteGraphics(graphics);
            graphics = NULL;
        }
        if (graphics) GdipDeleteGraphics(graphics);
        if (bitmap) GdipDisposeImage((GpImage *)bitmap);

        HGDIOBJ old = SelectObject(memory, section);
        POINT origin = { left, top };
        SIZE size = { width, height };
        POINT source = { 0, 0 };
        BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        UpdateLayeredWindow(note->title_buttons, screen, &origin, &size,
                            memory, &source, 0, &blend, ULW_ALPHA);
        SelectObject(memory, old);
    }
    if (section) DeleteObject(section);
    if (memory) DeleteDC(memory);
    if (screen) ReleaseDC(NULL, screen);
}

/* Put the buttons over the title bar next to the close button. */
static void PositionTitleButtons(Note *note)
{
    if (!note || !note->title_buttons || !note->window) return;
    RECT close;
    if (IsIconic(note->window) || !IsWindowVisible(note->window) ||
        !GetCloseButtonRect(note->window, &close)) {
        ShowWindow(note->title_buttons, SW_HIDE);
        return;
    }
    int button = close.right - close.left;
    int left = close.left - 2 * button;
    int top = close.top;
    int height = close.bottom - close.top;
    SetWindowPos(note->title_buttons, HWND_TOP, left, top, 2 * button, height,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    RenderTitleButtons(note, left, top, 2 * button, height);
}

static void RefreshNoteButtons(Note *note)
{
    PositionTitleButtons(note);
}

static int TitleButtonAt(HWND window, LPARAM lparam)
{
    RECT bounds;
    GetClientRect(window, &bounds);
    int x = GET_X_LPARAM(lparam);
    if (x < 0 || x >= bounds.right) return 0;
    return x < bounds.right / 2 ? TITLE_BUTTON_MINIMIZE : TITLE_BUTTON_PIN;
}

static void RedrawTitleButtons(Note *note, HWND window)
{
    RECT bounds;
    GetWindowRect(window, &bounds);
    RenderTitleButtons(note, bounds.left, bounds.top,
                       bounds.right - bounds.left,
                       bounds.bottom - bounds.top);
}

static LRESULT CALLBACK TitleButtonsProc(HWND window, UINT message,
                                         WPARAM wparam, LPARAM lparam)
{
    if (message == WM_NCCREATE) {
        SetWindowLongPtrW(window, GWLP_USERDATA,
                          (LONG_PTR)((CREATESTRUCTW *)lparam)->lpCreateParams);
        return DefWindowProcW(window, message, wparam, lparam);
    }
    Note *note = (Note *)GetWindowLongPtrW(window, GWLP_USERDATA);
    if (!note) return DefWindowProcW(window, message, wparam, lparam);

    switch (message) {
    case WM_CREATE:
        note->title_tooltip = CreateWindowExW(
            WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL,
            WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, CW_USEDEFAULT,
            CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, window, NULL,
            g_instance, NULL);
        if (note->title_tooltip) {
            for (int kind = TITLE_BUTTON_MINIMIZE; kind <= TITLE_BUTTON_PIN;
                 ++kind) {
                TOOLINFOW tool = { 0 };
                tool.cbSize = (UINT)offsetof(TOOLINFOW, lpReserved);
                tool.uFlags = 0;
                tool.hwnd = window;
                tool.uId = (UINT_PTR)kind;
                tool.lpszText = LPSTR_TEXTCALLBACKW;
                SendMessageW(note->title_tooltip, TTM_ADDTOOLW, 0, (LPARAM)&tool);
            }
        }
        return 0;
    case WM_SIZE:
        if (note->title_tooltip) {
            RECT area;
            GetClientRect(window, &area);
            for (int kind = TITLE_BUTTON_MINIMIZE; kind <= TITLE_BUTTON_PIN;
                 ++kind) {
                TOOLINFOW tool = { 0 };
                tool.cbSize = (UINT)offsetof(TOOLINFOW, lpReserved);
                tool.hwnd = window;
                tool.uId = (UINT_PTR)kind;
                tool.rect = area;
                if (kind == TITLE_BUTTON_MINIMIZE) {
                    tool.rect.right = area.right / 2;
                } else {
                    tool.rect.left = area.right / 2;
                }
                SendMessageW(note->title_tooltip, TTM_NEWTOOLRECTW, 0,
                             (LPARAM)&tool);
            }
        }
        return 0;
    case WM_NOTIFY: {
        NMTTDISPINFOW *info = (NMTTDISPINFOW *)lparam;
        if (info && info->hdr.code == TTN_GETDISPINFOW) {
            info->lpszText = (LPWSTR)Tr(info->hdr.idFrom == TITLE_BUTTON_MINIMIZE
                                 ? L"Minimize to taskbar"
                                 : (note->topmost ? L"Stop keeping this note on top of other windows"
                                                  : L"Keep this note on top of other windows"));
            return 0;
        }
        break;
    }
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_MOUSEMOVE: {
        if (note->title_tooltip) {
            MSG relay = { window, message, wparam, lparam, 0, { 0, 0 } };
            SendMessageW(note->title_tooltip, TTM_RELAYEVENT, 0, (LPARAM)&relay);
        }
        int hot = TitleButtonAt(window, lparam);
        if (!note->title_button_tracking) {
            TRACKMOUSEEVENT tracking = { 0 };
            tracking.cbSize = sizeof(tracking);
            tracking.dwFlags = TME_LEAVE;
            tracking.hwndTrack = window;
            if (TrackMouseEvent(&tracking)) note->title_button_tracking = TRUE;
        }
        if (hot != note->title_button_hot) {
            note->title_button_hot = hot;
            RedrawTitleButtons(note, window);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        note->title_button_tracking = FALSE;
        note->title_button_hot = 0;
        note->title_button_pressed = 0;
        RedrawTitleButtons(note, window);
        return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        note->title_button_pressed = TitleButtonAt(window, lparam);
        SetCapture(window);
        RedrawTitleButtons(note, window);
        return 0;
    case WM_LBUTTONUP: {
        int pressed = note->title_button_pressed;
        note->title_button_pressed = 0;
        if (GetCapture() == window) ReleaseCapture();
        if (pressed && pressed == TitleButtonAt(window, lparam)) {
            if (pressed == TITLE_BUTTON_MINIMIZE) {
                MinimizeNoteToTaskbar(note);
                return 0;
            }
            HandleCommand(note->window, IDM_ALWAYS_ON_TOP);
        }
        RedrawTitleButtons(note, window);
        return 0;
    }
    default:
        break;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

static LRESULT CALLBACK NoteWindowProc(HWND window, UINT message,
                                       WPARAM wparam, LPARAM lparam)
{
    Note *note = (Note *)GetWindowLongPtrW(window, GWLP_USERDATA);

    if (message == WM_NCCREATE) {
        CREATESTRUCTW *create = (CREATESTRUCTW *)lparam;
        SetWindowLongPtrW(window, GWLP_USERDATA,
                          (LONG_PTR)create->lpCreateParams);
        return DefWindowProcW(window, message, wparam, lparam);
    }
    note = (Note *)GetWindowLongPtrW(window, GWLP_USERDATA);

    switch (message) {
    case WM_CREATE:
        note->editor = CreateWindowExW(
            0, L"RICHEDIT50W", L"",
            WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS |
                ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN,
            0, 0, 0, 0, window, NULL, g_instance, NULL);
        if (!note->editor) return -1;
        note->scrollbar = CreateWindowExW(
            0, PENCIL_CLASS, L"", WS_CHILD | WS_CLIPSIBLINGS,
            0, 0, 0, 0, window, NULL, g_instance, note);
        if (!note->scrollbar) return -1;
        note->title_buttons = CreateWindowExW(
            WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            TITLE_BUTTONS_CLASS, L"", WS_POPUP, 0, 0, 1, 1,
            window, NULL, g_instance, note);
        if (!note->title_buttons) return -1;
        SetTimer(window, ID_NOTE_SCROLL_TIMER, 40, NULL);
        if (!SetWindowSubclass(note->editor, EditorSubclassProc, 1,
                               (DWORD_PTR)note)) return -1;
        SendMessageW(note->editor, EM_SETBKGNDCOLOR, FALSE, note->color);
        SendMessageW(note->editor, EM_SETLIMITTEXT, MAX_TEXT_CHARS, 0);
        SendMessageW(note->editor, EM_SETEVENTMASK, 0,
                     SendMessageW(note->editor, EM_GETEVENTMASK, 0, 0) |
                         ENM_LINK | ENM_CHANGE | ENM_DROPFILES);
        DragAcceptFiles(note->editor, TRUE); /* pictures can be dropped on the note */
        SendMessageW(note->editor, EM_AUTOURLDETECT, AURL_ENABLEURL | AURL_ENABLEEMAILADDR, 0);
        if (note->initial_rtf) {
            if (!SetEditorRtf(note->editor, note->initial_rtf,
                              note->initial_rtf_length)) {
                return -1;
            }
            free(note->initial_rtf);
            note->initial_rtf = NULL;
            note->initial_rtf_length = 0;
        } else if (note->initial_text) {
            SetWindowTextW(note->editor, note->initial_text);
            free(note->initial_text);
            note->initial_text = NULL;
        }
        if (note->sealed) {
            /* Locked and shut: no text yet, so keep the saved links as they
             * are (restoring them would drop them all) and block typing. */
            SendMessageW(note->editor, EM_SETREADONLY, TRUE, 0);
        } else {
            /* A note too long to read back keeps its links as they are; it must not stop Noted starting. */
            RestoreNoteLinks(note);
        }
        ApplyEditorTextTone(note);
        ApplyTitleBarTheme(window);
        return 0;
    case WM_TIMER:
        if (wparam == ID_NOTE_SCROLL_TIMER) {
            SyncPencilScrollbar(note, FALSE);
            return 0;
        }
        if (wparam == ID_NOTE_MENU_TIMER) {
            /* One click on the title bar, and no second click came to make it a double click. */
            KillTimer(window, ID_NOTE_MENU_TIMER);
            if (note) SetNoteMenuVisible(note, TRUE);
            return 0;
        }
        break;
    case WM_INITMENUPOPUP: {
        LRESULT result = DefWindowProcW(window, message, wparam, lparam);
        UpdateMenuChecks(note, (HMENU)wparam);
        return result;
    }
    case WM_WINDOWPOSCHANGING:
        /* A locked, shut note never appears on the desktop, whatever asks. */
        if (note && note->sealed && lparam) {
            ((WINDOWPOS *)lparam)->flags &= ~SWP_SHOWWINDOW;
        }
        break;
    case WM_WINDOWPOSCHANGED: {
        LRESULT result = DefWindowProcW(window, message, wparam, lparam);
        PositionTitleButtons(note);
        return result;
    }
    case WM_SHOWWINDOW:
    case WM_NCACTIVATE: {
        LRESULT result = DefWindowProcW(window, message, wparam, lparam);
        PositionTitleButtons(note);
        /* A note that started hidden showed up blank until something made it repaint (popping out a note
         * right after Noted starts). Ask for a full repaint once it is on screen. */
        if (message == WM_SHOWWINDOW && wparam && note && note->editor) {
            PostMessageW(window, WM_NOTED_REPAINT, 0, 0);
        }
        return result;
    }
    case WM_SETFOCUS:
        g_active_note = note;
        if (note && note->editor && !note->rolled) SetFocus(note->editor);
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wparam) != WA_INACTIVE) {
            g_active_note = note;
        } else if (note) {
            note->caption_click_pending = FALSE;
        }
        return 0;
    case WM_NCLBUTTONDOWN:
        if (note) {
            if (wparam == HTCAPTION) {
                DWORD now = GetTickCount();
                DWORD elapsed = now - note->caption_click_tick;
                DWORD double_click_time = GetDoubleClickTime();
                if (note->caption_click_pending &&
                    elapsed > double_click_time &&
                    elapsed <= double_click_time + RENAME_EXTRA_CLICK_MS) {
                    note->caption_click_pending = FALSE;
                    note->caption_mouse_down = FALSE;
                    note->caption_mouse_moved = FALSE;
                    RenameNote(note, window);
                    return 0;
                }
                note->caption_click_pending = TRUE;
                note->caption_click_tick = now;
                note->caption_mouse_down = TRUE;
                note->caption_mouse_moved = FALSE;
                if (!note->menu_visible) {
                    /* This click is for the menu, so it does not count towards a slow-click rename.
                     * Windows returns from here once the button is let go or the note was dragged;
                     * the menu comes out only for a click in place, and only after the time in
                     * which a second click would have made it a double click (full screen). */
                    RECT before, after;
                    GetWindowRect(window, &before);
                    LRESULT result = DefWindowProcW(window, message, wparam, lparam);
                    GetWindowRect(window, &after);
                    note->caption_click_pending = FALSE;
                    note->caption_mouse_down = FALSE;
                    note->caption_mouse_moved = FALSE;
                    if (EqualRect(&before, &after)) {
                        SetTimer(window, ID_NOTE_MENU_TIMER, GetDoubleClickTime() + 30, NULL);
                    }
                    return result;
                }
            } else {
                note->caption_click_pending = FALSE;
            }
        }
        break;
    case WM_NCLBUTTONUP:
        if (wparam == HTCAPTION && note) {
            note->caption_mouse_down = FALSE;
            note->caption_mouse_moved = FALSE;
        }
        break;
    case WM_NCLBUTTONDBLCLK:
        if (wparam == HTCAPTION && note) {
            note->caption_click_pending = FALSE;
            note->caption_mouse_down = FALSE;
            note->caption_mouse_moved = FALSE;
            KillTimer(window, ID_NOTE_MENU_TIMER);
            /* Full screen and back. Done here: the note has no native maximize button. */
            if (!note->rolled) {
                if (IsZoomed(window)) {
                    ShowWindow(window, SW_RESTORE);
                } else {
                    GetWindowRect(window, &note->normal_rect);
                    ShowWindow(window, SW_MAXIMIZE);
                }
            }
            return 0;
        }
        break;
    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)lparam)->ptMinTrackSize.x = 200;
        if (note && note->rolled) {
            int height = GetNoteFrameHeight(note);
            if (height > 0) {
                ((MINMAXINFO *)lparam)->ptMinTrackSize.y = height;
            }
        } else {
            ((MINMAXINFO *)lparam)->ptMinTrackSize.y = 120;
        }
        return 0;
    case WM_SIZE:
        if (wparam == SIZE_MINIMIZED) return 0;
        if (wparam == SIZE_MAXIMIZED && note && note->editor && !note->rolled) {
            /* Full screen is for now only: the size the note is saved with stays as it was. */
            RECT client;
            GetClientRect(window, &client);
            SetWindowPos(note->editor, NULL, 0, 0, client.right, client.bottom,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            if (note->scrollbar) {
                PositionPencilBar(note);
                SyncPencilScrollbar(note, TRUE);
            }
            return 0;
        }
        if (note && note->taskbar_mode) {
            /* Restored from the taskbar: go back to a button-less tool window. */
            PostMessageW(window, WM_NOTED_RESTORE_STYLE, 0, 0);
        }
        if (note && note->editor && !note->rolled) {
            RECT client;
            GetClientRect(window, &client);
            int width = client.right - client.left;
            int height = client.bottom - client.top;
            int editor_width = width;
            if (editor_width < 1) editor_width = 1;
            if (!SetWindowPos(note->editor, NULL, 0, 0, editor_width, height,
                              SWP_NOZORDER | SWP_NOACTIVATE)) {
                MessageBoxW(window, L"Noted could not resize the note editor.",
                            APP_TITLE, MB_OK | MB_ICONERROR);
                return 0;
            }
            if (note->scrollbar) {
                PositionPencilBar(note);
                SyncPencilScrollbar(note, TRUE);
            }
            note->expanded_height = height +
                                   GetSystemMetrics(SM_CYCAPTION) +
                                   (note->menu_visible
                                        ? GetSystemMetrics(SM_CYMENU) : 0) +
                                   2 * GetSystemMetrics(SM_CYFRAME);
            if (!note->menu_update) {
                MarkNoteModified(note);
                ScheduleSave();
            }
        }
        return 0;
    case WM_COMMAND:
        if (HIWORD(wparam) == EN_CHANGE) {
            if (!note->updating_links) {
                if (ShapesTextChanged(note->editor, note->shapes)) ShapesChanged(note, note->editor);
                UpdateNoteLinksAfterChange(note);
                MarkNoteModified(note);
                ScheduleSave();
                NoteEditorChanged(note);
                if (!note->title[0] || wcscmp(note->title, L"Untitled note") == 0) SetNoteWindowTitle(note);
                WikiPickerUpdate(note->editor, note);
                note->wiki_dirty = TRUE;
                WikiScheduleStyle();
            }
        } else if ((LOWORD(wparam) >= IDM_INSERT_LINK &&
                 LOWORD(wparam) <= IDM_HIGHLIGHT_RECENT_LAST) || LOWORD(wparam) == IDM_EMOJI_PICKER ||
                   (LOWORD(wparam) >= IDM_LIST_123 && LOWORD(wparam) <= IDM_LIST_OFF) ||
                   (LOWORD(wparam) >= IDM_SWATCH_TEXT && LOWORD(wparam) < IDM_SWATCH_HIGHLIGHT + COLOR_GRID)) {
            HandleEditorCommand(note, LOWORD(wparam));
        } else {
            HandleCommand(window, LOWORD(wparam));
        }
        return 0;
    case WM_NOTIFY:
        if (note && lparam) {
            NMHDR *header = (NMHDR *)lparam;
            if (header->hwndFrom == note->editor && header->code == EN_DROPFILES) {
                ENDROPFILES *drop = (ENDROPFILES *)lparam;
                if (!note->sealed && !note->trashed_day &&
                    InsertDroppedPictures(note->editor, window, (HDROP)drop->hDrop, drop->cp)) {
                    MarkNoteModified(note);
                    ScheduleSave();
                }
                return TRUE; /* handled: the control does nothing else with the files */
            }
            if (header->hwndFrom == note->editor && header->code == EN_LINK) {
                ENLINK *link = (ENLINK *)lparam;
                if (link->msg == WM_SETCURSOR || link->msg == WM_MOUSEMOVE) {
                    SetCursor(LoadCursorW(NULL, IDC_HAND));
                    return 1;
                }
                if (link->msg == WM_LBUTTONUP &&
                    !FindNoteLinkAtPosition(note, link->chrg.cpMin)) {
                    OpenLinkAtRange(note, link->chrg);
                }
                return 0;
            }
        }
        break;
    case WM_MEASUREITEM:
        if (lparam) {
            MEASUREITEMSTRUCT *item = (MEASUREITEMSTRUCT *)lparam;
            if (item->CtlType == ODT_MENU) {
                item->itemWidth = COLOR_SWATCH_MENU_WIDTH;
                item->itemHeight = (COLORREF)item->itemData == CLR_NONE ? 8u : COLOR_SWATCH_MENU_HEIGHT;
                return TRUE;
            }
        }
        break;
    case WM_DRAWITEM:
        if (lparam) {
            DRAWITEMSTRUCT *item = (DRAWITEMSTRUCT *)lparam;
            if (item->CtlType == ODT_MENU) {
                DrawColorSwatch(item);
                return TRUE;
            }
        }
        break;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
        if (note && note->brush) {
            HDC dc = (HDC)wparam;
            SetBkColor(dc, note->color);
            SetTextColor(dc, RGB(35, 35, 35));
            return (LRESULT)note->brush;
        }
        break;
    case WM_ERASEBKGND:
        if (note && note->brush) {
            RECT rect;
            GetClientRect(window, &rect);
            FillRect((HDC)wparam, &rect, note->brush);
            return 1;
        }
        break;
    case WM_NOTED_RESTORE_STYLE:
        RestoreNoteFromTaskbar(note, TRUE);
        return 0;
    case WM_NOTED_REPAINT:
        if (note && note->editor && !note->rolled && IsWindowVisible(window)) {
            RECT client;
            GetClientRect(window, &client);
            if (client.right > 0 && client.bottom > 0) {
                SetWindowPos(note->editor, NULL, 0, 0, client.right, client.bottom,
                             SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
                if (note->scrollbar) {
                    PositionPencilBar(note);
                    SyncPencilScrollbar(note, TRUE);
                }
            }
            RedrawWindow(window, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
        }
        return 0;
    case WM_MOVE:
        if (note && (IsIconic(window) || note->menu_update)) return 0;
        if (note && note->caption_mouse_down) {
            note->caption_mouse_moved = TRUE;
            note->caption_click_pending = FALSE;
        }
        MarkNoteModified(note);
        ScheduleSave();
        return 0;
    case WM_CLOSE:
        HideNote(note);
        return 0;
    case WM_DESTROY:
        if (note && note->window == window) {
            KillTimer(window, ID_NOTE_SCROLL_TIMER);
            PaneNoteDestroyed(note);
            if (!g_shutting_down && !g_loading) WikiRestyleAllSoon();
            if (note->title_buttons) {
                HWND buttons = note->title_buttons;
                note->title_buttons = NULL;
                DestroyWindow(buttons);
            }
            /* Windows destroys the children after this returns, and they still point at the note:
             * they go now, while it exists. */
            for (HWND child = GetWindow(window, GW_CHILD); child; child = GetWindow(window, GW_CHILD)) {
                if (!DestroyWindow(child)) break;
            }
            note->editor = NULL;
            note->scrollbar = NULL;
            free(note->hovered_underline);
            note->hovered_underline = NULL;
            note->hovered_link = NULL;
            RemoveNoteFromList(note);
            if (note->brush) DeleteObject(note->brush);
            if (note->menu) DestroyMenu(note->menu);
            free(note->initial_text);
            free(note->initial_rtf);
            free(note->sealed);
            free(note->link_text_snapshot);
            FreeNoteLinks(note->links);
            if (note->files) SecureZeroMemory(note->files, (size_t)note->file_count * sizeof(*note->files));
            free(note->files);
            free(note);
            if (!g_shutting_down) RefreshNoteList();
            if (!g_shutting_down) ScheduleSave();
        }
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

/* After a search: select the first match in the open note, so you see where
 * the word is. */
static void PaneShowSearchHit(void)
{
    if (!g_search_edit || !g_pane_editor || !g_pane_note || !NoteExists(g_pane_note) ||
        g_pane_note->sealed || GetFocus() == g_pane_editor) {
        return;
    }
    WCHAR query[256] = { 0 };
    GetWindowTextW(g_search_edit, query, (int)_countof(query));
    if (!query[0]) return;
    FINDTEXTEXW find = { 0 };
    find.chrg.cpMin = 0;
    find.chrg.cpMax = -1;
    find.lpstrText = query;
    LRESULT at = SendMessageW(g_pane_editor, EM_FINDTEXTEXW, FR_DOWN, (LPARAM)&find);
    if (at < 0) return;
    SendMessageW(g_pane_editor, EM_HIDESELECTION, FALSE, 0); /* keep it visible */
    SendMessageW(g_pane_editor, EM_EXSETSEL, 0, (LPARAM)&find.chrgText);
    SendMessageW(g_pane_editor, EM_SCROLLCARET, 0, 0);
}

/* The search box: Esc clears it, Enter jumps into the page, Down into the list. */
static LRESULT CALLBACK SearchBoxProc(HWND box, UINT message, WPARAM wparam,
                                      LPARAM lparam, UINT_PTR id, DWORD_PTR data)
{
    (void)id;
    (void)data;
    if (message == WM_CHAR && (wparam == VK_ESCAPE || wparam == VK_RETURN)) {
        return 0; /* no beep */
    }
    if (message == WM_KEYDOWN) {
        if (wparam == VK_ESCAPE) {
            if (GetWindowTextLengthW(box) > 0) SetWindowTextW(box, L"");
            return 0;
        }
        if (wparam == VK_RETURN) {
            KillTimer(g_manager, ID_SEARCH_TIMER);
            RefreshNoteList();
            if (g_pane_editor && IsWindowEnabled(g_pane_editor) && g_notebook_view) {
                SetFocus(g_pane_editor);
            }
            return 0;
        }
        if (wparam == VK_DOWN && g_note_list) {
            SetFocus(g_note_list);
            return 0;
        }
    }
    return DefSubclassProc(box, message, wparam, lparam);
}
static ARGB ColorToArgb(COLORREF color)
{
    return 0xFF000000u | ((ARGB)GetRValue(color) << 16) |
           ((ARGB)GetGValue(color) << 8) | (ARGB)GetBValue(color);
}

/* A rounded rectangle drawn as an anti-aliased polygon. */
static void FillRoundedRect(GpGraphics *graphics, ARGB color, int x, int y,
                            int width, int height, int radius)
{
    PencilPoint points[40];
    int count = 0;
    const int steps = 6;
    const double pi = 3.14159265358979;
    const int centers[4][2] = {
        { x + width - radius, y + radius },
        { x + width - radius, y + height - radius },
        { x + radius, y + height - radius },
        { x + radius, y + radius }
    };
    for (int corner = 0; corner < 4; ++corner) {
        for (int step = 0; step <= steps; ++step) {
            double angle = (-90.0 + 90.0 * corner + 90.0 * step / steps) * pi / 180.0;
            points[count].X = centers[corner][0] + (int)floor(radius * cos(angle) + 0.5);
            points[count].Y = centers[corner][1] + (int)floor(radius * sin(angle) + 0.5);
            ++count;
        }
    }
    PencilPolygon(graphics, color, points, count);
}

/* ---- The Trash row, fixed at the bottom of the left column ------------------ */
static int TrashedNoteCount(void)
{
    int count = 0;
    for (Note *note = g_notes; note; note = note->next) {
        if (note->trashed_day) ++count;
    }
    return count;
}

static void DrawTrashButton(const DRAWITEMSTRUCT *draw)
{
    Palette palette = CurrentPalette();
    BOOL picked = g_section_kind == SECTION_TRASH;
    COLORREF back = g_trash_drop_hot ? palette.accent_tint
                    : picked ? (g_dark ? RGB(62, 62, 66) : RGB(205, 205, 205))
                             : palette.window;
    HBRUSH brush = CreateSolidBrush(back);
    FillRect(draw->hDC, &draw->rcItem, brush);
    DeleteObject(brush);
    /* A thin line separates it from the tree above. */
    HPEN pen = CreatePen(PS_SOLID, 1, palette.muted);
    HGDIOBJ old_pen = SelectObject(draw->hDC, pen);
    MoveToEx(draw->hDC, draw->rcItem.left + 6, draw->rcItem.top, NULL);
    LineTo(draw->hDC, draw->rcItem.right - 6, draw->rcItem.top);
    SelectObject(draw->hDC, old_pen);
    DeleteObject(pen);

    HGDIOBJ old_font = SelectObject(draw->hDC, g_font_ui);
    SetBkMode(draw->hDC, TRANSPARENT);
    RECT name = draw->rcItem;
    name.left += 12;
    SetTextColor(draw->hDC, palette.text);
    DrawTextW(draw->hDC, Tr(L"\U0001F5D1  Trash"), -1, &name,
              DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX);
    int count = TrashedNoteCount();
    if (count > 0) {
        WCHAR text[16];
        swprintf_s(text, _countof(text), L"%d", count);
        RECT area = draw->rcItem;
        area.right -= 10;
        SetTextColor(draw->hDC, palette.muted);
        DrawTextW(draw->hDC, text, -1, &area,
                  DT_SINGLELINE | DT_VCENTER | DT_RIGHT | DT_NOPREFIX);
    }
    SelectObject(draw->hDC, old_font);
}

static void ShowTrashSection(void)
{
    FlushPaneToNote();
    g_section_kind = SECTION_TRASH;
    g_section_tag[0] = L'\0';
    g_section_note = NULL;
    if (g_search_edit) SetWindowTextW(g_search_edit, L"");
    RefreshNoteList();
    if (g_note_list && ListView_GetSelectedCount(g_note_list) == 0 &&
        ListView_GetItemCount(g_note_list) > 0) {
        /* Show the first deleted note rather than the one from before. */
        ListView_SetItemState(g_note_list, 0, LVIS_SELECTED | LVIS_FOCUSED,
                              LVIS_SELECTED | LVIS_FOCUSED);
    }
    if (g_trash_button) InvalidateRect(g_trash_button, NULL, FALSE);
}

static void ShowTrashButtonMenu(HWND owner)
{
    POINT screen;
    GetCursorPos(&screen);
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, 1, L"&Open the Trash");
    AppendMenuW(menu, MF_STRING | (TrashedNoteCount() ? 0 : MF_GRAYED), 2,
                L"&Empty the Trash...");
    UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, screen.x, screen.y,
                                  0, owner, NULL);
    DestroyMenu(menu);
    if (command == 1) ShowTrashSection();
    else if (command == 2) EmptyTrash(owner);
}

/* A group's colour ball, in the space before its name. */
static void DrawGroupBall(HDC dc, const RECT *row, const RECT *label, COLORREF color)
{
    GpGraphics *graphics = NULL;
    if (GdipCreateFromHDC(dc, &graphics) != Ok || !graphics) return;
    GdipSetSmoothingMode(graphics, SmoothingModeAntiAlias);
    GpSolidFill *fill = NULL;
    if (GdipCreateSolidFill(ColorToArgb(color), &fill) == Ok && fill) {
        int size = 10;
        int top = row->top + (row->bottom - row->top - size) / 2;
        GdipFillEllipseI(graphics, (GpBrush *)fill, label->left + 4, top, size, size);
        GdipDeleteBrush((GpBrush *)fill);
    }
    GdipDeleteGraphics(graphics);
}

/* Branch names in their own colour (they are bold, in capitals); a ball before
 * each group's name; counts on the right in a quieter colour. */
static LRESULT DrawBranchCounts(NMTVCUSTOMDRAW *draw)
{
    switch (draw->nmcd.dwDrawStage) {
    case CDDS_PREPAINT:
        return CDRF_NOTIFYITEMDRAW;
    case CDDS_ITEMPREPAINT: {
        const TreeNode *node = TreeNodeFromItem((HTREEITEM)draw->nmcd.dwItemSpec);
        if (node && (node->fkind == FK_BRANCH || node->fkind == FK_TAGS) &&
            node->path[0] && !(draw->nmcd.uItemState & CDIS_SELECTED)) {
            draw->clrText = FolderColor(node->path);
        }
        return CDRF_NOTIFYPOSTPAINT;
    }
    case CDDS_ITEMPOSTPAINT: {
        HTREEITEM item = (HTREEITEM)draw->nmcd.dwItemSpec;
        const TreeNode *node = TreeNodeFromItem(item);
        if (!node || node->kind == TREE_NOTE) break;
        RECT row, label;
        if (!TreeView_GetItemRect(g_section_list, item, &row, FALSE) ||
            !TreeView_GetItemRect(g_section_list, item, &label, TRUE)) {
            break;
        }
        if (node->kind == TREE_FOLDER && node->fkind == FK_GROUP) {
            DrawGroupBall(draw->nmcd.hdc, &row, &label, FolderColor(node->path));
        }
        if (node->kind == TREE_SECTION && node->section >= 0 && node->section < 4) {
            static const WCHAR *glyphs[4] = { L"\x2630", L"\x25F7", L"\x2605", L"\x23F0" };
            RECT box = { label.left + 1, row.top, label.left + 19, row.bottom };
            HGDIOBJ glyph_font = SelectObject(draw->nmcd.hdc, g_font_ui);
            SetBkMode(draw->nmcd.hdc, TRANSPARENT);
            SetTextColor(draw->nmcd.hdc, CurrentPalette().muted);
            DrawTextW(draw->nmcd.hdc, glyphs[node->section], -1, &box,
                      DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);
            SelectObject(draw->nmcd.hdc, glyph_font);
        }
        if (node->count <= 0) break;
        RECT area = { row.right - 32, row.top, row.right - 8, row.bottom };
        if (area.left < label.right) break; /* no room beside a long name */
        WCHAR text[16];
        swprintf_s(text, _countof(text), L"%d", node->count);
        HGDIOBJ old_font = SelectObject(draw->nmcd.hdc, g_font_ui);
        SetBkMode(draw->nmcd.hdc, TRANSPARENT);
        SetTextColor(draw->nmcd.hdc, CurrentPalette().muted);
        DrawTextW(draw->nmcd.hdc, text, -1, &area,
                  DT_SINGLELINE | DT_VCENTER | DT_RIGHT | DT_NOPREFIX);
        SelectObject(draw->nmcd.hdc, old_font);
        break;
    }
    }
    return CDRF_DODEFAULT;
}

/* Rename a branch or group (its name only; it stays where it is). Anything
 * inside a branch follows the new name. Returns FALSE if the name is taken. */
static BOOL RenameFolder(const WCHAR *old_path, const WCHAR *new_name)
{
    int index = FindFolder(old_path);
    if (index < 0 || IsSpecialFolder(old_path)) return FALSE;
    WCHAR parent[MAX_FOLDER_CHARS];
    FolderParentOf(old_path, parent, _countof(parent));
    WCHAR new_path[MAX_FOLDER_CHARS * 2];
    if (parent[0]) swprintf_s(new_path, _countof(new_path), L"%s/%s", parent, new_name);
    else wcscpy_s(new_path, _countof(new_path), new_name);
    if (wcscmp(new_path, old_path) == 0) return TRUE;
    int clash = FindFolder(new_path);
    if (clash >= 0 && clash != index) return FALSE; /* same name, other case, is fine */
    size_t length = wcslen(old_path);
    for (int i = 0; i < g_folder_count; ++i) {
        if (i != index && !FolderIsInside(g_folders[i], old_path)) continue;
        WCHAR renamed[MAX_FOLDER_CHARS * 2];
        swprintf_s(renamed, _countof(renamed), L"%s%s", new_path, g_folders[i] + length);
        wcsncpy_s(g_folders[i], MAX_FOLDER_CHARS, renamed, _TRUNCATE);
    }
    for (Note *note = g_notes; note; note = note->next) {
        if (PathInBranch(note->folder, old_path)) {
            WCHAR moved[MAX_FOLDER_CHARS * 2];
            swprintf_s(moved, _countof(moved), L"%s%s", new_path, note->folder + length);
            wcsncpy_s(note->folder, _countof(note->folder), moved, _TRUNCATE);
            MarkNoteModified(note);
        }
    }
    if (g_section_kind == SECTION_FOLDER && PathInBranch(g_section_tag, old_path)) {
        WCHAR moved[MAX_FOLDER_CHARS * 2];
        swprintf_s(moved, _countof(moved), L"%s%s", new_path, g_section_tag + length);
        wcsncpy_s(g_section_tag, _countof(g_section_tag), moved, _TRUNCATE);
    }
    g_folders_changed = TRUE;
    SaveFolders();
    ScheduleSave();
    return TRUE;
}

/* Delete a branch (and its groups) or a group. No note is deleted: the notes
 * of a group go to its branch (or to "General"), those of a branch to
 * "General". */
static void DeleteFolder(HWND owner, const WCHAR *path)
{
    int index = FindFolder(path);
    if (index < 0 || IsSpecialFolder(path)) return;
    BOOL branch = g_folder_kind[index] == FK_BRANCH;
    WCHAR parent[MAX_FOLDER_CHARS];
    FolderParentOf(path, parent, _countof(parent));
    const WCHAR *home = branch || !parent[0] ? GENERAL_GROUP : parent;
    if (_wcsicmp(home, path) == 0 ||
        (branch && FolderIsInside(GENERAL_GROUP, path))) {
        MessageBoxW(owner, L"\"General\" is where notes go when their group is deleted, "
                           L"so it stays. You can rename it or move it, though.",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
        return;
    }
    int notes = 0;
    for (Note *note = g_notes; note; note = note->next) {
        if (PathInBranch(note->folder, path)) ++notes;
    }
    WCHAR question[500];
    if (branch) {
        int groups = 0;
        for (int i = 0; i < g_folder_count; ++i) {
            if (FolderIsInside(g_folders[i], path)) ++groups;
        }
        swprintf_s(question, _countof(question),
                   L"Delete the branch \"%s\" and its %d group%s?\n\n"
                   L"No notes are deleted: its %d note%s move%s to \"General\".",
                   path, groups, groups == 1 ? L"" : L"s", notes, notes == 1 ? L"" : L"s",
                   notes == 1 ? L"s" : L"");
    } else {
        swprintf_s(question, _countof(question),
                   L"Delete the group \"%s\"?\n\nNo notes are deleted: its %d note%s "
                   L"move%s to %s.", path, notes, notes == 1 ? L"" : L"s",
                   notes == 1 ? L"s" : L"", parent[0] ? parent : L"\"General\"");
    }
    if (MessageBoxW(owner, question, APP_TITLE,
                    MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
        return;
    }
    if (notes > 0 && _wcsicmp(home, GENERAL_GROUP) == 0) EnsureGeneralGroup();
    for (Note *note = g_notes; note; note = note->next) {
        if (PathInBranch(note->folder, path)) {
            wcscpy_s(note->folder, _countof(note->folder), home);
            note->page_order = NextPageOrder(home);
            note->page_level = 0;
            MarkNoteModified(note);
        }
    }
    int kept = 0;
    for (int i = 0; i < g_folder_count; ++i) {
        if (!PathInBranch(g_folders[i], path)) {
            if (kept != i) {
                wcscpy_s(g_folders[kept], MAX_FOLDER_CHARS, g_folders[i]);
                g_folder_colors[kept] = g_folder_colors[i];
                g_folder_kind[kept] = g_folder_kind[i];
            }
            ++kept;
        }
    }
    g_folder_count = kept;
    g_folders_changed = TRUE;
    SaveFolders();
    if (g_section_kind == SECTION_FOLDER && PathInBranch(g_section_tag, path)) {
        g_section_kind = SECTION_ALL;
        g_section_tag[0] = L'\0';
        g_section_note = NULL;
    }
    ScheduleSave();
    RefreshNoteList();
}

/* Make a new branch, or a group (inside the branch "inside", or on its own),
 * and show it. */
static void NewEntryFromPrompt(HWND owner, int kind, const WCHAR *inside)
{
    WCHAR created[MAX_FOLDER_CHARS];
    if (!PromptNewEntry(owner, kind, inside, created, _countof(created))) return;
    if (!g_notebook_view) SetManagerViewMode(TRUE);
    FlushPaneToNote();
    g_section_kind = SECTION_FOLDER;
    wcscpy_s(g_section_tag, _countof(g_section_tag), created);
    g_section_note = NULL;
    RefreshNoteList();
    WCHAR message[240];
    swprintf_s(message, _countof(message),
               kind == FK_BRANCH
                   ? L"Branch \"%s\" created. Add groups inside it from its right-click menu."
                   : L"Group \"%s\" created. New note puts notes in it, or drag notes onto it.",
               created);
    ShowStatusMessage(message);
}

#define ID_TREE_NEW 3970
#define ID_TREE_RENAME 3971
#define ID_TREE_SUBFOLDER 3972
#define ID_TREE_EXPAND 3973
#define ID_TREE_COLLAPSE 3974
#define ID_TREE_NEW_FOLDER 3975
#define ID_TREE_DELETE 3976
#define ID_TREE_COLOR_AUTO 3977
#define ID_TREE_COLOR_CUSTOM 3978
#define ID_TREE_NEW_GROUP 3979
#define ID_TREE_EMPTY_TRASH 3984
#define ID_TREE_COLOR 6300 /* + index into kBranchColors */

#define ID_TREE_MOVE_UP 3986
#define ID_TREE_MOVE_DOWN 3987

static void SetFolderColor(HWND owner, const WCHAR *path, UINT command)
{
    int index = FindFolder(path);
    if (index < 0) return;
    COLORREF color = CLR_INVALID;
    if (command == ID_TREE_COLOR_CUSTOM) {
        static COLORREF custom[16];
        CHOOSECOLORW choose = { 0 };
        choose.lStructSize = sizeof(choose);
        choose.hwndOwner = owner;
        choose.rgbResult = FolderColor(path);
        choose.lpCustColors = custom;
        choose.Flags = CC_FULLOPEN | CC_RGBINIT;
        if (!ChooseColorW(&choose)) return;
        color = choose.rgbResult;
    } else if (command >= ID_TREE_COLOR &&
               command < ID_TREE_COLOR + COLOR_GRID) {
        color = kInkColors[command - ID_TREE_COLOR];
    }
    g_folder_colors[index] = color;
    SaveFolders();
    InvalidateRect(g_section_list, NULL, FALSE);
}

static void SetAllBranchesOpen(BOOL open)
{
    g_tree_building = TRUE;
    for (int i = 0; i < g_tree.count; ++i) {
        const TreeNode *node = &g_tree.nodes[i];
        if (node->kind == TREE_NOTE) continue;
        TreeView_Expand(g_section_list, node->item, open ? TVE_EXPAND : TVE_COLLAPSE);
        RememberBranchOpen(node->key, open);
    }
    g_tree_building = FALSE;
}

/* Right-click in the tree. */
static void ShowTreeContextMenu(HWND owner)
{
    POINT screen;
    GetCursorPos(&screen);
    TVHITTESTINFO hit = { 0 };
    hit.pt = screen;
    ScreenToClient(g_section_list, &hit.pt);
    HTREEITEM item = TreeView_HitTest(g_section_list, &hit);
    if (item && TreeView_GetSelection(g_section_list) != item) {
        TreeView_SelectItem(g_section_list, item); /* also filters the list */
    }
    const TreeNode *picked = TreeNodeFromItem(item);
    TreeNode node;
    if (picked) {
        node = *picked; /* the tree may be rebuilt while the menu runs */
    } else {
        memset(&node, 0, sizeof(node)); /* empty space below the entries */
        node.kind = TREE_HEADER;
    }
    BOOL movable = node.path[0] && FindFolder(node.path) >= 0 && node.fkind != FK_TRASH;
    BOOL is_branch = movable && node.fkind == FK_BRANCH;
    BOOL is_group = movable && node.fkind == FK_GROUP;

    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    if (is_branch) {
        AppendMenuW(menu, MF_STRING, ID_TREE_SUBFOLDER, L"Add &group in this branch...");
        AppendMenuW(menu, MF_STRING, ID_TREE_NEW, L"Add &note here");
        AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    } else if (is_group) {
        AppendMenuW(menu, MF_STRING, ID_TREE_NEW, L"Add &note here");
        AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    }
    if (is_branch || is_group || node.fkind == FK_TAGS) {
        HMENU colors = CreatePopupMenu();
        if (colors) {
            AppendMenuW(colors, MF_STRING, ID_TREE_COLOR_CUSTOM, L"&Custom...");
            AppendMenuW(colors, MF_STRING, ID_TREE_COLOR_AUTO, L"&Automatic");
            AppendColorGrid(colors, kInkColors, ID_TREE_COLOR, -1, 0);
            AppendMenuW(menu, MF_POPUP, (UINT_PTR)colors,
                        is_group ? L"&Colour of the ball" : L"&Colour of the name");
        }
    }
    if (movable) {
        AppendMenuW(menu, MF_STRING, ID_TREE_MOVE_UP, L"Move &up");
        AppendMenuW(menu, MF_STRING, ID_TREE_MOVE_DOWN, L"Move dow&n");
    }
    if (is_branch || is_group) {
        AppendMenuW(menu, MF_STRING, ID_TREE_RENAME,
                    is_branch ? L"&Rename branch..." : L"&Rename group...");
        AppendMenuW(menu, MF_STRING, ID_TREE_DELETE,
                    is_branch ? L"&Delete branch..." : L"&Delete group...");
    }
    if (node.section == SECTION_TRASH) {
        AppendMenuW(menu, MF_STRING, ID_TREE_EMPTY_TRASH, L"&Empty the Trash...");
    }
    if (GetMenuItemCount(menu) > 0) AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, ID_TREE_NEW_FOLDER, L"New &branch...");
    AppendMenuW(menu, MF_STRING, ID_TREE_NEW_GROUP, L"New g&roup...");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, ID_TREE_EXPAND, L"&Open everything");
    AppendMenuW(menu, MF_STRING, ID_TREE_COLLAPSE, L"&Close everything");
    UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, screen.x,
                                  screen.y, 0, owner, NULL);
    DestroyMenu(menu);

    if (movable &&
        ((command >= ID_TREE_COLOR && command < ID_TREE_COLOR + COLOR_GRID) ||
         command == ID_TREE_COLOR_AUTO || command == ID_TREE_COLOR_CUSTOM)) {
        SetFolderColor(owner, node.path, command);
        return;
    }
    switch (command) {
    case ID_TREE_MOVE_UP:
    case ID_TREE_MOVE_DOWN:
        FlushPaneToNote();
        MoveFolderStep(node.path, command == ID_TREE_MOVE_UP ? -1 : 1);
        RefreshNoteList();
        break;
    case ID_TREE_NEW:
        CreateNoteInManager();
        break;
    case ID_TREE_NEW_FOLDER:
        NewEntryFromPrompt(owner, FK_BRANCH, L"");
        break;
    case ID_TREE_SUBFOLDER:
        NewEntryFromPrompt(owner, FK_GROUP, node.path);
        break;
    case ID_TREE_NEW_GROUP: {
        WCHAR inside[MAX_FOLDER_CHARS] = L"";
        if (is_branch) wcscpy_s(inside, _countof(inside), node.path);
        else if (is_group) FolderParentOf(node.path, inside, _countof(inside));
        NewEntryFromPrompt(owner, FK_GROUP, inside);
        break;
    }
    case ID_TREE_DELETE:
        FlushPaneToNote();
        DeleteFolder(owner, node.path);
        break;
    case ID_TREE_EMPTY_TRASH:
        EmptyTrash(owner);
        break;
    case ID_TREE_EXPAND:
    case ID_TREE_COLLAPSE:
        SetAllBranchesOpen(command == ID_TREE_EXPAND);
        break;
    case ID_TREE_RENAME: {
        const WCHAR *slash = wcsrchr(node.path, L'/');
        WCHAR name[MAX_FOLDER_CHARS];
        wcscpy_s(name, _countof(name), slash ? slash + 1 : node.path);
        if (!PromptForText(owner, is_branch ? L"Branch name" : L"Group name", name,
                           _countof(name))) {
            break;
        }
        CleanFolderName(name);
        if (!name[0]) break;
        FlushPaneToNote();
        if (!RenameFolder(node.path, name)) {
            ShowStatusMessage(L"That name is already used here.");
        }
        RefreshNoteList();
        break;
    }
    default:
        break;
    }
}
/* ---- Drag pages: onto a branch, a tag, or another page ----------------------
 *   onto a branch          the page moves into that branch
 *   onto "Not in a branch" the page leaves its branch
 *   onto a tag             the page gets that tag (and keeps its others)
 *   onto a page            the page moves just above it (reordering), at
 *                          the same level, in that page's branch
 * The drag runs its own little message loop from LVN_BEGINDRAG, so the list
 * cannot take the mouse back half-way. Esc or a right-click cancels. */
static BOOL g_note_drag;

static const TreeNode *DropTargetAt(POINT screen)
{
    if (g_trash_button && IsWindowVisible(g_trash_button)) {
        static TreeNode trash_node;
        RECT trash;
        GetWindowRect(g_trash_button, &trash);
        if (PtInRect(&trash, screen)) {
            memset(&trash_node, 0, sizeof(trash_node));
            trash_node.kind = TREE_SECTION;
            trash_node.section = SECTION_TRASH;
            return &trash_node;
        }
    }
    if (!g_section_list || !IsWindowVisible(g_section_list)) return NULL;
    RECT tree;
    GetWindowRect(g_section_list, &tree);
    if (!PtInRect(&tree, screen)) return NULL;
    TVHITTESTINFO hit = { 0 };
    hit.pt = screen;
    ScreenToClient(g_section_list, &hit.pt);
    const TreeNode *node = TreeNodeFromItem(TreeView_HitTest(g_section_list, &hit));
    if (!node) return NULL;
    if (node->kind == TREE_FOLDER ||
        (node->kind == TREE_SECTION && node->section == SECTION_TRASH)) {
        return node;
    }
    return NULL;
}

/* The page under the pointer in the middle list (reordering works while a
 * branch's pages are shown). */
static Note *PageDropTargetAt(POINT screen, Note **dragged, int count, int *row_out,
                                BOOL *after_out)
{
    *row_out = -1;
    *after_out = FALSE;
    if (!g_notebook_view || !(SectionIsOrdered() || SectionIsFlatList())) return NULL;
    if (SectionIsFlatList() && g_sort_column >= 0) return NULL;
    if (g_search_edit && GetWindowTextLengthW(g_search_edit) > 0) return NULL; /* results, not the whole list */
    RECT list;
    GetWindowRect(g_note_list, &list);
    if (!PtInRect(&list, screen)) return NULL;
    LVHITTESTINFO hit = { 0 };
    hit.pt = screen;
    ScreenToClient(g_note_list, &hit.pt);
    int row = ListView_HitTest(g_note_list, &hit);
    int rows = ListView_GetItemCount(g_note_list);
    BOOL below_all = FALSE;
    if (row < 0) {
        /* Empty space under the last page: drop it at the end. */
        RECT last;
        if (rows > 0 && ListView_GetItemRect(g_note_list, rows - 1, &last, LVIR_BOUNDS) &&
            hit.pt.y >= last.bottom) {
            row = rows - 1;
            below_all = TRUE;
        } else {
            return NULL;
        }
    }
    LVITEMW item = { 0 };
    item.mask = LVIF_PARAM;
    item.iItem = row;
    if (!ListView_GetItem(g_note_list, &item) || !item.lParam) return NULL;
    Note *note = (Note *)item.lParam;
    for (int i = 0; i < count; ++i) {
        if (dragged[i] == note) return NULL;
        /* Reordering never changes a page's group: only among its own group's
         * pages. To change group, drop the page onto the group on the left. */
        if (SectionIsGroup() && _wcsicmp(dragged[i]->folder, note->folder) != 0) {
            return NULL;
        }
    }
    RECT bounds;
    BOOL lower_half = below_all;
    if (!below_all && ListView_GetItemRect(g_note_list, row, &bounds, LVIR_BOUNDS)) {
        lower_half = hit.pt.y >= (bounds.top + bounds.bottom) / 2;
    }
    *row_out = row;
    *after_out = lower_half;
    return note;
}

static void DropOnTree(TreeNode target, Note **notes, int count)
{
    FlushPaneToNote();
    if (target.section == SECTION_TRASH) {
        TrashNotes(notes, count);
        return;
    }
    MoveNotesToFolder(notes, count, target.path);
}
/* Put the dragged pages just above target (or just below it and its sub-pages),
 * in target's group and level. */
static void DropOnPage(Note **notes, int count, Note *target, BOOL after)
{
    FlushPaneToNote();
    WCHAR folder[MAX_FOLDER_CHARS];
    wcscpy_s(folder, _countof(folder), target->folder);
    for (int i = 0; i < count; ++i) {
        if (_wcsicmp(notes[i]->folder, folder) != 0) {
            wcscpy_s(notes[i]->folder, _countof(notes[i]->folder), folder);
            MarkNoteModified(notes[i]);
        }
    }
    Note *pages[MAX_NOTES];
    Note *reordered[MAX_NOTES];
    int total = BranchPages(folder, pages, MAX_NOTES);
    int out = 0;
    BOOL waiting = FALSE; /* dropped below target: wait for the end of its block */
    for (int i = 0; i < total; ++i) {
        BOOL dragged = FALSE;
        for (int k = 0; k < count; ++k) {
            if (pages[i] == notes[k]) dragged = TRUE;
        }
        if (dragged) continue;
        if (waiting && pages[i]->page_level <= target->page_level) {
            for (int k = 0; k < count; ++k) {
                notes[k]->page_level = target->page_level;
                reordered[out++] = notes[k];
            }
            waiting = FALSE;
        }
        if (pages[i] == target && !after) {
            for (int k = 0; k < count; ++k) {
                notes[k]->page_level = target->page_level;
                reordered[out++] = notes[k];
            }
        }
        reordered[out++] = pages[i];
        if (pages[i] == target && after) waiting = TRUE;
    }
    if (waiting) {
        for (int k = 0; k < count; ++k) {
            notes[k]->page_level = target->page_level;
            reordered[out++] = notes[k];
        }
    }
    RenumberPages(reordered, out);
    BranchPages(folder, pages, MAX_NOTES); /* settle levels */
    RefreshNoteList();
    SelectNoteInList(notes[0]);
}

/* In a branch: put the dragged pages above or below target in the branch's own
 * list order. Nothing changes about the groups they are in. */
static void DropOnBranchList(Note **notes, int count, Note *target, BOOL after)
{
    FlushPaneToNote();
    Note *rows[MAX_NOTES];
    Note *ordered[MAX_NOTES];
    int total = 0;
    int shown = ListView_GetItemCount(g_note_list);
    for (int row = 0; row < shown && total < MAX_NOTES; ++row) {
        LVITEMW item = { 0 };
        item.mask = LVIF_PARAM;
        item.iItem = row;
        if (ListView_GetItem(g_note_list, &item) && item.lParam) {
            rows[total++] = (Note *)item.lParam;
        }
    }
    int out = 0;
    for (int i = 0; i < total; ++i) {
        BOOL dragged = FALSE;
        for (int k = 0; k < count; ++k) {
            if (rows[i] == notes[k]) dragged = TRUE;
        }
        if (dragged) continue;
        if (rows[i] == target && !after) {
            for (int k = 0; k < count; ++k) ordered[out++] = notes[k];
        }
        ordered[out++] = rows[i];
        if (rows[i] == target && after) {
            for (int k = 0; k < count; ++k) ordered[out++] = notes[k];
        }
    }
    for (int i = 0; i < out; ++i) ordered[i]->branch_order = i + 1;
    ScheduleSave();
    RefreshNoteList();
    SelectNoteInList(notes[0]);
}

/* The general order of all notes: not placed yet first, then pinned, then the
 * most recently changed. Every list that is not a group or a branch shows its
 * notes in this order. */
static int CompareMasterOrder(const void *a, const void *b)
{
    const Note *left = *(const Note *const *)a;
    const Note *right = *(const Note *const *)b;
    if (left->all_order != right->all_order) return left->all_order < right->all_order ? -1 : 1;
    return -(int)CompareFileTime(&left->modified, &right->modified);
}

static int CompareInts(const void *a, const void *b)
{
    int x = *(const int *)a, y = *(const int *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

/* In All notes, Recent, Pinned, Reminders or the Trash: move the dragged notes
 * above or below target. Only the notes shown change places with each other;
 * the others keep their spot in the general order. */
static void DropOnFlatList(Note **notes, int count, Note *target, BOOL after)
{
    FlushPaneToNote();
    static Note *master[MAX_NOTES];
    int total_notes = 0;
    for (Note *note = g_notes; note && total_notes < MAX_NOTES; note = note->next) {
        master[total_notes++] = note;
    }
    qsort(master, (size_t)total_notes, sizeof(master[0]), CompareMasterOrder);
    for (int i = 0; i < total_notes; ++i) master[i]->all_order = i + 1; /* number them all */

    Note *rows[MAX_NOTES];
    Note *ordered[MAX_NOTES];
    int slots[MAX_NOTES];
    int total = 0;
    int shown = ListView_GetItemCount(g_note_list);
    for (int row = 0; row < shown && total < MAX_NOTES; ++row) {
        LVITEMW item = { 0 };
        item.mask = LVIF_PARAM;
        item.iItem = row;
        if (ListView_GetItem(g_note_list, &item) && item.lParam) {
            rows[total] = (Note *)item.lParam;
            slots[total] = rows[total]->all_order;
            ++total;
        }
    }
    qsort(slots, (size_t)total, sizeof(slots[0]), CompareInts);
    int out = 0;
    for (int i = 0; i < total; ++i) {
        BOOL dragged = FALSE;
        for (int k = 0; k < count; ++k) {
            if (rows[i] == notes[k]) dragged = TRUE;
        }
        if (dragged) continue;
        if (rows[i] == target && !after) {
            for (int k = 0; k < count; ++k) ordered[out++] = notes[k];
        }
        ordered[out++] = rows[i];
        if (rows[i] == target && after) {
            for (int k = 0; k < count; ++k) ordered[out++] = notes[k];
        }
    }
    for (int i = 0; i < out && i < total; ++i) ordered[i]->all_order = slots[i];
    ScheduleSave();
    RefreshNoteList();
    SelectNoteInList(notes[0]);
}

/* A line above or below a page in the middle list, where the drop would land. */
static void DrawListDropLine(int row, BOOL after)
{
    RECT bounds;
    if (row < 0 || !ListView_GetItemRect(g_note_list, row, &bounds, LVIR_BOUNDS)) return;
    RECT client;
    GetClientRect(g_note_list, &client);
    int y = after ? bounds.bottom - 2 : bounds.top;
    RECT line = { client.left + 6, y, client.right - 6, y + 2 };
    HDC dc = GetDC(g_note_list);
    if (!dc) return;
    HBRUSH brush = CreateSolidBrush(CurrentPalette().accent);
    FillRect(dc, &line, brush);
    DeleteObject(brush);
    ReleaseDC(g_note_list, dc);
}

static void RunNoteDrag(HWND window, int start_row)
{
    if (!g_notebook_view || !g_section_list) return;
    Note *chosen[MAX_NOTES];
    int count = CollectSelectedNotes(chosen, MAX_NOTES);
    if (count <= 0) return;
    for (int i = 0; i < count; ++i) {
        if (chosen[i]->pins & PinBitForView()) {
            ShowStatusMessage(L"\U0001F4CC A pinned note stays where it is. Unpin it to move it.");
            return;
        }
    }

    /* A picture of the dragged row follows the pointer. */
    POINT cursor;
    GetCursorPos(&cursor);
    POINT origin = { 0, 0 };
    HIMAGELIST image = start_row >= 0
                           ? ListView_CreateDragImage(g_note_list, start_row, &origin)
                           : NULL;
    if (image) {
        POINT in_list = cursor;
        ScreenToClient(g_note_list, &in_list);
        ImageList_BeginDrag(image, 0, in_list.x - origin.x, in_list.y - origin.y);
        ImageList_DragEnter(NULL, cursor.x, cursor.y);
    }

    g_note_drag = TRUE;
    SetCapture(window);
    HTREEITEM tree_hot = NULL;
    int list_hot = -1;
    BOOL list_after = FALSE;
    BOOL drop = FALSE;
    MSG msg;
    while (GetCapture() == window && GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (msg.message == WM_MOUSEMOVE) {
            GetCursorPos(&cursor);
            if (image) ImageList_DragMove(cursor.x, cursor.y);
            const TreeNode *node = DropTargetAt(cursor);
            int row = -1;
            BOOL after = FALSE;
            Note *page = node ? NULL : PageDropTargetAt(cursor, chosen, count, &row, &after);
            if (image) ImageList_DragShowNolock(FALSE);
            HTREEITEM hot = node ? node->item : NULL;
            BOOL over_trash = node && node->section == SECTION_TRASH;
            if (over_trash != g_trash_drop_hot && g_trash_button) {
                g_trash_drop_hot = over_trash;
                InvalidateRect(g_trash_button, NULL, FALSE);
                UpdateWindow(g_trash_button);
            }
            if (hot != tree_hot) {
                TreeView_SelectDropTarget(g_section_list, hot);
                tree_hot = hot;
            }
            if (row != list_hot || after != list_after) {
                InvalidateRect(g_note_list, NULL, FALSE);
                UpdateWindow(g_note_list);
                DrawListDropLine(row, after);
                list_hot = row;
                list_after = after;
            }
            /* Scroll the tree when the pointer reaches its top or bottom. */
            RECT tree;
            GetWindowRect(g_section_list, &tree);
            if (cursor.x >= tree.left && cursor.x < tree.right) {
                if (cursor.y < tree.top + 18 && cursor.y >= tree.top - 30) {
                    SendMessageW(g_section_list, WM_VSCROLL, SB_LINEUP, 0);
                } else if (cursor.y > tree.bottom - 18 && cursor.y <= tree.bottom + 30) {
                    SendMessageW(g_section_list, WM_VSCROLL, SB_LINEDOWN, 0);
                }
            }
            UpdateWindow(g_section_list);
            if (image) ImageList_DragShowNolock(TRUE);
            SetCursor(LoadCursorW(NULL, node || page ? IDC_ARROW : IDC_NO));
            continue;
        }
        if (msg.message == WM_LBUTTONUP) {
            drop = TRUE;
            break;
        }
        if ((msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) ||
            msg.message == WM_RBUTTONDOWN) {
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    g_note_drag = FALSE;
    if (GetCapture() == window) ReleaseCapture();
    if (image) {
        ImageList_DragLeave(NULL);
        ImageList_EndDrag();
        ImageList_Destroy(image);
    }
    TreeView_SelectDropTarget(g_section_list, NULL);
    if (list_hot >= 0) InvalidateRect(g_note_list, NULL, FALSE);
    if (g_trash_drop_hot && g_trash_button) {
        g_trash_drop_hot = FALSE;
        InvalidateRect(g_trash_button, NULL, FALSE);
    }
    if (!drop) return;

    GetCursorPos(&cursor);
    const TreeNode *found = DropTargetAt(cursor);
    if (found) {
        TreeNode target = *found; /* the tree is rebuilt by the move */
        DropOnTree(target, chosen, count);
        return;
    }
    int row = -1;
    BOOL after = FALSE;
    Note *page = PageDropTargetAt(cursor, chosen, count, &row, &after);
    if (page) {
        if (SectionIsBranch()) DropOnBranchList(chosen, count, page, after);
        else if (SectionIsFlatList()) DropOnFlatList(chosen, count, page, after);
        else DropOnPage(chosen, count, page, after);
    } else {
        RECT list;
        GetWindowRect(g_note_list, &list);
        if (PtInRect(&list, cursor)) {
            ShowStatusMessage(L"Open All notes, a group or a branch on the left to put its pages in your own order.");
        }
    }
}

/* ---- Drag branches, groups, TAGS and the Trash up and down the list ---------
 * Drop on the top or bottom edge of a row to put the entry above or below it;
 * drop a group on the middle of a branch to put it inside. Branches, TAGS and
 * the Trash stay at the top level; a group dropped beside a top-level entry
 * leaves its branch. */
typedef struct {
    HTREEITEM item;
    WCHAR anchor[MAX_FOLDER_CHARS];
    int place;
    BOOL valid;
    BOOL clash;
} TreeDropSpot;

static void TreeDropSpotAt(POINT screen, const WCHAR *source, TreeDropSpot *spot)
{
    memset(spot, 0, sizeof(*spot));
    TVHITTESTINFO hit = { 0 };
    hit.pt = screen;
    ScreenToClient(g_section_list, &hit.pt);
    HTREEITEM item = TreeView_HitTest(g_section_list, &hit);
    const TreeNode *node = TreeNodeFromItem(item);
    RECT row;
    if (!node || !node->path[0] || FindFolder(node->path) < 0 ||
        !TreeView_GetItemRect(g_section_list, item, &row, FALSE)) {
        return;
    }
    int edge = (row.bottom - row.top) / 4;
    if (edge < 3) edge = 3;
    int place = hit.pt.y < row.top + edge ? PLACE_BEFORE
                : hit.pt.y >= row.bottom - edge ? PLACE_AFTER : PLACE_INTO;
    if (place == PLACE_INTO && !(FolderKindOf(source) == FK_GROUP &&
                                 FolderKindOf(node->path) == FK_BRANCH)) {
        place = hit.pt.y < (row.top + row.bottom) / 2 ? PLACE_BEFORE : PLACE_AFTER;
    }
    spot->item = item;
    wcscpy_s(spot->anchor, _countof(spot->anchor), node->path);
    spot->place = place;
    spot->valid = PlaceFolder(source, node->path, place, TRUE, &spot->clash);
}

/* A line where the entry would land (below a branch means below its groups). */
static void DrawTreeDropLine(const TreeDropSpot *spot)
{
    if (!spot->item || !spot->valid || spot->place == PLACE_INTO) return;
    HTREEITEM edge_item = spot->item;
    if (spot->place == PLACE_AFTER && FolderKindOf(spot->anchor) == FK_BRANCH) {
        HTREEITEM child = TreeView_GetChild(g_section_list, edge_item);
        while (child) {
            edge_item = child;
            child = TreeView_GetNextSibling(g_section_list, child);
        }
    }
    RECT row;
    if (!TreeView_GetItemRect(g_section_list, edge_item, &row, FALSE)) return;
    int y = spot->place == PLACE_BEFORE ? row.top : row.bottom - 2;
    RECT line = { row.left + 4, y, row.right - 4, y + 2 };
    HDC dc = GetDC(g_section_list);
    if (!dc) return;
    HBRUSH brush = CreateSolidBrush(CurrentPalette().accent);
    FillRect(dc, &line, brush);
    DeleteObject(brush);
    ReleaseDC(g_section_list, dc);
}

static void RunTreeDrag(HWND window, HTREEITEM dragged)
{
    const TreeNode *start = TreeNodeFromItem(dragged);
    if (!start || !start->path[0] || FindFolder(start->path) < 0) return;
    WCHAR source[MAX_FOLDER_CHARS];
    wcscpy_s(source, _countof(source), start->path);

    g_note_drag = TRUE;
    SetCapture(window);
    TreeDropSpot shown;
    memset(&shown, 0, sizeof(shown));
    BOOL drop = FALSE;
    MSG msg;
    while (GetCapture() == window && GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (msg.message == WM_MOUSEMOVE) {
            POINT cursor;
            GetCursorPos(&cursor);
            TreeDropSpot spot;
            TreeDropSpotAt(cursor, source, &spot);
            if (spot.item != shown.item || spot.place != shown.place ||
                spot.valid != shown.valid) {
                TreeView_SelectDropTarget(g_section_list, NULL);
                InvalidateRect(g_section_list, NULL, FALSE);
                UpdateWindow(g_section_list);
                if (spot.valid && spot.place == PLACE_INTO) {
                    TreeView_SelectDropTarget(g_section_list, spot.item);
                }
                DrawTreeDropLine(&spot);
                shown = spot;
            }
            RECT tree;
            GetWindowRect(g_section_list, &tree);
            if (cursor.x >= tree.left && cursor.x < tree.right) {
                if (cursor.y < tree.top + 18 && cursor.y >= tree.top - 30) {
                    SendMessageW(g_section_list, WM_VSCROLL, SB_LINEUP, 0);
                } else if (cursor.y > tree.bottom - 18 && cursor.y <= tree.bottom + 30) {
                    SendMessageW(g_section_list, WM_VSCROLL, SB_LINEDOWN, 0);
                }
            }
            SetCursor(LoadCursorW(NULL, spot.valid ? IDC_ARROW : IDC_NO));
            continue;
        }
        if (msg.message == WM_LBUTTONUP) {
            drop = TRUE;
            break;
        }
        if ((msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) ||
            msg.message == WM_RBUTTONDOWN) {
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    g_note_drag = FALSE;
    if (GetCapture() == window) ReleaseCapture();
    TreeView_SelectDropTarget(g_section_list, NULL);
    InvalidateRect(g_section_list, NULL, FALSE);
    if (!drop) return;

    POINT cursor;
    GetCursorPos(&cursor);
    TreeDropSpot spot;
    TreeDropSpotAt(cursor, source, &spot);
    if (!spot.item) return;
    if (spot.clash) {
        ShowStatusMessage(L"There is already a group with that name there.");
        return;
    }
    if (!spot.valid) return;
    FlushPaneToNote();
    PlaceFolder(source, spot.anchor, spot.place, FALSE, NULL);
    RefreshNoteList();
}
/* ---- Manager ribbon ---------------------------------------------------------
 * Most ribbon buttons act on every note selected in the list, so a batch of
 * notes can be tagged, coloured, reminded or updated in one go. Text buttons
 * (Insert, To-do, Time stamp...) act on the page open in the notebook pane,
 * or on the single selected note in list view. */
static BOOL PaneIsEditable(void)
{
    return g_notebook_view && g_pane_note && NoteExists(g_pane_note) &&
           g_pane_note->editor && g_pane_editor && IsWindowEnabled(g_pane_editor);
}

static Note *RibbonTextNote(void)
{
    if (g_notebook_view) {
        return PaneIsEditable() && !g_pane_note->sealed ? g_pane_note : NULL;
    }
    Note *chosen[2];
    return CollectSelectedNotes(chosen, 2) == 1 && !chosen[0]->sealed ? chosen[0]
                                                                       : NULL;
}

/* The editor the Format/Insert/Draw/Review buttons work in. */
static HWND RibbonTextEditor(void)
{
    Note *note = RibbonTextNote();
    if (!note) return NULL;
    return g_notebook_view && note == g_pane_note ? g_pane_editor : note->editor;
}

static void MarkPaneEdited(void)
{
    g_note_ahead = FALSE; /* a deliberate change made in the pane */
    g_pane_dirty = TRUE;
    SetTimer(g_manager, ID_PANE_SYNC_TIMER, 300, NULL);
}

static void FormatStamp(WCHAR *text, size_t capacity)
{
    SYSTEMTIME now;
    GetLocalTime(&now);
    WCHAR date[48] = L"";
    WCHAR time[32] = L"";
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &now, NULL, date,
                    (int)_countof(date), NULL);
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &now, NULL, time,
                    (int)_countof(time));
    swprintf_s(text, capacity, L"[%s %s]", date, time);
}

/* Run a note-editor command (link, picture, highlight...) where the ribbon
 * points: through the note's own editor, as the pane's right-click menu does,
 * so links and pictures behave exactly as on the desktop. */
static void RibbonEditorCommand(UINT command)
{
    Note *note = RibbonTextNote();
    if (!note) return;
    if (g_notebook_view && note == g_pane_note && !note->sealed) {
        if (IsInPlaceCommand(command)) {
            RibbonFormatCommand(command);
            return;
        }
        if (IsPaneInsert(command)) {
            InsertOnPage(note, command);
            return;
        }
    }
    if (g_notebook_view && note == g_pane_note) {
        HWND real_editor = note->editor;
        CHARRANGE selection;
        SendMessageW(g_pane_editor, EM_EXGETSEL, 0, (LPARAM)&selection);
        FlushPaneToNote();
        SendMessageW(real_editor, EM_EXSETSEL, 0, (LPARAM)&selection);
        HandleEditorCommand(note, command);
        if (NoteExists(note) && note == g_pane_note) {
            SendMessageW(real_editor, EM_EXGETSEL, 0, (LPARAM)&selection);
            LoadNoteIntoPane(note, TRUE);
            SendMessageW(g_pane_editor, EM_EXSETSEL, 0, (LPARAM)&selection);
            SetFocus(g_pane_editor);
        }
        return;
    }
    HandleEditorCommand(note, command);
    ScheduleSave();
}

static void RibbonInsertText(const WCHAR *text)
{
    Note *note = RibbonTextNote();
    if (!note) return;
    if (g_notebook_view && note == g_pane_note) {
        SetFocus(g_pane_editor);
        SendMessageW(g_pane_editor, EM_REPLACESEL, TRUE, (LPARAM)text);
        MarkPaneEdited();
        return;
    }
    ReplaceSelection(note, text);
    MarkNoteModified(note);
}

static void RibbonFormatLines(BOOL checklist)
{
    Note *note = RibbonTextNote();
    if (!note) return;
    if (g_notebook_view && note == g_pane_note) {
        SetFocus(g_pane_editor);
        if (checklist) ToggleChecklistLinesOn(g_pane_editor);
        MarkPaneEdited();
        return;
    }
    if (checklist) ToggleChecklistOnSelection(note);
}

/* Append "[date time] text" as a new last line of a note. */
static void AppendLineToEditor(HWND editor, const WCHAR *line)
{
    GETTEXTLENGTHEX query = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    LONG length = (LONG)SendMessageW(editor, EM_GETTEXTLENGTHEX, (WPARAM)&query, 0);
    CHARRANGE end = { length, length };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&end);
    if (length > 0) {
        WCHAR last[2] = { 0 };
        TEXTRANGEW range = { { length - 1, length }, last };
        SendMessageW(editor, EM_GETTEXTRANGE, 0, (LPARAM)&range);
        if (last[0] != L'\r' && last[0] != L'\n') {
            SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)L"\r\n");
        }
    }
    SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)line);
}

static void AddUpdateToSelected(HWND owner)
{
    Note *chosen[MAX_NOTES];
    int count = CollectSelectedNotes(chosen, MAX_NOTES);
    if (count <= 0) return;
    WCHAR title[96];
    if (count == 1) {
        wcscpy_s(title, _countof(title), L"Add an update to the selected note");
    } else {
        swprintf_s(title, _countof(title), L"Add an update to %d selected notes",
                   count);
    }
    WCHAR update[512] = L"";
    if (!PromptForText(owner, title, update, _countof(update))) return;
    WCHAR stamp[96];
    FormatStamp(stamp, _countof(stamp));
    WCHAR line[640];
    swprintf_s(line, _countof(line), L"%s %s", stamp, update);

    FlushPaneToNote();
    BOOL pane_changed = FALSE;
    int added = 0, skipped = 0;
    for (int i = 0; i < count; ++i) {
        Note *note = chosen[i];
        if (!NoteExists(note) || !note->editor) continue;
        if (note->sealed) {
            ++skipped;
            continue;
        }
        AppendLineToEditor(note->editor, line);
        MarkNoteModified(note);
        ++added;
        if (note == g_pane_note) pane_changed = TRUE;
    }
    ScheduleSave();
    if (pane_changed && g_pane_note) LoadNoteIntoPane(g_pane_note, TRUE);
    RefreshNoteList();
    WCHAR message[160];
    if (skipped) {
        swprintf_s(message, _countof(message),
                   L"Update added to %d note%s. %d locked note%s skipped - unlock "
                   L"them first.", added, added == 1 ? L"" : L"s", skipped,
                   skipped == 1 ? L" was" : L"s were");
    } else {
        swprintf_s(message, _countof(message), L"\u2714 Update added to %d note%s.",
                   added, added == 1 ? L"" : L"s");
    }
    ShowStatusMessage(message);
}

/* Run a Note-menu command (colour, reminder, on top...) on several notes. */
static void RunNoteCommandOn(Note **notes, int count, UINT command)
{
    FlushPaneToNote();
    for (int i = 0; i < count; ++i) {
        if (!NoteExists(notes[i])) continue;
        g_command_note = notes[i];
        HandleCommand(g_manager, command);
    }
    g_command_note = NULL;
    if (g_pane_note && NoteExists(g_pane_note)) LoadNoteIntoPane(g_pane_note, TRUE);
    RefreshNoteList();
}

/* For toggles across a selection: if every note already has the setting the
 * button turns it off for all of them, otherwise it turns it on for all. */
static BOOL NoteHasToggle(const Note *note, UINT command)
{
    switch (command) {
    case NOTED_RIBBON_PIN:
        return NoteIsPinned(note);
    case NOTED_RIBBON_ON_TOP:
        return note->topmost;
    case NOTED_RIBBON_REMIND_DAILY:
        return ALARM_KIND(note->alarm_repeat) == ALARM_REPEAT_DAILY;
    default:
        return ALARM_KIND(note->alarm_repeat) == ALARM_REPEAT_WEEKLY ||
               ALARM_KIND(note->alarm_repeat) == ALARM_REPEAT_DAYS;
    }
}

static BOOL AllNotesHave(Note **notes, int count, UINT command)
{
    if (count <= 0) return FALSE;
    for (int i = 0; i < count; ++i) {
        if (!NoteHasToggle(notes[i], command)) return FALSE;
    }
    return TRUE;
}

/* The notes whose setting differs from where the button will put it. */
static int NotesNeedingToggle(Note **notes, int count, UINT command, Note **out)
{
    BOOL turn_on = !AllNotesHave(notes, count, command);
    int found = 0;
    for (int i = 0; i < count; ++i) {
        if (NoteHasToggle(notes[i], command) != turn_on) out[found++] = notes[i];
    }
    return found;
}

static BOOL AllSelectedHave(UINT command)
{
    Note *chosen[MAX_NOTES];
    int count = CollectSelectedNotes(chosen, MAX_NOTES);
    return AllNotesHave(chosen, count, command);
}

static void ShowRibbonColourMenu(HWND window, Note **chosen, int count)
{
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, IDM_COLOR_CUSTOM, L"&Custom...");
    AppendColorGrid(menu, kPaperColors, IDM_SWATCH_NOTE, -1, 0);
    POINT at = { 0, 0 };
    NotedMainMenuGetAnchor(g_main_menu, &at);
    UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN,
                                  at.x, at.y, 0, window, NULL);
    DestroyMenu(menu);
    if (!command) return;
    if (command != IDM_COLOR_CUSTOM) {
        RunNoteCommandOn(chosen, count, command);
        return;
    }
    FlushPaneToNote();
    Note *first = chosen[0];
    COLORREF before = first->color;
    ChooseEditorColor(first, FALSE, TRUE);
    if (NoteExists(first) && first->color != before) {
        for (int i = 1; i < count; ++i) {
            if (NoteExists(chosen[i])) SetNoteColor(chosen[i], first->color);
        }
    }
    if (g_pane_note && NoteExists(g_pane_note)) LoadNoteIntoPane(g_pane_note, TRUE);
    RefreshNoteList();
}

/* Text formatting from the ribbon. In the notebook the pane is lent to the
 * note as its editor for the length of the command, so formatting applies
 * directly where the user is typing (and stays undoable). */
static void RibbonFormatCommand(UINT command)
{
    Note *note = RibbonTextNote();
    if (!note) return;
    if (g_notebook_view && note == g_pane_note) {
        ClearLinkHover(note);
        HWND real_editor = note->editor;
        note->editor = g_pane_editor;
        HandleEditorCommand(note, command);
        if (NoteExists(note)) note->editor = real_editor;
        if (NoteExists(note) && note == g_pane_note) {
            MarkPaneEdited();
            SetFocus(g_pane_editor);
        }
        NotedMainMenuRefresh(g_main_menu);
        return;
    }
    HandleEditorCommand(note, command);
    ScheduleSave();
    NotedMainMenuRefresh(g_main_menu);
}

static UINT TrackRibbonMenu(HWND window, HMENU menu)
{
    POINT at = { 0, 0 };
    NotedMainMenuGetAnchor(g_main_menu, &at);
    UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN,
                                  at.x, at.y, 0, window, NULL);
    DestroyMenu(menu);
    return command;
}

static void RibbonStepSize(int direction)
{
    HWND editor = RibbonTextEditor();
    if (!editor) return;
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    SendMessageW(editor, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&format);
    int points = (format.dwMask & CFM_SIZE) ? (int)(format.yHeight / 20) : 11;
    int pick = -1;
    for (int i = 0; i < (int)_countof(g_size_points); ++i) {
        if (direction > 0 && g_size_points[i] > points) {
            pick = i;
            break;
        }
        if (direction < 0 && g_size_points[i] < points) pick = i;
    }
    if (pick >= 0) RibbonFormatCommand(g_size_commands[pick]);
}

/* View > Transparency: how see-through the selected notes are on the desktop. */
static void ShowRibbonTransparencyMenu(HWND window, Note **notes, int count)
{
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    int current = notes[0]->opacity > 0 ? notes[0]->opacity : 100;
    for (int i = 0; i < 7; ++i) {
        WCHAR label[24];
        if (i == 0) wcscpy_s(label, _countof(label), L"None (solid)");
        else swprintf_s(label, _countof(label), L"%d%%", i * 10);
        AppendMenuW(menu, MF_STRING | (current == 100 - i * 10 ? MF_CHECKED : 0), IDM_OPACITY_100 + i, label);
    }
    UINT command = TrackRibbonMenu(window, menu);
    if (command >= IDM_OPACITY_100 && command < IDM_OPACITY_100 + 7) {
        FlushPaneToNote();
        int opacity = 100 - (int)(command - IDM_OPACITY_100) * 10;
        for (int i = 0; i < count; ++i) {
            if (NoteExists(notes[i])) SetNoteOpacity(notes[i], opacity);
        }
        RefreshNoteList();
    }
}

static void ShowRibbonSizeMenu(HWND window)
{
    HWND editor = RibbonTextEditor();
    if (!editor) return;
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    SendMessageW(editor, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&format);
    int points = (format.dwMask & CFM_SIZE) ? (int)(format.yHeight / 20) : 0;
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    for (size_t i = 0; i < _countof(g_size_points); ++i) {
        WCHAR label[16];
        swprintf_s(label, _countof(label), L"%u pt", g_size_points[i]);
        AppendMenuW(menu, MF_STRING | (g_size_points[i] == points ? MF_CHECKED : 0),
                    g_size_commands[i], label);
    }
    UINT command = TrackRibbonMenu(window, menu);
    if (command) RibbonFormatCommand(command);
}

static void ShowRibbonTextColorMenu(HWND window)
{
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, IDM_TEXT_AUTOMATIC, L"&Automatic");
    AppendMenuW(menu, MF_STRING, IDM_TEXT_WHEEL, L"&Custom...");
    AppendColorGrid(menu, kInkColors, IDM_SWATCH_TEXT, RECENT_TEXT, IDM_TEXT_RECENT);
    UINT command = TrackRibbonMenu(window, menu);
    if (command) RibbonFormatCommand(command);
}

static void ShowRibbonCaseMenu(HWND window)
{
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, IDM_CASE_UPPER, L"&UPPERCASE");
    AppendMenuW(menu, MF_STRING, IDM_CASE_LOWER, L"&lowercase");
    AppendMenuW(menu, MF_STRING, IDM_CASE_TITLE, L"&Title Case");
    UINT command = TrackRibbonMenu(window, menu);
    if (command) RibbonFormatCommand(command);
}

/* State of Bold, Italic, alignment... at the cursor, for the ribbon. */
static UINT RibbonFormatState(UINT command)
{
    HWND editor = RibbonTextEditor();
    if (!editor) return 0;
    UINT state = NOTED_RIBBON_ENABLED;
    if (command >= NOTED_RIBBON_BOLD && command <= NOTED_RIBBON_STRIKE) {
        CHARFORMAT2W format = { 0 };
        format.cbSize = sizeof(format);
        SendMessageW(editor, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&format);
        DWORD mask = command == NOTED_RIBBON_BOLD        ? CFM_BOLD
                     : command == NOTED_RIBBON_ITALIC    ? CFM_ITALIC
                     : command == NOTED_RIBBON_UNDERLINE ? CFM_UNDERLINE
                                                         : CFM_STRIKEOUT;
        DWORD effect = command == NOTED_RIBBON_BOLD        ? CFE_BOLD
                       : command == NOTED_RIBBON_ITALIC    ? CFE_ITALIC
                       : command == NOTED_RIBBON_UNDERLINE ? CFE_UNDERLINE
                                                           : CFE_STRIKEOUT;
        if ((format.dwMask & mask) && (format.dwEffects & effect)) {
            state |= NOTED_RIBBON_CHECKED;
        }
    } else if ((command >= NOTED_RIBBON_ALIGN_LEFT &&
                command <= NOTED_RIBBON_ALIGN_RIGHT) ||
               command == NOTED_RIBBON_BULLETS || command == NOTED_RIBBON_NUMBERED) {
        PARAFORMAT2 paragraph = { 0 };
        paragraph.cbSize = sizeof(paragraph);
        SendMessageW(editor, EM_GETPARAFORMAT, 0, (LPARAM)&paragraph);
        BOOL on = command == NOTED_RIBBON_BULLETS
                      ? paragraph.wNumbering == PFN_BULLET
                  : command == NOTED_RIBBON_NUMBERED
                      ? (paragraph.wNumbering == PFN_ARABIC || paragraph.wNumbering == PFN_LCLETTER ||
                         paragraph.wNumbering == PFN_LCROMAN)
                  : command == NOTED_RIBBON_ALIGN_CENTER
                      ? paragraph.wAlignment == PFA_CENTER
                  : command == NOTED_RIBBON_ALIGN_RIGHT
                      ? paragraph.wAlignment == PFA_RIGHT
                      : paragraph.wAlignment != PFA_CENTER &&
                            paragraph.wAlignment != PFA_RIGHT;
        if (on) state |= NOTED_RIBBON_CHECKED;
    }
    return state;
}

/* ---- Drawing --------------------------------------------------------------- */
static COLORREF g_shape_color = RGB(225, 38, 38); /* colour of the quick shapes */

/* After "Insert into note": how should the drawing sit with the text? Returns 1..6, or 0 if the menu
 * was dismissed (the drawing then goes in line with the text). */
static int ChoosePicturePlacement(HWND window)
{
    HMENU menu = CreatePopupMenu();
    if (!menu) return 0;
    AppendMenuW(menu, MF_STRING, 1, L"In line with the text");
    AppendMenuW(menu, MF_STRING, 2, L"In line, in the centre");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, 3, L"Floating - in front of the text");
    AppendMenuW(menu, MF_STRING, 4, L"Floating - behind the text");
    AppendMenuW(menu, MF_STRING, 5, L"Floating - text around it");
    AppendMenuW(menu, MF_STRING, 6, L"Floating - text above and below");
    POINT at;
    GetCursorPos(&at);
    SetForegroundWindow(window);
    int pick = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, at.x, at.y, 0, window, NULL);
    DestroyMenu(menu);
    return pick;
}

/* Puts the drawing on the note as a floating picture (see shapes.c). */
static BOOL PlaceDrawingFloating(Note *note, HWND editor, IStream *stream, int placement)
{
    STATSTG info;
    LARGE_INTEGER zero = { 0 };
    if (FAILED(stream->lpVtbl->Stat(stream, &info, STATFLAG_NONAME)) || info.cbSize.QuadPart <= 0 ||
        info.cbSize.QuadPart > 64 * 1024 * 1024) {
        return FALSE;
    }
    ULONG size = (ULONG)info.cbSize.QuadPart, got = 0;
    BYTE *data = (BYTE *)malloc(size);
    if (!data) return FALSE;
    stream->lpVtbl->Seek(stream, zero, STREAM_SEEK_SET, NULL);
    BOOL ok = SUCCEEDED(stream->lpVtbl->Read(stream, data, size, &got)) && got == size;
    WCHAR temp[MAX_PATH], path[MAX_PATH + 40];
    if (ok) {
        GetTempPathW(MAX_PATH, temp);
        swprintf_s(path, _countof(path), L"%sNotedDrawing%08lX.png", temp, (unsigned long)GetTickCount());
        HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        DWORD written = 0;
        ok = file != INVALID_HANDLE_VALUE && WriteFile(file, data, size, &written, NULL) && written == size;
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    }
    free(data);
    if (!ok) return FALSE;
    UpdatePictureDir();
    ok = ShapesAddPicture(editor, &note->shapes, path);
    EraseFile(path);
    if (!ok) return FALSE;
    static const int actions[] = { 0, 0, 0, SHAPE_ACTION_FRONT, SHAPE_ACTION_BEHIND, SHAPE_ACTION_SQUARE,
                                   SHAPE_ACTION_TOPBOTTOM };
    ShapesAction(note->shapes, actions[placement], editor);
    ShapesChanged(note, editor);
    return TRUE;
}

static UINT TrackRibbonMenu(HWND window, HMENU menu);
/* Draw > Marker: pick a colour or a size and the marker is in the hand. */
static void ShowRibbonMarkerMenu(HWND window)
{
    static const WCHAR *names[] = { L"Yellow", L"Green", L"Pink", L"Blue", L"Orange" };
    static const COLORREF colors[] = { RGB(255, 226, 40), RGB(110, 220, 90), RGB(255, 105, 180),
                                       RGB(70, 170, 255), RGB(255, 140, 30) };
    static const WCHAR *sizes[] = { L"Thin", L"Medium", L"Thick" };
    static const int widths[] = { 10, 18, 32 };
    HWND editor = RibbonTextEditor();
    if (!RibbonTextNote() || !editor) return;
    BOOL on = ShapesTool() == SHAPE_TOOL_MARKER;
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    for (int i = 0; i < 5; ++i)
        AppendMenuW(menu, MF_STRING | (ShapesMarkerColor() == colors[i] ? MF_CHECKED : 0), 1 + i, names[i]);
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    for (int i = 0; i < 3; ++i)
        AppendMenuW(menu, MF_STRING | (ShapesMarkerWidth() == widths[i] ? MF_CHECKED : 0), 11 + i, sizes[i]);
    if (on) {
        AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
        AppendMenuW(menu, MF_STRING, 20, L"Turn the marker off");
    }
    UINT picked = TrackRibbonMenu(window, menu);
    if (!picked) return;
    if (picked == 20) {
        ShapesSetTool(SHAPE_TOOL_NONE);
        ShowStatusMessage(L"Marker off.");
    } else {
        if (picked >= 1 && picked <= 5) ShapesSetMarker(colors[picked - 1], ShapesMarkerWidth());
        else if (picked >= 11 && picked <= 13) ShapesSetMarker(ShapesMarkerColor(), widths[picked - 11]);
        ShapesSetTool(SHAPE_TOOL_MARKER);
        ShowStatusMessage(L"Marker on: draw anywhere on the note. Press Esc when you are done.");
    }
    SetFocus(editor);
    NotedMainMenuRefresh(g_main_menu);
}

static void RibbonDraw(HWND window, int tool, BOOL markup)
{
    Note *note = RibbonTextNote();
    HWND editor = RibbonTextEditor();
    if (!note || !editor) return;
    SketchResult result;
    BOOL quick = !markup && (tool == SKETCH_BOX || tool == SKETCH_CIRCLE || tool == SKETCH_ARROW ||
                             tool == SKETCH_LINE);
    if (quick) {
        /* A ready-made shape goes straight into the note as a picture; drag its corner to resize. */
        if (!SketchQuickShape(tool, g_shape_color, &result)) return;
    } else if (!SketchRun(window, tool, note->color, markup, &result)) {
        return;
    }
    if (!NoteExists(note) || RibbonTextEditor() != editor) {
        result.png->lpVtbl->Release(result.png);
        return;
    }
    int placement = quick ? 1 : (result.placement >= 1 && result.placement <= 6 ? result.placement : 1);
    if (placement >= 3 && PlaceDrawingFloating(note, editor, result.png, placement)) {
        result.png->lpVtbl->Release(result.png);
        SetFocus(editor);
        return;
    }
    if (placement == 2) {
        PARAFORMAT2 centre = { 0 };
        centre.cbSize = sizeof(centre);
        centre.dwMask = PFM_ALIGNMENT;
        centre.wAlignment = PFA_CENTER;
        SendMessageW(editor, EM_SETPARAFORMAT, 0, (LPARAM)&centre);
    }
    /* Picture size in HIMETRIC, shrunk to fit the note's width. */
    RECT client;
    GetClientRect(editor, &client);
    double width_px = result.width, height_px = result.height;
    double room = client.right - 40.0;
    if (room > 60.0 && width_px > room) {
        height_px *= room / width_px;
        width_px = room;
    }
    double room_height = client.bottom - 70.0; /* the whole drawing must fit in view, with a line under it */
    if (room_height > 100.0 && height_px > room_height) {
        width_px *= room_height / height_px;
        height_px = room_height;
    }
    RICHEDIT_IMAGE_PARAMETERS parameters = { 0 };
    parameters.xWidth = (LONG)(width_px * 2540.0 / 96.0);
    parameters.yHeight = (LONG)(height_px * 2540.0 / 96.0);
    parameters.Type = TA_BASELINE;
    parameters.pwszAlternateText = markup ? L"Marked-up picture" : quick ? L"Shape" : L"Drawing";
    parameters.pIStream = result.png;
    SetFocus(editor);
    LRESULT inserted = SendMessageW(editor, EM_INSERTIMAGE, 0, (LPARAM)&parameters);
    result.png->lpVtbl->Release(result.png);
    if (inserted != S_OK) {
        MessageBoxW(window, L"Noted could not put the drawing into the note.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return;
    }
    if (!quick) SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)L"\r\n");
    if (placement == 2) {
        PARAFORMAT2 left = { 0 };
        left.cbSize = sizeof(left);
        left.dwMask = PFM_ALIGNMENT;
        left.wAlignment = PFA_LEFT;
        SendMessageW(editor, EM_SETPARAFORMAT, 0, (LPARAM)&left); /* the text after it starts at the left */
    }
    if (editor == g_pane_editor) {
        MarkPaneEdited();
    } else {
        MarkNoteModified(note);
        ScheduleSave();
    }
}

/* Draw > Shape style: colour and thickness of new shapes (and of the selected one). */
static void ShowShapeColourMenu(HWND window)
{
    static const COLORREF colours[] = { RGB(225, 38, 38), RGB(245, 128, 0), RGB(242, 196, 0),
                                        RGB(24, 150, 72), RGB(30, 100, 220), RGB(128, 52, 182),
                                        RGB(32, 32, 36), RGB(255, 255, 255) };
    static const WCHAR *const names[] = { L"Red", L"Orange", L"Yellow", L"Green", L"Blue", L"Purple",
                                          L"Black", L"White" };
    static const int widths[] = { 2, 3, 6 };
    static const WCHAR *const width_names[] = { L"Thin line", L"Medium line", L"Thick line" };
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    for (int i = 0; i < 8; ++i) {
        AppendMenuW(menu, MF_STRING | (colours[i] == ShapesColor() ? MF_CHECKED : 0), 1 + i, names[i]);
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    for (int i = 0; i < 3; ++i) {
        AppendMenuW(menu, MF_STRING | (widths[i] == ShapesWidth() ? MF_CHECKED : 0), 20 + i, width_names[i]);
    }
    UINT pick = TrackRibbonMenu(window, menu);
    COLORREF colour = ShapesColor();
    int width = 0;
    if (pick >= 1 && pick <= 8) {
        colour = colours[pick - 1];
        ShapesSetColor(colour);
    } else if (pick >= 20 && pick <= 22) {
        width = widths[pick - 20];
        ShapesSetWidth(width);
    } else {
        return;
    }
    Note *note = RibbonTextNote();
    if (note && ShapesStyleSelected(note->shapes, colour, width)) ShapesChanged(note, RibbonTextEditor());
}

/* Draw > Floating picture: a picture that is not part of the text. */
static void RibbonFloatingPicture(HWND window)
{
    Note *note = RibbonTextNote();
    HWND editor = RibbonTextEditor();
    if (!note || !editor) return;
    WCHAR path[32768] = L"";
    OPENFILENAMEW dialog = { 0 };
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = window;
    dialog.lpstrFile = path;
    dialog.nMaxFile = (DWORD)_countof(path);
    dialog.lpstrFilter = L"Pictures\0*.png;*.jpg;*.jpeg;*.gif;*.bmp;*.tif;*.tiff\0All files\0*.*\0\0";
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_DONTADDTORECENT;
    if (!GetOpenFileNameW(&dialog)) return;
    UpdatePictureDir();
    if (!NoteExists(note) || RibbonTextEditor() != editor) return;
    if (ShapesAddPicture(editor, &note->shapes, path)) {
        SetFocus(editor);
        ShapesChanged(note, editor);
    } else {
        MessageBoxW(window, L"Noted could not use this picture. Try PNG, JPEG, GIF, BMP or TIFF.", APP_TITLE,
                    MB_OK | MB_ICONERROR);
    }
}

static void RibbonShapeAction(int action);
static void RibbonEditPicture(HWND window);

/* The picture bytes (PNG or JPEG) inside the RTF of one picture, and its size in twips. */
static BYTE *PictureFromRtf(const BYTE *rtf, size_t length, size_t *size, int *width_twips, int *height_twips)
{
    *size = 0;
    *width_twips = *height_twips = 0;
    const char *text = (const char *)rtf;
    const char *blip = NULL;
    for (size_t i = 0; i + 9 < length && !blip; ++i) {
        if (text[i] == '\\' && (strncmp(text + i, "\\pngblip", 8) == 0 || strncmp(text + i, "\\jpegblip", 9) == 0)) {
            blip = text + i;
        }
    }
    if (!blip) return NULL;
    /* the sizes come around the picture type word, before or after it */
    const char *from = blip > text + 300 ? blip - 300 : text;
    const char *to = blip + 300 < text + length ? blip + 300 : text + length;
    int scale_x = 100, scale_y = 100; /* the size shown is the picture's own size times these percentages */
    for (const char *q = from; q + 12 < to; ++q) {
        if (*q != '\\') continue;
        if (strncmp(q, "\\picwgoal", 9) == 0) *width_twips = atoi(q + 9);
        else if (strncmp(q, "\\pichgoal", 9) == 0) *height_twips = atoi(q + 9);
        else if (strncmp(q, "\\picscalex", 10) == 0) scale_x = atoi(q + 10);
        else if (strncmp(q, "\\picscaley", 10) == 0) scale_y = atoi(q + 10);
    }
    if (scale_x > 0 && scale_x != 100) *width_twips = (int)((long long)*width_twips * scale_x / 100);
    if (scale_y > 0 && scale_y != 100) *height_twips = (int)((long long)*height_twips * scale_y / 100);
    const char *p = blip + 1;
    while (p < text + length && *p != ' ' && *p != '\r' && *p != '\n') ++p; /* the end of the control word */
    BYTE *bytes = (BYTE *)malloc(length / 2 + 1);
    if (!bytes) return NULL;
    size_t count = 0;
    int high = -1;
    for (; p < text + length && *p != '}'; ++p) {
        int digit = *p >= '0' && *p <= '9' ? *p - '0' : *p >= 'a' && *p <= 'f' ? *p - 'a' + 10
                    : *p >= 'A' && *p <= 'F' ? *p - 'A' + 10 : -1;
        if (digit < 0) continue;
        if (high < 0) {
            high = digit;
        } else {
            bytes[count++] = (BYTE)(high * 16 + digit);
            high = -1;
        }
    }
    if (count < 16) {
        free(bytes);
        return NULL;
    }
    *size = count;
    return bytes;
}

/* Draw > Make floating: the picture clicked in the text (inserted, drawn or an emoji) becomes a floating
 * picture, in the same place and at the same size, with the text above and below it. */
static void MakePictureFloating(HWND window, Note *note, HWND editor)
{
    if (!note || !editor) return;
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    /* the picture is the one character selected, or the one just after or before the cursor */
    LONG candidates[2] = { -1, -1 };
    if (selection.cpMax - selection.cpMin == 1) {
        candidates[0] = selection.cpMin;
    } else if (selection.cpMax == selection.cpMin) {
        candidates[0] = selection.cpMin;
        candidates[1] = selection.cpMin > 0 ? selection.cpMin - 1 : -1;
    }
    LONG cp = -1;
    CHARRANGE one = { 0, 0 };
    size_t size = 0;
    int width_twips = 0, height_twips = 0;
    BYTE *bytes = NULL;
    for (int k = 0; k < 2 && !bytes; ++k) {
        if (candidates[k] < 0) continue;
        one.cpMin = candidates[k];
        one.cpMax = candidates[k] + 1;
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&one);
        MemoryStream rtf = { 0 };
        EDITSTREAM stream = { 0 };
        stream.dwCookie = (DWORD_PTR)&rtf;
        stream.pfnCallback = RtfWriteCallback;
        SendMessageW(editor, EM_STREAMOUT, SF_RTF | SFF_SELECTION, (LPARAM)&stream);
        if (rtf.data && !rtf.failed) {
            bytes = PictureFromRtf(rtf.data, rtf.length, &size, &width_twips, &height_twips);
            if (bytes) cp = candidates[k];
        }
        free(rtf.data);
    }
    if (!bytes) {
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&selection);
        MessageBoxW(window, L"Click the picture in the text first, then choose Make floating.", APP_TITLE,
                    MB_OK | MB_ICONINFORMATION);
        return;
    }
    one.cpMin = cp;
    one.cpMax = cp + 1;
    POINTL at = { 0, 0 };
    SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&at, cp);
    POINT scroll = { 0, 0 };
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    HDC dc = GetDC(editor);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc) ReleaseDC(editor, dc);
    int width = width_twips > 0 ? MulDiv(width_twips, dpi, 1440) : 0;
    int height = height_twips > 0 ? MulDiv(height_twips, dpi, 1440) : 0;

    WCHAR folder[MAX_PATH], temporary[MAX_PATH];
    GetTempPathW(_countof(folder), folder);
    swprintf_s(temporary, _countof(temporary), L"%snoted_float_%lu.png", folder, GetTickCount());
    BOOL written = FALSE;
    FILE *file = _wfopen(temporary, L"wb");
    if (file) {
        written = fwrite(bytes, 1, size, file) == size;
        fclose(file);
    }
    free(bytes);
    UpdatePictureDir();
    BOOL added = written && ShapesAddPictureAt(editor, &note->shapes, temporary, (int)at.x < 0 ? 0 : (int)at.x,
                                               (int)at.y + scroll.y, width, height, 3);
    EraseFile(temporary);
    if (!added) {
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&selection);
        MessageBoxW(window, L"Noted could not make this picture float.", APP_TITLE, MB_OK | MB_ICONINFORMATION);
        return;
    }
    /* the picture is a floating one now: take the copy out of the line */
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&one);
    SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)L"");
    if (editor == g_pane_editor) MarkPaneEdited();
    else {
        MarkNoteModified(note);
        ScheduleSave();
    }
    ShapesChanged(note, editor);
    SetFocus(editor);
}

static void RibbonMakeFloating(HWND window)
{
    MakePictureFloating(window, RibbonTextNote(), RibbonTextEditor());
}

/* The inline picture under a point of the editor (client coordinates): its character position, or -1. */
/* The picture selected in the line of text (the selection is just that picture), opened on the Drawing board;
 * the changed picture takes its place at the size it was shown. */
static BOOL EditInlinePicture(HWND window, Note *note, HWND editor)
{
    if (!note || !editor || note->sealed || note->trashed_day) return FALSE;
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    if (selection.cpMax != selection.cpMin + 1) return FALSE;
    MemoryStream rtf = { 0 };
    EDITSTREAM stream = { 0 };
    stream.dwCookie = (DWORD_PTR)&rtf;
    stream.pfnCallback = RtfWriteCallback;
    SendMessageW(editor, EM_STREAMOUT, SF_RTF | SFF_SELECTION, (LPARAM)&stream);
    size_t size = 0;
    int width_twips = 0, height_twips = 0;
    BYTE *bytes = rtf.data && !rtf.failed ? PictureFromRtf(rtf.data, rtf.length, &size, &width_twips, &height_twips)
                                          : NULL;
    free(rtf.data);
    if (!bytes) return FALSE;
    SketchResult result = { 0 };
    int shown_w = 0, shown_h = 0;
    BOOL ok = SketchEditPicture(window, bytes, size, 0, &shown_w, &shown_h, &result);
    free(bytes);
    if (!ok) return TRUE; /* closed without saving: nothing changes */
    if (!NoteExists(note) || note->sealed || (editor == g_pane_editor && note != g_pane_note)) {
        result.png->lpVtbl->Release(result.png);
        return TRUE;
    }
    /* the size it was shown at, for the picture as it opened; the changed one keeps that scale */
    double scale_x = shown_w > 0 && width_twips > 0 ? (double)width_twips / shown_w : 15.0;
    double scale_y = shown_h > 0 && height_twips > 0 ? (double)height_twips / shown_h : scale_x;
    RICHEDIT_IMAGE_PARAMETERS parameters = { 0 };
    parameters.xWidth = (LONG)(result.width * scale_x * 2540.0 / 1440.0);  /* twips to HIMETRIC */
    parameters.yHeight = (LONG)(result.height * scale_y * 2540.0 / 1440.0);
    parameters.Type = TA_BASELINE;
    parameters.pwszAlternateText = L"Picture";
    parameters.pIStream = result.png;
    SetFocus(editor);
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&selection);
    SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)L"");
    LRESULT inserted = SendMessageW(editor, EM_INSERTIMAGE, 0, (LPARAM)&parameters);
    result.png->lpVtbl->Release(result.png);
    if (inserted != S_OK) {
        SendMessageW(editor, EM_UNDO, 0, 0); /* the old picture comes back */
        MessageBoxW(window, L"Noted could not put the changed picture into the note.", APP_TITLE,
                    MB_OK | MB_ICONERROR);
        return TRUE;
    }
    if (editor == g_pane_editor) {
        MarkPaneEdited();
    } else {
        MarkNoteModified(note);
        ScheduleSave();
    }
    return TRUE;
}

static LONG InlinePictureAt(HWND editor, POINT client);

/* The words of the picture that is selected, floating or in the line of text, put on the clipboard. */
static void CopyPictureText(HWND window, Note *note, HWND editor, BOOL in_text)
{
    if (!note || !editor || note->sealed) return;
    BYTE *bytes = NULL;
    size_t size = 0;
    WCHAR path[MAX_PATH * 2];
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    if (!in_text && ShapesSelectedPictureFile(note->shapes, path, _countof(path))) {
        FILE *file = NULL;
        if (_wfopen_s(&file, path, L"rb") == 0 && file) {
            long length = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : 0;
            if (length > 0 && length <= (32 << 20) && fseek(file, 0, SEEK_SET) == 0) bytes = (BYTE *)malloc((size_t)length);
            if (bytes) size = fread(bytes, 1, (size_t)length, file);
            fclose(file);
        }
    } else if (selection.cpMax == selection.cpMin + 1) {
        MemoryStream rtf = { 0 };
        EDITSTREAM stream = { 0 };
        stream.dwCookie = (DWORD_PTR)&rtf;
        stream.pfnCallback = RtfWriteCallback;
        SendMessageW(editor, EM_STREAMOUT, SF_RTF | SFF_SELECTION, (LPARAM)&stream);
        int width_twips = 0, height_twips = 0;
        if (rtf.data && !rtf.failed) bytes = PictureFromRtf(rtf.data, rtf.length, &size, &width_twips, &height_twips);
        free(rtf.data);
    }
    if (!bytes || !size) {
        free(bytes);
        MessageBoxW(window, L"Click a picture first, then press Picture text.", APP_TITLE, MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (!OcrAvailable()) {
        free(bytes);
        MessageBoxW(window, L"Windows has no text recognition for your language. Add one in Windows Settings > "
                    L"Time & language.", APP_TITLE, MB_OK | MB_ICONINFORMATION);
        return;
    }
    HCURSOR before = SetCursor(LoadCursorW(NULL, IDC_WAIT));
    WCHAR *text = OcrRead(bytes, size);
    SetCursor(before);
    free(bytes);
    BOOL copied = FALSE;
    if (text && text[0] && OpenClipboard(window)) {
        size_t count = wcslen(text) + 1;
        HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, count * sizeof(WCHAR));
        WCHAR *into = memory ? (WCHAR *)GlobalLock(memory) : NULL;
        if (into) {
            memcpy(into, text, count * sizeof(WCHAR));
            GlobalUnlock(memory);
            EmptyClipboard();
            if (note && note->locked) NoteLockMarkLockedCopy();
            copied = SetClipboardData(CF_UNICODETEXT, memory) != NULL;
        }
        if (memory && !copied) GlobalFree(memory);
        CloseClipboard();
    }
    if (copied) {
        WCHAR shown[1600];
        _snwprintf_s(shown, _countof(shown), _TRUNCATE, L"%ls\n\n%ls",
                     Tr(L"This text was copied. Paste it with Ctrl+V."), text);
        MessageBoxW(window, shown, APP_TITLE, MB_OK | MB_ICONINFORMATION);
    } else {
        MessageBoxW(window, text && text[0] ? L"Noted could not copy the text." : L"No text was found in this picture.",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
    }
    free(text);
}

/* Double-click on a picture (in the text or floating): it opens in the Drawing board. */
static BOOL PictureDoubleClick(Note *note, HWND editor, LPARAM lparam)
{
    if (!note || note->sealed || note->trashed_day) return FALSE;
    if (ShapesTool() != SHAPE_TOOL_NONE && ShapesTool() != SHAPE_TOOL_SELECT) return FALSE;
    POINT client = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) }, screen = client;
    ClientToScreen(editor, &screen);
    HWND window = GetAncestor(editor, GA_ROOT);
    int kind = ShapesSelectAt(editor, &note->shapes, screen); /* 1 picture, 2 shape */
    if (kind == 1) {
        if (ShapesEditPicture(&note->shapes, editor)) ShapesChanged(note, editor);
        InvalidateRect(editor, NULL, FALSE);
        return TRUE;
    }
    if (kind) return FALSE;
    if (InlinePictureAt(editor, client) < 0) return FALSE;
    EditInlinePicture(window, note, editor);
    return TRUE;
}

static LONG InlinePictureAt(HWND editor, POINT client)
{
    LRESULT near_cp = SendMessageW(editor, EM_CHARFROMPOS, 0, (LPARAM)&client);
    if (near_cp < 0) return -1;
    for (LONG cp = (LONG)near_cp; cp >= (LONG)near_cp - 1 && cp >= 0; --cp) {
        POINT left = { 0, 0 }, right = { 0, 0 };
        SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&left, cp);
        SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&right, cp + 1);
        if (right.y != left.y || client.x < left.x - 2 || client.x > right.x + 2) continue;
        CHARRANGE one = { cp, cp + 1 }, saved;
        SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&saved);
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&one);
        MemoryStream rtf = { 0 };
        EDITSTREAM stream = { 0 };
        stream.dwCookie = (DWORD_PTR)&rtf;
        stream.pfnCallback = RtfWriteCallback;
        SendMessageW(editor, EM_STREAMOUT, SF_RTF | SFF_SELECTION, (LPARAM)&stream);
        size_t size = 0;
        int width_twips = 0, height_twips = 0;
        BYTE *bytes = rtf.data && !rtf.failed ? PictureFromRtf(rtf.data, rtf.length, &size, &width_twips, &height_twips) : NULL;
        BOOL is_picture = bytes != NULL;
        free(rtf.data);
        free(bytes);
        if (!is_picture) {
            SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&saved);
            continue;
        }
        HDC dc = GetDC(editor);
        int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
        if (dc) ReleaseDC(editor, dc);
        int height = height_twips > 0 ? MulDiv(height_twips, dpi, 1440) : 40;
        if (client.y >= left.y - 2 && client.y <= left.y + height + 2) return cp; /* it stays selected */
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&saved);
    }
    return -1;
}

/* Right-click on a picture (a floating picture or shape, or one in the line of text): a menu for the
 * picture itself, not the note's. Returns FALSE when the click was not on a picture. */
static BOOL ShowPictureContextMenu(Note *note, HWND editor, POINT screen)
{
    if (!note || !editor || note->sealed || note->trashed_day) return FALSE;
    int kind = ShapesSelectAt(editor, &note->shapes, screen); /* 1 picture, 2 shape */
    if (!kind) {
        POINT client = screen;
        ScreenToClient(editor, &client);
        if (InlinePictureAt(editor, client) >= 0) kind = 3; /* in the line of text */
    }
    if (!kind) return FALSE;
    SetFocus(editor);
    HMENU menu = CreatePopupMenu();
    if (!menu) return FALSE;
    if (kind == 3) {
        AppendMenuW(menu, MF_STRING, 2, L"Edit in the Drawing board");
        AppendMenuW(menu, MF_STRING, 1, L"Make floating (move it anywhere)");
    } else {
        AppendMenuW(menu, MF_STRING, 1, L"Square - text around it");
        AppendMenuW(menu, MF_STRING, 2, L"Tight - text follows its outline");
        AppendMenuW(menu, MF_STRING, 3, L"Top and bottom - text above and below");
        AppendMenuW(menu, MF_STRING, 4, L"Behind text");
        AppendMenuW(menu, MF_STRING, 5, L"In front of text");
        AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
        if (kind == 2) {
            AppendMenuW(menu, MF_STRING, 6, L"Fill on / off");
            AppendMenuW(menu, MF_STRING, 7, L"Line style: solid, dashed, dotted");
        }
        AppendMenuW(menu, MF_STRING, 8, L"Rotate a quarter turn");
        if (kind == 1 && ShapesSelectedIsAnimated(note->shapes)) {
            AppendMenuW(menu, MF_STRING, 10, L"Draw over the GIF");
            AppendMenuW(menu, MF_STRING, 11, L"Edit the GIF frame by frame");
        } else if (kind == 1) {
            AppendMenuW(menu, MF_STRING, 10, L"Edit in the Drawing board");
        }
        AppendMenuW(menu, MF_STRING, 9, L"Fit to the note's width");
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    if (kind != 2) AppendMenuW(menu, MF_STRING, 23, L"Copy text from picture");
    AppendMenuW(menu, MF_STRING, 20, L"Copy");
    AppendMenuW(menu, MF_STRING, 21, L"Cut");
    AppendMenuW(menu, MF_STRING, 22, kind == 3 ? L"Delete picture" : L"Delete");
    UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, screen.x, screen.y, 0,
                                  GetAncestor(editor, GA_ROOT), NULL);
    DestroyMenu(menu);
    if (!command || !NoteExists(note)) return TRUE;
    if (command == 23) {
        CopyPictureText(GetAncestor(editor, GA_ROOT), note, editor, kind == 3);
        return TRUE;
    }
    static const int actions[] = { 0, SHAPE_ACTION_SQUARE, SHAPE_ACTION_TIGHT, SHAPE_ACTION_TOPBOTTOM,
                                   SHAPE_ACTION_BEHIND, SHAPE_ACTION_FRONT, SHAPE_ACTION_FILL,
                                   SHAPE_ACTION_DASH, SHAPE_ACTION_ROTATE, SHAPE_ACTION_FIT };
    if (kind == 3) {
        if (command == 1) MakePictureFloating(GetAncestor(editor, GA_ROOT), note, editor);
        else if (command == 2) EditInlinePicture(GetAncestor(editor, GA_ROOT), note, editor);
        else if (command == 20) SendMessageW(editor, WM_COPY, 0, 0);
        else if (command == 21) SendMessageW(editor, WM_CUT, 0, 0);
        else if (command == 22) SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)L"");
        return TRUE;
    }
    if (command == 10) {
        if (ShapesEditPicture(&note->shapes, editor)) ShapesChanged(note, editor);
    } else if (command == 11) {
        if (ShapesEditFrames(&note->shapes, editor)) ShapesChanged(note, editor);
    } else if (command >= 1 && command <= 9) {
        if (ShapesAction(note->shapes, actions[command], editor)) ShapesChanged(note, editor);
    } else if (command == 20) {
        SendMessageW(editor, WM_COPY, 0, 0);
    } else if (command == 21 || command == 22) {
        if (command == 21) SendMessageW(editor, WM_COPY, 0, 0);
        if (ShapesAction(note->shapes, SHAPE_ACTION_DELETE, editor)) ShapesChanged(note, editor);
    }
    return TRUE;
}

/* Draw > Wrap text: how the text goes with the selected shape or picture. */
static void ShowShapeWrapMenu(HWND window)
{
    Note *note = RibbonTextNote();
    if (!note || !ShapesHasSelection(note->shapes)) {
        MessageBoxW(window, L"Click a shape or picture first (Draw > Select), then choose how the text goes with it.",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
        return;
    }
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, 1, L"Square - text around it");
    AppendMenuW(menu, MF_STRING, 2, L"Tight - text follows its outline");
    AppendMenuW(menu, MF_STRING, 3, L"Top and bottom - text above and below");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, 4, L"Behind text");
    AppendMenuW(menu, MF_STRING, 5, L"In front of text");
    UINT pick = TrackRibbonMenu(window, menu);
    static const int actions[] = { 0, SHAPE_ACTION_SQUARE, SHAPE_ACTION_TIGHT, SHAPE_ACTION_TOPBOTTOM,
                                   SHAPE_ACTION_BEHIND, SHAPE_ACTION_FRONT };
    if (pick >= 1 && pick <= 5) RibbonShapeAction(actions[pick]);
}

/* Draw > the shape tools. Clicking the active tool again goes back to typing. */
static void RibbonShapeTool(int tool)
{
    ShapesSetTool(ShapesTool() == tool ? SHAPE_TOOL_NONE : tool);
    HWND editor = RibbonTextEditor();
    if (editor) {
        SetFocus(editor);
        InvalidateRect(editor, NULL, FALSE);
    }
}

/* Draw > Edit picture: the picture editor for the selected floating picture. */
static void RibbonEditPicture(HWND window)
{
    Note *note = RibbonTextNote();
    HWND editor = RibbonTextEditor();
    if (note && editor && !note->sealed && !ShapesHasSelection(note->shapes) &&
        EditInlinePicture(window, note, editor)) {
        return; /* the picture selected in the text */
    }
    if (!note || note->sealed || !ShapesHasSelection(note->shapes)) {
        MessageBoxW(window, L"Click a picture first, then choose Edit picture: it opens in the Drawing board.\n\n"
                    L"You can also double-click a picture, or right-click it.", APP_TITLE,
                    MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (ShapesEditPicture(&note->shapes, editor)) ShapesChanged(note, editor);
}

static void RibbonShapeAction(int action)
{
    Note *note = RibbonTextNote();
    if (note && ShapesAction(note->shapes, action, RibbonTextEditor())) ShapesChanged(note, RibbonTextEditor());
}

/* ---- Spelling -------------------------------------------------------------- */
static void RibbonSpelling(HWND window)
{
    Note *note = RibbonTextNote();
    HWND editor = RibbonTextEditor();
    if (!note || !editor) return;
    const WCHAR *language = SpellLanguage();
    int changes = SpellReview(window, editor, language);
    if (changes < 0) {
        WCHAR name[128], text[400];
        SpellLanguageName(language, name, _countof(name));
        swprintf_s(text, _countof(text),
                   L"Windows cannot check %s spelling on this PC.\n\nPick another "
                   L"language under Review > Language, or add one in Windows "
                   L"Settings > Time & language > Language & region.",
                   name);
        MessageBoxW(window, text, APP_TITLE, MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (changes > 0 && NoteExists(note)) {
        if (editor == g_pane_editor) {
            MarkPaneEdited();
        } else {
            MarkNoteModified(note);
            ScheduleSave();
        }
    }
    SetFocus(editor);
}

/* The app's languages as Windows tags begin; Chinese has no entry (no spelling check for it). */
static const WCHAR *const kSpellCodes[LANG_COUNT] = { L"en", L"de", L"es", L"fr", L"it", L"pt", NULL, L"hi", L"pl" };
#define ID_SPELL_ADD_LANGUAGE 4100

/* Noted spells with the dictionaries of Windows: this says so and opens the page where one is added. */
static void OfferSpellingLanguage(HWND window, int language)
{
    WCHAR text[900];
    swprintf_s(text, _countof(text),
               L"Noted checks spelling with the dictionaries of Windows.\n\nTo add %s: press OK, then in the "
               L"Windows window choose \"Add a language\", pick it and keep \"Basic typing\" ticked. It then "
               L"appears under Review > Language.\n\nIf Windows has no spelling check for that language, it "
               L"will not appear.",
               I18nLanguageName(language));
    if (MessageBoxW(window, text, APP_TITLE, MB_OKCANCEL | MB_ICONINFORMATION) == IDOK) {
        ShellExecuteW(window, L"open", L"ms-settings:regionlanguage", NULL, NULL, SW_SHOWNORMAL);
    }
}

static void ShowRibbonLanguageMenu(HWND window)
{
    static WCHAR tags[48][SPELL_LANGUAGE_CHARS];
    int count = SpellListLanguages(tags, (int)_countof(tags));
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    const WCHAR *current = SpellLanguage();
    if (count == 0) {
        AppendMenuW(menu, MF_STRING | MF_GRAYED, 0,
                    L"No spelling languages are installed in Windows");
    }
    for (int i = 0; i < count; ++i) {
        WCHAR name[128];
        SpellLanguageName(tags[i], name, _countof(name));
        AppendMenuW(menu,
                    MF_STRING | (_wcsicmp(tags[i], current) == 0 ? MF_CHECKED : 0),
                    (UINT_PTR)(4000 + i), name);
    }
    HMENU add = CreatePopupMenu();
    int missing = 0;
    for (int language = 0; add && language < LANG_COUNT; ++language) {
        if (!kSpellCodes[language]) continue;
        BOOL have = FALSE;
        const size_t length = wcslen(kSpellCodes[language]);
        for (int i = 0; i < count && !have; ++i) {
            have = _wcsnicmp(tags[i], kSpellCodes[language], length) == 0 &&
                   (tags[i][length] == L'-' || !tags[i][length]);
        }
        if (have) continue;
        AppendMenuW(add, MF_STRING, (UINT_PTR)(ID_SPELL_ADD_LANGUAGE + language), I18nLanguageName(language));
        ++missing;
    }
    if (missing) {
        AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
        AppendMenuW(menu, MF_POPUP, (UINT_PTR)add, L"Add a spelling language");
    } else if (add) {
        DestroyMenu(add);
    }
    UINT command = TrackRibbonMenu(window, menu);
    if (command >= ID_SPELL_ADD_LANGUAGE && command < ID_SPELL_ADD_LANGUAGE + LANG_COUNT) {
        OfferSpellingLanguage(window, (int)(command - ID_SPELL_ADD_LANGUAGE));
        return;
    }
    if (command >= 4000 && command < 4000u + (UINT)count) {
        wcscpy_s(g_spell_language, _countof(g_spell_language), tags[command - 4000]);
        SaveSettings();
        if (g_live_spell && g_pane_note && !g_pane_note->sealed) {
            BOOL was = g_pane_syncing;
            g_pane_syncing = TRUE;
            SpellSetLiveChecking(g_pane_editor, TRUE, g_spell_language);
            g_pane_syncing = was;
        }
        WCHAR name[128], text[200];
        SpellLanguageName(g_spell_language, name, _countof(name));
        swprintf_s(text, _countof(text), L"\U0001F310 Spelling language: %s", name);
        ShowStatusMessage(text);
    }
}

static void ToggleLiveSpelling(void)
{
    g_live_spell = !g_live_spell;
    SaveSettings();
    BOOL was = g_pane_syncing;
    g_pane_syncing = TRUE;
    SpellSetLiveChecking(g_pane_editor, g_live_spell && g_pane_note && !g_pane_note->sealed,
                         g_live_spell ? SpellLanguage() : NULL);
    g_pane_syncing = was;
}

static void ShowWordCount(HWND window)
{
    HWND editor = RibbonTextEditor();
    if (!editor) return;
    GETTEXTLENGTHEX query = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    LONG length = (LONG)SendMessageW(editor, EM_GETTEXTLENGTHEX, (WPARAM)&query, 0);
    if (length < 0) length = 0;
    WCHAR *text = (WCHAR *)calloc((size_t)length + 1, sizeof(WCHAR));
    if (!text) return;
    LONG copied = TableTextRange(editor, 0, length, text);
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    LONG from = 0, to = copied;
    BOOL partial = selection.cpMax > selection.cpMin;
    if (partial) {
        from = selection.cpMin < 0 ? 0 : selection.cpMin;
        to = selection.cpMax > copied ? copied : selection.cpMax;
    }
    long words = 0, characters = 0, letters = 0, paragraphs = 0;
    BOOL in_word = FALSE, line_has_text = FALSE;
    for (LONG i = from; i < to; ++i) {
        WCHAR c = text[i];
        if (c == L'\r' || c == L'\n') {
            if (line_has_text) ++paragraphs;
            line_has_text = FALSE;
            in_word = FALSE;
            continue;
        }
        ++characters;
        if (iswspace(c) || c == 0xFFFC) {
            in_word = FALSE;
        } else {
            ++letters;
            line_has_text = TRUE;
            if (!in_word) ++words;
            in_word = TRUE;
        }
    }
    if (line_has_text) ++paragraphs;
    free(text);
    WCHAR message[300];
    swprintf_s(message, _countof(message),
               L"%s\n\nWords:\t\t%ld\nCharacters:\t%ld\nWithout spaces:\t%ld\n"
               L"Paragraphs:\t%ld",
               partial ? L"Selected text" : L"Whole note", words, characters, letters,
               paragraphs);
    MessageBoxW(window, message, L"Noted - Word count", MB_OK | MB_ICONINFORMATION);
}

/* ---- Locked notes ------------------------------------------------------------ */
static BOOL AnyNoteSealed(void)
{
    for (Note *note = g_notes; note; note = note->next) {
        if (note->sealed) return TRUE;
    }
    return FALSE;
}

static BOOL AnyNoteOpenLocked(void)
{
    for (Note *note = g_notes; note; note = note->next) {
        if (note->locked && !note->sealed) return TRUE;
    }
    return FALSE;
}

/* Encrypt an open locked note into memory and empty its editor. */
/* ---- no readable copy of a locked note in the backups ----------------------------------------------
 * Every backup is a copy of notes.dat (and of shapes.txt) from the day it was made. A backup taken before a
 * note was locked holds that note's text in the clear. Locking therefore goes through the backups too: in
 * each one, the note is replaced by its encrypted form (marked as locked, with its shapes and pictures
 * inside), so restoring a backup still brings the note back - behind the password. Backups from before the
 * file format had locking (version 4 and older) cannot be rewritten and are left alone. */
typedef struct {
    BYTE *data;
    size_t length;
    size_t capacity;
} ByteBuffer;

static BOOL BufferAppend(ByteBuffer *buffer, const void *source, size_t count)
{
    if (buffer->length + count > buffer->capacity) {
        size_t wanted = (buffer->length + count) * 2 + 4096;
        BYTE *bigger = (BYTE *)realloc(buffer->data, wanted);
        if (!bigger) return FALSE;
        buffer->data = bigger;
        buffer->capacity = wanted;
    }
    memcpy(buffer->data + buffer->length, source, count);
    buffer->length += count;
    return TRUE;
}

static BOOL SameTime(FILETIME a, FILETIME b)
{
    return a.dwLowDateTime == b.dwLowDateTime && a.dwHighDateTime == b.dwHighDateTime;
}

static BYTE *ReadWholeFile(const WCHAR *path, size_t *length)
{
    *length = 0;
    FILE *file = _wfopen(path, L"rb");
    if (!file) return NULL;
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    rewind(file);
    BYTE *data = NULL;
    if (size > 0 && size < 256L * 1024 * 1024) {
        data = (BYTE *)malloc((size_t)size);
        if (data && fread(data, 1, (size_t)size, file) != (size_t)size) {
            free(data);
            data = NULL;
        }
        if (data) *length = (size_t)size;
    }
    fclose(file);
    return data;
}

/* The lines of a shapes file that belong to the note tagged `tag` ("S|<tag>|...": kept = TRUE), or all the
 * other lines (kept = FALSE). Returns a malloc'd, zero-terminated text. */
static char *ShapeLines(const char *text, const char *tag, BOOL belonging)
{
    size_t length = text ? strlen(text) : 0;
    char *out = (char *)malloc(length + 1);
    if (!out) return NULL;
    size_t used = 0;
    char prefix[32];
    sprintf_s(prefix, sizeof(prefix), "S|%s|", tag);
    size_t prefix_length = strlen(prefix);
    for (size_t pos = 0; pos < length;) {
        const char *end = (const char *)memchr(text + pos, '\n', length - pos);
        size_t line = end ? (size_t)(end - (text + pos)) + 1 : length - pos;
        BOOL mine = line >= prefix_length && memcmp(text + pos, prefix, prefix_length) == 0;
        if (mine == belonging) {
            memcpy(out + used, text + pos, line);
            used += line;
        }
        pos += line;
    }
    out[used] = '\0';
    return out;
}

/* Rewrites one backup so that every note listed in `created` (by creation time) is encrypted in it.
 * Needs the encryption key (the note is being locked, so it is open). */
static Note *LockedNoteMadeAt(FILETIME made)
{
    for (Note *note = g_notes; note; note = note->next) {
        ULONGLONG now = HistoryTicks(note->created), then = HistoryTicks(made);
        if (note->locked && then <= now && now - then <= RENUMBER_REACH) return note;
    }
    return NULL;
}

/* A shut note's file keys are inside its encrypted text: read for as long as old copies are cleaned. */
static void LoadSealedNames(Note *note)
{
    if (note->files || !note->sealed) return;
    BYTE *plain = NULL;
    size_t length = 0;
    if (!NoteLockOpen(note->sealed, note->sealed_length, &plain, &length)) return;
    size_t inner = length - SealedTitleSize(plain, length);
    TakeSealedFiles(note, plain, inner - SealedLinksSize(plain, inner));
    SecureZeroMemory(plain, length);
    free(plain);
}

static void ForgetShutNames(void)
{
    for (Note *note = g_notes; note; note = note->next) {
        if (note->sealed) ForgetSealedNames(note);
    }
}

/* The files an old copy of a locked note links to: encrypted in the Backups folder, readable copies erased. */
static void SealBackupFiles(Note *note, const BYTE *links, size_t size)
{
    WCHAR folder[MAX_PATH], kept[MAX_PATH];
    if (!AttachmentsFolder(folder, _countof(folder)) || !BackupAttachments(kept, _countof(kept))) return;
    for (size_t pos = 0; pos + sizeof(FileLinkV4) <= size;) {
        FileLinkV4 record;
        memcpy(&record, links + pos, sizeof(record));
        pos += sizeof(record);
        size_t chars = record.target_length;
        if (chars > (size - pos) / sizeof(WCHAR)) break;
        WCHAR target[MAX_LINK_TARGET_CHARS + 1] = { 0 };
        if (chars <= MAX_LINK_TARGET_CHARS) memcpy(target, links + pos, chars * sizeof(WCHAR));
        pos += chars * sizeof(WCHAR);
        NoteLink link = { 0, 0, target, NULL };
        const WCHAR *name = LinkedFile(&link);
        if (!name || FileIsShared(note, name)) continue;
        WCHAR old[MAX_PATH * 2], live[MAX_PATH * 2], copy[MAX_PATH * 2];
        swprintf_s(old, _countof(old), L"%s\\%s", kept, name);
        swprintf_s(live, _countof(live), L"%s\\%s", folder, name);
        LockedName(copy, _countof(copy), kept, note->created, name, L".locked");
        const WCHAR *from = FileExists(old) ? old : live;
        SealedName *entry = SealedEntry(note, 0, name, FileExists(from));
        if (!entry || (!FileExists(copy) && !SealFile(from, copy, entry->key))) continue;
        if (!FileStillNeeded(note, name)) {
            EraseFile(old);
            if (!NoteLinksFile(note, name)) EraseFile(live); /* taken out of the note before it was locked */
        }
    }
}

static BOOL ScrubOneBackup(const WCHAR *path, const FILETIME *created, int created_count)
{
    size_t size = 0;
    BYTE *in = ReadWholeFile(path, &size);
    if (!in) return FALSE;
    FileHeader header;
    if (size < sizeof(header)) {
        free(in);
        return FALSE;
    }
    memcpy(&header, in, sizeof(header));
    if (header.magic != FILE_MAGIC || header.version < 5 || header.version > FILE_VERSION ||
        header.count > MAX_NOTES) {
        free(in);
        return FALSE;
    }
    /* rewritten as the newest layout, so that builds which would lose the sealed links refuse it */
    DWORD new_version = FILE_VERSION;
    WCHAR shapes_path[MAX_PATH];
    wcscpy_s(shapes_path, _countof(shapes_path), path);
    size_t path_length = wcslen(shapes_path);
    if (path_length > 4) wcscpy_s(shapes_path + path_length - 4, 5, L".shp");
    size_t shapes_size = 0;
    BYTE *shapes_raw = ReadWholeFile(shapes_path, &shapes_size);
    char *shapes_text = NULL;
    /* drawings that are there but cannot be read must not be left out of the sealed notes */
    WIN32_FILE_ATTRIBUTE_DATA shapes_data;
    BOOL shapes_lost = !shapes_raw && GetFileAttributesExW(shapes_path, GetFileExInfoStandard, &shapes_data) &&
                       (shapes_data.nFileSizeLow || shapes_data.nFileSizeHigh);
    if (shapes_raw) {
        shapes_text = (char *)malloc(shapes_size + 1);
        shapes_lost = !shapes_text;
        if (shapes_text) {
            memcpy(shapes_text, shapes_raw, shapes_size);
            shapes_text[shapes_size] = '\0';
        }
        free(shapes_raw);
    }

    ByteBuffer out = { 0 };
    BOOL ok = BufferAppend(&out, &header, sizeof(header)), changed = FALSE;
    size_t pos = sizeof(header);
    char (*dropped_tags)[20] = (char (*)[20])calloc((size_t)header.count + 1, 20);
    int dropped = 0;
    ok = ok && dropped_tags && !shapes_lost;
    BOOL ours = FALSE; /* holds a note sealed with the password in use */
    for (DWORD i = 0; ok && i < header.count; ++i) {
        size_t start = pos;
        FileNoteV4 record;
        FileNoteExtV5 extension;
        FileNoteExtV7 folder = { 0 };
        FileNoteExtV8 page = { 0 };
        if (pos + sizeof(record) + sizeof(extension) > size) { ok = FALSE; break; }
        memcpy(&record, in + pos, sizeof(record));
        pos += sizeof(record);
        memcpy(&extension, in + pos, sizeof(extension));
        pos += sizeof(extension);
        if (header.version >= 7) {
            if (pos + sizeof(folder) > size) { ok = FALSE; break; }
            memcpy(&folder, in + pos, sizeof(folder));
            pos += sizeof(folder);
        }
        if (header.version >= 8) {
            if (pos + sizeof(page) > size) { ok = FALSE; break; }
            memcpy(&page, in + pos, sizeof(page));
            pos += sizeof(page);
        }
        DWORD content_length = record.note.note.content_length;
        if (content_length == 0 || content_length > MAX_RTF_BYTES || pos + content_length > size ||
            record.link_count > MAX_NOTE_LINKS) {
            ok = FALSE;
            break;
        }
        const BYTE *content = in + pos;
        pos += content_length;
        size_t links_start = pos;
        for (DWORD link = 0; link < record.link_count; ++link) {
            FileLinkV4 link_record;
            if (pos + sizeof(link_record) > size) { ok = FALSE; break; }
            memcpy(&link_record, in + pos, sizeof(link_record));
            pos += sizeof(link_record) + (size_t)link_record.target_length * sizeof(WCHAR);
            if (pos > size) { ok = FALSE; break; }
        }
        if (!ok) break;

        BOOL wanted = FALSE;
        for (int k = 0; k < created_count; ++k) {
            /* a note given a new time because two shared one (MakeCreatedUnique) is found under its old one too */
            ULONGLONG now = HistoryTicks(created[k]), then = HistoryTicks(record.note.created);
            if (then <= now && now - then <= RENUMBER_REACH) wanted = TRUE;
        }
        BOOL already = NoteLockIsSealed(content, content_length);
        /* a note sealed by an earlier build still has its links in the open */
        record.note.title[_countof(record.note.title) - 1] = L'\0';
        BOOL as_is = !wanted || (already && !record.link_count && !TitleTells(record.note.title));
        BYTE *joined = NULL;
        size_t joined_length = 0;
        if (wanted && already && as_is) {
            BYTE *probe = NULL;
            size_t probe_length = 0;
            if (NoteLockOpen(content, content_length, &probe, &probe_length)) {
                ours = TRUE;
                SecureZeroMemory(probe, probe_length);
                free(probe);
            }
        }
        if (!as_is && already && !NoteLockOpen(content, content_length, &joined, &joined_length)) {
            joined = NULL;
            as_is = TRUE; /* sealed under another password */
        }
        if (as_is) {
            ok = BufferAppend(&out, &record, sizeof(record)) && BufferAppend(&out, &extension, sizeof(extension)) &&
                 BufferAppend(&out, &folder, sizeof(folder)) && BufferAppend(&out, &page, sizeof(page)) &&
                 BufferAppend(&out, content, pos - (size_t)(content - in));
            (void)start;
            continue;
        }
        char tag[24];
        sprintf_s(tag, sizeof(tag), "%08lX%08lX", (unsigned long)record.note.created.dwHighDateTime,
                  (unsigned long)record.note.created.dwLowDateTime);
        char *lines = shapes_text ? ShapeLines(shapes_text, tag, TRUE) : NULL;
        if (shapes_text && !lines) {
            free(joined);
            ok = FALSE;
            break;
        }
        ShapeSet *shapes = NULL;
        ShapesLoadText(&shapes, lines ? lines : "");
        if (!already) joined = RtfWithShapes(content, content_length, shapes, &joined_length, NULL, NULL);
        Note *owner = LockedNoteMadeAt(record.note.created);
        /* one sealed with its lists already only has its title left to take in */
        BOOL complete = joined && already && !record.link_count &&
                        (SealedLinksSize(joined, joined_length) ||
                         (joined_length >= 12 && memcmp(joined + joined_length - 8, SEAL_FILES_MARK, 8) == 0) ||
                         SealedTitleSize(joined, joined_length));
        if (joined && owner && !complete) {
            LoadSealedNames(owner);
            SealBackupFiles(owner, in + links_start, pos - links_start);
            if (!AppendSealedFiles(&joined, &joined_length, owner)) {
                free(joined);
                joined = NULL;
            }
        }
        ShapesFree(&shapes);
        free(lines);
        BYTE *sealed = NULL;
        size_t sealed_length = 0;
        if (!joined || !AppendSealedLinks(&joined, &joined_length, in + links_start, pos - links_start) ||
            (TitleTells(record.note.title) && !SealedTitleSize(joined, joined_length) &&
             !AppendSealedTitle(&joined, &joined_length, record.note.title)) ||
            !NoteLockSeal(joined, joined_length, &sealed, &sealed_length) ||
            sealed_length > MAX_RTF_BYTES) {
            if (joined) {
                SecureZeroMemory(joined, joined_length);
                free(joined);
            }
            free(sealed);
            ok = FALSE;
            break;
        }
        SecureZeroMemory(joined, joined_length);
        free(joined);
        record.note.note.content_length = (DWORD)sealed_length;
        record.link_count = 0; /* they are inside the encrypted part now */
        SecureZeroMemory(record.note.title, sizeof(record.note.title));
        extension.flags |= NOTE_EXT_LOCKED;
        ok = BufferAppend(&out, &record, sizeof(record)) && BufferAppend(&out, &extension, sizeof(extension)) &&
             BufferAppend(&out, &folder, sizeof(folder)) && BufferAppend(&out, &page, sizeof(page)) &&
             BufferAppend(&out, sealed, sealed_length);
        free(sealed);
        if (ok) {
            changed = TRUE;
            ours = TRUE;
            strcpy_s(dropped_tags[dropped++], 20, tag);
        }
    }
    BOOL replaced = FALSE; /* the file on the disk now holds newly sealed notes */
    if (ok && pos < size) ok = BufferAppend(&out, in + pos, size - pos);
    if (ok && changed) {
        memcpy(out.data + offsetof(FileHeader, version), &new_version, sizeof(new_version));
        WCHAR temporary[MAX_PATH];
        swprintf_s(temporary, _countof(temporary), L"%s.tmp", path);
        FILE *file = _wfopen(temporary, L"wb");
        BOOL written = file != NULL;
        if (file) {
            written = fwrite(out.data, 1, out.length, file) == out.length;
            if (!NotesCloseDurably(file)) written = FALSE;
        }
        /* the readable bytes are erased, but only once the new file is in their place */
        if (written && EraseAndReplace(temporary, path)) {
            replaced = TRUE;
            /* its shapes: the lines of the notes now encrypted are taken out of the readable file */
            if (shapes_text) {
                char *rest = _strdup(shapes_text);
                for (int k = 0; rest && k < dropped; ++k) {
                    char *next = ShapeLines(rest, dropped_tags[k], FALSE);
                    free(rest);
                    rest = next;
                }
                if (!rest) {
                    ok = FALSE;
                } else {
                    if (rest[0]) {
                        WCHAR waiting[MAX_PATH + 8];
                        swprintf_s(waiting, _countof(waiting), L"%s.tmp", shapes_path);
                        FILE *shp = _wfopen(waiting, L"wb");
                        BOOL put = shp && fwrite(rest, 1, strlen(rest), shp) == strlen(rest);
                        if (shp && !NotesCloseDurably(shp)) put = FALSE;
                        if (!put || !EraseAndReplace(waiting, shapes_path)) {
                            EraseFile(waiting);
                            ok = FALSE;
                        }
                    } else if (!EraseFile(shapes_path)) {
                        ok = FALSE;
                    }
                    free(rest);
                }
            }
        } else {
            EraseFile(temporary);
            ok = FALSE;
        }
    }
    free(dropped_tags);
    free(out.data);
    free(shapes_text);
    free(in);
    /* kept beside the backup, so it still opens on another PC or if the settings are lost */
    size_t end = wcslen(path);
    if (((ok && ours) || replaced) && end > 4 && _wcsicmp(path + end - 4, L".dat") == 0) {
        WCHAR ini[MAX_PATH * 2], settings[MAX_PATH];
        wcscpy_s(ini, _countof(ini), path);
        wcscpy_s(ini + end - 4, 5, L".ini");
        if (GetSettingsPath(settings, _countof(settings))) NotesAddLockSettings(settings, ini);
    }
    return ok;
}

/* Encrypts, inside every backup, the notes in `created` (their creation times). */
static void ForOldCopies(void (*with)(const WCHAR *path, void *data), void *data)
{
    WCHAR root[MAX_PATH], path[MAX_PATH * 2], pattern[MAX_PATH * 2];
    if (!GetNotedFolder(root, _countof(root))) return;
    static const WCHAR *folders[] = { L"Backups", L"Damaged" };
    /* first what a cleaning that was cut short left aside */
    static const WCHAR *aside[] = { L"Backups\\notes-*.old", L"Damaged\\notes-*.old", L"notes.dat.*.old" };
    for (int i = 0; i < 3; ++i) {
        swprintf_s(pattern, _countof(pattern), L"%s\\%s", root, aside[i]);
        WIN32_FIND_DATAW found;
        HANDLE find = FindFirstFileW(pattern, &found);
        if (find == INVALID_HANDLE_VALUE) continue;
        do {
            const WCHAR *in = i == 0 ? L"Backups\\" : i == 1 ? L"Damaged\\" : L"";
            swprintf_s(path, _countof(path), L"%s\\%s%s", root, in, found.cFileName);
            TidyReplaced(path);
        } while (FindNextFileW(find, &found));
        FindClose(find);
    }
    for (int i = 0; i < 2; ++i) {
        swprintf_s(pattern, _countof(pattern), L"%s\\%s\\notes-*.dat", root, folders[i]);
        WIN32_FIND_DATAW found;
        HANDLE find = FindFirstFileW(pattern, &found);
        if (find == INVALID_HANDLE_VALUE) continue;
        do {
            swprintf_s(path, _countof(path), L"%s\\%s\\%s", root, folders[i], found.cFileName);
            with(path, data);
        } while (FindNextFileW(find, &found));
        FindClose(find);
    }
    static const WCHAR *left[] = { L"notes.dat.tmp", L"notes.dat.copy" };
    for (int i = 0; i < 2; ++i) {
        swprintf_s(path, _countof(path), L"%s\\%s", root, left[i]);
        if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) with(path, data);
    }
}

typedef struct {
    const FILETIME *created;
    int count;
} NoteTimes;

/* A copy too damaged to clean cannot be kept: it may hold the text in the open. */
static void EraseUnreadable(const WCHAR *path)
{
    if (NotesFileCheck(path, NULL, NULL) != NOTES_DAMAGED) return;
    EraseFile(path);
    WCHAR shapes[MAX_PATH * 2];
    wcscpy_s(shapes, _countof(shapes), path);
    size_t length = wcslen(shapes);
    if (length > 4 && _wcsicmp(shapes + length - 4, L".dat") == 0) {
        wcscpy_s(shapes + length - 4, 5, L".shp");
        EraseFile(shapes);
    }
}

/* Old copies that could not be cleaned: the user is told, never left to think they were. */
static int g_uncleaned;
static WCHAR g_uncleaned_name[MAX_PATH];

static void CountUncleaned(const WCHAR *path)
{
    EraseUnreadable(path);
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) return;
    const WCHAR *name = wcsrchr(path, L'\\');
    if (!g_uncleaned++) wcscpy_s(g_uncleaned_name, _countof(g_uncleaned_name), name ? name + 1 : path);
}

static void ReportUncleaned(HWND owner)
{
    if (!g_uncleaned) return;
    WCHAR text[MAX_PATH + 300];
    swprintf_s(text, _countof(text),
               L"%d old copies of your notes could not be cleaned and may still hold readable text, for "
               L"example \"%s\". Close any program that uses them, then close Noted and unlock again.",
               g_uncleaned, g_uncleaned_name);
    g_uncleaned = 0;
    MessageBoxW(owner, text, APP_TITLE, MB_OK | MB_ICONWARNING);
}

static void ScrubCopy(const WCHAR *path, void *data)
{
    const NoteTimes *times = (const NoteTimes *)data;
    if (!ScrubOneBackup(path, times->created, times->count)) CountUncleaned(path);
}

/* Encrypts, inside every old copy, the notes in `created` (their creation times). */
static void ScrubBackups(const FILETIME *created, int created_count)
{
    if (created_count <= 0 || !NoteLockIsOpen()) return;
    NoteTimes times = { created, created_count };
    WaitForAttachmentCopy();
    g_uncleaned = 0;
    ForOldCopies(ScrubCopy, &times);
    ForgetShutNames();
}

/* ---- a locked note deleted for good leaves nothing behind ---- */
static void RemoveFromCopy(const WCHAR *path, void *data)
{
    const NoteTimes *times = (const NoteTimes *)data;
    if (NotesRemoveNotes(path, times->created, times->count) < 0) {
        CountUncleaned(path);
        return;
    }
    WCHAR shapes[MAX_PATH * 2];
    wcscpy_s(shapes, _countof(shapes), path);
    size_t length = wcslen(shapes), size = 0;
    if (length <= 4 || _wcsicmp(shapes + length - 4, L".dat") != 0) return;
    wcscpy_s(shapes + length - 4, 5, L".shp");
    WIN32_FILE_ATTRIBUTE_DATA there;
    if (!GetFileAttributesExW(shapes, GetFileExInfoStandard, &there) ||
        (!there.nFileSizeLow && !there.nFileSizeHigh)) {
        return; /* no drawings beside this copy */
    }
    BYTE *raw = ReadWholeFile(shapes, &size);
    char *text = raw ? (char *)malloc(size + 1) : NULL;
    if (text) {
        memcpy(text, raw, size);
        text[size] = '\0';
    }
    for (int i = 0; text && i < times->count; ++i) {
        char tag[24];
        sprintf_s(tag, sizeof(tag), "%08lX%08lX", (unsigned long)times->created[i].dwHighDateTime,
                  (unsigned long)times->created[i].dwLowDateTime);
        char *rest = ShapeLines(text, tag, FALSE);
        free(text);
        text = rest;
    }
    /* the other notes' drawings are in the same file: it is replaced whole or not at all */
    if (!text || (strlen(text) != size && !EraseAndRewrite(shapes, text, strlen(text)))) CountUncleaned(path);
    free(text);
    free(raw);
}

static void EraseNoteFile(const WCHAR *path, const WCHAR *folder, const WCHAR *name, void *data)
{
    (void)data;
    WCHAR plain[MAX_PATH * 2];
    swprintf_s(plain, _countof(plain), L"%s\\%s", folder, name);
    if (!FileStillNeeded(NULL, name)) EraseFile(plain);
    EraseFile(path);
}

static void PurgeLockedRemains(const FILETIME *created, int count)
{
    NoteTimes times = { created, count };
    WaitForAttachmentCopy();
    g_uncleaned = 0;
    ForOldCopies(RemoveFromCopy, &times);
    for (int i = 0; i < count; ++i) {
        for (int back = 0; back <= RENUMBER_REACH; ++back) {
            ULARGE_INTEGER time;
            time.LowPart = created[i].dwLowDateTime;
            time.HighPart = created[i].dwHighDateTime;
            time.QuadPart -= (ULONGLONG)back;
            FILETIME made = { time.LowPart, time.HighPart };
            WCHAR folder[MAX_PATH];
            if (AttachmentsFolder(folder, _countof(folder))) ForNoteFiles(folder, made, EraseNoteFile, NULL);
            if (PictureDirPath(folder, _countof(folder))) ForNoteFiles(folder, made, EraseNoteFile, NULL);
            if (BackupAttachments(folder, _countof(folder))) ForNoteFiles(folder, made, EraseNoteFile, NULL);
        }
    }
}

/* Once per run, when the key is open: any note already locked (by an older build, say) gets the same treatment. */
static void ScrubBackupsOfLockedNotes(void)
{
    static BOOL done;
    g_uncleaned = 0;
    if (done || !NoteLockIsOpen()) return;
    FILETIME times[MAX_NOTES];
    int count = 0;
    for (Note *note = g_notes; note && count < MAX_NOTES; note = note->next) {
        if (note->locked) times[count++] = note->created;
    }
    ScrubBackups(times, count);
    done = !g_uncleaned; /* tried again at the next unlock when something was left */
}

static BOOL SealNote(Note *note)
{
    if (!note || !note->locked || note->sealed || !note->editor) return TRUE;
    if (note == g_pane_note) FlushPaneToNote();
    ClearLinkHover(note);
    MemoryStream rtf = { 0 };
    if (!GetEditorRtf(note->editor, &rtf)) {
        free(rtf.data);
        return FALSE;
    }
    BYTE *sealed = NULL;
    size_t sealed_length = 0;
    size_t joined_length = 0;
    static WCHAR embedded[SEAL_MAX_PICTURES][40];
    int embedded_count = 0;
    BYTE *joined = RtfWithShapes(rtf.data, rtf.length, note->shapes, &joined_length, embedded,
                                 &embedded_count);
    SecureZeroMemory(rtf.data, rtf.length);
    free(rtf.data);
    if (!joined) return FALSE; /* before any file is touched */
    rtf.data = joined;
    rtf.length = joined_length;
    UpdateSealedFiles(note, embedded, embedded_count, TRUE);
    BOOL ok = AppendSealedFiles(&rtf.data, &rtf.length, note) &&
              AppendNoteLinks(&rtf.data, &rtf.length, note->links) &&
              AppendSealedTitle(&rtf.data, &rtf.length, note->title) &&
              NoteLockSeal(rtf.data, rtf.length, &sealed, &sealed_length);
    SecureZeroMemory(rtf.data, rtf.length);
    free(rtf.data);
    if (!ok) {
        RestoreSealedFiles(note); /* the note stays open: none of its files may be erased */
        return FALSE;
    }
    FreeNoteLinks(note->links); /* they are inside the encrypted text now */
    note->links = NULL;
    ForgetSealedNames(note);
    ShapesLoadText(&note->shapes, ""); /* the shapes are inside the encrypted text now: nothing to show; this also lets go of the picture files */
    /* the pictures are inside the encrypted text now: their files go once that is saved */
    for (int i = 0; i < embedded_count && g_dropped_count < (int)_countof(g_dropped_pictures); ++i) {
        wcscpy_s(g_dropped_pictures[g_dropped_count++], 40, embedded[i]);
    }
    HideNote(note);
    note->sealed = sealed;
    note->sealed_length = sealed_length;
    SecureZeroMemory(note->title, sizeof(note->title)); /* inside the encrypted text now */
    note->updating_links = TRUE;
    SetWindowTextW(note->editor, L"");
    SendMessageW(note->editor, EM_EMPTYUNDOBUFFER, 0, 0);
    SendMessageW(note->editor, EM_SETREADONLY, TRUE, 0);
    note->updating_links = FALSE;
    free(note->link_text_snapshot);
    note->link_text_snapshot = NULL;
    note->link_text_length = 0;
    SetNoteWindowTitle(note);
    if (note == g_pane_note) LoadNoteIntoPane(note, TRUE);
    return TRUE;
}

/* Decrypt a shut locked note back into its editor (needs the key). */
static BOOL OpenSealedNoteFrom(Note *note, BYTE *plain, size_t length);
static BOOL OpenSealedNote(Note *note)
{
    if (!note || !note->sealed) return TRUE;
    BYTE *plain = NULL;
    size_t length = 0;
    if (!NoteLockOpen(note->sealed, note->sealed_length, &plain, &length)) return FALSE;
    return OpenSealedNoteFrom(note, plain, length);
}

/* The floating pictures kept inside a locked note, written back to the pictures folder. */
static BOOL WriteSealedPictures(const BYTE *cursor, const BYTE *end)
{
    WCHAR picture_dir[MAX_PATH];
    if (!PictureDirPath(picture_dir, _countof(picture_dir))) return TRUE;
    CreateDirectoryW(picture_dir, NULL);
    while (cursor < end) {
        const BYTE *zero = (const BYTE *)memchr(cursor, 0, (size_t)(end - cursor));
        if (!zero || zero - cursor > 39 || zero + 1 + 4 > end) break;
        char name8[48];
        memcpy(name8, cursor, (size_t)(zero - cursor));
        name8[zero - cursor] = '\0';
        DWORD size32 = 0;
        memcpy(&size32, zero + 1, 4);
        const BYTE *body = zero + 1 + 4;
        if (size32 == 0 || body + size32 > end) break;
        BOOL plain_name = name8[0] != '\0';
        for (const char *c = name8; *c; ++c) {
            if (!((*c >= '0' && *c <= '9') || (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') ||
                  *c == '.' || *c == '_' || *c == '-')) {
                plain_name = FALSE;
            }
        }
        if (plain_name) {
            WCHAR name[48], path[MAX_PATH * 2];
            MultiByteToWideChar(CP_UTF8, 0, name8, -1, name, (int)_countof(name));
            swprintf_s(path, _countof(path), L"%s\\%s", picture_dir, name);
            if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) {
                HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
                DWORD wrote = 0;
                BOOL written = file != INVALID_HANDLE_VALUE && WriteFile(file, body, size32, &wrote, NULL) &&
                               wrote == size32;
                if (file != INVALID_HANDLE_VALUE && !CloseHandle(file)) written = FALSE;
                if (!written) {
                    /* the only copy is the encrypted one: it stays */
                    if (file != INVALID_HANDLE_VALUE) DeleteFileW(path);
                    return FALSE;
                }
            }
        }
        cursor = body + size32;
    }
    return TRUE;
}

/* Where the floating pictures start in what follows the text; `length` when there are none. */
static size_t SealedPicturesAt(const char *shape_text, size_t length)
{
    const size_t picture_mark = sizeof(SEAL_PICTURES_MARK) - 1;
    for (size_t i = 0; i + picture_mark <= length; ++i) {
        if (shape_text[i] == '\r' && memcmp(shape_text + i, SEAL_PICTURES_MARK, picture_mark) == 0) return i;
    }
    return length;
}

/* Puts the decrypted text of a sealed note back in its editor; takes over `plain` (frees it). */
static BOOL OpenSealedNoteFrom(Note *note, BYTE *plain, size_t length)
{
    note->updating_links = TRUE;
    SendMessageW(note->editor, EM_SETREADONLY, FALSE, 0);
    size_t plain_length = length;
    WCHAR title[MAX_NOTE_TITLE_CHARS] = L"";
    size_t title_size = SealedTitleSize(plain, length);
    if (title_size) TakeSealedTitle(title, plain, length, title_size);
    length -= title_size;
    size_t links_size = SealedLinksSize(plain, length);
    length -= links_size;
    length -= TakeSealedFiles(note, plain, length);
    BOOL files_ok = RestoreSealedFiles(note);
    const char *shape_text = NULL;
    size_t text_length = HistoryTextLength(plain, length, &shape_text);
    BOOL ok = SetEditorRtf(note->editor, plain, text_length);
    BOOL pictures_ok = files_ok;
    if (ok && shape_text) {
        size_t shape_bytes = length - (text_length + sizeof(SEAL_SHAPES_MARK) - 1);
        /* the floating pictures, if any, follow the shapes */
        size_t picture_at = SealedPicturesAt(shape_text, shape_bytes);
        if (picture_at < shape_bytes &&
            !WriteSealedPictures((const BYTE *)shape_text + picture_at + sizeof(SEAL_PICTURES_MARK) - 1,
                                 (const BYTE *)shape_text + shape_bytes)) {
            pictures_ok = FALSE;
        }
        char *copy = pictures_ok ? (char *)malloc(picture_at + 1) : NULL;
        if (copy) {
            memcpy(copy, shape_text, picture_at);
            copy[picture_at] = '\0';
            ShapesLoadText(&note->shapes, copy);
            SecureZeroMemory(copy, picture_at);
            free(copy);
        }
    }
    if (ok && pictures_ok && links_size) {
        TakeSealedLinks(note, plain + plain_length - title_size - links_size, links_size - 12);
    }
    if (!pictures_ok) SetWindowTextW(note->editor, L"");
    SendMessageW(note->editor, EM_EMPTYUNDOBUFFER, 0, 0);
    note->updating_links = FALSE;
    SecureZeroMemory(plain, plain_length);
    free(plain);
    if (!pictures_ok) {
        ok = FALSE;
        MessageBoxW(g_manager, L"Noted could not put the pictures of a locked note back (is the disk full?). "
                               L"The note stays locked. Free some space and unlock it again.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
    }
    if (!ok) {
        /* the note stays shut: nothing this attempt brought back may stay readable */
        for (int place = 0; place < 2; ++place) {
            WCHAR folder[MAX_PATH];
            if (SealedFolder(place, folder, _countof(folder))) ForNoteFiles(folder, note->created, DropLeftOpen, note);
        }
        ForgetSealedNames(note);
        SendMessageW(note->editor, EM_SETREADONLY, TRUE, 0);
        return FALSE;
    }
    free(note->sealed);
    note->sealed = NULL;
    note->sealed_length = 0;
    if (title_size) wcscpy_s(note->title, _countof(note->title), title);
    SetNoteWindowTitle(note);
    RestoreNoteLinks(note);
    ApplyEditorTextTone(note);
    if (note == g_pane_note) LoadNoteIntoPane(note, TRUE);
    return TRUE;
}

/* Shown once, right after a password is set or changed: the recovery code
 * that can stand in for it if it is ever forgotten. Also copied to the
 * clipboard, so it does not have to be copied out of this box by hand. */
static BOOL LockDialogsDark(void)
{
    return g_dark;
}

static void ShowRecoveryCode(HWND owner, const WCHAR *code)
{
    BOOL email = FALSE;
    /* shown again when the email is called off, so the code is not lost with it */
    while (NoteLockShowRecoveryCode(
        owner, L"Noted - Recovery code",
        L"Your recovery code. Save it somewhere safe, away from Noted: press Copy, or write it down. If "
        L"the password is ever forgotten, Forgot password? on the Review tab takes this code instead and "
        L"lets you set a new one.",
        code)) {
        if (MessageBoxW(owner, L"Anyone who can read that email can open your locked notes. Put the code in "
                               L"an email draft?", APP_TITLE, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES) {
            email = TRUE;
            break;
        }
    }
    if (email) {
        /* Nothing is sent by Noted: the mail app opens with a draft, and you press Send. */
        WCHAR link[300];
        swprintf_s(link, _countof(link),
                   L"mailto:?subject=Noted%%20recovery%%20code&body=Noted%%20recovery%%20code%%3A%%20%s", code);
        ShellExecuteW(owner, L"open", link, NULL, NULL, SW_SHOWNORMAL);
    }
}

static BOOL AskLockPassword(HWND owner, const WCHAR *message)
{
    WCHAR path[MAX_PATH];
    SettingsPath(path);
    for (int attempt = 0; attempt < 5; ++attempt) {
        WCHAR password[256];
        if (!NoteLockPrompt(owner, L"Noted - Password",
                            attempt ? L"That password is not right. Try again."
                                    : message,
                            FALSE, L"Password", TRUE, password, _countof(password))) {
            return FALSE;
        }
        BOOL ok = NoteLockTryPassword(path, password);
        SecureZeroMemory(password, sizeof(password));
        if (ok) return TRUE;
    }
    if (NoteLockHasRecoveryCode(path)) {
        MessageBoxW(owner,
                    L"The password was not accepted.\n\nIf you saved a recovery code "
                    L"when it was set, Forgot password? on the Review tab takes that "
                    L"instead and lets you set a new password.",
                    APP_TITLE, MB_OK | MB_ICONWARNING);
    } else {
        MessageBoxW(owner, L"The password was not accepted.", APP_TITLE,
                    MB_OK | MB_ICONWARNING);
    }
    return FALSE;
}

/* Deleting a locked note takes the password. With none set any more, the question already asked is all. */
static BOOL MayDeleteLocked(void)
{
    WCHAR path[MAX_PATH];
    SettingsPath(path);
    if (!NoteLockHasPassword(path)) return TRUE;
    BOOL ok = AskLockPassword(g_manager, L"Type your Noted password to delete locked notes for good.");
    if (!AnyNoteOpenLocked()) NoteLockForget();
    return ok;
}

/* A copy of the lock settings in the Backups folder, in case settings.ini is ever lost or damaged. */
static void KeepLatestLockSettings(void)
{
    WCHAR settings[MAX_PATH], kept[MAX_PATH];
    if (!GetSettingsPath(settings, _countof(settings)) || !GetBackupFolder(kept, _countof(kept))) return;
    wcscat_s(kept, _countof(kept), L"\\lock-latest.ini");
    if (NoteLockHasPassword(settings)) NotesKeepLockSettings(settings, kept);
}

static BOOL CreateLockPassword(HWND owner)
{
    WCHAR path[MAX_PATH];
    SettingsPath(path);
    WCHAR password[256];
    if (!NoteLockPrompt(owner, L"Noted - Create a password",
                        L"Choose the password for your locked notes. A recovery "
                        L"code is shown next, in case it is ever forgotten.",
                        TRUE, L"Password", TRUE, password, _countof(password))) {
        return FALSE;
    }
    WCHAR code[64];
    BOOL ok = path[0] && NoteLockSetPassword(path, password, code, _countof(code));
    SecureZeroMemory(password, sizeof(password));
    if (!ok) {
        MessageBoxW(owner, L"Noted could not save the password.", APP_TITLE,
                    MB_OK | MB_ICONERROR);
        return FALSE;
    }
    KeepLatestLockSettings();
    ShowRecoveryCode(owner, code);
    SecureZeroMemory(code, sizeof(code));
    return TRUE;
}

/* The key is needed to lock (encrypt) notes. */
static BOOL EnsureLockKey(HWND owner)
{
    WCHAR path[MAX_PATH];
    SettingsPath(path);
    if (!NoteLockHasPassword(path)) return CreateLockPassword(owner);
    if (NoteLockIsOpen()) return TRUE;
    return AskLockPassword(owner, L"Type your Noted password to lock these notes.");
}

/* Notes locked under a password that was later started over (a separate helper tool keeps its check data):
 * they open only with that older password or its recovery code. They come out unlocked, since the
 * current password is not the one they were sealed with. Returns how many were opened. */
static int OpenOlderLockedNotes(HWND owner, Note **notes, int count, BOOL keep_locked)
{
    WCHAR path[MAX_PATH];
    SettingsPath(path);
    if (!NoteLockHasOld(path)) return 0;
    /* they can stay locked when there is a current password to lock them under */
    BOOL keep = keep_locked && NoteLockHasPassword(path) && NoteLockIsOpen();
    int pending = 0;
    for (int i = 0; i < count; ++i) {
        if (notes[i]->sealed) ++pending;
    }
    if (!pending) return 0;
    for (int attempt = 0; attempt < 5; ++attempt) {
        WCHAR text[256];
        if (!NoteLockPrompt(owner, L"Noted - Older password",
                            attempt ? L"That is not right. Try again."
                                    : L"Some locked notes did not open: they use an older password, or are "
                                      L"damaged. Type the older password (or its recovery code), or Cancel.",
                            FALSE, L"Password", TRUE, text, _countof(text))) {
            return 0;
        }
        int opened = 0;
        for (int i = 0; i < count; ++i) {
            Note *note = notes[i];
            if (!NoteExists(note) || !note->sealed) continue;
            BYTE *plain = NULL;
            size_t length = 0;
            if (NoteLockOpenWithOld(path, text, note->sealed, note->sealed_length, &plain, &length) &&
                OpenSealedNoteFrom(note, plain, length)) {
                if (!keep) {
                    note->locked = FALSE;
                    ReleaseSealedFiles(note);
                    SetNoteWindowTitle(note);
                }
                ++opened;
            }
        }
        SecureZeroMemory(text, sizeof(text));
        if (opened) return opened;
    }
    MessageBoxW(owner, L"That older password was not accepted. The notes stay locked; you can try "
                       L"again any time.", APP_TITLE, MB_OK | MB_ICONWARNING);
    return 0;
}

static BOOL UnlockLockedNotes(HWND owner)
{
    if (!AnyNoteSealed()) return TRUE;
    WCHAR settings[MAX_PATH];
    SettingsPath(settings);
    /* With no current password but an older one kept, there is nothing to ask for first. */
    if ((NoteLockHasPassword(settings) || !NoteLockHasOld(settings)) &&
        !AskLockPassword(owner, L"Type your Noted password to open your locked notes.")) {
        return FALSE;
    }
    int opened = 0, failed = 0;
    Note *left[MAX_NOTES];
    int left_count = 0;
    for (Note *note = g_notes; note; note = note->next) {
        if (!note->sealed) continue;
        if (OpenSealedNote(note)) {
            ++opened;
        } else {
            ++failed;
            if (left_count < MAX_NOTES) left[left_count++] = note;
        }
    }
    BOOL unlocked_older = FALSE;
    if (left_count) {
        int older = OpenOlderLockedNotes(owner, left, left_count, TRUE);
        opened += older;
        failed -= older;
        if (older) {
            unlocked_older = !NoteLockHasPassword(settings);
            SaveAllNotes(owner, TRUE); /* straight away, under the current password */
        }
    }
    ScrubBackupsOfLockedNotes(); /* the key is open: old backups must hold no readable copy */
    RefreshNoteList();
    WCHAR message[200];
    swprintf_s(message, _countof(message),
               L"\U0001F513 %d locked note%s open. They lock again with Lock now or "
               L"when the manager is closed.%s",
               opened, opened == 1 ? L" is" : L"s are",
               failed ? Tr(L" Some could not be opened.") : L"");
    ShowStatusMessage(message);
    if (unlocked_older) {
        MessageBoxW(owner, L"Notes from an older password are no longer locked, because no current password is "
                           L"set. Set one and lock them again.", APP_TITLE, MB_OK | MB_ICONWARNING);
    }
    ReportUncleaned(owner);
    return TRUE;
}

static BOOL LockAllNow(BOOL quiet)
{
    BOOL all_sealed = TRUE;
    int sealed = 0;
    for (Note *note = g_notes; note; note = note->next) {
        if (!note->locked || note->sealed) continue;
        if (SealNote(note)) ++sealed;
        else all_sealed = FALSE;
    }
    /* Forget the key only once nothing open still needs it for saving. */
    if (all_sealed) NoteLockForget();
    if (sealed) ScheduleSave();
    RefreshNoteList();
    if (!all_sealed) {
        const WCHAR *still = L"Some locked notes could not be locked and are still open.";
        ShowStatusMessage(still);
        if (!quiet) MessageBoxW(g_manager, still, APP_TITLE, MB_OK | MB_ICONWARNING);
    } else if (!quiet) {
        ShowStatusMessage(sealed ? L"\U0001F510 Locked notes are hidden again."
                                 : L"\U0001F510 Locked notes are already hidden.");
    }
    return all_sealed;
}


/* Notes locked by an earlier build have their link addresses in the open, in notes.dat and the backups.
 * Only the password can put them inside the encrypted text. */
static void ProtectOlderLocks(HWND window)
{
    BOOL exposed = FALSE;
    for (Note *note = g_notes; note; note = note->next) {
        if (note->sealed && (note->links || TitleTells(note->title))) exposed = TRUE;
    }
    if (!exposed ||
        MessageBoxW(window, L"Some notes locked earlier still have their titles or link addresses stored "
                            L"unencrypted. Type your password to protect them now?", APP_TITLE,
                    MB_YESNO | MB_ICONWARNING) != IDYES ||
        !UnlockLockedNotes(window)) {
        return;
    }
    static FILETIME times[MAX_NOTES];
    int count = 0;
    for (Note *note = g_notes; note && count < MAX_NOTES; note = note->next) {
        if (note->locked) times[count++] = note->created;
    }
    for (Note *note = g_notes; note; note = note->next) {
        if (note->locked && !note->sealed) SealNote(note);
    }
    SaveAllNotes(window, TRUE);
    /* that save may have made the day's backup, from the file that still had the addresses readable */
    ScrubBackups(times, count);
    LockAllNow(FALSE); /* forgets the key, and says the notes are hidden */
    ReportUncleaned(window);
}
static void ToggleLockOnSelection(HWND window, Note **chosen, int count)
{
    if (count <= 0) return;
    BOOL all_locked = TRUE;
    for (int i = 0; i < count; ++i) {
        if (!chosen[i]->locked) all_locked = FALSE;
    }
    WCHAR message[160];
    if (!all_locked) {
        if (!EnsureLockKey(window)) return;
        int done = 0, refused = 0;
        FILETIME to_scrub[MAX_NOTES];
        int scrub_count = 0;
        g_still_readable = 0;
        static Note *locking[MAX_NOTES];
        int locking_count = 0;
        for (int i = 0; i < count && locking_count < MAX_NOTES; ++i) {
            if (NoteExists(chosen[i]) && !chosen[i]->locked) locking[locking_count++] = chosen[i];
        }
        for (int i = 0; i < locking_count; ++i) locking[i]->locked = TRUE;
        for (int i = 0; i < locking_count; ++i) {
            Note *note = locking[i];
            note->locked = TRUE;
            if (SealNote(note)) {
                ++done;
                to_scrub[scrub_count++] = note->created;
            } else {
                /* it stays as it was, without a lock */
                note->locked = FALSE;
                ReleaseSealedFiles(note);
                SetNoteWindowTitle(note);
                ++refused;
            }
        }
        /* no readable copy of these notes may stay in a backup (after sealing: the file keys are needed) */
        ScrubBackups(to_scrub, scrub_count);
        ScrubBackupsOfLockedNotes();
        AiUiForgetPictures(); /* what the AI read from their pictures */
        if (done) PlaySoundEvent(SND_LOCK);
        ScheduleSave();
        SaveAllNotes(window, TRUE); /* straight away: the pictures' own files are removed after it */
        /* that save may have made the day's backup, from the file that still had the text readable */
        ScrubBackups(to_scrub, scrub_count);
        ReportUncleaned(window);
        if (refused) {
            MessageBoxW(window, L"Some notes could not be locked and were left as they were. Free some disk "
                                L"space and try again.", APP_TITLE, MB_OK | MB_ICONERROR);
        }
        if (g_still_readable > 0) {
            MessageBoxW(window, L"Some files of these notes are still readable: they are also used by a note that is not "
                                L"locked, or could not be encrypted.", APP_TITLE, MB_OK | MB_ICONWARNING);
        }
        swprintf_s(message, _countof(message),
                   L"\U0001F512 %d note%s locked. Their text is now stored encrypted.",
                   done, done == 1 ? L"" : L"s");
    } else {
        WCHAR settings[MAX_PATH];
        SettingsPath(settings);
        if ((NoteLockHasPassword(settings) || !NoteLockHasOld(settings)) &&
            !AskLockPassword(window, L"Type your Noted password to take the lock "
                                     L"off the selected notes.")) {
            return;
        }
        int done = 0;
        Note *left[MAX_NOTES];
        int left_count = 0;
        for (int i = 0; i < count; ++i) {
            Note *note = chosen[i];
            if (!NoteExists(note)) continue;
            if (OpenSealedNote(note)) {
                note->locked = FALSE;
                ReleaseSealedFiles(note);
                SetNoteWindowTitle(note);
                ++done;
            } else if (left_count < MAX_NOTES) {
                left[left_count++] = note;
            }
        }
        if (left_count) done += OpenOlderLockedNotes(window, left, left_count, FALSE);
        ScheduleSave();
        swprintf_s(message, _countof(message), L"\U0001F513 Lock removed from %d note%s.",
                   done, done == 1 ? L"" : L"s");
    }
    RefreshNoteList();
    if (g_pane_note && NoteExists(g_pane_note)) LoadNoteIntoPane(g_pane_note, TRUE);
    ShowStatusMessage(message);
}

/* ---- old copies follow the password ----------------------------------------------------------------
 * After a change, the locked notes in every backup are sealed again under the new password; after a
 * removal they are unlocked there too. The lock settings kept beside each backup follow. */
typedef struct {
    BYTE old_key[NOTE_LOCK_KEY_BYTES];
    BOOL unlock;
} Rekey;

/* The files a backup's copy of a note needs once that copy has no lock. */
static BOOL UnsealBackupFiles(const Note *note)
{
    BOOL all = TRUE;
    WCHAR kept[MAX_PATH], live[MAX_PATH], pictures[MAX_PATH], target[MAX_PATH * 2], locked[MAX_PATH * 2];
    if (!BackupAttachments(kept, _countof(kept)) || !AttachmentsFolder(live, _countof(live)) ||
        !PictureDirPath(pictures, _countof(pictures))) {
        return FALSE;
    }
    for (int i = 0; i < note->file_count; ++i) {
        const SealedName *entry = &note->files[i];
        const WCHAR *folder = entry->place == 1 ? pictures : kept;
        swprintf_s(target, _countof(target), L"%s\\%s", folder, entry->name);
        if (FileExists(target)) continue;
        LockedName(locked, _countof(locked), folder, note->created, entry->name, L".locked");
        if (!FileExists(locked) && entry->place == 0) {
            LockedName(locked, _countof(locked), live, note->created, entry->name, L".locked");
        }
        if (FileExists(locked) && !UnsealFile(locked, target, entry->key)) all = FALSE;
    }
    return all;
}

/* FALSE when the copy could not be brought up to date. */
static BOOL RekeyOneBackup(const WCHAR *path, const Rekey *rekey)
{
    size_t size = 0;
    BYTE *in = ReadWholeFile(path, &size);
    FileHeader header = { 0 };
    if (in && size >= sizeof(header)) memcpy(&header, in, sizeof(header));
    if (header.magic != FILE_MAGIC || header.version < 1 || header.version > FILE_VERSION ||
        header.count > MAX_NOTES) {
        free(in);
        return FALSE;
    }
    if (header.version < 5) { /* from before notes could be locked */
        free(in);
        return TRUE;
    }
    WCHAR shapes_path[MAX_PATH * 2], shapes_waiting[MAX_PATH * 2 + 8];
    wcscpy_s(shapes_path, _countof(shapes_path), path);
    size_t path_length = wcslen(shapes_path);
    if (path_length > 4) wcscpy_s(shapes_path + path_length - 4, 5, L".shp");
    swprintf_s(shapes_waiting, _countof(shapes_waiting), L"%s.tmp", shapes_path);
    FILE *shapes_file = NULL; /* the drawings of notes that lose their lock are written there */

    ByteBuffer out = { 0 };
    BOOL ok = BufferAppend(&out, &header, sizeof(header)), changed = FALSE, others = FALSE, complete = TRUE;
    size_t pos = sizeof(header);
    for (DWORD i = 0; ok && i < header.count; ++i) {
        FileNoteV4 record;
        FileNoteExtV5 extension;
        FileNoteExtV7 folder = { 0 };
        FileNoteExtV8 page = { 0 };
        size_t fixed = sizeof(record) + sizeof(extension) + (header.version >= 7 ? sizeof(folder) : 0) +
                       (header.version >= 8 ? sizeof(page) : 0);
        if (fixed > size - pos) { ok = FALSE; break; }
        const BYTE *at = in + pos;
        memcpy(&record, at, sizeof(record));
        at += sizeof(record);
        memcpy(&extension, at, sizeof(extension));
        at += sizeof(extension);
        if (header.version >= 7) { memcpy(&folder, at, sizeof(folder)); at += sizeof(folder); }
        if (header.version >= 8) memcpy(&page, at, sizeof(page));
        pos += fixed;
        DWORD content_length = record.note.note.content_length;
        if (content_length == 0 || content_length > MAX_RTF_BYTES || content_length > size - pos ||
            record.link_count > MAX_NOTE_LINKS) {
            ok = FALSE;
            break;
        }
        const BYTE *content = in + pos;
        pos += content_length;
        size_t links_start = pos;
        for (DWORD link = 0; ok && link < record.link_count; ++link) {
            FileLinkV4 entry;
            if (sizeof(entry) > size - pos) { ok = FALSE; break; }
            memcpy(&entry, in + pos, sizeof(entry));
            pos += sizeof(entry);
            if ((unsigned long long)entry.target_length * sizeof(WCHAR) > size - pos) { ok = FALSE; break; }
            pos += (size_t)entry.target_length * sizeof(WCHAR);
        }
        if (!ok) break;

        BYTE *plain = NULL;
        size_t length = 0;
        BOOL sealed_note = NoteLockIsSealed(content, content_length);
        if (sealed_note && !NoteLockOpenUsing(rekey->old_key, content, content_length, &plain, &length)) {
            BYTE *now = NULL;
            size_t now_length = 0;
            if (NoteLockOpen(content, content_length, &now, &now_length)) {
                SecureZeroMemory(now, now_length);
                free(now);
            } else {
                others = TRUE; /* under an older password still: its settings must stay */
            }
        }
        const BYTE *body = content, *links = in + links_start;
        size_t body_length = content_length, links_length = pos - links_start;
        BYTE *sealed = NULL;
        if (plain && !rekey->unlock) {
            size_t sealed_length = 0;
            ok = NoteLockSeal(plain, length, &sealed, &sealed_length) && sealed_length <= MAX_RTF_BYTES;
            body = sealed;
            body_length = sealed_length;
            changed = TRUE;
        } else if (plain) {
            size_t title_size = SealedTitleSize(plain, length), inner = length - title_size;
            if (title_size) TakeSealedTitle(record.note.title, plain, length, title_size);
            size_t links_size = SealedLinksSize(plain, inner);
            inner -= links_size;
            Note files = { 0 };
            files.created = record.note.created;
            inner -= TakeSealedFiles(&files, plain, inner);
            if (!UnsealBackupFiles(&files)) complete = FALSE;
            ForgetSealedNames(&files);
            const char *shape_text = NULL;
            size_t text_length = HistoryTextLength(plain, inner, &shape_text);
            body = plain;
            body_length = text_length;
            if (links_size) {
                links = plain + length - title_size - links_size;
                links_length = links_size - 12;
                record.link_count = 0;
                for (size_t k = 0; k + sizeof(FileLinkV4) <= links_length; ++record.link_count) {
                    FileLinkV4 entry;
                    memcpy(&entry, links + k, sizeof(entry));
                    k += sizeof(entry) + (size_t)entry.target_length * sizeof(WCHAR);
                }
            }
            if (shape_text) {
                size_t shape_bytes = inner - (text_length + sizeof(SEAL_SHAPES_MARK) - 1);
                size_t picture_at = SealedPicturesAt(shape_text, shape_bytes);
                if (picture_at < shape_bytes &&
                    !WriteSealedPictures((const BYTE *)shape_text + picture_at + sizeof(SEAL_PICTURES_MARK) - 1,
                                         (const BYTE *)shape_text + shape_bytes)) {
                    complete = FALSE;
                }
                char *copy = picture_at ? (char *)malloc(picture_at + 1) : NULL;
                if (copy) {
                    memcpy(copy, shape_text, picture_at);
                    copy[picture_at] = '\0';
                    ShapeSet *shapes = NULL;
                    ShapesLoadText(&shapes, copy);
                    if (ShapesAny(shapes)) {
                        if (!shapes_file) {
                            size_t old_size = 0;
                            BYTE *old = ReadWholeFile(shapes_path, &old_size);
                            WIN32_FILE_ATTRIBUTE_DATA there;
                            /* drawings that are there but cannot be read must not be written over */
                            BOOL lost = !old && GetFileAttributesExW(shapes_path, GetFileExInfoStandard, &there) &&
                                        (there.nFileSizeLow || there.nFileSizeHigh);
                            shapes_file = lost ? NULL : _wfopen(shapes_waiting, L"wb");
                            if (shapes_file && old) fwrite(old, 1, old_size, shapes_file);
                            free(old);
                        }
                        if (shapes_file) {
                            char tag[24];
                            sprintf_s(tag, sizeof(tag), "%08lX%08lX", (unsigned long)record.note.created.dwHighDateTime,
                                      (unsigned long)record.note.created.dwLowDateTime);
                            ShapesWrite(shapes, shapes_file, tag);
                        } else {
                            ok = FALSE;
                        }
                    }
                    ShapesFree(&shapes);
                    SecureZeroMemory(copy, picture_at);
                    free(copy);
                } else if (picture_at) {
                    ok = FALSE;
                }
            }
            extension.flags &= ~(DWORD)NOTE_EXT_LOCKED;
            changed = TRUE;
        }
        record.note.note.content_length = (DWORD)body_length;
        ok = ok && BufferAppend(&out, &record, sizeof(record)) && BufferAppend(&out, &extension, sizeof(extension));
        if (header.version >= 7) ok = ok && BufferAppend(&out, &folder, sizeof(folder));
        if (header.version >= 8) ok = ok && BufferAppend(&out, &page, sizeof(page));
        ok = ok && BufferAppend(&out, body, body_length) && BufferAppend(&out, links, links_length);
        free(sealed);
        if (plain) {
            SecureZeroMemory(plain, length);
            free(plain);
        }
    }
    if (ok && pos < size) ok = BufferAppend(&out, in + pos, size - pos);
    if (shapes_file && !NotesCloseDurably(shapes_file)) ok = FALSE;
    if (ok && changed) {
        WCHAR temporary[MAX_PATH * 2];
        swprintf_s(temporary, _countof(temporary), L"%s.tmp", path);
        FILE *file = _wfopen(temporary, L"wb");
        BOOL written = file != NULL;
        if (file) {
            written = fwrite(out.data, 1, out.length, file) == out.length;
            if (!NotesCloseDurably(file)) written = FALSE;
        }
        if (!written || !EraseAndReplace(temporary, path)) {
            EraseFile(temporary);
            ok = FALSE;
        }
    }
    if (shapes_file) {
        if (!ok || !EraseAndReplace(shapes_waiting, shapes_path)) {
            EraseFile(shapes_waiting);
            ok = FALSE;
        }
    }
    free(out.data);
    free(in);
    /* the lock settings kept beside the backup follow it */
    if (ok && !others && path_length > 4 && _wcsicmp(path + path_length - 4, L".dat") == 0) {
        WCHAR ini[MAX_PATH * 2], settings[MAX_PATH];
        wcscpy_s(ini, _countof(ini), path);
        wcscpy_s(ini + path_length - 4, 5, L".ini");
        SettingsPath(settings);
        if (FileExists(ini)) {
            if (rekey->unlock) WritePrivateProfileStringW(L"Lock", NULL, NULL, ini);
            else NotesKeepLockSettings(settings, ini);
        }
    }
    return ok && complete;
}

static void RekeyCopy(const WCHAR *path, void *data)
{
    if (!RekeyOneBackup(path, (const Rekey *)data)) CountUncleaned(path);
}

/* Returns FALSE when some copy still opens only with the old password; the user is told. */
static BOOL RekeyBackups(HWND owner, const Rekey *rekey)
{
    WaitForAttachmentCopy();
    g_uncleaned = 0;
    ForOldCopies(RekeyCopy, (void *)rekey);
    if (!g_uncleaned) return TRUE;
    WCHAR text[MAX_PATH + 300];
    swprintf_s(text, _countof(text),
               L"%d old copies of your notes could not be updated and still open only with the old password, "
               L"for example \"%s\".", g_uncleaned, g_uncleaned_name);
    g_uncleaned = 0;
    MessageBoxW(owner, text, APP_TITLE, MB_OK | MB_ICONWARNING);
    return FALSE;
}

/* The shared tail of changing the password and of recovering it: everything
 * locked is already open under the key `credential` proved ownership of (the
 * old password, or a recovery code); this prompts for a brand new password,
 * sets it (which also makes a brand new recovery code), re-seals everything
 * under it, and shows the code. On any failure, the account is put back
 * exactly as it was - including its old recovery code, if it had one, since
 * otherwise the fields left behind would not match what notes are sealed
 * under any more. `credential` is zeroed before returning either way. */
typedef BOOL (*LockReverifyFn)(const WCHAR *settings_path, const WCHAR *credential);

static void FinishPasswordReset(HWND window, const WCHAR *path, LockReverifyFn reverify,
                                WCHAR *credential, size_t credential_capacity,
                                BOOL keep_old, const WCHAR *prompt_title, const WCHAR *success_message)
{
    WCHAR new_password[256];
    if (!NoteLockPrompt(window, prompt_title,
                        L"Type the new password. Locked notes use it from now on.",
                        TRUE, L"Password", TRUE, new_password, _countof(new_password))) {
        SecureZeroMemory(credential, credential_capacity);
        RefreshNoteList();
        return;
    }
    WCHAR old_salt[64] = L"", old_verifier[96] = L"";
    WCHAR old_recovery_salt[64] = L"", old_recovery_verifier[96] = L"";
    WCHAR old_recovery_key[200] = L"";
    WCHAR old_iter[16] = L"", old_recovery_iter[16] = L"";
    GetPrivateProfileStringW(L"Lock", L"Iter", L"", old_iter, 16, path);
    GetPrivateProfileStringW(L"Lock", L"RecoveryIter", L"", old_recovery_iter, 16, path);
    GetPrivateProfileStringW(L"Lock", L"Salt", L"", old_salt, 64, path);
    GetPrivateProfileStringW(L"Lock", L"Verifier", L"", old_verifier, 96, path);
    GetPrivateProfileStringW(L"Lock", L"RecoverySalt", L"", old_recovery_salt, 64, path);
    GetPrivateProfileStringW(L"Lock", L"RecoveryVerifier", L"", old_recovery_verifier, 96,
                             path);
    GetPrivateProfileStringW(L"Lock", L"RecoveryKey", L"", old_recovery_key, 200, path);
    WCHAR code[64];
    Rekey rekey = { 0 };
    BOOL have_old = NoteLockExportKey(rekey.old_key);
    /* Windows may have been locked, or Lock now used, while the box was up: a note shut again under the old key
     * would be left behind by the change. */
    BOOL shut_again = !have_old;
    for (Note *note = g_notes; note && !shut_again; note = note->next) {
        BYTE *plain = NULL;
        size_t length = 0;
        if (note->sealed && NoteLockOpen(note->sealed, note->sealed_length, &plain, &length)) {
            SecureZeroMemory(plain, length);
            free(plain);
            shut_again = TRUE;
        }
    }
    if (shut_again) {
        MessageBoxW(window, L"Your notes were locked again in the meantime, so the password was not changed.",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
        SecureZeroMemory(&rekey, sizeof(rekey));
        SecureZeroMemory(credential, credential_capacity);
        SecureZeroMemory(new_password, sizeof(new_password));
        RefreshNoteList();
        return;
    }
    CreateBackup(); /* with the settings as they are: it still opens with what worked until now */
    WCHAR added[16] = L""; /* where the present password's check data was kept, for notes left sealed under it */
    /* the notes on disk are brought up to date first: the mark below is of that file */
    BOOL ok = SaveAllNotes(window, TRUE) && NotesBeginLockChange(path, g_data_path) &&
              (!keep_old || NoteLockKeepAsOld(path, added, _countof(added))) &&
              NoteLockSetPassword(path, new_password, code, _countof(code)) &&
              SaveAllNotes(window, TRUE);
    if (!ok) {
        /* Put everything back so the saved notes stay readable with what they had. */
        WritePrivateProfileStringW(L"Lock", L"Iter", old_iter[0] ? old_iter : NULL, path);
        WritePrivateProfileStringW(L"Lock", L"RecoveryIter", old_recovery_iter[0] ? old_recovery_iter : NULL, path);
        WritePrivateProfileStringW(L"Lock", L"Salt", old_salt[0] ? old_salt : NULL, path);
        WritePrivateProfileStringW(L"Lock", L"Verifier", old_verifier[0] ? old_verifier : NULL,
                                   path);
        WritePrivateProfileStringW(L"Lock", L"RecoverySalt",
                                   old_recovery_salt[0] ? old_recovery_salt : NULL, path);
        WritePrivateProfileStringW(L"Lock", L"RecoveryVerifier",
                                   old_recovery_verifier[0] ? old_recovery_verifier : NULL, path);
        WritePrivateProfileStringW(L"Lock", L"RecoveryKey",
                                   old_recovery_key[0] ? old_recovery_key : NULL, path);
        if (added[0]) WritePrivateProfileStringW(added, NULL, NULL, path);
        NotesEndLockChange(path);
        reverify(path, credential);
        MessageBoxW(window, L"The password was not changed.", APP_TITLE,
                    MB_OK | MB_ICONERROR);
    } else {
        KeepLatestLockSettings();
        if (have_old) RekeyBackups(window, &rekey); /* the old password and code stop working there too */
        ShowRecoveryCode(window, code);
        NotesEndLockChange(path); /* only now is it finished: the new code has been shown */
        ShowStatusMessage(keep_old ? L"The password was changed. Some notes could not be opened and are unchanged."
                                   : success_message);
    }
    SecureZeroMemory(&rekey, sizeof(rekey));
    SecureZeroMemory(credential, credential_capacity);
    SecureZeroMemory(new_password, sizeof(new_password));
    SecureZeroMemory(code, sizeof(code));
    RefreshNoteList();
}

/* Before a new password, every locked note is opened with the present key. One whose text will not decrypt
 * (damaged, or locked under an older password) does not stop the change: after asking, it is left as it is, and
 * *keep_old says that the present password's check data must be kept for it. FALSE when the change is off. */
static BOOL OpenAllForNewPassword(HWND window, const WCHAR *path, BOOL *keep_old)
{
    *keep_old = FALSE;
    Note *unreadable = NULL;
    for (Note *note = g_notes; note; note = note->next) {
        BYTE *plain = NULL;
        size_t length = 0;
        if (!note->sealed) continue;
        if (NoteLockOpen(note->sealed, note->sealed_length, &plain, &length)) {
            SecureZeroMemory(plain, length);
            free(plain);
        } else if (!unreadable) {
            unreadable = note;
        }
    }
    if (unreadable) {
        if (!NoteLockCanKeepAsOld(path)) {
            MessageBoxW(window, L"There is no room to keep another old password, so the password was not changed. "
                                L"Delete the locked notes that do not open, then try again.",
                        APP_TITLE, MB_OK | MB_ICONERROR);
            return FALSE;
        }
        RefreshNoteList();
        if (g_notebook_view) NavigateToNote(unreadable); /* its title is locked inside it: show which it is */
        else SelectNoteInList(unreadable);
        WCHAR question[600];
        swprintf_s(question, _countof(question), L"%s\n\n%s",
                   Tr(L"Some locked notes could not be opened: they are damaged, or use an older password. One of "
                      L"them is now selected."),
                   Tr(L"Change the password for the other notes? The ones that could not be opened stay as they are "
                      L"and do not get the new password."));
        if (MessageBoxW(window, question, APP_TITLE, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
            return FALSE;
        }
        if (!NoteLockIsOpen()) {
            /* Windows was locked while the question was up */
            MessageBoxW(window, L"Your notes were locked again in the meantime, so the password was not changed.",
                        APP_TITLE, MB_OK | MB_ICONINFORMATION);
            return FALSE;
        }
        *keep_old = TRUE;
    }
    for (Note *note = g_notes; note; note = note->next) {
        BYTE *plain = NULL;
        size_t length = 0;
        if (!note->sealed) continue;
        if (!NoteLockOpen(note->sealed, note->sealed_length, &plain, &length)) {
            if (*keep_old) continue;
        } else if (OpenSealedNoteFrom(note, plain, length)) {
            continue;
        }
        MessageBoxW(window, L"A locked note could not be opened, so the password was not changed.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return FALSE;
    }
    return TRUE;
}

static void ChangeLockPassword(HWND window)
{
    WCHAR path[MAX_PATH];
    SettingsPath(path);
    if (!NoteLockHasPassword(path)) {
        if (CreateLockPassword(window)) {
            ShowStatusMessage(L"\U0001F511 Password set. Select notes and click Lock "
                              L"to protect them.");
        }
        return;
    }
    WCHAR old_password[256];
    if (!NoteLockPrompt(window, L"Noted - Change password",
                        L"Type your current Noted password.", FALSE, L"Password", TRUE,
                        old_password, _countof(old_password))) {
        return;
    }
    if (!NoteLockTryPassword(path, old_password)) {
        SecureZeroMemory(old_password, sizeof(old_password));
        MessageBoxW(window, L"That password is not right.", APP_TITLE,
                    MB_OK | MB_ICONWARNING);
        return;
    }
    /* Everything that can be must be open with the old key before the key changes. */
    BOOL keep_old = FALSE;
    if (!OpenAllForNewPassword(window, path, &keep_old)) {
        SecureZeroMemory(old_password, sizeof(old_password));
        RefreshNoteList();
        return;
    }
    FinishPasswordReset(window, path, NoteLockTryPassword, old_password,
                        sizeof(old_password), keep_old, L"Noted - New password",
                        L"\U0001F511 Password changed. Your locked notes are open "
                        L"- click Lock now when you are done.");
}

static void EraseNoteCopy(const WCHAR *path, const WCHAR *folder, const WCHAR *name, void *data)
{
    (void)folder;
    (void)name;
    (void)data;
    EraseFile(path);
}

/* Review > Remove password: every note loses its lock first, then the password goes. */
static void RemoveLockPassword(HWND window)
{
    WCHAR path[MAX_PATH];
    SettingsPath(path);
    if (!NoteLockHasPassword(path)) {
        MessageBoxW(window, L"No Noted password is set.", APP_TITLE, MB_OK | MB_ICONINFORMATION);
        return;
    }
    WCHAR password[256];
    if (!NoteLockPrompt(window, L"Noted - Remove password", L"Type your current Noted password.", FALSE,
                        L"Password", TRUE, password, _countof(password))) {
        return;
    }
    BOOL right = NoteLockTryPassword(path, password);
    SecureZeroMemory(password, sizeof(password));
    if (!right) {
        MessageBoxW(window, L"That password is not right.", APP_TITLE, MB_OK | MB_ICONWARNING);
        return;
    }
    if (MessageBoxW(window, L"Remove your Noted password? Every locked note loses its lock, in your notes and "
                            L"in every backup, and can be read without a password.",
                    APP_TITLE, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
        if (!AnyNoteOpenLocked()) NoteLockForget();
        return;
    }
    if (!NoteLockIsOpen()) {
        /* Windows was locked while the question was up */
        MessageBoxW(window, L"Your notes were locked again in the meantime, so the password was not removed.",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
        return;
    }
    int left = 0;
    static Note *opened[MAX_NOTES];
    int opened_count = 0;
    for (Note *note = g_notes; note; note = note->next) {
        if (!note->locked) continue;
        if (opened_count >= MAX_NOTES || !OpenSealedNote(note)) {
            ++left; /* one locked under an older password, say: it stays as it is */
            continue;
        }
        note->locked = FALSE;
        opened[opened_count++] = note;
    }
    /* the notes must be on disk without their locks before the password that opens them goes, and
     * their encrypted files and keys are kept until they are */
    BOOL saved = SaveAllNotes(window, TRUE), ok = FALSE;
    if (saved) {
        for (int i = 0; i < opened_count; ++i) ReleaseSealedFiles(opened[i]);
        WaitForAttachmentCopy();
        EraseQueued();
        Rekey rekey = { 0 };
        rekey.unlock = TRUE;
        BOOL have_old = NoteLockExportKey(rekey.old_key);
        ok = NoteLockRemovePassword(path);
        if (ok && have_old && RekeyBackups(window, &rekey)) {
            /* nothing in the backups needs their encrypted files any more */
            WCHAR folder[MAX_PATH];
            for (int i = 0; i < opened_count && BackupAttachments(folder, _countof(folder)); ++i) {
                ForNoteFiles(folder, opened[i]->created, EraseNoteCopy, NULL);
            }
        }
        SecureZeroMemory(&rekey, sizeof(rekey));
    } else {
        for (int i = 0; i < opened_count; ++i) {
            opened[i]->locked = TRUE;
            HistoryDeleteLocked(opened[i]); /* the failed save may have written one */
        }
    }
    for (int i = 0; i < opened_count; ++i) SetNoteWindowTitle(opened[i]);
    if (ok) {
        WCHAR kept[MAX_PATH];
        if (GetBackupFolder(kept, _countof(kept))) {
            wcscat_s(kept, _countof(kept), L"\\lock-latest.ini");
            DeleteFileW(kept);
            NotesKeepLockSettings(path, kept);
        }
    }
    RefreshNoteList();
    if (g_pane_note && NoteExists(g_pane_note)) LoadNoteIntoPane(g_pane_note, TRUE);
    if (!saved) {
        MessageBoxW(window, L"The password was not removed. Your notes are still locked notes; they are open "
                            L"until you click Lock now.", APP_TITLE, MB_OK | MB_ICONERROR);
    } else if (!ok) {
        MessageBoxW(window, L"Your notes are no longer locked, but the password itself could not be removed.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
    } else if (left) {
        MessageBoxW(window, L"The password was removed. Some notes could not be opened and are still locked.",
                    APP_TITLE, MB_OK | MB_ICONWARNING);
    } else {
        ShowStatusMessage(L"The password was removed. Your notes are no longer locked.");
    }
}

/* Review > Recovery code: a code for the password as it is, no password change. Asks for the
 * password first (that is what proves it is the right key), and says so when it replaces a code. */
static void MakeRecoveryCode(HWND window)
{
    WCHAR path[MAX_PATH];
    SettingsPath(path);
    if (!NoteLockHasPassword(path)) {
        MessageBoxW(window, L"No Noted password is set yet. Use Password to choose one; a recovery "
                            L"code is made with it.", APP_TITLE, MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (NoteLockHasRecoveryCode(path) &&
        MessageBoxW(window, L"This password already has a recovery code. A new one replaces it: the "
                            L"old code will stop working.\n\nMake a new one?", APP_TITLE,
                    MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES) {
        return;
    }
    if (!AskLockPassword(window, L"Type your Noted password to make a recovery code for it.")) {
        return;
    }
    WCHAR code[64];
    if (!NoteLockCreateRecoveryCode(path, code, _countof(code))) {
        MessageBoxW(window, L"Noted could not make the recovery code.", APP_TITLE, MB_OK | MB_ICONERROR);
        return;
    }
    KeepLatestLockSettings();
    Rekey rekey = { 0 }; /* same password: this takes the old code out of the backups */
    if (NoteLockExportKey(rekey.old_key)) RekeyBackups(window, &rekey);
    SecureZeroMemory(&rekey, sizeof(rekey));
    ShowRecoveryCode(window, code);
    SecureZeroMemory(code, sizeof(code));
    ShowStatusMessage(L"\U0001F511 Recovery code made for your current password.");
}

/* Review > Forgot password?: a recovery code stands in for the forgotten
 * password, and a new one is set. Nothing is possible this way for a
 * password that never had a recovery code shown for it. */
static void RecoverLockPassword(HWND window)
{
    WCHAR path[MAX_PATH];
    SettingsPath(path);
    if (!NoteLockHasPassword(path)) {
        MessageBoxW(window, L"No Noted password is set yet, so there is nothing to "
                            L"recover. Use Password to choose one.",
                    APP_TITLE, MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (!NoteLockHasRecoveryCode(path)) {
        MessageBoxW(window,
                    L"This password has no recovery code: either it was set by an "
                    L"older version of Noted, or Forgot password? was used before and "
                    L"no new code was saved afterwards.\n\nWithout the password or a "
                    L"recovery code, notes already locked with it cannot be opened "
                    L"again - the text is only readable to someone who proves they "
                    L"know one of the two.",
                    APP_TITLE, MB_OK | MB_ICONWARNING);
        return;
    }
    WCHAR code[256] = L"";
    for (int attempt = 0; attempt < 5; ++attempt) {
        if (!NoteLockPromptRecoveryCode(window, L"Noted - Recovery code",
                                        attempt ? L"That recovery code is not right. Try again."
                                                : L"Type your recovery code (the one shown when "
                                                  L"the password was last set or changed).",
                                        code, _countof(code))) {
            return;
        }
        if (NoteLockTryRecovery(path, code)) break;
        if (attempt == 4) {
            SecureZeroMemory(code, sizeof(code));
            MessageBoxW(window, L"The recovery code was not accepted.", APP_TITLE,
                        MB_OK | MB_ICONWARNING);
            return;
        }
    }
    /* Everything that can be must be open with the recovered key before it changes again. */
    BOOL keep_old = FALSE;
    if (!OpenAllForNewPassword(window, path, &keep_old)) {
        SecureZeroMemory(code, sizeof(code));
        RefreshNoteList();
        return;
    }
    FinishPasswordReset(window, path, NoteLockTryRecovery, code, sizeof(code), keep_old,
                        L"Noted - New password",
                        L"\U0001F511 Password reset. Your locked notes are open - "
                        L"click Lock now when you are done.");
}

/* ---- Reminder confirmation ------------------------------------------------- */
static void ConfirmReminder(Note **notes, int count)
{
    if (count <= 0 || !NoteExists(notes[0])) return;
    WCHAR when[80], message[200];
    FormatAlarmFriendly(notes[0], when, _countof(when));
    if (when[0]) {
        swprintf_s(message, _countof(message), L"\x23F0 Reminder set%s%s: %s",
                   count > 1 ? L" for " : L"", count > 1 ? L"the selected notes" : L"",
                   when);
    } else {
        swprintf_s(message, _countof(message), L"\U0001F515 Reminder cleared from %d "
                   L"note%s.", count, count == 1 ? L"" : L"s");
    }
    ShowStatusMessage(message);
}

static void ShowRibbonHighlightMenu(HWND window)
{
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, IDM_HIGHLIGHT_NONE, L"&None");
    AppendMenuW(menu, MF_STRING, IDM_HIGHLIGHT_WHEEL, L"&Custom...");
    AppendColorGrid(menu, kPaperColors, IDM_SWATCH_HIGHLIGHT, RECENT_HIGHLIGHT, IDM_HIGHLIGHT_RECENT);
    POINT at = { 0, 0 };
    NotedMainMenuGetAnchor(g_main_menu, &at);
    UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN,
                                  at.x, at.y, 0, window, NULL);
    DestroyMenu(menu);
    if (command) RibbonFormatCommand(command);
}

static void ShowShortcutHelp(HWND owner)
{
    MessageBoxW(owner,
                L"In the manager\n"
                L"  Ctrl+N\tNew note\n"
                L"  Ctrl+E or Ctrl+K\tSearch every note (Esc clears it)\n"
                L"  Ctrl+S\tSave now\n"
                L"  F2\tRename the selected note\n"
                L"  Del\tDelete the selected notes\n"
                L"  Enter\tOpen the selected note on the desktop\n"
                L"  F11\tShow only the note (hide the two columns); again to bring them back\n"
                L"  Ctrl+click, Shift+click\tSelect several notes for the ribbon\n\n"
                L"While typing\n"
                L"  Ctrl+B / Ctrl+I / Ctrl+U\tBold / italic / underline\n"
                L"  Ctrl+X / Ctrl+C / Ctrl+V\tCut / copy / paste\n"
                L"  Ctrl+Shift+V\tPaste as plain text\n"
                L"  Ctrl+A\tSelect all (text, pictures and shapes)\n"
                L"  Ctrl+Z / Ctrl+Y\tUndo / redo\n"
                L"  Ctrl+L\tTo-do checkbox\n"
                L"  Ctrl+F / Ctrl+H\tFind / replace in the open note\n"
                L"  Ctrl+P\tPrint the note (or make a PDF of it)\n"
                L"  Ctrl+. / Ctrl+/\tBulleted / numbered list\n"
                L"  1.  a)  i.  -  []  + space\tAt the start of a line: starts that list or a to-do\n"
                L"  Tab / Shift+Tab\tIndent / outdent a list item (moves between cells in a table)\n"
                L"  Alt+Shift+Right / Left\tIndent / outdent any paragraph\n"
                L"  Ctrl+Alt+1, 2, 3 / 0\tHeading 1, 2, 3 / normal text\n"
                L"  Ctrl+Space\tClear the formatting of the selected text\n"
                L"  F7\tCheck spelling\n"
                L"  [[\tLink to another note\n"
                L"  Win + .\tWindows emoji panel\n\n"
                L"Shapes and pictures (Draw tab)\n"
                L"  Drag handle\tResize (corners keep the proportions)\n"
                L"  Numbered step\tEach click puts the next number; deleting one renumbers the rest\n"
                L"  Del\tRemove the selected shape or picture\n"
                L"  Esc\tDeselect, then leave shape mode\n"
                L"  Ctrl+A, Ctrl+C, Ctrl+V\tSelect, copy and paste shapes with the text\n\n"
                L"Drawing board and code window\n"
                L"  Ctrl+Z / Ctrl+Y\tUndo / redo (drawing board)\n"
                L"  P H E K I T\tPencil, highlighter, eraser, fill, colour picker, text\n"
                L"  L A R O N\tLine, arrow, rectangle, oval, numbered steps\n"
                L"  S F W\tSelect, free-form select, smart select\n"
                L"  [ ]  X\tSmaller / larger; swap colour 1 and 2\n"
                L"  Ctrl+A / Ctrl+D\tSelect all / nothing (drawing is limited to a picked area)\n"
                L"  Ctrl+X, C, V\tCut, copy, paste (drawing board)\n"
                L"  Ctrl+Shift+X\tCrop to the picked area\n"
                L"  Delete\tDelete the picked area or the shape being placed\n"
                L"  Arrow keys\tNudge the picked area (Shift: 10 pixels)\n"
                L"  Shift\tKeep lines at 45 degrees and shapes even\n"
                L"  Ctrl+wheel\tZoom (drawing board); Space+drag moves the view\n"
                L"  Ctrl+Enter\tInsert (drawing board and code window)\n"
                L"  Esc\tCancel\n\n"
                L"Anywhere (Global hotkeys on)\n"
                L"  Ctrl+Alt+N\tNew note\n"
                L"  Ctrl+Alt+H\tShow or hide all notes\n\n"
                L"Ribbon\n"
                L"  Double-click a tab\tHide or show the ribbon\n"
                L"  Mouse wheel on the tabs\tSwitch tabs",
                L"Noted - Keyboard shortcuts", MB_OK | MB_ICONINFORMATION);
}

static UINT RibbonCommandState(UINT command)
{
    const UINT on = NOTED_RIBBON_ENABLED;
    int selected = g_note_list ? (int)ListView_GetSelectedCount(g_note_list) : 0;
    switch (command) {
    case NOTED_RIBBON_EXPORT:
    case NOTED_RIBBON_EMAIL:
    case NOTED_RIBBON_HISTORY:
    case NOTED_RIBBON_RENAME:
        return selected == 1 ? on : 0;
    case NOTED_RIBBON_DELETE:
    case NOTED_RIBBON_TAGS:
    case NOTED_RIBBON_ADD_UPDATE:
    case NOTED_RIBBON_COLOR:
    case NOTED_RIBBON_TRANSPARENCY:
    case NOTED_RIBBON_SHOW:
    case NOTED_RIBBON_HIDE:
    case NOTED_RIBBON_REMIND_10M:
    case NOTED_RIBBON_REMIND_1H:
    case NOTED_RIBBON_REMIND_TOMORROW:
    case NOTED_RIBBON_REMIND_CUSTOM:
    case NOTED_RIBBON_REMIND_CLEAR:
        return selected > 0 ? on : 0;
    case NOTED_RIBBON_PIN:
    case NOTED_RIBBON_ON_TOP:
    case NOTED_RIBBON_REMIND_DAILY:
    case NOTED_RIBBON_REMIND_WEEKLY:
        if (selected <= 0) return 0;
        return on | (AllSelectedHave(command) ? NOTED_RIBBON_CHECKED : 0);
    case NOTED_RIBBON_TIMESTAMP:
    case NOTED_RIBBON_TODO:
    case NOTED_RIBBON_HIGHLIGHT:
    case NOTED_RIBBON_LINK:
    case NOTED_RIBBON_NOTE_LINK:
    case NOTED_RIBBON_PICTURE:
    case NOTED_RIBBON_PICTURE_TEXT:
    case NOTED_RIBBON_EMOJI:
    case NOTED_RIBBON_FILE_PATH:
    case NOTED_RIBBON_DIVIDER:
    case NOTED_RIBBON_CODE:
    case NOTED_RIBBON_FONT:
    case NOTED_RIBBON_SIZE:
    case NOTED_RIBBON_GROW:
    case NOTED_RIBBON_SHRINK:
    case NOTED_RIBBON_TEXT_COLOR:
    case NOTED_RIBBON_CASE:
    case NOTED_RIBBON_DRAW_PEN:
    case NOTED_RIBBON_DRAW_LINE:
    case NOTED_RIBBON_DRAW_ARROW:
    case NOTED_RIBBON_DRAW_BOX:
    case NOTED_RIBBON_DRAW_CIRCLE:
    case NOTED_RIBBON_SHAPE_PICTURE:
    case NOTED_RIBBON_SHAPE_FLOAT:
    case NOTED_RIBBON_INDENT:
    case NOTED_RIBBON_STYLES:
    case NOTED_RIBBON_TABLE:
    case NOTED_RIBBON_FIND:
    case NOTED_RIBBON_PRINT:
        return RibbonTextNote() ? on : 0;
    case NOTED_RIBBON_SHAPE_STEP:
        return RibbonTextNote() ? on | (ShapesTool() == SHAPE_TOOL_STEP ? NOTED_RIBBON_CHECKED : 0) : 0;
    case NOTED_RIBBON_OUTDENT: {
        HWND editor = RibbonTextEditor();
        if (!editor) return 0;
        PARAFORMAT2 paragraph = { 0 };
        paragraph.cbSize = sizeof(paragraph);
        SendMessageW(editor, EM_GETPARAFORMAT, 0, (LPARAM)&paragraph);
        return paragraph.dxStartIndent > 0 ? on : 0;
    }
    case NOTED_RIBBON_SHAPE_WRAP:
        return RibbonTextNote() && ShapesHasSelection(RibbonTextNote()->shapes) ? on : 0;
    case NOTED_RIBBON_SHAPE_SELECT:
        return RibbonTextNote() ? on | (ShapesTool() == SHAPE_TOOL_SELECT ? NOTED_RIBBON_CHECKED : 0) : 0;
    case NOTED_RIBBON_DRAW_MARKER:
        return RibbonTextNote() ? on | (ShapesTool() == SHAPE_TOOL_MARKER ? NOTED_RIBBON_CHECKED : 0) : 0;
    case NOTED_RIBBON_SHAPE_PEN:
        return RibbonTextNote() ? on | (ShapesTool() == SHAPE_TOOL_PEN ? NOTED_RIBBON_CHECKED : 0) : 0;
    case NOTED_RIBBON_SHAPE_LINE:
        return RibbonTextNote() ? on | (ShapesTool() == SHAPE_TOOL_LINE ? NOTED_RIBBON_CHECKED : 0) : 0;
    case NOTED_RIBBON_SHAPE_ARROW:
        return RibbonTextNote() ? on | (ShapesTool() == SHAPE_TOOL_ARROW ? NOTED_RIBBON_CHECKED : 0) : 0;
    case NOTED_RIBBON_SHAPE_RECT:
        return RibbonTextNote() ? on | (ShapesTool() == SHAPE_TOOL_RECT ? NOTED_RIBBON_CHECKED : 0) : 0;
    case NOTED_RIBBON_SHAPE_TRIANGLE:
        return RibbonTextNote() ? on | (ShapesTool() == SHAPE_TOOL_TRIANGLE ? NOTED_RIBBON_CHECKED : 0) : 0;
    case NOTED_RIBBON_SHAPE_CIRCLE:
        return RibbonTextNote() ? on | (ShapesTool() == SHAPE_TOOL_ELLIPSE ? NOTED_RIBBON_CHECKED : 0) : 0;
    case NOTED_RIBBON_SHAPE_BEHIND:
    case NOTED_RIBBON_SHAPE_FRONT:
    case NOTED_RIBBON_SHAPE_FILL:
    case NOTED_RIBBON_SHAPE_DASH:
    case NOTED_RIBBON_SHAPE_ROTATE:
    case NOTED_RIBBON_SHAPE_FIT:
    case NOTED_RIBBON_SHAPE_DELETE:
        return RibbonTextNote() && ShapesHasSelection(RibbonTextNote()->shapes) ? on : 0;
    case NOTED_RIBBON_SHAPE_EDIT: {
        /* a floating picture, or one picture selected in the text */
        Note *note = RibbonTextNote();
        HWND editor = RibbonTextEditor();
        if (!note || note->sealed) return 0;
        if (ShapesHasSelection(note->shapes)) return on;
        CHARRANGE selection = { 0, 0 };
        if (editor) SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
        WCHAR one[2] = { 0 };
        TEXTRANGEW range = { selection, one };
        return editor && selection.cpMax == selection.cpMin + 1 &&
               SendMessageW(editor, EM_GETTEXTRANGE, 0, (LPARAM)&range) == 1 && one[0] == 0xFFFC ? on : 0;
    }
    case NOTED_RIBBON_DRAW_TEXT:
    case NOTED_RIBBON_SHAPE_COLOR:
    case NOTED_RIBBON_SPELLING:
    case NOTED_RIBBON_WORD_COUNT:
        return RibbonTextNote() ? on : 0;
    case NOTED_RIBBON_DRAW_MARKUP:
        return RibbonTextNote() && SketchClipboardHasImage() ? on : 0;
    case NOTED_RIBBON_BOLD:
    case NOTED_RIBBON_ITALIC:
    case NOTED_RIBBON_UNDERLINE:
    case NOTED_RIBBON_STRIKE:
    case NOTED_RIBBON_ALIGN_LEFT:
    case NOTED_RIBBON_ALIGN_CENTER:
    case NOTED_RIBBON_ALIGN_RIGHT:
    case NOTED_RIBBON_BULLETS:
    case NOTED_RIBBON_NUMBERED:
        return RibbonFormatState(command);
    case NOTED_RIBBON_LIVE_SPELL:
        return on | (g_live_spell ? NOTED_RIBBON_CHECKED : 0);
    case NOTED_RIBBON_LOCK: {
        if (selected <= 0) return 0;
        Note *chosen[MAX_NOTES];
        int count = CollectSelectedNotes(chosen, MAX_NOTES);
        BOOL all = count > 0;
        for (int i = 0; i < count; ++i) {
            if (!chosen[i]->locked) all = FALSE;
        }
        return on | (all ? NOTED_RIBBON_CHECKED : 0);
    }
    case NOTED_RIBBON_UNLOCK:
        return AnyNoteSealed() ? on : 0;
    case NOTED_RIBBON_LOCK_NOW:
        return AnyNoteOpenLocked() ? on : 0;
    case NOTED_RIBBON_VIEW_NOTEBOOK:
        return on | (g_notebook_view ? NOTED_RIBBON_CHECKED : 0);
    case NOTED_RIBBON_SHOW_SECTIONS:
        return g_notebook_view ? (on | (g_show_sections ? NOTED_RIBBON_CHECKED : 0)) : 0;
    case NOTED_RIBBON_SHOW_PAGES:
        return g_notebook_view ? (on | (g_show_pages ? NOTED_RIBBON_CHECKED : 0)) : 0;
    case NOTED_RIBBON_NOTE_ONLY:
        return g_notebook_view ? (on | (!g_show_sections && !g_show_pages ? NOTED_RIBBON_CHECKED : 0)) : 0;
    case NOTED_RIBBON_VIEW_LIST:
        return on | (g_notebook_view ? 0 : NOTED_RIBBON_CHECKED);
    case NOTED_RIBBON_DARK:
        return on | (g_dark ? NOTED_RIBBON_CHECKED : 0);
    case NOTED_RIBBON_STARTUP:
        return on | (IsStartupEnabled() ? NOTED_RIBBON_CHECKED : 0);
    case NOTED_RIBBON_HOTKEYS:
        return on | (g_hotkeys_enabled ? NOTED_RIBBON_CHECKED : 0);
    default:
        return on;
    }
}

static void RibbonStatusText(WCHAR *text, size_t capacity)
{
    if (!g_note_list) {
        text[0] = L'\0';
        return;
    }
    int shown = ListView_GetItemCount(g_note_list);
    int selected = (int)ListView_GetSelectedCount(g_note_list);
    Note *single = selected == 1 ? GetSelectedNote() : NULL;
    WCHAR when[80] = L"";
    if (single) FormatAlarmFriendly(single, when, _countof(when));
    if (when[0]) {
        swprintf_s(text, capacity, L"\x23F0 %s   \x00B7   1 of %d selected", when, shown);
    } else if (selected > 0) {
        swprintf_s(text, capacity, L"%d of %d note%s selected", selected, shown,
                   shown == 1 ? L"" : L"s");
    } else {
        swprintf_s(text, capacity, L"%d note%s", shown, shown == 1 ? L"" : L"s");
    }
}

static COLORREF RibbonCommandColor(UINT command)
{
    return RecentColor(command == NOTED_RIBBON_HIGHLIGHT ? RECENT_HIGHLIGHT : RECENT_TEXT, 0);
}

static const NotedRibbonCallbacks g_ribbon_callbacks = {
    RibbonCommandState, RibbonStatusText, RibbonCommandColor
};

/* Returns TRUE when the command was a ribbon command. */
static BOOL HandleRibbonCommand(HWND window, UINT command)
{
    if (command < NOTED_RIBBON_FIRST || command > NOTED_RIBBON_VIEW) return FALSE;
    Note *chosen[MAX_NOTES];
    Note *toggled[MAX_NOTES];
    int count = CollectSelectedNotes(chosen, MAX_NOTES);

    switch (command) {
    /* File */
    case NOTED_RIBBON_NEW:
        if (g_notebook_view) CreateNoteInManager(); else CreateNote(NULL);
        break;
    case NOTED_RIBBON_NEW_TAG: /* "Add branch" */
        NewEntryFromPrompt(window, FK_BRANCH, L"");
        break;
    case NOTED_RIBBON_NEW_GROUP: { /* "Add group": in the picked branch, if any */
        WCHAR inside[MAX_FOLDER_CHARS] = L"";
        if (g_section_kind == SECTION_FOLDER) {
            if (FolderKindOf(g_section_tag) == FK_BRANCH) wcscpy_s(inside, _countof(inside), g_section_tag);
            else FolderParentOf(g_section_tag, inside, _countof(inside));
        }
        NewEntryFromPrompt(window, FK_GROUP, inside);
        break;
    }
    case NOTED_RIBBON_SAVE:
        FlushPaneToNote();
        HandleCommand(window, IDM_SAVE);
        break;
    case NOTED_RIBBON_IMPORT: {
        HMENU menu = CreatePopupMenu();
        if (!menu) break;
        AppendMenuW(menu, MF_STRING, IDM_IMPORT_NOTE, L"A text or RTF file\x2026");
        AppendMenuW(menu, MF_STRING, IDM_IMPORT_ONENOTE, L"From OneNote (notebooks, sections and pages)\x2026");
        UINT pick = TrackRibbonMenu(window, menu);
        if (pick) HandleCommand(window, pick);
        break;
    }
    case NOTED_RIBBON_EXPORT:
    case NOTED_RIBBON_EMAIL:
        if (count == 1 && chosen[0]->sealed &&
            (!UnlockLockedNotes(window) || chosen[0]->sealed)) {
            break;
        }
        if (count == 1) {
            FlushPaneToNote();
            if (command == NOTED_RIBBON_EXPORT) ExportNote(chosen[0], window);
            else EmailNote(chosen[0]);
        }
        break;
    case NOTED_RIBBON_BACKUP:
        FlushPaneToNote();
        HandleCommand(window, IDM_BACKUP_NOW);
        break;
    case NOTED_RIBBON_RESTORE:
        HandleCommand(window, IDM_RESTORE_BACKUP);
        break;
    case NOTED_RIBBON_BACKUP_FOLDER:
        HandleCommand(window, IDM_OPEN_BACKUPS);
        break;
    case NOTED_RIBBON_STARTUP:
        HandleCommand(window, IDM_TOGGLE_STARTUP);
        break;
    case NOTED_RIBBON_SETTINGS:
        ShowSettingsDialog(window);
        break;
    case NOTED_RIBBON_HOTKEYS:
        HandleCommand(window, IDM_TOGGLE_HOTKEYS);
        break;
    case NOTED_RIBBON_EXIT:
        FlushPaneToNote();
        HandleCommand(window, IDM_EXIT);
        return TRUE;
    /* Home */
    case NOTED_RIBBON_RENAME:
        if (count == 1) RenameNote(chosen[0], window);
        break;
    case NOTED_RIBBON_HISTORY:
        if (count == 1) ShowVersionHistory(window, chosen[0]);
        break;
    case NOTED_RIBBON_DELETE:
        BulkDelete(chosen, count, window);
        break;
    case NOTED_RIBBON_PIN: {
        int n = NotesNeedingToggle(chosen, count, command, toggled);
        for (int i = 0; i < n; ++i) TogglePinnedTag(toggled[i]);
        UpdatePinButton();
        RefreshNoteList();
        break;
    }
    case NOTED_RIBBON_ADD_UPDATE:
        AddUpdateToSelected(window);
        break;
    case NOTED_RIBBON_TIMESTAMP: {
        WCHAR stamp[100];
        FormatStamp(stamp, _countof(stamp));
        wcscat_s(stamp, _countof(stamp), L" ");
        RibbonInsertText(stamp);
        break;
    }
    case NOTED_RIBBON_TODO:
        RibbonFormatLines(TRUE);
        break;
    case NOTED_RIBBON_CODE:
        OpenCodeDialog(RibbonTextNote(), RibbonTextEditor());
        break;
    case NOTED_RIBBON_HIGHLIGHT:
        ShowRibbonHighlightMenu(window);
        break;
    case NOTED_RIBBON_BULLETS:
        RibbonFormatCommand(IDM_BULLETS);
        break;
    case NOTED_RIBBON_NUMBERED: {
        Note *note = RibbonTextNote();
        HWND editor = note ? (g_notebook_view && note == g_pane_note ? g_pane_editor : note->editor) : NULL;
        PARAFORMAT2 paragraph = { 0 };
        paragraph.cbSize = sizeof(paragraph);
        if (editor) SendMessageW(editor, EM_GETPARAFORMAT, 0, (LPARAM)&paragraph);
        HMENU menu = CreatePopupMenu();
        if (!menu) break;
        AppendListKinds(menu, editor ? ListKindOf(&paragraph) : LIST_OFF);
        UINT pick = TrackRibbonMenu(window, menu);
        if (pick) RibbonFormatCommand(pick);
        break;
    }
    case NOTED_RIBBON_INDENT:
        RibbonFormatCommand(IDM_INDENT);
        break;
    case NOTED_RIBBON_OUTDENT:
        RibbonFormatCommand(IDM_OUTDENT);
        break;
    case NOTED_RIBBON_STYLES: {
        HMENU menu = CreatePopupMenu();
        if (!menu) break;
        AppendMenuW(menu, MF_STRING, IDM_STYLE_H1, L"Heading 1\tCtrl+Alt+1");
        AppendMenuW(menu, MF_STRING, IDM_STYLE_H2, L"Heading 2\tCtrl+Alt+2");
        AppendMenuW(menu, MF_STRING, IDM_STYLE_H3, L"Heading 3\tCtrl+Alt+3");
        AppendMenuW(menu, MF_STRING, IDM_STYLE_NORMAL, L"Normal text\tCtrl+Alt+0");
        AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
        AppendMenuW(menu, MF_STRING, IDM_CLEAR_FORMAT, L"Clear formatting\tCtrl+Space");
        UINT style = TrackRibbonMenu(window, menu);
        if (style) RibbonFormatCommand(style);
        break;
    }
    case NOTED_RIBBON_TABLE: {
        Note *table_note = RibbonTextNote();
        HWND table_editor = RibbonTextEditor();
        if (!table_note || !table_editor) break;
        ShowTableMenu(window, table_editor, FALSE);
        if (NoteExists(table_note)) FindEditorChanged(table_editor);
        break;
    }
    case NOTED_RIBBON_FIND:
        if (RibbonTextEditor()) OpenFindInNote(RibbonTextEditor(), FALSE);
        break;
    case NOTED_RIBBON_PRINT:
        HandleCommand(window, IDM_PRINT_NOTE);
        break;
    case NOTED_RIBBON_PASTE:
        HandleCommand(window, IDM_PASTE);
        break;
    case NOTED_RIBBON_CUT:
        HandleCommand(window, IDM_CUT);
        break;
    case NOTED_RIBBON_COPY:
        HandleCommand(window, IDM_COPY);
        break;
    case NOTED_RIBBON_SELECT_ALL:
        HandleCommand(window, IDM_SELECT_ALL);
        break;
    case NOTED_RIBBON_ASK:
        AiUiOpenAsk();
        break;
    case NOTED_RIBBON_SEARCH: {
        /* one Search: every note, or just the open note (with Replace) */
        HMENU menu = CreatePopupMenu();
        if (!menu) break;
        UINT in_note = RibbonTextEditor() ? MF_STRING : MF_STRING | MF_GRAYED;
        AppendMenuW(menu, MF_STRING, IDM_FOCUS_SEARCH, L"Search all notes\tCtrl+E");
        AppendMenuW(menu, in_note, IDM_FIND_IN_NOTE, L"Find in this note\tCtrl+F");
        AppendMenuW(menu, in_note | (RibbonTextNote() && RibbonTextNote()->sealed ? MF_GRAYED : 0),
                    IDM_REPLACE_IN_NOTE, L"Replace in this note\tCtrl+H");
        SetMenuDefaultItem(menu, IDM_FOCUS_SEARCH, FALSE);
        UINT pick = TrackRibbonMenu(window, menu);
        if (pick == IDM_FOCUS_SEARCH) HandleCommand(window, IDM_FOCUS_SEARCH);
        else if (pick && RibbonTextEditor()) OpenFindInNote(RibbonTextEditor(), pick == IDM_REPLACE_IN_NOTE);
        break;
    }
    case NOTED_RIBBON_TAGS:
        if (count == 1) EditNoteTags(chosen[0], window);
        else if (count > 1) BulkSetTags(chosen, count, window);
        UpdatePinButton();
        break;
    /* Insert */
    case NOTED_RIBBON_LINK:
        RibbonEditorCommand(IDM_INSERT_LINK);
        break;
    case NOTED_RIBBON_NOTE_LINK: {
        /* Words selected become [[words]]; otherwise [[ opens the note picker. */
        HWND link_editor = RibbonTextEditor();
        if (link_editor) {
            SetFocus(link_editor);
            WikiWrapSelection(link_editor);
        }
        break;
    }
    case NOTED_RIBBON_PICTURE:
        RibbonEditorCommand(IDM_INSERT_PICTURE);
        break;
    case NOTED_RIBBON_PICTURE_TEXT:
        CopyPictureText(window, RibbonTextNote(), RibbonTextEditor(), FALSE);
        break;
    case NOTED_RIBBON_EMOJI:
        OpenEmojiPicker(RibbonTextNote(), RibbonTextEditor());
        break;
    case NOTED_RIBBON_FILE_PATH:
        RibbonEditorCommand(IDM_INSERT_FILE);
        break;
    case NOTED_RIBBON_DIVIDER:
        RibbonEditorCommand(IDM_INSERT_SEPARATOR);
        break;
    /* Organize */
    case NOTED_RIBBON_COLOR:
        if (count > 0) ShowRibbonColourMenu(window, chosen, count);
        break;
    case NOTED_RIBBON_TRANSPARENCY:
        if (count > 0) ShowRibbonTransparencyMenu(window, chosen, count);
        break;
    case NOTED_RIBBON_SHOW:
    case NOTED_RIBBON_HIDE:
        if (count > 0) {
            FlushPaneToNote();
            BulkSetHidden(chosen, count, command == NOTED_RIBBON_HIDE);
        }
        break;
    case NOTED_RIBBON_ON_TOP: {
        int n = NotesNeedingToggle(chosen, count, command, toggled);
        RunNoteCommandOn(toggled, n, IDM_ALWAYS_ON_TOP);
        break;
    }
    /* Remind */
    case NOTED_RIBBON_REMIND_10M:
        RunNoteCommandOn(chosen, count, IDM_REMIND_10M);
        ConfirmReminder(chosen, count);
        break;
    case NOTED_RIBBON_REMIND_1H:
        RunNoteCommandOn(chosen, count, IDM_REMIND_1H);
        ConfirmReminder(chosen, count);
        break;
    case NOTED_RIBBON_REMIND_TOMORROW:
        RunNoteCommandOn(chosen, count, IDM_REMIND_TOMORROW);
        ConfirmReminder(chosen, count);
        break;
    case NOTED_RIBBON_REMIND_CUSTOM:
        if (count > 0) {
            FlushPaneToNote();
            Note *first = chosen[0];
            if (ChooseReminder(first, window, -1) && NoteExists(first) && NoteHasAlarm(first)) {
                for (int i = 1; i < count; ++i) {
                    if (NoteExists(chosen[i])) {
                        SetNoteAlarm(chosen[i], FileTimeValue(first->alarm), first->alarm_repeat);
                    }
                }
                ConfirmReminder(chosen, count);
            }
            RefreshNoteList();
        }
        break;
    case NOTED_RIBBON_REMIND_DAILY:
    case NOTED_RIBBON_REMIND_WEEKLY: {
        int n = NotesNeedingToggle(chosen, count, command, toggled);
        RunNoteCommandOn(toggled, n,
                         command == NOTED_RIBBON_REMIND_DAILY ? IDM_REMIND_DAILY
                                                              : IDM_REMIND_WEEKLY);
        ConfirmReminder(chosen, count);
        break;
    }
    case NOTED_RIBBON_REMIND_CLEAR:
        RunNoteCommandOn(chosen, count, IDM_REMIND_CLEAR);
        ConfirmReminder(chosen, count);
        break;
    /* Format */
    case NOTED_RIBBON_FONT:
        RibbonFormatCommand(IDM_FONT);
        break;
    case NOTED_RIBBON_SIZE:
        ShowRibbonSizeMenu(window);
        break;
    case NOTED_RIBBON_GROW:
    case NOTED_RIBBON_SHRINK:
        RibbonStepSize(command == NOTED_RIBBON_GROW ? 1 : -1);
        break;
    case NOTED_RIBBON_BOLD:
        RibbonFormatCommand(IDM_BOLD);
        break;
    case NOTED_RIBBON_ITALIC:
        RibbonFormatCommand(IDM_ITALIC);
        break;
    case NOTED_RIBBON_UNDERLINE:
        RibbonFormatCommand(IDM_UNDERLINE);
        break;
    case NOTED_RIBBON_STRIKE:
        RibbonFormatCommand(IDM_STRIKEOUT);
        break;
    case NOTED_RIBBON_TEXT_COLOR:
        ShowRibbonTextColorMenu(window);
        break;
    case NOTED_RIBBON_CASE:
        ShowRibbonCaseMenu(window);
        break;
    case NOTED_RIBBON_ALIGN_LEFT:
        RibbonFormatCommand(IDM_ALIGN_LEFT);
        break;
    case NOTED_RIBBON_ALIGN_CENTER:
        RibbonFormatCommand(IDM_ALIGN_CENTER);
        break;
    case NOTED_RIBBON_ALIGN_RIGHT:
        RibbonFormatCommand(IDM_ALIGN_RIGHT);
        break;
    /* Draw */
    case NOTED_RIBBON_DRAW_PEN:
    case NOTED_RIBBON_DRAW_LINE:
    case NOTED_RIBBON_DRAW_ARROW:
    case NOTED_RIBBON_DRAW_BOX:
    case NOTED_RIBBON_DRAW_CIRCLE:
    case NOTED_RIBBON_DRAW_TEXT: {
        static const int tools[] = { SKETCH_PEN, SKETCH_LINE, SKETCH_ARROW, SKETCH_BOX,
                                     SKETCH_CIRCLE, SKETCH_MARKER, SKETCH_TEXT };
        RibbonDraw(window, tools[command - NOTED_RIBBON_DRAW_PEN], FALSE);
        break;
    }
    case NOTED_RIBBON_DRAW_MARKER: ShowRibbonMarkerMenu(window); break;
    case NOTED_RIBBON_SHAPE_COLOR:
        ShowShapeColourMenu(window);
        break;
    case NOTED_RIBBON_SHAPE_PICTURE: RibbonFloatingPicture(window); break;
    case NOTED_RIBBON_SHAPE_WRAP: ShowShapeWrapMenu(window); break;
    case NOTED_RIBBON_SHAPE_SELECT: RibbonShapeTool(SHAPE_TOOL_SELECT); break;
    case NOTED_RIBBON_SHAPE_PEN: RibbonShapeTool(SHAPE_TOOL_PEN); break;
    case NOTED_RIBBON_SHAPE_LINE: RibbonShapeTool(SHAPE_TOOL_LINE); break;
    case NOTED_RIBBON_SHAPE_ARROW: RibbonShapeTool(SHAPE_TOOL_ARROW); break;
    case NOTED_RIBBON_SHAPE_RECT: RibbonShapeTool(SHAPE_TOOL_RECT); break;
    case NOTED_RIBBON_SHAPE_TRIANGLE: RibbonShapeTool(SHAPE_TOOL_TRIANGLE); break;
    case NOTED_RIBBON_SHAPE_CIRCLE: RibbonShapeTool(SHAPE_TOOL_ELLIPSE); break;
    case NOTED_RIBBON_SHAPE_STEP: RibbonShapeTool(SHAPE_TOOL_STEP); break;
    case NOTED_RIBBON_SHAPE_BEHIND: RibbonShapeAction(SHAPE_ACTION_BEHIND); break;
    case NOTED_RIBBON_SHAPE_FRONT: RibbonShapeAction(SHAPE_ACTION_FRONT); break;
    case NOTED_RIBBON_SHAPE_DELETE: RibbonShapeAction(SHAPE_ACTION_DELETE); break;
    case NOTED_RIBBON_SHAPE_FILL: RibbonShapeAction(SHAPE_ACTION_FILL); break;
    case NOTED_RIBBON_SHAPE_DASH: RibbonShapeAction(SHAPE_ACTION_DASH); break;
    case NOTED_RIBBON_SHAPE_ROTATE: RibbonShapeAction(SHAPE_ACTION_ROTATE); break;
    case NOTED_RIBBON_SHAPE_FIT: RibbonShapeAction(SHAPE_ACTION_FIT); break;
    case NOTED_RIBBON_SHAPE_FLOAT: RibbonMakeFloating(window); break;
    case NOTED_RIBBON_SHAPE_EDIT: RibbonEditPicture(window); break;
    case NOTED_RIBBON_DRAW_MARKUP:
        RibbonDraw(window, SKETCH_ARROW, TRUE);
        break;
    /* Review */
    case NOTED_RIBBON_SPELLING:
        RibbonSpelling(window);
        break;
    case NOTED_RIBBON_LANGUAGE:
        ShowRibbonLanguageMenu(window);
        break;
    case NOTED_RIBBON_LIVE_SPELL:
        ToggleLiveSpelling();
        break;
    case NOTED_RIBBON_WORD_COUNT:
        ShowWordCount(window);
        break;
    case NOTED_RIBBON_LOCK:
        ToggleLockOnSelection(window, chosen, count);
        break;
    case NOTED_RIBBON_UNLOCK:
        UnlockLockedNotes(window);
        break;
    case NOTED_RIBBON_LOCK_NOW:
        LockAllNow(FALSE);
        break;
    case NOTED_RIBBON_PASSWORD:
        ChangeLockPassword(window);
        break;
    case NOTED_RIBBON_FORGOT_PASSWORD:
        RecoverLockPassword(window);
        break;
    case NOTED_RIBBON_RECOVERY_CODE:
        MakeRecoveryCode(window);
        break;
    case NOTED_RIBBON_REMOVE_PASSWORD:
        RemoveLockPassword(window);
        break;
    /* View */
    case NOTED_RIBBON_VIEW_NOTEBOOK:
        SetManagerViewMode(TRUE);
        break;
    case NOTED_RIBBON_VIEW_LIST:
        SetManagerViewMode(FALSE);
        break;
    case NOTED_RIBBON_VIEW:
        SetManagerViewMode(!g_notebook_view);
        break;
    case NOTED_RIBBON_SHOW_SECTIONS:
        SetPanelsVisible(!g_show_sections, g_show_pages);
        break;
    case NOTED_RIBBON_SHOW_PAGES:
        SetPanelsVisible(g_show_sections, !g_show_pages);
        break;
    case NOTED_RIBBON_NOTE_ONLY: {
        BOOL only = !g_show_sections && !g_show_pages;
        SetPanelsVisible(only, only); /* all hidden -> show both; otherwise hide both */
        break;
    }
    case NOTED_RIBBON_SHOW_ALL:
        HandleCommand(window, IDM_SHOW_ALL);
        RefreshNoteList();
        break;
    case NOTED_RIBBON_HIDE_ALL:
        HandleCommand(window, IDM_HIDE_ALL);
        RefreshNoteList();
        break;
    case NOTED_RIBBON_APP_LANGUAGE:
        break; /* it lives in Settings now */
        break;
    case NOTED_RIBBON_DARK:
        HandleCommand(window, IDM_TOGGLE_DARK);
        break;
    /* Help */
    case NOTED_RIBBON_SHORTCUTS:
        ShowShortcutHelp(window);
        break;
    case NOTED_RIBBON_ABOUT:
        HandleCommand(window, IDM_ABOUT);
        break;
    case NOTED_RIBBON_REPORT:
        HandleCommand(window, IDM_REPORT_PROBLEM);
        break;
    case NOTED_RIBBON_LEARN:
        HandleCommand(window, IDM_LEARN_NOTED);
        break;
    case NOTED_RIBBON_SUGGEST:
        HandleCommand(window, IDM_SUGGEST_IDEA);
        break;
    default:
        break;
    }
    NotedMainMenuRefresh(g_main_menu);
    return TRUE;
}

/* ---- Ask your notes (ai_ui.c) --------------------------------------------- */

/* Every note the AI may read: not the Trash, and nothing locked. */
static BOOL ContentsForAi(void *id, BYTE **data, size_t *length)
{
    Note *note = (Note *)id;
    if (!NoteExists(note) || note->trashed_day || note->locked || note->sealed || !note->editor) return FALSE;
    MemoryStream rtf = { 0 };
    if (!GetEditorRtf(note->editor, &rtf)) {
        free(rtf.data);
        return FALSE;
    }
    *data = rtf.data;
    *length = rtf.length;
    return TRUE;
}

static int CollectForAi(AiNote **out)
{
    WCHAR folder[MAX_PATH];
    int count = 0, capacity = 0;
    AiNote *notes = NULL;
    FlushPaneToNote();
    BOOL pictures = FALSE;
    if (GetNotedFolder(folder, MAX_PATH)) {
#ifndef NOTED_PORTABLE
        if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, folder) == S_OK) wcscat_s(folder, MAX_PATH, L"\\Noted");
#endif
        wcscat_s(folder, MAX_PATH, L"\\ai");
        pictures = AiHasVision(folder) || OcrAvailable();
    }
    for (Note *note = g_notes; note; note = note->next) {
        if (note->trashed_day || note->locked || note->sealed || !note->editor) continue;
        if (count == capacity) {
            capacity = capacity ? capacity * 2 : 64;
            AiNote *grown = (AiNote *)realloc(notes, (size_t)capacity * sizeof(AiNote));
            if (!grown) break;
            notes = grown;
        }
        AiNote *item = &notes[count];
        memset(item, 0, sizeof(*item));
        LONG length = 0;
        WCHAR title[MAX_NOTE_TITLE_CHARS + 8];
        NoteShownTitle(note, title, _countof(title));
        item->id = note;
        item->stamp = ((unsigned long long)note->modified.dwHighDateTime << 32) | note->modified.dwLowDateTime;
        item->title = _wcsdup(title);
        item->text = GetEditorText(note, &length);
        if (item->text && length > 0) TableTextCellLines(note->editor, length, item->text);
        if (!item->title || !item->text) {
            free(item->title);
            free(item->text);
            continue;
        }
        item->pictures = pictures && !AiUiPicturesKnown(item->id, item->stamp);
        ++count;
    }
    *out = notes;
    return count;
}

/* Selects `line` where it stands in the editor, so that the answer can be checked at a glance. */
static void SelectAiLine(HWND editor, const WCHAR *line)
{
    GETTEXTLENGTHEX request = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    LRESULT length = SendMessageW(editor, EM_GETTEXTLENGTHEX, (WPARAM)&request, 0);
    if (length <= 0 || length > MAX_TEXT_CHARS) return;
    WCHAR *text = (WCHAR *)calloc((size_t)length + 1, sizeof(WCHAR));
    if (!text) return;
    LONG got = (LONG)TableTextCellLines(editor, (LONG)length, text);
    const WCHAR *at = got > 0 && got <= length ? wcsstr(text, line) : NULL;
    if (at) {
        CHARRANGE range = { (LONG)(at - text), (LONG)(at - text + wcslen(line)) };
        SetFocus(editor);
        /* the end first and then the start, so that the start of the line is in view */
        CHARRANGE end = { range.cpMax, range.cpMax };
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&end);
        SendMessageW(editor, EM_SCROLLCARET, 0, 0);
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&range);
        SendMessageW(editor, EM_SCROLLCARET, 0, 0);
    }
    free(text);
}

static void OpenNoteForAi(void *id, const wchar_t *line)
{
    Note *note = (Note *)id;
    if (!NoteExists(note) || note->trashed_day) return;
    NavigateToNote(note);
    HWND editor = g_notebook_view ? g_pane_editor : note->editor;
    if (line && line[0] && editor) SelectAiLine(editor, line);
}

static void OpenAiSettings(void)
{
    g_settings_page = 5;
    ShowSettingsDialog(g_manager);
}

static void RelayoutManager(void)
{
    RECT client;
    if (!g_manager) return;
    GetClientRect(g_manager, &client);
    LayoutManager(g_manager, client.right, client.bottom);
}

static BOOL AiDark(void)
{
    return g_dark;
}

static void StartAi(HWND manager)
{
    static WCHAR folder[MAX_PATH], settings[MAX_PATH];
    if (!GetNotedFolder(folder, MAX_PATH) || !GetSettingsPath(settings, MAX_PATH)) return;
#ifndef NOTED_PORTABLE
    /* Gigabytes of model do not belong in the roaming profile. */
    if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, folder) == S_OK) wcscat_s(folder, MAX_PATH, L"\\Noted");
#endif
    wcscat_s(folder, MAX_PATH, L"\\ai");
    AiHost host = { manager, g_instance, g_font_ui, g_font_title, folder, settings, CollectForAi, ContentsForAi, OpenNoteForAi,
                    OpenAiSettings, RelayoutManager, DarkDialogErase, DarkDialogColor, DarkDialogControls, AiDark };
    AiUiStart(&host);
}

/* The drawing board and the code window hold work that is not in any note yet. */
static BOOL CALLBACK FindUnfinishedWindow(HWND window, LPARAM found)
{
    WCHAR name[64] = L"";
    GetClassNameW(window, name, (int)_countof(name));
    if (wcscmp(name, L"NotedSketchWindow") != 0 && wcscmp(name, L"NotedCodeDialog") != 0) return TRUE;
    *(HWND *)found = window;
    return FALSE;
}

static LRESULT CALLBACK ManagerWindowProc(HWND window, UINT message,
                                          WPARAM wparam, LPARAM lparam)
{
    if (g_taskbar_created_message &&
        message == g_taskbar_created_message) {
        if (!AddTrayIcon(window)) {
            MessageBoxW(window, L"Noted could not restore its tray icon.",
                        APP_TITLE, MB_OK | MB_ICONERROR);
        }
        return 0;
    }

    switch (message) {
    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)lparam)->ptMinTrackSize.x = 880;
        ((MINMAXINFO *)lparam)->ptMinTrackSize.y = 440;
        return 0;
    case WM_CREATE: {
        g_manager = window;
        if (g_instance_key[0]) SetPropW(window, g_instance_key, (HANDLE)1); /* how a second start finds it */
        if (NotedMainMenuRegister(g_instance)) {
            g_main_menu = NotedMainMenuCreate(window, g_instance, &g_ribbon_callbacks);
        }
        LoadSettings();
        {
            WCHAR settings[MAX_PATH];
            SettingsPath(settings);
            SketchSetSettingsPath(settings); /* the drawing board keeps its colours there too */
        }
        ApplyNotesTaskbarSetting(); /* notes opened before the settings were read */
        g_font_ui = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        g_font_title = CreateFontW(-20, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                   DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                   CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                   DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        g_search_edit = CreateWindowExW(
            WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
            160, 12, 360, 26, window,
            (HMENU)(INT_PTR)ID_MANAGER_SEARCH, g_instance, NULL);
        g_note_list = CreateWindowExW(
            0, WC_LISTVIEWW, L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT |
                LVS_SHOWSELALWAYS,
            16, 48, 840, 480, window,
            (HMENU)(INT_PTR)ID_MANAGER_LIST, g_instance, NULL);
        HWND status = CreateWindowExW(
            0, L"STATIC", L"",
            WS_CHILD | WS_VISIBLE, 16, 536, 840, 20, window,
            (HMENU)(INT_PTR)ID_MANAGER_STATUS, g_instance, NULL);
        if (!g_search_edit || !g_note_list || !status) {
            return -1;
        }
        if (!CreateNotebookControls(window)) return -1;
        CreateBacklinkControls(window);
        UpdateUiStart(window, g_instance, g_font_ui);
        StartAi(window);
        SendMessageW(g_search_edit, EM_LIMITTEXT, 255, 0);
        SetWindowSubclass(g_search_edit, SearchBoxProc, 4, 0);
        SendMessageW(g_search_edit, 0x1501 /* EM_SETCUEBANNER */, FALSE,
                     (LPARAM)Tr(L"Search notes   (Ctrl+K)"));
        ListView_SetExtendedListViewStyle(
            g_note_list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
        SetWindowSubclass(g_note_list, PageListProc, 4, 0);
        /* A tall, blank image list makes the rows roomier. */
        ListView_SetImageList(g_note_list,
                              ImageList_Create(1, 30, ILC_COLOR32, 1, 1),
                              LVSIL_SMALL);
        for (HWND child = GetWindow(window, GW_CHILD); child;
             child = GetWindow(child, GW_HWNDNEXT)) {
            if (child != g_pane_title && child != g_pane_editor) {
                SendMessageW(child, WM_SETFONT, (WPARAM)g_font_ui, TRUE);
            }
        }
        SendMessageW(g_pane_title, WM_SETFONT, (WPARAM)g_font_title, TRUE);
        LVCOLUMNW column = { 0 };
        column.mask = LVCF_TEXT | LVCF_WIDTH;
        column.pszText = (LPWSTR)Tr(L"Title");
        column.cx = 420;
        ListView_InsertColumn(g_note_list, 0, &column);
        column.pszText = (LPWSTR)Tr(L"Created");
        column.cx = 150;
        ListView_InsertColumn(g_note_list, 1, &column);
        column.pszText = (LPWSTR)Tr(L"Modified");
        column.cx = 150;
        ListView_InsertColumn(g_note_list, 2, &column);
        column.pszText = (LPWSTR)Tr(L"Tags");
        column.cx = 130;
        ListView_InsertColumn(g_note_list, 3, &column);
        column.pszText = (LPWSTR)Tr(L"Reminder");
        column.cx = 140;
        ListView_InsertColumn(g_note_list, 4, &column);
        RECT client;
        GetClientRect(window, &client);
        SendMessageW(window, WM_SIZE, SIZE_RESTORED,
                     MAKELPARAM(client.right, client.bottom));
        ApplyManagerTheme();
        {
            /* before anything can write the notes file */
            WCHAR settings[MAX_PATH];
            if (GetDataPath() && GetSettingsPath(settings, _countof(settings))) {
                g_unfinished_change = NotesFinishInterruptedLockChange(settings, g_data_path);
            }
        }
        if (!LoadNotes(window) || !LoadShapesFile()) {
            g_load_failed = TRUE; /* stop here: running on would save over what did not load */
            return -1;
        }
        KeepLatestLockSettings();
        WTSRegisterSessionNotification(window, NOTIFY_FOR_THIS_SESSION);
        CleanOrphanPictures();
        PurgeOldTrash();
        CleanLeftOpen();
        PostMessageW(window, WM_NOTED_PROTECT, 0, 0);
        GetSystemTimeAsFileTime(&g_history_session_start);
        SetTimer(window, ID_HISTORY_TIMER, 4000, NULL);
        WikiRestyleAllSoon();
        ApplyThemeEverywhere();
        ApplyHotkeys();
        SetTimer(window, ID_ALARM_TIMER, 5000, NULL);
        RefreshNoteList();
        if (g_notebook_view && ListView_GetItemCount(g_note_list) > 0 &&
            !GetSelectedNote()) {
            ListView_SetItemState(g_note_list, 0, LVIS_SELECTED | LVIS_FOCUSED,
                                  LVIS_SELECTED | LVIS_FOCUSED);
        }
        return 0;
    }
    case WM_SIZE: {
        if (wparam != SIZE_MINIMIZED) {
            LayoutManager(window, LOWORD(lparam), HIWORD(lparam));
        } else {
            /* Minimizing the manager must not take the notes on the desktop with it, and
             * Windows must not hand the screen to whatever lies behind (which would cover
             * them): the note the user was working with is made the active window now, while
             * this program still has the right to do it. */
            KeepNotesUp(TRUE);
            SetTimer(window, ID_KEEP_NOTES_TIMER, 150, NULL);
        }
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wparam) == ID_PANE_BRANCH) {
            if (HIWORD(wparam) == CBN_SELCHANGE) OnBranchPicked(window);
            return 0;
        }
        if (LOWORD(wparam) == ID_ADD_PAGE) {
            CreateNoteInManager();
            return 0;
        }
        if (LOWORD(wparam) == ID_UPDATE_LINE) {
            if (HIWORD(wparam) == STN_CLICKED) UpdateUiClicked();
            return 0;
        }
        /* The icon of a colour button: apply the last colour, no menu. */
        if (HIWORD(wparam) == NOTED_RIBBON_APPLY && (LOWORD(wparam) == NOTED_RIBBON_TEXT_COLOR ||
                                                     LOWORD(wparam) == NOTED_RIBBON_HIGHLIGHT)) {
            RibbonFormatCommand(LOWORD(wparam) == NOTED_RIBBON_HIGHLIGHT ? IDM_HIGHLIGHT_RECENT : IDM_TEXT_RECENT);
            return 0;
        }
        if (HandleRibbonCommand(window, LOWORD(wparam))) return 0;
        if (LOWORD(wparam) == ID_MANAGER_SEARCH &&
            HIWORD(wparam) == EN_CHANGE) {
            g_last_manager_click_note = NULL;
            /* Wait for a pause in typing: each search reads every note. */
            SetTimer(window, ID_SEARCH_TIMER, 220, NULL);
            return 0;
        }
        if (LOWORD(wparam) == ID_PANE_EDITOR && HIWORD(wparam) == EN_CHANGE) {
            if (!g_pane_syncing && g_pane_note) {
                if (ShapesTextChanged(g_pane_editor, g_pane_note->shapes)) ShapesChanged(g_pane_note, g_pane_editor);
                if (GetFocus() == g_pane_editor) g_note_ahead = FALSE; /* typing in the pane: it is the newest */
                g_pane_dirty = TRUE;
                SetTimer(window, ID_PANE_SYNC_TIMER, 300, NULL);
                WikiPickerUpdate(g_pane_editor, g_pane_note);
                g_wiki_pane_dirty = TRUE;
                WikiScheduleStyle();
            }
            return 0;
        }
        if (LOWORD(wparam) == ID_PANE_TITLE && HIWORD(wparam) == EN_SETFOCUS) {
            wcscpy_s(g_title_before_edit, _countof(g_title_before_edit),
                     g_pane_note ? g_pane_note->title : L"");
            return 0;
        }
        if (LOWORD(wparam) == ID_PANE_TITLE && HIWORD(wparam) == EN_KILLFOCUS) {
            /* Leaving the title box: links to the old title follow the rename. */
            if (g_pane_note && NoteExists(g_pane_note) && g_title_before_edit[0]) {
                WCHAR old_title[MAX_NOTE_TITLE_CHARS];
                wcscpy_s(old_title, _countof(old_title), g_title_before_edit);
                g_title_before_edit[0] = L'\0';
                WikiTitleChanged(old_title, g_pane_note);
            }
            return 0;
        }
        if (LOWORD(wparam) == ID_BACKLINKS && HIWORD(wparam) == LBN_SELCHANGE) {
            int index = (int)SendMessageW(g_backlinks, LB_GETCURSEL, 0, 0);
            if (index >= 0) {
                Note *source = (Note *)SendMessageW(g_backlinks, LB_GETITEMDATA,
                                                    (WPARAM)index, 0);
                if (source && source != (Note *)LB_ERR && NoteExists(source)) {
                    WikiPushHistory();
                    NavigateToNote(source);
                }
            }
            return 0;
        }
        if (LOWORD(wparam) == ID_PANE_TITLE && HIWORD(wparam) == EN_CHANGE) {
            if (!g_pane_syncing && g_pane_note) {
                WCHAR title[MAX_NOTE_TITLE_CHARS];
                GetWindowTextW(g_pane_title, title, (int)_countof(title));
                wcscpy_s(g_pane_note->title, _countof(g_pane_note->title),
                         title[0] ? title : L"Untitled note");
                SetNoteWindowTitle(g_pane_note);
                MarkNoteModified(g_pane_note);
                ScheduleSave();
            }
            return 0;
        }
        switch (LOWORD(wparam)) {
        case ID_PANE_POPOUT:
            PopOutPaneNote();
            return 0;
        case ID_PANE_PIN:
            if (g_pane_note) {
                TogglePinnedTag(g_pane_note);
                UpdatePinButton();
                RefreshNoteList();
            }
            return 0;
        case ID_PANE_CODE:
            if (g_pane_note) OpenCodeDialog(g_pane_note, g_pane_editor);
            return 0;
        case ID_PANE_COPY:
            CopyFromPane();
            return 0;
        case ID_TRASH_BUTTON:
            ShowTrashSection();
            return 0;
        case ID_PANE_TAGS:
            if (g_pane_note) {
                EditNoteTags(g_pane_note, window);
                UpdatePinButton();
            }
            return 0;
        default:
            break;
        }
        HandleCommand(window, LOWORD(wparam));
        return 0;
    case WM_NOTIFY:
        if (lparam && g_section_list && ((NMHDR *)lparam)->hwndFrom == g_section_list) {
            NMHDR *header = (NMHDR *)lparam;
            if (header->code == TVN_SELCHANGEDW) {
                if (!g_tree_building) {
                    ChooseSectionFromList();
                    RefreshNoteList();
                    if (g_section_note) {
                        SelectNoteInList(g_section_note);
                        LoadNoteIntoPane(g_section_note, FALSE);
                    } else if (ListView_GetSelectedCount(g_note_list) == 0 &&
                               ListView_GetItemCount(g_note_list) > 0) {
                        /* Show the branch's first note rather than one from
                         * somewhere else. */
                        ListView_SetItemState(g_note_list, 0,
                                              LVIS_SELECTED | LVIS_FOCUSED,
                                              LVIS_SELECTED | LVIS_FOCUSED);
                    }
                }
                return 0;
            }
            if (header->code == TVN_BEGINDRAGW) {
                RunTreeDrag(window, ((NMTREEVIEWW *)lparam)->itemNew.hItem);
                return 0;
            }
            if (header->code == TVN_ITEMEXPANDEDW) {
                NMTREEVIEWW *change = (NMTREEVIEWW *)lparam;
                const TreeNode *node = TreeNodeFromItem(change->itemNew.hItem);
                if (node && !g_tree_building) {
                    RememberBranchOpen(node->key, change->action == TVE_EXPAND);
                }
                return 0;
            }
            if (header->code == NM_CUSTOMDRAW) {
                return DrawBranchCounts((NMTVCUSTOMDRAW *)lparam);
            }
            if (header->code == NM_RCLICK) {
                ShowTreeContextMenu(window);
                return TRUE;
            }
            break;
        }
        if (lparam && g_pane_editor &&
            ((NMHDR *)lparam)->hwndFrom == g_pane_editor &&
            ((NMHDR *)lparam)->code == EN_DROPFILES) {
            ENDROPFILES *drop = (ENDROPFILES *)lparam;
            if (g_pane_note && NoteExists(g_pane_note) && !g_pane_note->sealed &&
                !g_pane_note->trashed_day && IsWindowEnabled(g_pane_editor) &&
                InsertDroppedPictures(g_pane_editor, window, (HDROP)drop->hDrop, drop->cp)) {
                MarkPaneEdited();
            }
            return TRUE;
        }
        if (lparam && g_pane_editor &&
            ((NMHDR *)lparam)->hwndFrom == g_pane_editor &&
            ((NMHDR *)lparam)->code == EN_SELCHANGE) {
            /* Bold, alignment... on the Format tab follow the cursor. */
            NotedMainMenuRefresh(g_main_menu);
            return 0;
        }
        if (lparam && g_pane_editor &&
            ((NMHDR *)lparam)->hwndFrom == g_pane_editor &&
            ((NMHDR *)lparam)->code == EN_LINK) {
            ENLINK *link = (ENLINK *)lparam;
            if (link->msg == WM_SETCURSOR || link->msg == WM_MOUSEMOVE) {
                SetCursor(LoadCursorW(NULL, IDC_HAND)); /* the pointing hand over any link */
                return 1;
            }
            if (link->msg == WM_LBUTTONUP && g_pane_note &&
                !FindNoteLinkAtPosition(g_pane_note, link->chrg.cpMin)) {
                FlushPaneToNote();
                OpenLinkAtRange(g_pane_note, link->chrg);
            }
            return 0;
        }
        if (lparam && ((NMHDR *)lparam)->hwndFrom == g_note_list) {
            NMHDR *header = (NMHDR *)lparam;
            if (header->code == LVN_BEGINDRAG) {
                /* Onto a branch, a tag, or another page. */
                RunNoteDrag(window, ((NMLISTVIEW *)lparam)->iItem);
                return 0;
            }
            if (header->code == LVN_ITEMCHANGED) {
                NMLISTVIEW *change = (NMLISTVIEW *)lparam;
                if ((change->uChanged & LVIF_STATE) &&
                    ((change->uNewState ^ change->uOldState) & LVIS_SELECTED)) {
                    UpdatePaneFromSelection();
                    NotedMainMenuRefresh(g_main_menu);
                }
                return 0;
            }
            if (header->code == NM_RCLICK) {
                g_last_manager_click_note = NULL;
                NMITEMACTIVATE *activation = (NMITEMACTIVATE *)lparam;
                BOOL keep_selection =
                    activation->iItem >= 0 &&
                    (ListView_GetItemState(g_note_list, activation->iItem,
                                           LVIS_SELECTED) & LVIS_SELECTED);
                if (!keep_selection) {
                    ListView_SetItemState(
                        g_note_list, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
                    if (activation->iItem >= 0) {
                        ListView_SetItemState(
                            g_note_list, activation->iItem,
                            LVIS_SELECTED | LVIS_FOCUSED,
                            LVIS_SELECTED | LVIS_FOCUSED);
                    }
                }
                POINT point = activation->ptAction;
                ClientToScreen(g_note_list, &point);
                ShowNoteListContextMenu(
                    activation->iItem >= 0 ? GetSelectedNote() : NULL,
                    point);
                return 0;
            }
            if (header->code == NM_CLICK) {
                NMITEMACTIVATE *activation = (NMITEMACTIVATE *)lparam;
                Note *clicked_note = NULL;
                if (activation->iItem >= 0) {
                    LVITEMW item = { 0 };
                    item.mask = LVIF_PARAM;
                    item.iItem = activation->iItem;
                    if (ListView_GetItem(g_note_list, &item)) {
                        clicked_note = (Note *)item.lParam;
                    }
                }

                DWORD now = GetTickCount();
                DWORD elapsed = now - g_last_manager_click_tick;
                DWORD double_click_time = GetDoubleClickTime();
                BOOL multi_select_click = (GetKeyState(VK_CONTROL) & 0x8000) ||
                                          (GetKeyState(VK_SHIFT) & 0x8000);
                if (multi_select_click) {
                    g_last_manager_click_note = NULL;
                } else if (clicked_note &&
                    clicked_note == g_last_manager_click_note &&
                    elapsed > double_click_time &&
                    elapsed <= double_click_time +
                                   RENAME_EXTRA_CLICK_MS) {
                    g_last_manager_click_note = NULL;
                    RenameNote(clicked_note, window);
                } else {
                    g_last_manager_click_note = clicked_note;
                    g_last_manager_click_tick = now;
                }
                return 0;
            }
            if (header->code == NM_DBLCLK) {
                g_last_manager_click_note = NULL;
                OpenSelectedNote();
                return 0;
            }
            if (header->code == LVN_COLUMNCLICK) {
                g_last_manager_click_note = NULL;
                SortNoteListByColumn(
                    ((NMLISTVIEW *)lparam)->iSubItem);
                return 0;
            }
            if (header->code == LVN_KEYDOWN) {
                NMLVKEYDOWN *key = (NMLVKEYDOWN *)lparam;
                if (key->wVKey == VK_RETURN) {
                    OpenSelectedNote();
                    return 0;
                }
                if (key->wVKey == VK_F2) {
                    RenameNote(GetSelectedNote(), window);
                    return 0;
                }
                if (key->wVKey == VK_DELETE) {
                    Note *chosen[MAX_NOTES];
                    int chosen_count = CollectSelectedNotes(chosen, MAX_NOTES);
                    BulkDelete(chosen, chosen_count, window);
                    return 0;
                }
            }
        }
        break;
    case WM_MOUSEWHEEL:
        /* the wheel over the ribbon scrolls a tab that is wider than the window */
        if (g_main_menu) {
            RECT ribbon_box;
            POINT at = { (short)LOWORD(lparam), (short)HIWORD(lparam) };
            if (GetWindowRect(g_main_menu, &ribbon_box) && PtInRect(&ribbon_box, at)) {
                return SendMessageW(g_main_menu, message, wparam, lparam);
            }
        }
        break;
    case WM_TIMER:
        if (wparam == ID_SAVE_TIMER) {
            KillTimer(window, ID_SAVE_TIMER);
            if (g_dirty) SaveAllNotes(window, TRUE);
            RefreshNoteList();
        } else if (wparam == ID_KEEP_NOTES_TIMER) {
            static int keep_pass;
            KillTimer(window, ID_KEEP_NOTES_TIMER);
            if (keep_pass == 0) {
                keep_pass = 1;
                SetTimer(window, ID_KEEP_NOTES_TIMER, 450, NULL); /* once more, after Windows has settled */
            } else {
                keep_pass = 0;
            }
            KeepNotesUp(IsIconic(window));
        } else if (wparam == ID_ALARM_TIMER) {
            CheckAlarms();
        } else if (wparam == ID_UPDATE_TIMER) {
            UpdateUiTimer();
        } else if (wparam == ID_STATUS_TIMER) {
            KillTimer(window, ID_STATUS_TIMER);
            RefreshNoteList();
        } else if (wparam == ID_SEARCH_TIMER) {
            KillTimer(window, ID_SEARCH_TIMER);
            RefreshNoteList();
            PaneShowSearchHit();
        } else if (wparam == ID_HISTORY_TIMER) {
            HistoryEnsureBaselines();
        } else if (wparam == ID_WIKI_STYLE_TIMER) {
            WikiProcessTimer();
        } else if (wparam == ID_PANE_SYNC_TIMER) {
            FlushPaneToNote();
            if (g_live_spell && g_pane_editor) {
                InvalidateRect(g_pane_editor, NULL, FALSE); /* refresh squiggles */
            }
        } else if (wparam == ID_NOTE_TO_PANE_TIMER) {
            KillTimer(window, ID_NOTE_TO_PANE_TIMER);
            if (g_pane_note && NoteExists(g_pane_note) &&
                GetFocus() != g_pane_editor) {
                LoadNoteIntoPane(g_pane_note, TRUE);
            }
        }
        return 0;
    case WM_NOTED_UPDATE:
        UpdateUiMessage(lparam);
        return 0;
    case WM_HOTKEY:
        if (wparam == ID_HOTKEY_NEW) {
            CreateNote(NULL);
        } else if (wparam == ID_HOTKEY_TOGGLE) {
            BOOL any_visible = FALSE;
            for (Note *item = g_notes; item; item = item->next) {
                if (!item->hidden) any_visible = TRUE;
            }
            HandleCommand(window, any_visible ? IDM_HIDE_ALL : IDM_SHOW_ALL);
        }
        return 0;
    case WM_INITMENUPOPUP:
        UpdateMenuChecks(NULL, (HMENU)wparam);
        break;
    case WM_SETTINGCHANGE:
        if (lparam && wcscmp((const WCHAR *)lparam, L"ImmersiveColorSet") == 0) {
            UpdateDarkMode();
            ApplyThemeEverywhere();
        }
        break;
    case WM_ERASEBKGND:
        if (g_dark_brush) {
            RECT area;
            GetClientRect(window, &area);
            FillRect((HDC)wparam, &area, g_dark_brush);
            return 1;
        }
        break;
    case WM_MEASUREITEM:
        if (lparam) {
            MEASUREITEMSTRUCT *measure = (MEASUREITEMSTRUCT *)lparam;
            if (measure->CtlType == ODT_MENU) {
                /* Colour swatches in the right-click menus. */
                measure->itemWidth = COLOR_SWATCH_MENU_WIDTH;
                measure->itemHeight = (COLORREF)measure->itemData == CLR_NONE ? 8u : COLOR_SWATCH_MENU_HEIGHT;
                return TRUE;
            }
        }
        break;
    case WM_DRAWITEM:
        if (lparam) {
            const DRAWITEMSTRUCT *draw = (const DRAWITEMSTRUCT *)lparam;
            if (draw->CtlType == ODT_MENU) {
                DrawColorSwatch(draw);
                return TRUE;
            }
            if (draw->CtlType == ODT_BUTTON && draw->hwndItem == g_trash_button) {
                DrawTrashButton(draw);
                return TRUE;
            }
        }
        break;
    case WM_CTLCOLOREDIT:
        if (g_panel_brush) {
            Palette palette = CurrentPalette();
            SetTextColor((HDC)wparam, palette.text);
            SetBkColor((HDC)wparam, palette.panel);
            return (LRESULT)g_panel_brush;
        }
        break;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORLISTBOX:
        if (g_dark_brush) {
            Palette palette = CurrentPalette();
            if ((HWND)lparam == g_pane_reminder || (HWND)lparam == g_backlinks ||
                (HWND)lparam == g_backlink_label || (HWND)lparam == UpdateUiLine()) {
                SetTextColor((HDC)wparam, palette.accent);
                SetBkColor((HDC)wparam, palette.window);
                return (LRESULT)g_dark_brush;
            }
            SetTextColor((HDC)wparam, palette.muted);
            SetBkColor((HDC)wparam, palette.window);
            return (LRESULT)g_dark_brush;
        }
        break;
    case WM_CONTEXTMENU:
        if (g_trash_button && (HWND)wparam == g_trash_button) {
            ShowTrashButtonMenu(window);
            return 0;
        }
        break;
    case WM_TRAYICON:
        if (wparam == ID_TRAY_ICON) {
            switch ((UINT)lparam) {
            case WM_LBUTTONUP:
            case WM_LBUTTONDBLCLK:
                ShowManagerFromTray();
                return 0;
            case WM_RBUTTONUP:
            case WM_CONTEXTMENU:
                ShowTrayContextMenu(window);
                return 0;
            }
        }
        return 0;
    case WM_WTSSESSION_CHANGE:
        /* Windows was locked (Win+L): open locked notes are shut and written at once */
        /* what was copied from a locked note leaves the clipboard; if Windows does not let it while locked,
         * on the way back */
        static BOOL clipboard_left;
        if (wparam == WTS_SESSION_UNLOCK && clipboard_left) clipboard_left = !NoteLockEmptyLockedCopy(window);
        if (wparam == WTS_SESSION_LOCK) {
            clipboard_left = !NoteLockEmptyLockedCopy(window);
            LinksFree(g_copied_links, g_copied_count);
            g_copied_count = 0;
            NoteLockCancelPrompts(); /* what they were asked for is called off */
            FlushPaneToNote();
            if (AnyNoteOpenLocked()) {
                BOOL all = LockAllNow(TRUE);
                KillTimer(window, ID_SAVE_TIMER);
                SaveAllNotes(window, FALSE);
                if (!all) {
                    MessageBoxW(window, L"Some locked notes could not be locked and are still open.", APP_TITLE,
                                MB_OK | MB_ICONWARNING);
                }
            } else {
                NoteLockForget();
            }
        }
        return 0;
    case WM_NOTED_PROTECT:
        if (g_unfinished_change) {
            MessageBoxW(window,
                        g_unfinished_change == 1
                            ? L"A password change did not finish, so your previous password still works."
                            : L"Your password was changed, but Noted closed before it finished. Make a new recovery "
                              L"code on the Review tab. Older backups still open with the previous password.",
                        APP_TITLE, MB_OK | MB_ICONINFORMATION);
            g_unfinished_change = 0;
        }
        ProtectOlderLocks(window);
        return 0;
    case WM_NOTED_BACKUP_DONE:
        ShowStatusMessage(wparam ? L"Some attached files could not be copied into the backup."
                                 : L"The attached files are in the backup.");
        if (wparam) {
            MessageBoxW(window, L"Some attached files could not be copied into the backup.", APP_TITLE,
                        MB_OK | MB_ICONWARNING);
        }
        return 0;
    case WM_CLOSE:
        /* Closing the manager keeps Noted running in the tray; notes stay
         * exactly where they are. Exit is File > Exit or the tray menu. */
        if (g_tray_icon_installed) {
            ShowWindow(window, SW_HIDE);
            /* Walking away from the manager locks the locked notes again. */
            FlushPaneToNote();
            LockAllNow(TRUE); /* with nothing open this only forgets the key */
            return 0;
        }
        /* No tray icon to come back from: fall through to a real exit. */
    case WM_NOTED_EXIT: {
        HWND unfinished = NULL;
        EnumThreadWindows(GetCurrentThreadId(), FindUnfinishedWindow, (LPARAM)&unfinished);
        if (unfinished) { /* it would go without a question: show it instead of closing */
            static BOOL telling;
            SetForegroundWindow(unfinished);
            if (!telling) {
                telling = TRUE;
                MessageBoxW(unfinished, L"Finish or close this window first, then choose Exit again.",
                            APP_TITLE, MB_OK | MB_ICONINFORMATION);
                telling = FALSE;
            }
            return 0;
        }
        FlushPaneToNote(); /* what is still being typed in the notebook pane */
        if (AnyNoteOpenLocked()) LockAllNow(TRUE); /* no opened pictures left lying about */
        if (g_dirty && !SaveAllNotes(window, TRUE)) return 0;
        WaitForAttachmentCopy();
        RemoveTrayIcon(window);
        g_shutting_down = TRUE;
        while (g_notes) {
            DestroyWindow(g_notes->window);
        }
        DestroyWindow(window);
        return 0;
    }
    case WM_QUERYENDSESSION:
        return TRUE;
    case WM_ENDSESSION:
        /* Windows is shutting down or signing out: keep notes and positions. */
        if (wparam) {
            FlushPaneToNote();
            if (AnyNoteOpenLocked()) LockAllNow(TRUE);
            if (g_dirty) SaveAllNotes(window, FALSE);
            WaitForAttachmentCopy();
        }
        return 0;
    case WM_DESTROY:
        WTSUnRegisterSessionNotification(window);
        AiUiStop();
        UpdateUiStop();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

static BOOL CreateIconFromImage(GpImage *image, int width, int height,
                                HICON *icon)
{
    GpBitmap *bitmap = NULL;
    GpGraphics *graphics = NULL;
    GpStatus status = GdipCreateBitmapFromScan0(
        width, height, 0, PixelFormat32bppARGB, NULL, &bitmap);
    if (status != Ok || !bitmap) return FALSE;
    status = GdipGetImageGraphicsContext((GpImage *)bitmap, &graphics);
    if (status == Ok && graphics) {
        status = GdipGraphicsClear(graphics, 0x00000000);
    }
    if (status == Ok) {
        status = GdipSetInterpolationMode(
            graphics, InterpolationModeHighQualityBicubic);
    }
    if (status == Ok) {
        status = GdipDrawImageRectI(graphics, image, 0, 0, width, height);
    }
    if (graphics) GdipDeleteGraphics(graphics);
    if (status == Ok) status = GdipCreateHICONFromBitmap(bitmap, icon);
    GdipDisposeImage((GpImage *)bitmap);
    return status == Ok && *icon != NULL;
}

/* The picture is inside the program (Noted_.png beside it is only a fallback). */
static GpImage *LoadEmbeddedImage(int id)
{
    HRSRC found = FindResourceW(NULL, MAKEINTRESOURCEW(id), RT_RCDATA);
    HGLOBAL loaded = found ? LoadResource(NULL, found) : NULL;
    const void *data = loaded ? LockResource(loaded) : NULL;
    DWORD size = found ? SizeofResource(NULL, found) : 0;
    if (!data || size == 0) return NULL;
    HGLOBAL copy = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!copy) return NULL;
    void *target = GlobalLock(copy);
    if (!target) {
        GlobalFree(copy);
        return NULL;
    }
    memcpy(target, data, size);
    GlobalUnlock(copy);
    IStream *stream = NULL;
    if (CreateStreamOnHGlobal(copy, TRUE, &stream) != S_OK || !stream) {
        GlobalFree(copy);
        return NULL;
    }
    GpImage *image = NULL;
    /* GDI+ reads the stream lazily, so it stays open for the life of the program. */
    if (GdipLoadImageFromStream(stream, &image) != Ok || !image) return NULL;
    return image;
}

static BOOL LoadAppIcons(void)
{
    GpImage *image = LoadEmbeddedImage(IDR_APP_PNG);
    if (!image) {
    WCHAR executable[MAX_PATH];
    DWORD length = GetModuleFileNameW(NULL, executable,
                                     (DWORD)_countof(executable));
    if (length == 0 || length >= _countof(executable)) {
        MessageBoxW(NULL, L"Noted could not locate its application folder.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return FALSE;
    }
    WCHAR *separator = wcsrchr(executable, L'\\');
    if (!separator) {
        MessageBoxW(NULL, L"Noted could not locate its application folder.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return FALSE;
    }
    *separator = L'\0';

    for (int level = 0; level < 4; ++level) {
        WCHAR image_path[MAX_PATH];
        if (swprintf_s(image_path, _countof(image_path),
                       L"%s\\Noted_.png", executable) < 0) {
            break;
        }
        if (GdipLoadImageFromFile(image_path, &image) == Ok && image) break;
        if (image) {
            GdipDisposeImage(image);
            image = NULL;
        }
        separator = wcsrchr(executable, L'\\');
        if (!separator || separator == executable + 2) break;
        *separator = L'\0';
    }
    if (!image) {
        MessageBoxW(NULL,
                    L"Noted could not load Noted_.png from the application "
                    L"folder or its parent folders.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return FALSE;
    }
    }

    int small_width = GetSystemMetrics(SM_CXSMICON);
    int small_height = GetSystemMetrics(SM_CYSMICON);
    int large_width = GetSystemMetrics(SM_CXICON);
    int large_height = GetSystemMetrics(SM_CYICON);
    BOOL ok = small_width > 0 && small_height > 0 &&
              large_width > 0 && large_height > 0 &&
              CreateIconFromImage(image, small_width, small_height,
                                  &g_app_icon_small) &&
              CreateIconFromImage(image, large_width, large_height,
                                  &g_app_icon_large);
    GdipDisposeImage(image);
    if (!ok) {
        DestroyAppIcons();
        MessageBoxW(NULL, L"Noted could not create its application icons.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return FALSE;
    }
    return TRUE;
}

static void DestroyAppIcons(void)
{
    if (g_app_icon_small) DestroyIcon(g_app_icon_small);
    if (g_app_icon_large) DestroyIcon(g_app_icon_large);
    g_app_icon_small = NULL;
    g_app_icon_large = NULL;
}

static BOOL AddTrayIcon(HWND window)
{
    NOTIFYICONDATAW icon = { 0 };
    icon.cbSize = sizeof(icon);
    icon.hWnd = window;
    icon.uID = ID_TRAY_ICON;
    icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    icon.uCallbackMessage = WM_TRAYICON;
    icon.hIcon = g_app_icon_small;
    wcscpy_s(icon.szTip, _countof(icon.szTip), APP_TITLE);
    g_tray_icon_installed = Shell_NotifyIconW(NIM_ADD, &icon);
    return g_tray_icon_installed;
}

static void RemoveTrayIcon(HWND window)
{
    if (!g_tray_icon_installed) return;
    NOTIFYICONDATAW icon = { 0 };
    icon.cbSize = sizeof(icon);
    icon.hWnd = window;
    icon.uID = ID_TRAY_ICON;
    Shell_NotifyIconW(NIM_DELETE, &icon);
    g_tray_icon_installed = FALSE;
}

/* A note that is out on the desktop stays up when the manager is minimized: any that
 * went down with it is brought back (a note the user shrank to the taskbar on purpose,
 * or hid, is left alone), and the one used last becomes the active window so the
 * program behind the manager does not come to the front over it. */
static void KeepNotesUp(BOOL manager_minimized)
{
    Note *front = NULL;
    for (Note *note = g_notes; note; note = note->next) {
        if (note->hidden || note->trashed_day || note->taskbar_mode || !note->window) continue;
        if (IsIconic(note->window)) {
            ShowWindow(note->window, SW_SHOWNOACTIVATE);
            ShowWindow(note->window, SW_RESTORE);
        } else if (!IsWindowVisible(note->window)) {
            ShowWindow(note->window, SW_SHOWNOACTIVATE);
        }
        if (!front || note == g_active_note) front = note;
    }
    if (manager_minimized && front) {
        SetWindowPos(front->window, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        SetForegroundWindow(front->window);
    }
}

static void ShowManagerFromTray(void)
{
    if (!g_manager) return;
    ShowWindow(g_manager, SW_RESTORE);
    SetForegroundWindow(g_manager);
}

static void ShowTrayContextMenu(HWND window)
{
    HMENU menu = CreatePopupMenu();
    if (!menu) {
        MessageBoxW(window, L"Noted could not open the tray menu.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return;
    }
    if (!AppendMenuW(menu, MF_STRING, ID_TRAY_OPEN, L"&Open Noted") ||
        !AppendMenuW(menu, MF_SEPARATOR, 0, NULL) ||
        !AppendMenuW(menu, MF_STRING, ID_TRAY_EXIT, L"E&xit Noted")) {
        DestroyMenu(menu);
        MessageBoxW(window, L"Noted could not open the tray menu.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return;
    }

    POINT point;
    GetCursorPos(&point);
    SetForegroundWindow(window);
    UINT command = TrackPopupMenu(
        menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
        point.x, point.y, 0, window, NULL);
    DestroyMenu(menu);
    PostMessageW(window, WM_NULL, 0, 0);
    if (command == ID_TRAY_OPEN) {
        ShowManagerFromTray();
    } else if (command == ID_TRAY_EXIT) {
        SendMessageW(window, WM_NOTED_EXIT, 0, 0);
    }
}

static BOOL RegisterWindowClasses(void)
{
    WNDCLASSEXW manager = { 0 };
    manager.cbSize = (UINT)sizeof(manager);
    manager.style = CS_HREDRAW | CS_VREDRAW;
    manager.lpfnWndProc = ManagerWindowProc;
    manager.hInstance = g_instance;
    manager.hCursor = LoadCursorW(NULL, IDC_ARROW);
    manager.hIcon = g_app_icon_large;
    manager.hIconSm = g_app_icon_small;
    manager.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    manager.lpszClassName = APP_CLASS;
    if (!RegisterClassExW(&manager)) return FALSE;

    WNDCLASSEXW note = { 0 };
    note.cbSize = (UINT)sizeof(note);
    note.style = CS_DBLCLKS;
    note.lpfnWndProc = NoteWindowProc;
    note.hInstance = g_instance;
    note.hCursor = LoadCursorW(NULL, IDC_IBEAM);
    note.hIcon = g_app_icon_large;
    note.hIconSm = g_app_icon_small;
    note.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    note.lpszClassName = NOTE_CLASS;
    if (!RegisterClassExW(&note)) return FALSE;

    WNDCLASSEXW pencil = { 0 };
    pencil.cbSize = (UINT)sizeof(pencil);
    pencil.lpfnWndProc = PencilScrollProc;
    pencil.hInstance = g_instance;
    pencil.hCursor = LoadCursorW(NULL, IDC_ARROW);
    pencil.lpszClassName = PENCIL_CLASS;
    if (!RegisterClassExW(&pencil)) return FALSE;

    WNDCLASSEXW buttons = { 0 };
    buttons.cbSize = (UINT)sizeof(buttons);
    buttons.style = CS_DBLCLKS;
    buttons.lpfnWndProc = TitleButtonsProc;
    buttons.hInstance = g_instance;
    buttons.hCursor = LoadCursorW(NULL, IDC_ARROW);
    buttons.lpszClassName = TITLE_BUTTONS_CLASS;
    return RegisterClassExW(&buttons) != 0;
}

/* ---- the notes file at start-up ----------------------------------------- */
static int Ask(const WCHAR *text, UINT buttons)
{
    return MessageBoxW(NULL, text, APP_TITLE, buttons | MB_ICONWARNING | MB_SETFOREGROUND);
}

/* Puts a good copy (a backup, or what an interrupted save left) in place of notes.dat. */
static BOOL UseCopy(const WCHAR *copy)
{
    if (!NotesCopyFile(copy, g_data_path)) return FALSE;
    WCHAR beside[MAX_PATH], shapes[MAX_PATH];
    wcscpy_s(beside, _countof(beside), copy);
    size_t length = wcslen(beside);
    if (length > 4 && _wcsicmp(beside + length - 4, L".dat") == 0) {
        wcscpy_s(beside + length - 4, 5, L".shp");
        ShapesFilePath(shapes, _countof(shapes));
        if (GetFileAttributesW(beside) != INVALID_FILE_ATTRIBUTES) NotesCopyFile(beside, shapes);
        WCHAR folders[MAX_PATH];
        wcscpy_s(beside + length - 4, 5, L".brn");
        if (GetFoldersPath(folders, _countof(folders)) &&
            GetFileAttributesW(folders) == INVALID_FILE_ATTRIBUTES &&
            GetFileAttributesW(beside) != INVALID_FILE_ATTRIBUTES) {
            NotesCopyFile(beside, folders);
        }
    }
    BringAttachments(copy);
    return TRUE;
}

static void DescribeCopy(const WCHAR *copy, WCHAR *text, size_t capacity)
{
    int count = 0;
    NotesFileCheck(copy, &count, NULL);
    WIN32_FILE_ATTRIBUTE_DATA data;
    FILETIME local;
    SYSTEMTIME when = { 0 };
    if (GetFileAttributesExW(copy, GetFileExInfoStandard, &data) &&
        FileTimeToLocalFileTime(&data.ftLastWriteTime, &local)) {
        FileTimeToSystemTime(&local, &when);
    }
    swprintf_s(text, capacity, L"%d note%s, saved %04u-%02u-%02u %02u:%02u", count, count == 1 ? L"" : L"s",
               when.wYear, when.wMonth, when.wDay, when.wHour, when.wMinute);
}

static BOOL PortableFolderIsSafe(const WCHAR *root)
{
#ifdef NOTED_PORTABLE
    size_t length = wcslen(root);
    if (length < 11 || _wcsicmp(root + length - 11, L"\\Noted-Data") != 0) {
        return Ask(L"This is the portable Noted, but it cannot create its Noted-Data folder next to itself. "
                   L"The notes you see and save now would be the ones on this PC, not the ones you carry.\n\n"
                   L"Press OK to go on anyway, or Cancel to close and move Noted to a folder you can write to.",
                   MB_OKCANCEL | MB_DEFBUTTON2) == IDOK;
    }
    if (StrStrIW(root, L".zip\\") || StrStrIW(root, L"\\Temp\\Temp1_") || StrStrIW(root, L"\\Temp\\Rar$") ||
        StrStrIW(root, L"\\Temp\\7z")) {
        return Ask(L"Noted is running from inside a compressed file. Notes saved here are in a temporary "
                   L"folder that Windows can delete.\n\nExtract the program to a normal folder first.\n\n"
                   L"Press OK to go on anyway, or Cancel to close.", MB_OKCANCEL | MB_DEFBUTTON2) == IDOK;
    }
#else
    (void)root;
#endif
    return TRUE;
}

/* Before anything is loaded: make sure the files on disk can be read, and if not, never write over them.
 * FALSE means Noted should close, having changed nothing. */
static BOOL PrepareDataFiles(void)
{
    WCHAR root[MAX_PATH], copy[MAX_PATH], about[96], text[1024];
    if (!GetDataPath() || !NotedDataRoot(root, _countof(root))) {
        ShowFileError(NULL, L"locate");
        return FALSE;
    }
    if (!PortableFolderIsSafe(root)) return FALSE;
    int locked = 0;
    for (int round = 0;; ++round) {
        NotesFileState state = NotesFileCheck(g_data_path, NULL, &locked);
        if (state == NOTES_BUSY && round < 10) {
            Sleep(150);
            continue;
        }
        if (state == NOTES_OK) break;
        if (state == NOTES_BUSY) {
            if (Ask(L"Another program is holding your notes file (antivirus or a sync tool, perhaps).",
                    MB_RETRYCANCEL) != IDRETRY) {
                return FALSE;
            }
            round = 0;
            continue;
        }
        if (state == NOTES_NEWER) {
            Ask(L"These notes were saved by a newer Noted than this one. Use the newer program.\n\n"
                L"Nothing was changed.", MB_OK);
            return FALSE;
        }
        BOOL found = NotesFindGoodCopy(root, copy, _countof(copy));
        if (found) DescribeCopy(copy, about, _countof(about));
        if (state == NOTES_MISSING) {
            if (!found) break; /* a first start */
            swprintf_s(text, _countof(text), L"There is no notes file, but there is a copy of one: %s.\n\n"
                       L"Yes: bring it back.\nNo: start with no notes.\nCancel: close without changing anything.", about);
            int answer = Ask(text, MB_YESNOCANCEL);
            if (answer == IDNO) break;
            if (answer != IDYES || !UseCopy(copy)) return FALSE;
        } else {
            if (round > 12 || !NotesSetAside(root)) {
                Ask(L"Your notes file cannot be read, and Noted could not keep a copy of it, so it was left "
                    L"alone. Check that the disk is not full or read-only.", MB_OK);
                return FALSE;
            }
            if (found) {
                swprintf_s(text, _countof(text), L"Your notes file is damaged. It has been kept in the \"Damaged\" "
                           L"folder next to your notes.\n\nBring back the most recent good copy (%s)?\n\n"
                           L"No closes Noted without changing your notes file.", about);
                if (Ask(text, MB_YESNO) != IDYES || !UseCopy(copy)) return FALSE;
            } else {
                if (Ask(L"Your notes file is damaged and there is no good copy of it. It has been kept in the "
                        L"\"Damaged\" folder next to your notes.\n\nStart with no notes?",
                        MB_YESNO | MB_DEFBUTTON2) != IDYES) {
                    return FALSE;
                }
                if (!DeleteFileW(g_data_path)) return FALSE;
            }
        }
    }
    WCHAR shapes[MAX_PATH];
    ShapesFilePath(shapes, _countof(shapes));
    for (int round = 0;; ++round) {
        HANDLE file = CreateFileW(shapes, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file != INVALID_HANDLE_VALUE) {
            CloseHandle(file);
            break;
        }
        if (GetLastError() == ERROR_FILE_NOT_FOUND) break;
        if (round < 10) {
            Sleep(150);
            continue;
        }
        if (Ask(L"Another program is holding the file with your drawings and floating pictures (shapes.txt).",
                MB_RETRYCANCEL) != IDRETRY) {
            return FALSE;
        }
        round = 0;
    }
    /* Locked notes need their lock settings as much as the password. */
    WCHAR settings[MAX_PATH], kept[MAX_PATH];
    if (locked > 0 && GetSettingsPath(settings, _countof(settings)) && !NoteLockHasPassword(settings) &&
        !NoteLockHasOld(settings) && GetBackupFolder(kept, _countof(kept))) {
        wcscat_s(kept, _countof(kept), L"\\lock-latest.ini");
        if (GetFileAttributesW(kept) != INVALID_FILE_ATTRIBUTES &&
            Ask(L"You have locked notes, but the lock settings are missing from settings.ini. A copy of them was "
                L"found in the Backups folder.\n\nBring them back? Your password stays the same.",
                MB_YESNO) == IDYES) {
            NotesBringBackLockSettings(kept, settings);
        }
    }
    return TRUE;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous,
                    PWSTR command_line, int show_command)
{
    (void)previous;
    /* Load libraries only from the Windows system folder, never from the
     * folder the program was started from or the current folder. */
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);

    g_instance = instance;
    {
        WCHAR folder[MAX_PATH];
        if (NotedDataRoot(folder, _countof(folder))) {
#ifdef NOTED_PORTABLE
            CrashReportInstall(folder, TRUE);
#else
            CrashReportInstall(folder, FALSE);
#endif
        }
    }
    {
        WCHAR settings[MAX_PATH];
        I18nInit(GetSettingsPath(settings, MAX_PATH) ? settings : NULL);
    }
    if (!BecomeTheOnlyCopy(command_line && wcsstr(command_line, L"--background"))) return 0;
    {
        /* Automatic updates: one downloaded earlier goes in before anything is opened. */
        WCHAR folder[MAX_PATH];
        if (NotedDataRoot(folder, _countof(folder)) &&
            UpdateUiInstallAtStart(folder, command_line && wcsstr(command_line, L"--background"))) return 0;
    }
    g_rich_edit_module = LoadLibraryW(L"Msftedit.dll");
    if (!g_rich_edit_module) {
        MessageBoxW(NULL, L"Noted could not load the Windows rich-text editor.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return 1;
    }

    GdiplusStartupInput gdiplus_input = { 1, NULL, FALSE, FALSE };
    if (GdiplusStartup(&g_gdiplus_token, &gdiplus_input, NULL) != 0) {
        FreeLibrary(g_rich_edit_module);
        MessageBoxW(NULL, L"Noted could not initialize picture support.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return 1;
    }

    /* OLE on the UI thread: RichEdit's spell checking (and the Windows spell
     * checker used by Review > Spelling) run through it. */
    OleInitialize(NULL);
    INITCOMMONCONTROLSEX common_controls = {
        sizeof(common_controls), ICC_LISTVIEW_CLASSES
    };
    NoteLockSetDarkSource(LockDialogsDark);
    SketchSetPrivateSource(ShowsLockedNote, NoteLockMarkLockedCopy);
    if (!InitCommonControlsEx(&common_controls)) {
        GdiplusShutdown(g_gdiplus_token);
        FreeLibrary(g_rich_edit_module);
        MessageBoxW(NULL, L"Noted could not initialize the notes list.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return 1;
    }

    if (!LoadAppIcons()) {
        GdiplusShutdown(g_gdiplus_token);
        FreeLibrary(g_rich_edit_module);
        return 1;
    }

    g_taskbar_created_message = RegisterWindowMessageW(L"TaskbarCreated");
    if (!RegisterWindowClasses()) {
        DestroyAppIcons();
        GdiplusShutdown(g_gdiplus_token);
        FreeLibrary(g_rich_edit_module);
        MessageBoxW(NULL, L"Noted could not register its window classes.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return 1;
    }

    if (!PrepareDataFiles()) {
        DestroyAppIcons();
        GdiplusShutdown(g_gdiplus_token);
        FreeLibrary(g_rich_edit_module);
        return 0;
    }

    HMENU manager_menu = CreateMenuBar(FALSE);
    if (!manager_menu) {
        DestroyAppIcons();
        GdiplusShutdown(g_gdiplus_token);
        FreeLibrary(g_rich_edit_module);
        MessageBoxW(NULL, L"Noted could not create its menus.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return 1;
    }

    ACCEL keys[] = {
        { FVIRTKEY | FCONTROL, 'N', IDM_NEW_NOTE },
        { FVIRTKEY | FCONTROL, 'S', IDM_SAVE },
        { FVIRTKEY | FCONTROL, 'Z', IDM_UNDO },
        { FVIRTKEY | FCONTROL, 'Y', IDM_REDO },
        { FVIRTKEY | FCONTROL, 'X', IDM_CUT },
        { FVIRTKEY | FCONTROL, 'C', IDM_COPY },
        { FVIRTKEY | FCONTROL, 'V', IDM_PASTE },
        { FVIRTKEY | FCONTROL | FSHIFT, 'V', IDM_PASTE_PLAIN },
        { FVIRTKEY | FCONTROL, 'A', IDM_SELECT_ALL },
        { FVIRTKEY | FCONTROL, 'L', IDM_CHECKLIST },
        { FVIRTKEY | FCONTROL, 'K', IDM_FOCUS_SEARCH },
        { FVIRTKEY | FCONTROL, 'F', IDM_FIND_IN_NOTE },
        { FVIRTKEY | FCONTROL, 'E', IDM_FOCUS_SEARCH },
        { FVIRTKEY | FCONTROL, 'H', IDM_REPLACE_IN_NOTE },
        { FVIRTKEY | FCONTROL, 'P', IDM_PRINT_NOTE },
        { FVIRTKEY, VK_F7, NOTED_RIBBON_SPELLING },
        { FVIRTKEY, VK_F11, NOTED_RIBBON_NOTE_ONLY }
    };
    g_accelerators = CreateAcceleratorTableW(
        keys, (int)(sizeof(keys) / sizeof(keys[0])));
    if (!g_accelerators) {
        DestroyMenu(manager_menu);
        DestroyAppIcons();
        GdiplusShutdown(g_gdiplus_token);
        FreeLibrary(g_rich_edit_module);
        MessageBoxW(NULL, L"Noted could not create its keyboard shortcuts.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        return 1;
    }

    HWND manager = CreateWindowExW(
        0, APP_CLASS, L"Noted - Notes",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
        1120, 680,
        NULL, NULL, instance, NULL);
    if (!manager) {
        DestroyMenu(manager_menu);
        if (g_accelerators) DestroyAcceleratorTable(g_accelerators);
        DestroyAppIcons();
        GdiplusShutdown(g_gdiplus_token);
        FreeLibrary(g_rich_edit_module);
        if (!g_load_failed) { /* otherwise the reason has been shown already */
            MessageBoxW(NULL, L"Noted could not create its main window.",
                        APP_TITLE, MB_OK | MB_ICONERROR);
        }
        return 1;
    }
    DestroyMenu(manager_menu);
    BOOL background = command_line && wcsstr(command_line, L"--background");
    if (AddTrayIcon(manager)) {
        ShowWindow(manager, background ? SW_HIDE : show_command);
    } else {
        ShowWindow(manager, show_command);
        MessageBoxW(manager,
                    L"Noted could not add its tray icon. The notes manager "
                    L"will remain open.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
    }
    UpdateWindow(manager);
    if (command_line && wcsstr(command_line, L"--crash-test")) {
        /* Hidden switch to see a report: stops Noted on purpose. */
        volatile int *nothing = NULL;
        *nothing = 1;
    }
    if (!background && CrashReportPending()) OfferProblemReport(manager, TRUE);

    MSG message = { 0 };
    int result;
    while ((result = (int)GetMessageW(&message, NULL, 0, 0)) > 0) {
        if (g_find_dialog && IsDialogMessageW(g_find_dialog, &message)) continue; /* Find / Replace */
        if (AiUiMessage(&message)) continue; /* Ask your notes */
        HWND target = GetAncestor(message.hwnd, GA_ROOT);
        if (!target ||
            !TranslateAcceleratorW(target, g_accelerators, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }

    if (g_accelerators) DestroyAcceleratorTable(g_accelerators);
    if (result == -1) {
        RemoveTrayIcon(manager);
        MessageBoxW(NULL, L"Noted encountered an error in its message loop.",
                    APP_TITLE, MB_OK | MB_ICONERROR);
        DestroyAppIcons();
        GdiplusShutdown(g_gdiplus_token);
        FreeLibrary(g_rich_edit_module);
        return 1;
    }
    DestroyAppIcons();
    GdiplusShutdown(g_gdiplus_token);
    FreeLibrary(g_rich_edit_module);
    if (g_restart_wanted) StartAgain();
    else UpdateUiOnQuit();
    return (int)message.wParam;
}

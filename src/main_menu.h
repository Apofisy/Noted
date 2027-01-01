#ifndef NOTED_MAIN_MENU_H
#define NOTED_MAIN_MENU_H
/* The manager's ribbon: a OneNote-style tab strip with large emoji buttons,
 * grouped by task. Buttons send WM_COMMAND to the parent window with one of
 * the NOTED_RIBBON_* ids below; the parent decides what each one does. */
#include <windows.h>

#define NOTED_MENU_HEIGHT 132          /* expanded ribbon */
#define NOTED_MENU_COLLAPSED_HEIGHT 39 /* tab strip only */

enum {
    NOTED_RIBBON_FIRST = 3001,
    /* File */
    NOTED_RIBBON_NEW = NOTED_RIBBON_FIRST,
    NOTED_RIBBON_SAVE,
    NOTED_RIBBON_IMPORT,
    NOTED_RIBBON_EXPORT,
    NOTED_RIBBON_EMAIL,
    NOTED_RIBBON_BACKUP,
    NOTED_RIBBON_RESTORE,
    NOTED_RIBBON_BACKUP_FOLDER,
    NOTED_RIBBON_STARTUP,
    NOTED_RIBBON_HOTKEYS,
    NOTED_RIBBON_EXIT,
    /* Home */
    NOTED_RIBBON_RENAME,
    NOTED_RIBBON_DELETE,
    NOTED_RIBBON_PIN,
    NOTED_RIBBON_ADD_UPDATE,
    NOTED_RIBBON_TIMESTAMP,
    NOTED_RIBBON_TODO,
    NOTED_RIBBON_HIGHLIGHT,
    NOTED_RIBBON_BULLETS,
    NOTED_RIBBON_PASTE,
    NOTED_RIBBON_CUT,
    NOTED_RIBBON_COPY,
    NOTED_RIBBON_SELECT_ALL,
    NOTED_RIBBON_SEARCH,
    NOTED_RIBBON_TAGS,
    /* Insert */
    NOTED_RIBBON_LINK,
    NOTED_RIBBON_PICTURE,
    NOTED_RIBBON_FILE_PATH,
    NOTED_RIBBON_DIVIDER,
    NOTED_RIBBON_CODE,
    /* Organize */
    NOTED_RIBBON_COLOR,
    NOTED_RIBBON_SHOW,
    NOTED_RIBBON_HIDE,
    NOTED_RIBBON_ON_TOP,
    /* Remind */
    NOTED_RIBBON_REMIND_10M,
    NOTED_RIBBON_REMIND_1H,
    NOTED_RIBBON_REMIND_TOMORROW,
    NOTED_RIBBON_REMIND_CUSTOM,
    NOTED_RIBBON_REMIND_DAILY,
    NOTED_RIBBON_REMIND_WEEKLY,
    NOTED_RIBBON_REMIND_CLEAR,
    /* View */
    NOTED_RIBBON_VIEW_NOTEBOOK,
    NOTED_RIBBON_VIEW_LIST,
    NOTED_RIBBON_SHOW_ALL,
    NOTED_RIBBON_HIDE_ALL,
    NOTED_RIBBON_DARK,
    /* Help */
    NOTED_RIBBON_SHORTCUTS,
    NOTED_RIBBON_ABOUT,
    /* Format */
    NOTED_RIBBON_FONT,
    NOTED_RIBBON_SIZE,
    NOTED_RIBBON_GROW,
    NOTED_RIBBON_SHRINK,
    NOTED_RIBBON_BOLD,
    NOTED_RIBBON_ITALIC,
    NOTED_RIBBON_UNDERLINE,
    NOTED_RIBBON_STRIKE,
    NOTED_RIBBON_TEXT_COLOR,
    NOTED_RIBBON_CASE,
    NOTED_RIBBON_ALIGN_LEFT,
    NOTED_RIBBON_ALIGN_CENTER,
    NOTED_RIBBON_ALIGN_RIGHT,
    /* Draw */
    NOTED_RIBBON_DRAW_PEN,
    NOTED_RIBBON_DRAW_LINE,
    NOTED_RIBBON_DRAW_ARROW,
    NOTED_RIBBON_DRAW_BOX,
    NOTED_RIBBON_DRAW_CIRCLE,
    NOTED_RIBBON_DRAW_MARKER,
    NOTED_RIBBON_DRAW_TEXT,
    NOTED_RIBBON_DRAW_MARKUP,
    /* Review */
    NOTED_RIBBON_SPELLING,
    NOTED_RIBBON_LANGUAGE,
    NOTED_RIBBON_LIVE_SPELL,
    NOTED_RIBBON_WORD_COUNT,
    NOTED_RIBBON_LOCK,
    NOTED_RIBBON_UNLOCK,
    NOTED_RIBBON_LOCK_NOW,
    NOTED_RIBBON_PASSWORD,
    NOTED_RIBBON_FORGOT_PASSWORD, /* set a new password using the recovery code instead of the old one */
    NOTED_RIBBON_RECOVERY_CODE,   /* make a recovery code for the password as it is now */
    NOTED_RIBBON_REMOVE_PASSWORD,
    NOTED_RIBBON_NEW_TAG,
    NOTED_RIBBON_NOTE_LINK,
    NOTED_RIBBON_HISTORY,
    NOTED_RIBBON_NEW_GROUP,
    NOTED_RIBBON_SETTINGS,
    NOTED_RIBBON_TRANSPARENCY,
    NOTED_RIBBON_SHOW_SECTIONS,
    NOTED_RIBBON_SHOW_PAGES,
    NOTED_RIBBON_NOTE_ONLY,
    NOTED_RIBBON_EMOJI,
    NOTED_RIBBON_SHAPE_COLOR, /* the "Shape style" menu: colour and thickness */
    NOTED_RIBBON_SHAPE_SELECT,
    NOTED_RIBBON_SHAPE_PEN,
    NOTED_RIBBON_SHAPE_LINE,
    NOTED_RIBBON_SHAPE_ARROW,
    NOTED_RIBBON_SHAPE_RECT,
    NOTED_RIBBON_SHAPE_TRIANGLE,
    NOTED_RIBBON_SHAPE_CIRCLE,
    NOTED_RIBBON_SHAPE_BEHIND,
    NOTED_RIBBON_SHAPE_FRONT,
    NOTED_RIBBON_SHAPE_DELETE,
    NOTED_RIBBON_SHAPE_PICTURE, /* a floating picture */
    NOTED_RIBBON_SHAPE_WRAP,    /* the "Wrap text" menu */
    NOTED_RIBBON_SHAPE_FILL,    /* fill the selected box, triangle or circle */
    NOTED_RIBBON_SHAPE_DASH,    /* solid, dashed, dotted */
    NOTED_RIBBON_SHAPE_ROTATE,  /* a quarter turn */
    NOTED_RIBBON_SHAPE_FIT,     /* make it fit the width of the note */
    NOTED_RIBBON_SHAPE_FLOAT,   /* a picture in the line of text becomes a floating one */
    NOTED_RIBBON_SHAPE_EDIT,    /* the picture editor: any angle, mirror, pick an area by colour */
    NOTED_RIBBON_NUMBERED,      /* 1. 2. 3. list */
    NOTED_RIBBON_INDENT,
    NOTED_RIBBON_OUTDENT,
    NOTED_RIBBON_STYLES,        /* the "Styles" menu: headings, normal text, clear formatting */
    NOTED_RIBBON_TABLE,         /* the "Table" menu: pick a size */
    NOTED_RIBBON_FIND,          /* find and replace in the open note */
    NOTED_RIBBON_PRINT,
    NOTED_RIBBON_SHAPE_STEP,    /* numbered steps 1, 2, 3 on the note */
    NOTED_RIBBON_APP_LANGUAGE,  /* the menu with the interface languages */
    NOTED_RIBBON_REPORT,        /* Help > Report a problem */
    NOTED_RIBBON_SUGGEST,       /* Help > Suggest an idea */
    NOTED_RIBBON_LEARN,         /* Help > Learn Noted */
    NOTED_RIBBON_PICTURE_TEXT,  /* copy the words in the picture clicked */
    NOTED_RIBBON_ASK,           /* Ask your notes: the AI on this PC */
    NOTED_RIBBON_LAST = NOTED_RIBBON_ASK,
    /* Kept for older callers: toggles between notebook and list view. */
    NOTED_RIBBON_VIEW
};

/* Bits returned by the state callback. */
#define NOTED_RIBBON_ENABLED 0x1
#define NOTED_RIBBON_CHECKED 0x2

typedef struct {
    /* Enabled/checked state of a command, asked for every time the ribbon
     * paints. NULL means every command is enabled and unchecked. */
    UINT (*command_state)(UINT command);
    /* Short text shown on the right of the tab strip, e.g. "3 notes
     * selected". May be NULL. */
    void (*status_text)(wchar_t *text, size_t capacity);
    /* The colour a split colour button applies, shown as a bar under its icon. */
    COLORREF (*command_color)(UINT command);
} NotedRibbonCallbacks;

/* In the HIWORD of WM_COMMAND: the icon of a split button was clicked, not the part that opens its menu. */
#define NOTED_RIBBON_APPLY 1

BOOL NotedMainMenuRegister(HINSTANCE instance);
HWND NotedMainMenuCreate(HWND parent, HINSTANCE instance,
                         const NotedRibbonCallbacks *callbacks);
/* Current height: NOTED_MENU_HEIGHT, or the tab strip only when collapsed. */
int NotedMainMenuHeight(HWND ribbon);
void NotedMainMenuSetDark(HWND ribbon, BOOL dark);
/* Repaint after the selection or a setting changed. */
void NotedMainMenuRefresh(HWND ribbon);
/* Screen point under the button that sent the last command, for dropdowns. */
BOOL NotedMainMenuGetAnchor(HWND ribbon, POINT *screen_point);
#endif

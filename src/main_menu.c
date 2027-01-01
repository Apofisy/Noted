/* The manager ribbon: a OneNote-style tab strip over large emoji buttons,
 * grouped by task, built for working through many notes at once. Painting
 * goes through ribbon_draw (Direct2D, colour emoji); this file owns layout,
 * hit-testing, hover/press feedback, tooltips and collapsing. */
#include "main_menu.h"
#include "ribbon_draw.h"

#include <commctrl.h>
#include <stdlib.h>
#include <windowsx.h>
#include <wchar.h>
#include "i18n.h"

/* ---- Geometry ------------------------------------------------------------ */
#define TAB_STRIP_H 38
#define BUTTON_TOP (TAB_STRIP_H + 6)
#define LARGE_H 66
#define SMALL_H 21
#define CAPTION_TOP (BUTTON_TOP + LARGE_H + 2)
#define CAPTION_H 18
#define MAX_ITEMS 24
#define MAX_GROUPS 8
#define MAX_TABS 12
#define CHEVRON_TOOL_ID 1000

static const wchar_t UI_FONT[] = L"Segoe UI";
static const wchar_t ICON_FONT[] = L"Segoe MDL2 Assets";

/* ---- Content ------------------------------------------------------------- */
enum { KIND_LARGE, KIND_SMALL };
#define F_DROPDOWN 0x1
#define F_GLYPH 0x2      /* "emoji" is plain text drawn in Segoe UI (B, I, U...) */
#define F_ICON 0x4       /* "emoji" is a Segoe MDL2 Assets icon */
#define F_BOLD 0x8
#define F_ITALIC 0x10
#define F_UNDERLINE 0x20
#define F_STRIKE 0x40
#define F_COLORBAR 0x80  /* a bar under the icon showing the colour the button applies */
#define F_SPLIT 0x100    /* the icon applies at once; the rest of the button opens the menu */
#define SPLIT_W 27       /* width of the icon part of a split button */

typedef struct {
    const wchar_t *group;
    const wchar_t *emoji;
    const wchar_t *label;
    const wchar_t *tip;
    UINT command;
    unsigned char kind;
    unsigned short flags;
} RibbonItem;

typedef struct {
    const wchar_t *name;
    const RibbonItem *items;
    int count;
} RibbonTab;

#define E_MEMO L"\U0001F4DD"
#define E_FLOPPY L"\U0001F4BE"
#define E_INBOX L"\U0001F4E5"
#define E_OUTBOX L"\U0001F4E4"
#define E_ENVELOPE L"\u2709\uFE0F"
#define E_CABINET L"\U0001F5C4\uFE0F"
#define E_RECYCLE L"\u267B\uFE0F"
#define E_FOLDER L"\U0001F4C2"
#define E_GHOST L"\U0001F47B"
#define E_TABS L"\U0001F4D1"
#define E_PAGE L"\U0001F4C4"
#define E_ROCKET L"\U0001F680"
#define E_ZAP L"\u26A1"
#define E_DOOR L"\U0001F6AA"
#define E_PENCIL L"\u270F\uFE0F"
#define E_BIN L"\U0001F5D1\uFE0F"
#define E_PIN L"\U0001F4CC"
#define E_RECEIPT L"\U0001F9FE"
#define E_CLOCK L"\U0001F552"
#define E_CHECK L"\u2611\uFE0F"
#define E_CRAYON L"\U0001F58D\uFE0F"
#define E_DIAMOND L"\U0001F539"
#define E_CLIPBOARD L"\U0001F4CB"
#define E_SCISSORS L"\u2702\uFE0F"
#define E_PAGE L"\U0001F4C4"
#define E_ABC L"\U0001F524"
#define E_MAGNIFIER L"\U0001F50D"
#define E_LABEL L"\U0001F3F7\uFE0F"
#define E_LINK L"\U0001F517"
#define E_BOOK L"\U0001F4D6"
#define E_REWIND L"\u23EA"
#define E_PICTURE L"\U0001F5BC\uFE0F"
#define E_PAPERCLIP L"\U0001F4CE"
#define E_MINUS L"\u2796"
#define E_LAPTOP L"\U0001F4BB"
#define E_PALETTE L"\U0001F3A8"
#define E_DESKTOP L"\U0001F5A5\uFE0F"
#define E_MONKEY L"\U0001F648"
#define E_TOP L"\U0001F51D"
#define E_ALARM L"\u23F0"
#define E_HOURGLASS L"\u23F3"
#define E_SUNRISE L"\U0001F305"
#define E_TEAR_CALENDAR L"\U0001F4C6"
#define E_REPEAT L"\U0001F501"
#define E_CALENDAR L"\U0001F4C5"
#define E_NO_BELL L"\U0001F515"
#define E_NOTEBOOK L"\U0001F4D3"
#define E_CURL_PAGE L"\U0001F4C3"
#define E_EYES L"\U0001F440"
#define E_MOON L"\U0001F319"
#define E_SUN L"\u2600\uFE0F"
#define E_KEYBOARD L"\u2328\uFE0F"
#define E_INFO L"\u2139\uFE0F"
#define E_BUG L"\U0001F41E"
#define E_BULB L"\U0001F4A1"
#define E_LEDGER L"\U0001F4D2"

static const RibbonItem file_items[] = {
    { L"Note", E_FLOPPY, L"Save now", L"Save every note now.  Ctrl+S\nNoted also saves on its own a moment after each change.", NOTED_RIBBON_SAVE, KIND_LARGE, 0 },
    { L"Note", E_INBOX, L"Import", L"Bring a .txt or .rtf file in as a new note, or all your notebooks from OneNote.", NOTED_RIBBON_IMPORT, KIND_LARGE, F_DROPDOWN },
    { L"Share", L"\U0001F5A8\uFE0F", L"Print", L"Print the open note, with its title.  Ctrl+P\nChoose \"Microsoft Print to PDF\" as the printer to make a PDF of it.", NOTED_RIBBON_PRINT, KIND_LARGE, 0 },
    { L"Share", E_OUTBOX, L"Export", L"Save the selected note as a .txt or .rtf file.", NOTED_RIBBON_EXPORT, KIND_LARGE, 0 },
    { L"Share", E_ENVELOPE, L"Email draft", L"Open the selected note as a draft in your mail app.\nNothing is sent until you press Send there.", NOTED_RIBBON_EMAIL, KIND_LARGE, 0 },
    { L"Backup", E_CABINET, L"Back up now", L"Copy all notes to the Backups folder now.\nA backup is also made once a day; the latest 30 are kept.", NOTED_RIBBON_BACKUP, KIND_LARGE, 0 },
    { L"Backup", E_RECYCLE, L"Restore\x2026", L"Replace your notes with an earlier backup.", NOTED_RIBBON_RESTORE, KIND_SMALL, 0 },
    { L"Backup", E_FOLDER, L"Backup folder", L"Open the Backups folder in File Explorer.", NOTED_RIBBON_BACKUP_FOLDER, KIND_SMALL, 0 },
    { L"App", E_ROCKET, L"Start with Windows", L"Open Noted in the background when you sign in.", NOTED_RIBBON_STARTUP, KIND_SMALL, 0 },
    { L"App", E_ZAP, L"Global hotkeys", L"Ctrl+Alt+N makes a note and Ctrl+Alt+H shows or hides all notes, from any program.", NOTED_RIBBON_HOTKEYS, KIND_SMALL, 0 },
    { L"App", L"\u2699\uFE0F", L"Settings", L"Open the settings: language, dark mode, sounds and more.", NOTED_RIBBON_SETTINGS, KIND_SMALL, 0 },
    { L"App", E_DOOR, L"Exit Noted", L"Save everything and close Noted completely.", NOTED_RIBBON_EXIT, KIND_SMALL, 0 },
};

static const RibbonItem home_items[] = {
    { L"Notes", E_MEMO, L"Add page", L"Add a page (note) to the branch picked on the left.  Ctrl+N\nRight-click a page for sub-pages.", NOTED_RIBBON_NEW, KIND_LARGE, 0 },
    { L"Notes", E_FOLDER, L"Add branch", L"Make a new branch on the left: a heading in capitals that holds groups.\nDrag it up or down, or right-click it for its colour.", NOTED_RIBBON_NEW_TAG, KIND_LARGE, 0 },
    { L"Notes", L"\U0001F4C1", L"Add group", L"Make a new group (a coloured ball) on the left, inside the picked branch or on its own.\nGroups hold notes. Drag one onto a branch to put it inside.", NOTED_RIBBON_NEW_GROUP, KIND_LARGE, 0 },
    { L"Notes", E_PENCIL, L"Rename", L"Rename the selected note.  F2", NOTED_RIBBON_RENAME, KIND_SMALL, 0 },
    { L"Notes", E_PIN, L"Pin", L"Keep the selected notes at the top of the list.", NOTED_RIBBON_PIN, KIND_SMALL, 0 },
    { L"Notes", E_BIN, L"Delete", L"Move the selected notes to the Trash (kept 30 days; open Trash on the left to restore them).  Del", NOTED_RIBBON_DELETE, KIND_SMALL, 0 },
    { L"Notes", E_REWIND, L"History", L"See earlier versions of the selected note and go back to one.", NOTED_RIBBON_HISTORY, KIND_LARGE, 0 },
    { L"Add details", E_CLOCK, L"Time stamp", L"Type the current date and time at the cursor.", NOTED_RIBBON_TIMESTAMP, KIND_LARGE, 0 },
    { L"Clipboard", E_CLIPBOARD, L"Paste", L"Paste at the cursor.  Ctrl+V\nCtrl+Shift+V pastes plain text.", NOTED_RIBBON_PASTE, KIND_LARGE, 0 },
    { L"Clipboard", E_SCISSORS, L"Cut", L"Cut the selection.  Ctrl+X", NOTED_RIBBON_CUT, KIND_SMALL, 0 },
    { L"Clipboard", E_PAGE, L"Copy", L"Copy the selection.  Ctrl+C", NOTED_RIBBON_COPY, KIND_SMALL, 0 },
    { L"Clipboard", E_ABC, L"Select all", L"Select all the text in the box you are typing in.  Ctrl+A", NOTED_RIBBON_SELECT_ALL, KIND_SMALL, 0 },
    { L"Find", E_MAGNIFIER, L"Search", L"Search all notes (titles, text, tags, dates and reminders), or find and replace in the open note.\nCtrl+E all notes, Ctrl+F this note, Ctrl+H replace.", NOTED_RIBBON_SEARCH, KIND_LARGE, F_DROPDOWN },
    { L"Find", L"\U0001F4AC", L"Ask your notes", L"Ask a question and get an answer from your notes. The AI runs on this PC; locked notes are left out.", NOTED_RIBBON_ASK, KIND_LARGE, 0 },
};

static const RibbonItem insert_items[] = {
    { L"Insert", E_LINK, L"Link", L"Add a clickable link. Selected text becomes its label.", NOTED_RIBBON_LINK, KIND_LARGE, 0 },
    { L"Insert", E_BOOK, L"Note link", L"Link to another note: [[Note title]]. Selected words become the link; otherwise pick a note from the list.", NOTED_RIBBON_NOTE_LINK, KIND_LARGE, 0 },
    { L"Insert", L"\U0001F5C3\uFE0F", L"Table", L"Put a table in the note. Tab and Shift+Tab move between the cells; Tab in the last cell adds a row.", NOTED_RIBBON_TABLE, KIND_LARGE, F_DROPDOWN },
    { L"Insert", E_PICTURE, L"Picture", L"Insert a PNG, JPEG, GIF, BMP or TIFF picture.", NOTED_RIBBON_PICTURE, KIND_LARGE, 0 },
    { L"Insert", L"\U0001F50D", L"Picture text", L"Read the words in the picture you clicked and copy them, ready to paste. It uses the text recognition built into Windows, on this PC.", NOTED_RIBBON_PICTURE_TEXT, KIND_LARGE, 0 },
    { L"Insert", L"\U0001F600", L"Emoji", L"Insert a coloured emoji picture from a small picker. It also links to the Windows emoji panel (Win + .).", NOTED_RIBBON_EMOJI, KIND_LARGE, 0 },
    { L"Insert", L"@500", L"File path", L"Insert the full path of a file on this PC.", NOTED_RIBBON_FILE_PATH, KIND_LARGE, 0 },
    { L"Insert", L"@501", L"Divider", L"Insert a line across the whole note to separate sections.", NOTED_RIBBON_DIVIDER, KIND_LARGE, 0 },
    { L"Insert", E_LAPTOP, L"Code", L"Open the code window: pick a language, type or paste code, and add it as a coloured block.", NOTED_RIBBON_CODE, KIND_LARGE, 0 },
};

static const RibbonItem organize_items[] = {
    { L"Label", E_LABEL, L"Tags", L"Set the tags of every selected note.", NOTED_RIBBON_TAGS, KIND_LARGE, 0 },
    { L"Label", E_PALETTE, L"Colour", L"Colour every selected note.", NOTED_RIBBON_COLOR, KIND_LARGE, F_DROPDOWN },
    { L"Desktop", E_DESKTOP, L"Show", L"Put the selected notes on the desktop as sticky notes.", NOTED_RIBBON_SHOW, KIND_LARGE, 0 },
    { L"Desktop", E_MONKEY, L"Hide", L"Take the selected notes off the desktop. They stay in the notebook.", NOTED_RIBBON_HIDE, KIND_LARGE, 0 },
    { L"Desktop", E_TOP, L"On top", L"Keep the selected desktop notes above other windows.", NOTED_RIBBON_ON_TOP, KIND_LARGE, 0 },
};

static const RibbonItem remind_items[] = {
    { L"Remind me", E_ALARM, L"In 10 min", L"Remind me about the selected notes in 10 minutes.", NOTED_RIBBON_REMIND_10M, KIND_LARGE, 0 },
    { L"Remind me", E_HOURGLASS, L"In 1 hour", L"Remind me about the selected notes in an hour.", NOTED_RIBBON_REMIND_1H, KIND_LARGE, 0 },
    { L"Remind me", E_SUNRISE, L"Tomorrow 9:00", L"Remind me about the selected notes tomorrow at 09:00.", NOTED_RIBBON_REMIND_TOMORROW, KIND_LARGE, 0 },
    { L"Remind me", E_TEAR_CALENDAR, L"Pick a time\x2026", L"Choose the date and time for the selected notes.", NOTED_RIBBON_REMIND_CUSTOM, KIND_LARGE, 0 },
    { L"Repeat", E_REPEAT, L"Daily", L"Repeat the reminder every day.", NOTED_RIBBON_REMIND_DAILY, KIND_SMALL, 0 },
    { L"Repeat", E_CALENDAR, L"Weekly", L"Repeat the reminder every week.", NOTED_RIBBON_REMIND_WEEKLY, KIND_SMALL, 0 },
    { L"Clear", E_NO_BELL, L"Clear", L"Remove the reminders from the selected notes.", NOTED_RIBBON_REMIND_CLEAR, KIND_LARGE, 0 },
};

#define E_GLOBE_LANG L"\U0001F30D"
static const RibbonItem view_items[] = {
    { L"Layout", E_NOTEBOOK, L"Notebook", L"Branches and groups, the notes and the note side by side.", NOTED_RIBBON_VIEW_NOTEBOOK, KIND_LARGE, 0 },
    { L"Layout", E_CURL_PAGE, L"List", L"A sortable table of every note with its dates, tags and reminder.", NOTED_RIBBON_VIEW_LIST, KIND_LARGE, 0 },
    { L"Desktop notes", E_EYES, L"Show all", L"Put every note on the desktop.", NOTED_RIBBON_SHOW_ALL, KIND_LARGE, 0 },
    { L"Desktop notes", E_MONKEY, L"Hide all", L"Take every note off the desktop.", NOTED_RIBBON_HIDE_ALL, KIND_LARGE, 0 },
    { L"Desktop notes", E_GHOST, L"Transparency", L"How see-through the selected notes on the desktop are (0% is solid).", NOTED_RIBBON_TRANSPARENCY, KIND_LARGE, F_DROPDOWN },
    { L"Panels", E_TABS, L"Branches", L"Show or hide the first column: your branches and groups.", NOTED_RIBBON_SHOW_SECTIONS, KIND_LARGE, 0 },
    { L"Panels", E_PAGE, L"Groups", L"Show or hide the second column: the notes of the picked branch or group.", NOTED_RIBBON_SHOW_PAGES, KIND_LARGE, 0 },
    { L"Panels", E_MEMO, L"Note only", L"Hide both columns so only the note is left.  F11\nPress again to bring them back.", NOTED_RIBBON_NOTE_ONLY, KIND_LARGE, 0 },
};

static const RibbonItem help_items[] = {
    { L"Help", E_BOOK, L"Learn Noted", L"Open the introduction to Noted on its website, in your browser.", NOTED_RIBBON_LEARN, KIND_LARGE, 0 },
    { L"Help", E_KEYBOARD, L"Shortcuts", L"Every keyboard shortcut in one place.", NOTED_RIBBON_SHORTCUTS, KIND_LARGE, 0 },
    { L"Help", E_INFO, L"About", L"About Noted.", NOTED_RIBBON_ABOUT, KIND_LARGE, 0 },
    { L"Feedback", E_BUG, L"Report a problem", L"Start a bug report on GitHub.  You read it first, and nothing is sent until you press Submit there.", NOTED_RIBBON_REPORT, KIND_LARGE, 0 },
    { L"Feedback", E_BULB, L"Suggest an idea", L"Tell us on GitHub what Noted could do, or do better.", NOTED_RIBBON_SUGGEST, KIND_LARGE, 0 },
};

#define E_ABC_UPPER L"\U0001F520"
#define E_PEN L"\U0001F58A\uFE0F"
#define E_RULER L"\U0001F4CF"
#define E_ARROW L"\u27A1\uFE0F"
#define E_SQUARE L"\U0001F532"
#define E_CIRCLE L"\u2B55"
#define E_CAMERA L"\U0001F4F8"
#define E_CHECK_MARK L"\u2705"
#define E_GLOBE L"\U0001F310"
#define E_WAVY L"\u3030\uFE0F"
#define E_NUMBERS L"\U0001F522"
#define E_LOCK L"\U0001F512"
#define E_UNLOCK L"\U0001F513"
#define E_LOCK_KEY L"\U0001F510"
#define E_KEY L"\U0001F511"

static const RibbonItem format_items[] = {
    { L"Font", E_ABC_UPPER, L"Font\x2026", L"Choose the font, size and style of the selected text.", NOTED_RIBBON_FONT, KIND_LARGE, 0 },
    { L"Font", L"A+", L"Bigger", L"Make the selected text one size bigger.", NOTED_RIBBON_GROW, KIND_SMALL, F_GLYPH | F_BOLD },
    { L"Font", L"A-", L"Smaller", L"Make the selected text one size smaller.", NOTED_RIBBON_SHRINK, KIND_SMALL, F_GLYPH },
    { L"Font", L"12", L"Size", L"Pick a text size in points.", NOTED_RIBBON_SIZE, KIND_SMALL, F_GLYPH | F_DROPDOWN },
    { L"Style", L"B", L"Bold", L"Bold.  Ctrl+B", NOTED_RIBBON_BOLD, KIND_SMALL, F_GLYPH | F_BOLD },
    { L"Style", L"I", L"Italic", L"Italic.  Ctrl+I", NOTED_RIBBON_ITALIC, KIND_SMALL, F_GLYPH | F_ITALIC },
    { L"Style", L"U", L"Underline", L"Underline.  Ctrl+U", NOTED_RIBBON_UNDERLINE, KIND_SMALL, F_GLYPH | F_UNDERLINE },
    { L"Style", L"S", L"Strikethrough", L"Cross the text out, e.g. for finished items.", NOTED_RIBBON_STRIKE, KIND_SMALL, F_GLYPH | F_STRIKE },
    { L"Style", L"A", L"Text colour", L"Colour the selected text.", NOTED_RIBBON_TEXT_COLOR, KIND_SMALL, F_GLYPH | F_BOLD | F_COLORBAR | F_DROPDOWN | F_SPLIT },
    { L"Style", E_CRAYON, L"Highlight", L"Highlight the selected text.", NOTED_RIBBON_HIGHLIGHT, KIND_SMALL, F_COLORBAR | F_DROPDOWN | F_SPLIT },
    { L"Paragraph", L"\uE8E4", L"Left", L"Line the paragraph up on the left.", NOTED_RIBBON_ALIGN_LEFT, KIND_SMALL, F_ICON },
    { L"Paragraph", L"\uE8E3", L"Center", L"Center the paragraph.", NOTED_RIBBON_ALIGN_CENTER, KIND_SMALL, F_ICON },
    { L"Paragraph", L"\uE8E2", L"Right", L"Line the paragraph up on the right.", NOTED_RIBBON_ALIGN_RIGHT, KIND_SMALL, F_ICON },
    { L"Paragraph", E_DIAMOND, L"Bullets", L"Turn the current lines into a bulleted list.  Ctrl+.\nOr type \"- \" or \"* \" at the start of a line.", NOTED_RIBBON_BULLETS, KIND_SMALL, 0 },
    { L"Paragraph", L"1.", L"Numbered", L"Number the current lines: 1. 2. 3., 1) 2) 3), a. b. c., A. B. C., i. ii. iii. or I. II. III.\nCtrl+/ for 1. 2. 3. Or just type \"1. \" or \"a) \" at the start of a line.", NOTED_RIBBON_NUMBERED, KIND_SMALL, F_GLYPH | F_BOLD | F_DROPDOWN },
    { L"Paragraph", L"\u21E5", L"Indent", L"Move the paragraph (or list item) in by one step.  Tab in a list, or Alt+Shift+Right", NOTED_RIBBON_INDENT, KIND_SMALL, F_GLYPH },
    { L"Paragraph", L"\u21E4", L"Outdent", L"Move the paragraph (or list item) back out.  Shift+Tab, or Alt+Shift+Left", NOTED_RIBBON_OUTDENT, KIND_SMALL, F_GLYPH },
    { L"Paragraph", E_CHECK, L"To-do", L"Turn the current lines into checkboxes.  Ctrl+L\nOr type \"[] \" at the start of a line. Enter starts the next to-do; Enter on an empty one ends the list.", NOTED_RIBBON_TODO, KIND_SMALL, 0 },
    { L"Paragraph", L"Aa", L"Change case", L"UPPERCASE, lowercase or Title Case for the selected text.", NOTED_RIBBON_CASE, KIND_SMALL, F_GLYPH | F_DROPDOWN },
    { L"Styles", L"H", L"Styles", L"Heading 1, 2 and 3 for titles inside the note, Normal text, or Clear formatting.\nCtrl+Alt+1, 2, 3 / Ctrl+Alt+0; Ctrl+Space clears the formatting.", NOTED_RIBBON_STYLES, KIND_LARGE, F_GLYPH | F_BOLD | F_DROPDOWN },
};

static const RibbonItem draw_items[] = {
    { L"Shapes on the note", L"\U0001F5B1\uFE0F", L"Select", L"Click a shape to select it, drag it to move it, drag its handles to resize it.\nDelete removes it. Esc leaves shape mode.", NOTED_RIBBON_SHAPE_SELECT, KIND_LARGE, 0 },
    { L"Shapes on the note", E_PEN, L"Smart pen", L"Draw freely on the note. A line, arrow, box, triangle or circle you draw is recognised and straightened.", NOTED_RIBBON_SHAPE_PEN, KIND_LARGE, 0 },
    { L"Shapes on the note", E_CRAYON, L"Marker", L"A see-through marker: draw over text, pictures or empty space. Pick its colour and size here. Esc stops.", NOTED_RIBBON_DRAW_MARKER, KIND_LARGE, F_DROPDOWN },
    { L"Shapes on the note", E_RULER, L"Line", L"Drag on the note to draw a line.", NOTED_RIBBON_SHAPE_LINE, KIND_LARGE, 0 },
    { L"Shapes on the note", E_ARROW, L"Arrow", L"Drag from where the arrow starts to where it points.", NOTED_RIBBON_SHAPE_ARROW, KIND_LARGE, 0 },
    { L"Shapes on the note", E_SQUARE, L"Box", L"Drag on the note to draw a box.", NOTED_RIBBON_SHAPE_RECT, KIND_LARGE, 0 },
    { L"Shapes on the note", L"\U0001F53A", L"Triangle", L"Drag on the note to draw a triangle.", NOTED_RIBBON_SHAPE_TRIANGLE, KIND_LARGE, 0 },
    { L"Shapes on the note", E_CIRCLE, L"Circle", L"Drag on the note to draw a circle or an oval.", NOTED_RIBBON_SHAPE_CIRCLE, KIND_LARGE, 0 },
    { L"Shapes on the note", L"1\uFE0F\u20E3", L"Numbered step", L"Click on the note to put a numbered circle: 1, then 2, 3... with each click, to point out the steps of a picture or a list.\nDrag one to move it; Delete removes it and the others close the gap. Esc stops.", NOTED_RIBBON_SHAPE_STEP, KIND_LARGE, 0 },
    { L"Shapes on the note", E_PICTURE, L"Floating picture", L"Put a picture on the note that is not part of the text: move and resize it, and use Behind text or In front to place it under or over the words.", NOTED_RIBBON_SHAPE_PICTURE, KIND_LARGE, 0 },
    { L"Shapes on the note", L"\U0001F5BC\uFE0F", L"Edit picture", L"Open the selected picture in the Drawing board, to draw on it, crop, turn, mirror or rub out parts of it. Click a picture first, or just double-click it.", NOTED_RIBBON_SHAPE_EDIT, KIND_LARGE, 0 },
    { L"Shapes on the note", E_PALETTE, L"Shape style", L"The colour and thickness of new shapes. If a shape is selected it changes too.", NOTED_RIBBON_SHAPE_COLOR, KIND_LARGE, F_DROPDOWN },
    { L"Arrange", L"\U0001F4D0", L"Wrap text", L"How the text goes with the selected shape or picture: around it (square), following its outline (tight), above and below it, behind it or in front of it.", NOTED_RIBBON_SHAPE_WRAP, KIND_LARGE, F_DROPDOWN },
    { L"Arrange", L"\u2B07\uFE0F", L"Behind text", L"Put the selected shape or floating picture behind the text: the text stays on top of it.", NOTED_RIBBON_SHAPE_BEHIND, KIND_LARGE, 0 },
    { L"Arrange", L"\u2B06\uFE0F", L"In front", L"Put the selected shape or floating picture in front of the text.", NOTED_RIBBON_SHAPE_FRONT, KIND_LARGE, 0 },
    { L"Arrange", L"\U0001F3A8", L"Fill", L"Fill the selected box, triangle or circle with a see-through tint of its colour. Click again to take it off.", NOTED_RIBBON_SHAPE_FILL, KIND_SMALL, 0 },
    { L"Arrange", L"\u2796", L"Line style", L"Change the selected shape's line: solid, dashed or dotted. Click again for the next one.", NOTED_RIBBON_SHAPE_DASH, KIND_SMALL, 0 },
    { L"Arrange", L"\U0001F504", L"Rotate", L"Turn the selected shape or picture a quarter turn clockwise.", NOTED_RIBBON_SHAPE_ROTATE, KIND_SMALL, 0 },
    { L"Arrange", L"\u2194\uFE0F", L"Fit to note", L"Bring the selected shape or picture inside the width of the note, smaller if it is too wide.", NOTED_RIBBON_SHAPE_FIT, KIND_SMALL, 0 },
    { L"Arrange", L"\u2197\uFE0F", L"Make floating", L"Turn the picture you clicked in the text (an inserted picture, a drawing or an emoji) into a floating picture you can move, resize and wrap text around.", NOTED_RIBBON_SHAPE_FLOAT, KIND_SMALL, 0 },
    { L"Arrange", E_BIN, L"Delete shape", L"Remove the selected shape.  Del", NOTED_RIBBON_SHAPE_DELETE, KIND_SMALL, 0 },
    { L"Pictures and text", L"\U0001F9D1\U0000200D\U0001F3A8", L"Drawing board", L"Open the drawing board: a white canvas with layers, a pointer to move what you drew, pen, text, eraser, numbered steps, cover-up boxes and area selection.\nWhen you insert the drawing, choose how it sits with the text: in line, in front, behind, around or above and below.", NOTED_RIBBON_DRAW_PEN, KIND_LARGE, 0 },
    { L"Pictures and text", E_CAMERA, L"Mark up picture", L"Draw arrows, circles and notes on the picture you copied - for example a screenshot taken with Windows+Shift+S - and put it in the note.", NOTED_RIBBON_DRAW_MARKUP, KIND_LARGE, 0 },
};

static const RibbonItem review_items[] = {
    { L"Proofing", E_CHECK_MARK, L"Spelling", L"Check the spelling of the open note.  F7", NOTED_RIBBON_SPELLING, KIND_LARGE, 0 },
    { L"Proofing", E_GLOBE, L"Language", L"The language used to check spelling.", NOTED_RIBBON_LANGUAGE, KIND_LARGE, F_DROPDOWN },
    { L"Proofing", E_WAVY, L"Check as you type", L"Underline misspelled words in red while you type.\nRight-click a word for suggestions.", NOTED_RIBBON_LIVE_SPELL, KIND_SMALL, 0 },
    { L"Proofing", E_NUMBERS, L"Word count", L"Count the words and characters in the open note.", NOTED_RIBBON_WORD_COUNT, KIND_SMALL, 0 },
    { L"Protect", E_LOCK, L"Lock", L"Lock the selected notes with your Noted password.\nTheir text is stored encrypted and stays hidden until you unlock.", NOTED_RIBBON_LOCK, KIND_LARGE, 0 },
    { L"Protect", E_UNLOCK, L"Unlock", L"Type your password to open locked notes.", NOTED_RIBBON_UNLOCK, KIND_LARGE, 0 },
    { L"Protect", E_LOCK_KEY, L"Lock now", L"Hide every locked note again right now.\nLocked notes also lock when the manager is closed.", NOTED_RIBBON_LOCK_NOW, KIND_LARGE, 0 },
    { L"Protect", E_KEY, L"Password", L"Set or change your Noted password. A recovery code to use if it is forgotten is shown each time.", NOTED_RIBBON_PASSWORD, KIND_LARGE, 0 },
    { L"Protect", L"\U0001F9FE", L"Recovery code", L"Make a recovery code for your current password, without changing it. Needed once if your password was set before recovery codes existed. A new code replaces the old one.", NOTED_RIBBON_RECOVERY_CODE, KIND_SMALL, 0 },
    { L"Protect", L"❓", L"Forgot password?", L"Type your recovery code instead of the password, then set a new one. Only works for a password that has had a recovery code shown for it.", NOTED_RIBBON_FORGOT_PASSWORD, KIND_SMALL, 0 },
    { L"Protect", L"\u2716", L"Remove password", L"Take the lock off every note and delete your password and recovery code. Asks for the password first.", NOTED_RIBBON_REMOVE_PASSWORD, KIND_SMALL, 0 },
};

#define TAB(name, items) { name, items, (int)(sizeof(items) / sizeof(items[0])) }
static const RibbonTab tabs[] = {
    TAB(L"File", file_items),         TAB(L"Home", home_items),
    TAB(L"Format", format_items),     TAB(L"Insert", insert_items),
    TAB(L"Draw", draw_items),         TAB(L"Organize", organize_items),
    TAB(L"Remind", remind_items),     TAB(L"Review", review_items),
    TAB(L"View", view_items),         TAB(L"Help", help_items),
};
#define TAB_COUNT ((int)(sizeof(tabs) / sizeof(tabs[0])))
#define HOME_TAB 1

/* ---- Colours ------------------------------------------------------------- */
typedef struct {
    COLORREF band, band_hover, band_text, band_muted;
    COLORREF body, border, text, muted, disabled;
    COLORREF hover, pressed, checked, checked_edge, accent;
} RibbonColors;

static RibbonColors Colors(BOOL dark)
{
    RibbonColors c;
    if (dark) {
        c.band = RGB(18, 42, 72);
        c.band_hover = RGB(30, 64, 104);
        c.band_text = RGB(236, 244, 252);
        c.band_muted = RGB(160, 188, 214);
        c.body = RGB(37, 38, 43);
        c.border = RGB(58, 59, 66);
        c.text = RGB(236, 236, 238);
        c.muted = RGB(150, 152, 160);
        c.disabled = RGB(102, 102, 110);
        c.hover = RGB(50, 58, 70);
        c.pressed = RGB(60, 74, 92);
        c.checked = RGB(40, 58, 84);
        c.checked_edge = RGB(96, 150, 210);
        c.accent = RGB(110, 170, 235);
    } else {
        c.band = RGB(16, 92, 176);
        c.band_hover = RGB(46, 120, 205);
        c.band_text = RGB(255, 255, 255);
        c.band_muted = RGB(200, 222, 245);
        c.body = RGB(248, 250, 253);
        c.border = RGB(214, 224, 236);
        c.text = RGB(36, 36, 40);
        c.muted = RGB(108, 114, 124);
        c.disabled = RGB(172, 170, 178);
        c.hover = RGB(231, 240, 250);
        c.pressed = RGB(211, 228, 246);
        c.checked = RGB(222, 236, 250);
        c.checked_edge = RGB(90, 150, 215);
        c.accent = RGB(16, 92, 176);
    }
    return c;
}

/* ---- State --------------------------------------------------------------- */
typedef struct {
    RECT caption;
    const wchar_t *name;
    int separator_x; /* 0 = none */
} RibbonGroup;

typedef struct {
    HWND window;
    HWND tooltip;
    NotedRibbonCallbacks callbacks;
    int active_tab;
    BOOL collapsed;
    BOOL dark;
    int hot_item;
    int pressed_item;
    int hot_tab;
    BOOL hot_chevron;
    BOOL tracking;
    int width;
    int scroll_x;    /* how far the buttons are scrolled to the left when the tab is wider than the window */
    int max_scroll;
    RECT brand;
    RECT tab_rects[MAX_TABS];
    RECT chevron;
    RECT items[MAX_ITEMS];
    int item_count;
    RibbonGroup groups[MAX_GROUPS];
    int group_count;
    int tool_count;
    POINT anchor;
    wchar_t tip_text[1024];
} Ribbon;

static Ribbon *GetRibbon(HWND window)
{
    return (Ribbon *)GetWindowLongPtrW(window, GWLP_USERDATA);
}

static const RibbonTab *ActiveTab(const Ribbon *r)
{
    return &tabs[r->active_tab];
}

static UINT CommandState(const Ribbon *r, UINT command)
{
    return r->callbacks.command_state ? r->callbacks.command_state(command)
                                      : NOTED_RIBBON_ENABLED;
}

static BOOL g_theme_is_dark; /* the Theme button offers the other theme */

static void ItemLabel(const RibbonItem *item, wchar_t *text, size_t capacity)
{
    const wchar_t *label = item->label;
    if (item->command == NOTED_RIBBON_DARK && g_theme_is_dark) label = L"Light mode";
    _snwprintf_s(text, capacity, _TRUNCATE, L"%s%s", Tr(label),
                 (item->flags & F_DROPDOWN) ? L" \u25BE" : L"");
}

/* ---- Layout -------------------------------------------------------------- */
static void UpdateTooltips(Ribbon *r);

/* The arrows at the sides of a tab that does not fit: -1 left, 1 right, 0 neither. */
#define ARROW_W 22

static RECT ScrollArrow(const Ribbon *r, int side)
{
    int left = side < 0 ? 0 : r->width - ARROW_W;
    RECT box = { left, BUTTON_TOP, left + ARROW_W, CAPTION_TOP + CAPTION_H };
    return box;
}

static int HitArrow(const Ribbon *r, POINT p)
{
    if (r->collapsed) return 0;
    RECT left = ScrollArrow(r, -1), right = ScrollArrow(r, 1);
    if (r->scroll_x > 0 && PtInRect(&left, p)) return -1;
    if (r->scroll_x < r->max_scroll && PtInRect(&right, p)) return 1;
    return 0;
}

static void Layout(Ribbon *r)
{
    RECT client;
    GetClientRect(r->window, &client);
    r->width = client.right;

    int x = 12;
    int brand_width = 22 + 6 + RdMeasure(L"Noted", UI_FONT, 14.0f, 600);
    SetRect(&r->brand, x, 0, x + brand_width, TAB_STRIP_H);
    x += brand_width + 16;
    for (int i = 0; i < TAB_COUNT && i < MAX_TABS; ++i) {
        int w = RdMeasure(tabs[i].name, UI_FONT, 13.0f, 600) + 22;
        SetRect(&r->tab_rects[i], x, 6, x + w, TAB_STRIP_H);
        x += w + 2;
    }
    SetRect(&r->chevron, client.right - 38, 6, client.right - 10, 32);

    /* Buttons of the active tab, group by group. */
    const RibbonTab *tab = ActiveTab(r);
    r->item_count = 0;
    r->group_count = 0;
    x = 10 - r->scroll_x;
    int i = 0;
    while (i < tab->count && r->group_count < MAX_GROUPS) {
        const wchar_t *group = tab->items[i].group;
        int group_left = x;
        while (i < tab->count && wcscmp(tab->items[i].group, group) == 0) {
            const RibbonItem *item = &tab->items[i];
            wchar_t label[64];
            if (item->kind == KIND_LARGE) {
                ItemLabel(item, label, 64);
                int w = RdMeasure(label, UI_FONT, 12.0f, 400) + 18;
                if (w < 58) w = 58;
                SetRect(&r->items[i], x, BUTTON_TOP, x + w, BUTTON_TOP + LARGE_H);
                x += w + 2;
                ++i;
            } else {
                /* Up to three small buttons stacked in one column. */
                int first = i, column_width = 0;
                while (i < tab->count && i - first < 3 &&
                       tab->items[i].kind == KIND_SMALL &&
                       wcscmp(tab->items[i].group, group) == 0) {
                    ItemLabel(&tab->items[i], label, 64);
                    int w = RdMeasure(label, UI_FONT, 12.0f, 400) + 26 + 12;
                    if (w > column_width) column_width = w;
                    ++i;
                }
                for (int k = first; k < i; ++k) {
                    int top = BUTTON_TOP + 1 + (k - first) * (SMALL_H + 1);
                    SetRect(&r->items[k], x, top, x + column_width, top + SMALL_H);
                }
                x += column_width + 2;
            }
        }
        int right = x - 2;
        int caption_width = RdMeasure(group, UI_FONT, 11.0f, 400) + 16;
        if (right - group_left < caption_width) right = group_left + caption_width;
        RibbonGroup *g = &r->groups[r->group_count++];
        g->name = group;
        SetRect(&g->caption, group_left, CAPTION_TOP, right, CAPTION_TOP + CAPTION_H);
        g->separator_x = i < tab->count ? right + 6 : 0;
        x = right + 13;
    }
    r->item_count = tab->count < MAX_ITEMS ? tab->count : MAX_ITEMS;
    /* A tab wider than the window scrolls sideways (mouse wheel over the buttons). */
    int content_end = x + r->scroll_x - 8;
    int visible = client.right - 44;
    int max_scroll = content_end > visible ? content_end - visible : 0;
    r->max_scroll = max_scroll;
    if (r->scroll_x > max_scroll || r->scroll_x < 0) {
        r->scroll_x = r->scroll_x < 0 ? 0 : max_scroll;
        Layout(r);
        return;
    }
    UpdateTooltips(r);
}

/* ---- Tooltips ------------------------------------------------------------ */
static void UpdateTooltips(Ribbon *r)
{
    if (!r->tooltip) return;
    TOOLINFOW info = { 0 };
    info.cbSize = sizeof(info);
    info.hwnd = r->window;
    for (int i = 0; i < r->tool_count; ++i) {
        info.uId = (UINT_PTR)(i + 1);
        SendMessageW(r->tooltip, TTM_DELTOOLW, 0, (LPARAM)&info);
    }
    info.uId = CHEVRON_TOOL_ID;
    SendMessageW(r->tooltip, TTM_DELTOOLW, 0, (LPARAM)&info);

    info.uFlags = TTF_SUBCLASS;
    info.lpszText = LPSTR_TEXTCALLBACKW;
    r->tool_count = r->collapsed ? 0 : r->item_count;
    for (int i = 0; i < r->tool_count; ++i) {
        info.uId = (UINT_PTR)(i + 1);
        info.rect = r->items[i];
        SendMessageW(r->tooltip, TTM_ADDTOOLW, 0, (LPARAM)&info);
    }
    info.uId = CHEVRON_TOOL_ID;
    info.rect = r->chevron;
    SendMessageW(r->tooltip, TTM_ADDTOOLW, 0, (LPARAM)&info);
}

static void FillTooltip(Ribbon *r, NMTTDISPINFOW *info)
{
    UINT_PTR id = info->hdr.idFrom;
    if (id == CHEVRON_TOOL_ID) {
        SendMessageW(r->tooltip, TTM_SETTITLEW, TTI_NONE,
                     (LPARAM)Tr(r->collapsed ? L"Show the ribbon" : L"Hide the ribbon"));
        _snwprintf_s(r->tip_text, 1024, _TRUNCATE, L"%s", Tr(L"Double-click any tab to do the same."));
        info->lpszText = r->tip_text;
        return;
    }
    int index = (int)id - 1;
    if (index < 0 || index >= r->item_count) return;
    const RibbonItem *item = &ActiveTab(r)->items[index];
    SendMessageW(r->tooltip, TTM_SETTITLEW, TTI_NONE,
                 (LPARAM)Tr((item->command == NOTED_RIBBON_DARK && g_theme_is_dark) ? L"Light mode" : item->label));
    if (CommandState(r, item->command) & NOTED_RIBBON_ENABLED) {
        _snwprintf_s(r->tip_text, 1024, _TRUNCATE, L"%s", Tr(item->tip));
    } else {
        _snwprintf_s(r->tip_text, 1024, _TRUNCATE, Tr(L"%s\n\nSelect a note in the list first."), Tr(item->tip));
    }
    info->lpszText = r->tip_text;
}

/* ---- Painting ------------------------------------------------------------ */
static void PaintItem(const Ribbon *r, const RibbonColors *c, int index)
{
    const RibbonItem *item = &ActiveTab(r)->items[index];
    RECT box = r->items[index];
    UINT state = CommandState(r, item->command);
    BOOL enabled = (state & NOTED_RIBBON_ENABLED) != 0;
    BOOL checked = (state & NOTED_RIBBON_CHECKED) != 0;
    BOOL hot = enabled && r->hot_item == index;
    BOOL pressed = hot && r->pressed_item == index;

    if (pressed) {
        RdFillRound(&box, 5.0f, c->pressed);
    } else if (checked) {
        RdFillRound(&box, 5.0f, hot ? c->pressed : c->checked);
        RdStrokeRound(&box, 5.0f, c->checked_edge, 1.0f);
    } else if (hot) {
        RdFillRound(&box, 5.0f, c->hover);
    }

    wchar_t label[64];
    ItemLabel(item, label, 64);
    COLORREF text = enabled ? c->text : c->disabled;
    BOOL large = item->kind == KIND_LARGE;
    RECT icon = large ? (RECT){ box.left, box.top + 5, box.right, box.top + 39 }
                      : (RECT){ box.left + 3, box.top, box.left + 25, box.bottom };
    if (item->flags & F_GLYPH) {
        int style = ((item->flags & F_ITALIC) ? RD_STYLE_ITALIC : 0) |
                    ((item->flags & F_UNDERLINE) ? RD_STYLE_UNDERLINE : 0) |
                    ((item->flags & F_STRIKE) ? RD_STYLE_STRIKE : 0);
        RECT glyph = icon;
        if (item->flags & F_COLORBAR) glyph.bottom -= 3;
        RdStyledText(item->emoji, &glyph, L"Georgia", large ? 24.0f : 14.0f,
                     (item->flags & F_BOLD) ? 700 : 400, style,
                     enabled ? c->accent : c->disabled, RD_ALIGN_CENTER);
    } else if (item->flags & F_ICON) {
        RdText(item->emoji, &icon, ICON_FONT, large ? 22.0f : 13.0f, 400,
               enabled ? c->accent : c->disabled, RD_ALIGN_CENTER);
    } else {
        const wchar_t *emoji = item->emoji;
        if (item->command == NOTED_RIBBON_DARK && g_theme_is_dark) emoji = E_SUN;
        RECT picture = icon;
        if (item->flags & F_COLORBAR) picture.bottom -= 3;
        RdEmoji(emoji, &picture, large ? 24.0f : 13.0f, !enabled);
    }
    if (item->flags & F_COLORBAR) {
        int mid = (icon.left + icon.right) / 2;
        RECT bar = { mid - 7, icon.bottom - 5, mid + 7, icon.bottom - 2 };
        COLORREF color = r->callbacks.command_color ? r->callbacks.command_color(item->command) : c->accent;
        RdFillRect(&bar, enabled ? color : c->disabled);
    }
    if ((item->flags & F_SPLIT) && hot) {
        RdLine(box.left + SPLIT_W, box.top + 3, box.left + SPLIT_W, box.bottom - 3, c->border, 1.0f);
    }
    if (large) {
        RECT caption = { box.left + 3, box.top + 40, box.right - 3, box.bottom - 4 };
        RdText(label, &caption, UI_FONT, 12.0f, 400, text, RD_ALIGN_CENTER);
    } else {
        RECT caption = { box.left + 28, box.top, box.right - 6, box.bottom };
        RdText(label, &caption, UI_FONT, 12.0f, 400, text, RD_ALIGN_LEFT);
    }
}

static void Paint(Ribbon *r, HDC dc)
{
    RECT client;
    GetClientRect(r->window, &client);
    int width = client.right, height = client.bottom;
    if (width <= 0 || height <= 0) return;

    BITMAPINFO bitmap_info = { 0 };
    bitmap_info.bmiHeader.biSize = sizeof(bitmap_info.bmiHeader);
    bitmap_info.bmiHeader.biWidth = width;
    bitmap_info.bmiHeader.biHeight = -height;
    bitmap_info.bmiHeader.biPlanes = 1;
    bitmap_info.bmiHeader.biBitCount = 32;
    bitmap_info.bmiHeader.biCompression = BI_RGB;
    void *bits = NULL;
    HDC memory = CreateCompatibleDC(dc);
    HBITMAP bitmap = memory ? CreateDIBSection(dc, &bitmap_info, DIB_RGB_COLORS,
                                               &bits, NULL, 0) : NULL;
    if (!bitmap) {
        if (memory) DeleteDC(memory);
        return;
    }
    HGDIOBJ old_bitmap = SelectObject(memory, bitmap);

    RibbonColors c = Colors(r->dark);
    RdBegin(memory, width, height);

    /* Tab strip */
    RECT band = { 0, 0, width, TAB_STRIP_H };
    RdFillRect(&band, c.band);
    RECT brand_icon = { r->brand.left, 0, r->brand.left + 22, TAB_STRIP_H };
    RdEmoji(E_LEDGER, &brand_icon, 15.0f, FALSE);
    RECT brand_text = { r->brand.left + 27, 0, r->brand.right + 4, TAB_STRIP_H };
    RdText(L"Noted", &brand_text, UI_FONT, 14.0f, 600, c.band_text, RD_ALIGN_LEFT);

    /* Body */
    if (!r->collapsed) {
        RECT body = { 0, TAB_STRIP_H, width, height - 1 };
        RdFillRect(&body, c.body);
    }
    RdLine(0, height - 1, width, height - 1, c.border, 1.0f);

    for (int i = 0; i < TAB_COUNT; ++i) {
        RECT tab = r->tab_rects[i];
        BOOL active = i == r->active_tab && !r->collapsed;
        if (active) {
            RECT lifted = { tab.left, tab.top, tab.right, TAB_STRIP_H + 8 };
            RdFillRound(&lifted, 6.0f, c.body);
        } else if (i == r->hot_tab) {
            RECT hover = { tab.left, tab.top + 2, tab.right, TAB_STRIP_H - 4 };
            RdFillRound(&hover, 5.0f, c.band_hover);
        }
        RECT label = { tab.left, tab.top + (active ? 0 : -1), tab.right, TAB_STRIP_H };
        RdText(tabs[i].name, &label, UI_FONT, 13.0f, active ? 600 : 400,
               active ? c.accent : c.band_text, RD_ALIGN_CENTER);
    }
    if (!r->collapsed) {
        /* Re-cover the bottom of the lifted tab so it joins the body. */
        RECT join = { 0, TAB_STRIP_H, width, TAB_STRIP_H + 9 };
        RdFillRect(&join, c.body);
    }

    /* Chevron and status, right side of the tab strip */
    if (r->hot_chevron) RdFillRound(&r->chevron, 5.0f, c.band_hover);
    RdText(r->collapsed ? L"\uE70D" : L"\uE70E", &r->chevron, ICON_FONT, 11.0f, 400,
           c.band_text, RD_ALIGN_CENTER);
    if (r->callbacks.status_text) {
        wchar_t status[128] = L"";
        r->callbacks.status_text(status, 128);
        int last_tab = TAB_COUNT - 1;
        RECT area = { r->tab_rects[last_tab].right + 16, 0, r->chevron.left - 10,
                      TAB_STRIP_H };
        if (status[0] && area.right - area.left > 60) {
            RdText(status, &area, UI_FONT, 12.0f, 400, c.band_muted, RD_ALIGN_RIGHT);
        }
    }

    if (!r->collapsed) {
        for (int g = 0; g < r->group_count; ++g) {
            RdText(r->groups[g].name, &r->groups[g].caption, UI_FONT, 11.0f, 400,
                   c.muted, RD_ALIGN_CENTER);
            if (r->groups[g].separator_x) {
                RdLine(r->groups[g].separator_x, BUTTON_TOP + 4,
                       r->groups[g].separator_x, CAPTION_TOP + CAPTION_H - 3,
                       c.border, 1.0f);
            }
        }
        for (int i = 0; i < r->item_count; ++i) PaintItem(r, &c, i);
        for (int side = -1; side <= 1; side += 2) {
            if (side < 0 ? r->scroll_x <= 0 : r->scroll_x >= r->max_scroll) continue;
            RECT box = ScrollArrow(r, side);
            RdFillRect(&box, c.hover);
            int edge = side < 0 ? box.right : box.left;
            RdLine(edge, box.top, edge, box.bottom, c.border, 1.0f);
            RdText(side < 0 ? L"\uE76B" : L"\uE76C", &box, ICON_FONT, 12.0f, 400, c.accent, RD_ALIGN_CENTER);
        }
    }

    RdEnd();
    BitBlt(dc, 0, 0, width, height, memory, 0, 0, SRCCOPY);
    SelectObject(memory, old_bitmap);
    DeleteObject(bitmap);
    DeleteDC(memory);
}

/* ---- Interaction --------------------------------------------------------- */
static int HitItem(const Ribbon *r, POINT p)
{
    if (r->collapsed || HitArrow(r, p)) return -1;
    for (int i = 0; i < r->item_count; ++i) {
        if (PtInRect(&r->items[i], p)) return i;
    }
    return -1;
}

static int HitTab(const Ribbon *r, POINT p)
{
    for (int i = 0; i < TAB_COUNT; ++i) {
        if (PtInRect(&r->tab_rects[i], p)) return i;
    }
    return -1;
}

static void NotifyParentOfHeight(Ribbon *r)
{
    HWND parent = GetParent(r->window);
    RECT client;
    if (!parent || !GetClientRect(parent, &client)) return;
    SendMessageW(parent, WM_SIZE, SIZE_RESTORED,
                 MAKELPARAM(client.right, client.bottom));
}

static void SetCollapsed(Ribbon *r, BOOL collapsed)
{
    if (r->collapsed == collapsed) return;
    r->collapsed = collapsed;
    r->hot_item = r->pressed_item = -1;
    UpdateTooltips(r);
    NotifyParentOfHeight(r);
    InvalidateRect(r->window, NULL, FALSE);
}

static void SelectTab(Ribbon *r, int tab)
{
    if (tab < 0 || tab >= TAB_COUNT) return;
    BOOL changed = tab != r->active_tab;
    r->active_tab = tab;
    r->hot_item = r->pressed_item = -1;
    if (changed) r->scroll_x = 0;
    if (changed) Layout(r);
    if (r->collapsed) SetCollapsed(r, FALSE);
    InvalidateRect(r->window, NULL, FALSE);
}

static void UpdateHot(Ribbon *r, POINT p)
{
    int item = HitItem(r, p);
    int tab = HitTab(r, p);
    BOOL chevron = PtInRect(&r->chevron, p);
    if (item != r->hot_item || tab != r->hot_tab || chevron != r->hot_chevron) {
        r->hot_item = item;
        r->hot_tab = tab;
        r->hot_chevron = chevron;
        InvalidateRect(r->window, NULL, FALSE);
    }
    if (!r->tracking) {
        TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE, r->window, 0 };
        r->tracking = TrackMouseEvent(&track);
    }
}

static void PressAt(Ribbon *r, POINT p, BOOL double_click)
{
    int tab = HitTab(r, p);
    if (tab >= 0) {
        if (double_click) SetCollapsed(r, !r->collapsed);
        else SelectTab(r, tab);
        return;
    }
    if (PtInRect(&r->chevron, p)) {
        SetCollapsed(r, !r->collapsed);
        return;
    }
    int side = HitArrow(r, p);
    if (side) {
        int moved = r->scroll_x + side * (r->width * 2 / 3);
        r->scroll_x = moved < 0 ? 0 : moved > r->max_scroll ? r->max_scroll : moved;
        Layout(r);
        InvalidateRect(r->window, NULL, FALSE);
        return;
    }
    int item = HitItem(r, p);
    if (item >= 0 &&
        (CommandState(r, ActiveTab(r)->items[item].command) & NOTED_RIBBON_ENABLED)) {
        r->pressed_item = item;
        SetCapture(r->window);
        InvalidateRect(r->window, NULL, FALSE);
    }
}

static void ReleaseAt(Ribbon *r, POINT p)
{
    int pressed = r->pressed_item;
    if (pressed < 0) return;
    r->pressed_item = -1;
    if (GetCapture() == r->window) ReleaseCapture();
    InvalidateRect(r->window, NULL, FALSE);
    if (HitItem(r, p) != pressed) return;
    const RibbonItem *item = &ActiveTab(r)->items[pressed];
    WORD part = (item->flags & F_SPLIT) && p.x < r->items[pressed].left + SPLIT_W ? NOTED_RIBBON_APPLY : 0;
    POINT anchor = { r->items[pressed].left, r->items[pressed].bottom + 2 };
    ClientToScreen(r->window, &anchor);
    r->anchor = anchor;
    /* The command may open a dialog; the ribbon's own state is settled. */
    r->hot_item = -1;
    UpdateWindow(r->window);
    SendMessageW(GetParent(r->window), WM_COMMAND, MAKEWPARAM(item->command, part),
                 (LPARAM)r->window);
}

static LRESULT CALLBACK RibbonProc(HWND window, UINT message, WPARAM wparam,
                                   LPARAM lparam)
{
    Ribbon *r = GetRibbon(window);
    switch (message) {
    case WM_NCCREATE: {
        CREATESTRUCTW *create = (CREATESTRUCTW *)lparam;
        r = (Ribbon *)calloc(1, sizeof(Ribbon));
        if (!r) return FALSE;
        r->window = window;
        r->active_tab = HOME_TAB;
        r->hot_item = r->pressed_item = r->hot_tab = -1;
        if (create->lpCreateParams) {
            r->callbacks = *(const NotedRibbonCallbacks *)create->lpCreateParams;
        }
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)r);
        break;
    }
    case WM_CREATE:
        r->tooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL,
                                     WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                                     CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                                     CW_USEDEFAULT, window, NULL,
                                     ((CREATESTRUCTW *)lparam)->hInstance, NULL);
        if (r->tooltip) {
            SendMessageW(r->tooltip, TTM_SETMAXTIPWIDTH, 0, 340);
            SendMessageW(r->tooltip, TTM_SETDELAYTIME, TTDT_INITIAL, 500);
            SendMessageW(r->tooltip, TTM_SETDELAYTIME, TTDT_AUTOPOP, 12000);
        }
        Layout(r);
        return 0;
    case WM_SIZE:
        if (r) {
            Layout(r);
            InvalidateRect(window, NULL, FALSE);
        }
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(window, &paint);
        if (r) Paint(r, dc);
        EndPaint(window, &paint);
        return 0;
    }
    case WM_MOUSEMOVE: {
        POINT p = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        UpdateHot(r, p);
        return 0;
    }
    case WM_MOUSELEAVE:
        r->tracking = FALSE;
        if (r->hot_item >= 0 || r->hot_tab >= 0 || r->hot_chevron) {
            r->hot_item = r->hot_tab = -1;
            r->hot_chevron = FALSE;
            InvalidateRect(window, NULL, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK: {
        POINT p = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        PressAt(r, p, message == WM_LBUTTONDBLCLK);
        return 0;
    }
    case WM_LBUTTONUP: {
        POINT p = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        ReleaseAt(r, p);
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (r && r->pressed_item >= 0 && (HWND)lparam != window) {
            r->pressed_item = -1;
            InvalidateRect(window, NULL, FALSE);
        }
        return 0;
    case WM_MOUSEWHEEL: {
        /* Scroll through the tabs while the pointer is on the tab strip. */
        POINT p = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        ScreenToClient(window, &p);
        if (p.y < TAB_STRIP_H) {
            int step = GET_WHEEL_DELTA_WPARAM(wparam) > 0 ? -1 : 1;
            int next = r->active_tab + step;
            if (next >= 0 && next < TAB_COUNT) SelectTab(r, next);
            return 0;
        }
        if (r->max_scroll > 0) {
            int moved = r->scroll_x - GET_WHEEL_DELTA_WPARAM(wparam) * 90 / WHEEL_DELTA;
            if (moved < 0) moved = 0;
            if (moved > r->max_scroll) moved = r->max_scroll;
            if (moved != r->scroll_x) {
                r->scroll_x = moved;
                Layout(r);
                InvalidateRect(window, NULL, FALSE);
            }
            return 0;
        }
        /* Never hand it to DefWindowProc: that passes the wheel to the parent, and the
         * parent sends it straight back here, which recurses until the stack is gone. */
        return 0;
    }
    case WM_NOTIFY:
        if (r && lparam && ((NMHDR *)lparam)->hwndFrom == r->tooltip &&
            ((NMHDR *)lparam)->code == TTN_GETDISPINFOW) {
            FillTooltip(r, (NMTTDISPINFOW *)lparam);
            return 0;
        }
        break;
    case WM_DESTROY:
        if (r && r->tooltip) DestroyWindow(r->tooltip);
        RdShutdown();
        return 0;
    case WM_NCDESTROY:
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        free(r);
        break;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

/* ---- Public API ---------------------------------------------------------- */
BOOL NotedMainMenuRegister(HINSTANCE instance)
{
    WNDCLASSW window_class = { 0 };
    window_class.style = CS_DBLCLKS;
    window_class.lpfnWndProc = RibbonProc;
    window_class.hInstance = instance;
    window_class.lpszClassName = L"NotedMainRibbon";
    window_class.hCursor = LoadCursorW(NULL, IDC_ARROW);
    return RegisterClassW(&window_class) != 0 ||
           GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
}

HWND NotedMainMenuCreate(HWND parent, HINSTANCE instance,
                         const NotedRibbonCallbacks *callbacks)
{
    return CreateWindowExW(0, L"NotedMainRibbon", L"", WS_CHILD | WS_VISIBLE, 0, 0,
                           100, NOTED_MENU_HEIGHT, parent, NULL, instance,
                           (LPVOID)callbacks);
}

int NotedMainMenuHeight(HWND ribbon)
{
    Ribbon *r = ribbon ? GetRibbon(ribbon) : NULL;
    if (!r) return 0;
    return r->collapsed ? NOTED_MENU_COLLAPSED_HEIGHT : NOTED_MENU_HEIGHT;
}

void NotedMainMenuSetDark(HWND ribbon, BOOL dark)
{
    Ribbon *r = ribbon ? GetRibbon(ribbon) : NULL;
    if (!r) return;
    r->dark = dark;
    g_theme_is_dark = dark;
    InvalidateRect(ribbon, NULL, FALSE);
}

void NotedMainMenuRefresh(HWND ribbon)
{
    if (ribbon) InvalidateRect(ribbon, NULL, FALSE);
}

BOOL NotedMainMenuGetAnchor(HWND ribbon, POINT *screen_point)
{
    Ribbon *r = ribbon ? GetRibbon(ribbon) : NULL;
    if (!r || !screen_point) return FALSE;
    *screen_point = r->anchor;
    return TRUE;
}

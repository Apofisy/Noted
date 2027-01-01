#ifndef NOTED_ONENOTE_H
#define NOTED_ONENOTE_H
/* Bringing notebooks in from OneNote: OneNote for Windows (the desktop app of Microsoft 365 / Office) is asked
 * for its notebooks, sections and pages, and each page becomes a note (as RTF) with its text, headings, lists,
 * to-dos, tables, links and pictures. */
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    WCHAR id[160];        /* OneNote's ID of the page */
    WCHAR notebook[128];  /* the notebook it is in */
    WCHAR section[256];   /* its section, with the section groups above it: "Group - Section" */
    WCHAR name[256];      /* the page title */
    int level;            /* 0 page, 1 sub-page, 2 sub-sub-page */
    FILETIME created;     /* UTC; zero when unknown */
    FILETIME modified;
} OneNotePageInfo;

typedef struct {
    OneNotePageInfo *pages;
    int count;
    int locked_sections;  /* sections with a password: OneNote does not give their pages */
    WCHAR notebooks[64][128];
    int notebook_count;
} OneNoteList;

/* The notebooks, sections and pages in OneNote's hierarchy XML (as GetHierarchy gives it). */
BOOL OneNoteParseHierarchy(const WCHAR *xml, OneNoteList *list);
void OneNoteFreeList(OneNoteList *list);

/* Keeps a copy of a file attached to a page: `path` is OneNote's own copy, `name` what the page calls it.
 * Gives back in `kept` the name the copy has now; FALSE when it could not be kept. */
typedef BOOL (*OneNoteKeepFile)(const WCHAR *path, const WCHAR *name, WCHAR *kept, size_t capacity);
void OneNoteSetFileKeeper(OneNoteKeepFile keep);

/* One page (GetPageContent's XML, with pictures) as RTF for a note; `title` gets the page title.
 * *ink and *files count what could not be brought in (handwriting, attached files). Free the result. */
char *OneNotePageToRtf(const WCHAR *xml, WCHAR *title, size_t title_capacity, int *ink, int *files);

/* Formatted text as copied to the clipboard ("HTML Format", as OneNote and web pages give it) as RTF that
 * keeps its faces, sizes, colours, highlights, lists, indents, tables and pictures. `width` is the room for a
 * table, in twips. NULL when there is no text in it. Free the result. */
typedef struct {
    BOOL has_table;
    BOOL text_outside_table; /* more than a table: words before, after or between */
    BOOL from_onenote;
} HtmlPasteInfo;
char *HtmlToNoteRtf(const char *html, size_t length, int width, HtmlPasteInfo *info);

/* Talking to OneNote. OneNoteOpen returns NULL when OneNote for Windows is not installed. */
typedef struct OneNoteApp OneNoteApp;
OneNoteApp *OneNoteOpen(void);
void OneNoteClose(OneNoteApp *app);
WCHAR *OneNoteGetHierarchy(OneNoteApp *app); /* free() it */
WCHAR *OneNoteGetPage(OneNoteApp *app, const WCHAR *page_id);
/* Prints one page to an XPS file (onenote_ink.h reads the drawings from it). */
BOOL OneNoteExportXps(OneNoteApp *app, const WCHAR *page_id, const WCHAR *file);

#ifdef __cplusplus
}
#endif
#endif

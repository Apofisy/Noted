#ifndef NOTED_TABLES_H
#define NOTED_TABLES_H
/* Tables in a note (a RichEdit control): find the table the cursor is in, add and remove rows and columns
 * (keeping what is in the cells and how it looks), read its cells, and bring tables in from and out to
 * Excel (.xlsx) and CSV files. */
#include <windows.h>
#include <commctrl.h> /* CLR_NONE */

#ifdef __cplusplus
extern "C" {
#endif

/* A merged block of cells: its top left cell and how many rows and columns it covers. */
typedef struct {
    int row, col, rows, cols;
} TableMerge;

typedef struct {
    int rows;
    int cols;
    WCHAR **cells; /* rows * cols texts, row by row; NULL is an empty cell */
    TableMerge *merges; /* from an Excel workbook; NULL when there are none */
    int merge_count;
} TableData;

void TableFree(TableData *table);
const WCHAR *TableCell(const TableData *table, int row, int col); /* never NULL */

/* Where the table around `cp` is: [*start, *end) covers its rows; *row and *col are the cell `cp` is in.
 * Returns FALSE when `cp` is not in a table. Any of the outputs may be NULL. */
BOOL TableAt(HWND editor, LONG cp, LONG *start, LONG *end, int *row, int *col, int *rows, int *cols);
/* TRUE if the table at cp has merged cells, or rows that are divided differently (the control corrupts those
 * when a column edge is dragged). */
BOOL TableHasMerges(HWND editor, LONG cp);
/* Stretches or shrinks every column of the table at the cursor so the table is `target_twips` wide. Works on
 * tables with merged cells too: all column edges move by the same factor. */
BOOL TableFitWidth(HWND editor, long target_twips);
/* The column edge of the table under client point (x, y), in twips, if the point is within a few pixels of one. */
BOOL TableEdgeAtPoint(HWND editor, int x, int y, long *edge_twips, LONG *table_cp);
/* The same, with the point at most `within` pixels from the edge. */
BOOL TableEdgeNear(HWND editor, int x, int y, double within, long *edge_twips, LONG *table_cp);
/* Moves that column edge by delta_twips in every row (merged cells included); neighbours keep a minimum width. */
BOOL TableMoveEdge(HWND editor, LONG table_cp, long edge_twips, long delta_twips);

/* The text of each cell of the table around `cp`. */
BOOL TableRead(HWND editor, LONG cp, TableData *table);

enum {
    TABLE_ROW_ABOVE = 1,
    TABLE_ROW_BELOW,
    TABLE_COL_LEFT,
    TABLE_COL_RIGHT,
    TABLE_DELETE_ROW,
    TABLE_DELETE_COL,
    TABLE_DELETE,
    TABLE_SELECT,
    TABLE_SPLIT_CELL_2, /* only the cursor's row changes: its cell becomes two, or three, narrower ones */
    TABLE_SPLIT_CELL_3,
    TABLE_MERGE_CELL,   /* the cursor's cell and the one to its right become one */
    TABLE_MERGE_LEFT,   /* the cursor's cell and the one to its left */
    TABLE_MERGE_UP,     /* with the cell above, which must be as wide and in the same place */
    TABLE_MERGE_DOWN,   /* with the cell below, likewise */
    TABLE_UNMERGE,      /* the cells merged one above the other become separate again */
    TABLE_SELECT_ROW,   /* the rows the selection is in */
    TABLE_SELECT_CELL,
    TABLE_SPLIT_BASE = 100 /* + n: the cursor's cell becomes n narrower ones */
};
/* The cells the selection runs over; a selection over several rows is always whole rows. */
BOOL TableSelected(HWND editor, int *row, int *col, int *last_row, int *last_col);
BOOL TableMergeSelected(HWND editor);                /* the selected cells of one row become one */
BOOL TableDeleteSelected(HWND editor, BOOL columns); /* every row, or column, the selection is in */
/* Puts the rows in the order of the cursor's column (all of them, or the selected ones); a header row stays. */
BOOL TableSort(HWND editor, BOOL descending, BOOL selected_only);
BOOL TableHasHeader(HWND editor);                    /* the first row is bold */
BOOL TableToggleHeader(HWND editor);
BOOL TableBordersHidden(HWND editor);
/* One change to the table the cursor is in. The cursor ends up in the cell that makes sense. */
BOOL TableEdit(HWND editor, int action);

enum {
    TABLE_STYLE_FILL = 1,     /* the selected cells (or the cursor's): `color`, or CLR_NONE for no colour */
    TABLE_STYLE_BORDER_COLOR, /* every border of the table */
    TABLE_STYLE_BORDER_WIDTH  /* every border of the table: `twips` thick, 0 for no borders */
};
BOOL TableStyle(HWND editor, int what, COLORREF color, int twips);

/* A table inside a table is more than the text box can be trusted with: with the cursor in one, puts it on a new
 * line under that table. Call before putting a new table in. */
void TableStepOutside(HWND editor);

/* The text of [from, to) with exactly one character for every position, so that out[i] is the character at
 * from + i. EM_GETTEXTRANGE leaves out the marks of a table, which moves everything after a table to the wrong
 * place; here they come back as tabs. `out` needs room for to - from + 1 characters. Returns how many. */
LONG TableTextRange(HWND editor, LONG from, LONG to, WCHAR *out);
/* The same from the start, with the line breaks inside a table cell turned into spaces. */
LONG TableTextCellLines(HWND editor, LONG length, WCHAR *out);

/* If either end of the selection is in a table, puts the cursor just after that table: for what must not go
 * into a cell, such as a divider. */
void TableLeave(HWND editor);

/* A new table at the cursor with these texts (the first row bold when `header`), as wide as the note. */
BOOL TableInsertData(HWND editor, const TableData *table, BOOL header);

/* Comma, semicolon or tab separated text (the separator is guessed) as a table. */
BOOL TableParseDelimited(const WCHAR *text, size_t length, TableData *table);
/* A .csv / .tsv / .txt file, or one sheet of an .xlsx workbook (`sheet` 0 = the first; *sheet_names gets the
 * names of all sheets, separated by '\n', when not NULL; free it). */
BOOL TableLoadFile(const WCHAR *path, int sheet, TableData *table, WCHAR **sheet_names, WCHAR *error,
                   size_t error_capacity);

/* A number as an Excel number format such as "#,##0.00" or "0%" shows it, with these separators. FALSE when the
 * format is one Noted does not copy (General, text, fractions, scientific): the plain number is used then. */
BOOL TableFormatNumber(double value, const WCHAR *code, const WCHAR *decimal, const WCHAR *thousands, WCHAR *out,
                       size_t capacity);

/* Text for the clipboard: tab separated (as Excel copies), and an HTML table (UTF-8, "HTML Format"). */
WCHAR *TableToTsv(const TableData *table);
char *TableToClipboardHtml(const TableData *table);
/* Save as .csv (UTF-8 with a byte order mark, so Excel reads accents right; `separator` ',' or ';') or as
 * an Excel workbook (.xlsx). */
BOOL TableSaveCsv(const TableData *table, const WCHAR *path, WCHAR separator);
BOOL TableSaveXlsx(const TableData *table, const WCHAR *path, BOOL header);

#ifdef __cplusplus
}
#endif
#endif

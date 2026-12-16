#ifndef NOTED_TABLES_H
#define NOTED_TABLES_H
/* Tables in a note (a RichEdit control): find the table the cursor is in, add and remove rows and columns
 * (keeping what is in the cells and how it looks), read its cells, and bring tables in from and out to
 * Excel (.xlsx) and CSV files. */
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int rows;
    int cols;
    WCHAR **cells; /* rows * cols texts, row by row; NULL is an empty cell */
} TableData;

void TableFree(TableData *table);
const WCHAR *TableCell(const TableData *table, int row, int col); /* never NULL */

/* Where the table around `cp` is: [*start, *end) covers its rows; *row and *col are the cell `cp` is in.
 * Returns FALSE when `cp` is not in a table. Any of the outputs may be NULL. */
BOOL TableAt(HWND editor, LONG cp, LONG *start, LONG *end, int *row, int *col, int *rows, int *cols);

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
    TABLE_SELECT
};
/* One change to the table the cursor is in. The cursor ends up in the cell that makes sense. */
BOOL TableEdit(HWND editor, int action);

/* A new table at the cursor with these texts (the first row bold when `header`), as wide as the note. */
BOOL TableInsertData(HWND editor, const TableData *table, BOOL header);

/* Comma, semicolon or tab separated text (the separator is guessed) as a table. */
BOOL TableParseDelimited(const WCHAR *text, size_t length, TableData *table);
/* A .csv / .tsv / .txt file, or one sheet of an .xlsx workbook (`sheet` 0 = the first; *sheet_names gets the
 * names of all sheets, separated by '\n', when not NULL; free it). */
BOOL TableLoadFile(const WCHAR *path, int sheet, TableData *table, WCHAR **sheet_names, WCHAR *error,
                   size_t error_capacity);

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

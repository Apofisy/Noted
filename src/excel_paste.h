#ifndef NOTED_EXCEL_PASTE_H
#define NOTED_EXCEL_PASTE_H

#include <windows.h>

typedef enum {
    EXCEL_PASTE_NOT_TABLE,
    EXCEL_PASTE_INSERTED,
    EXCEL_PASTE_FAILED
} ExcelPasteResult;

ExcelPasteResult TryPasteExcelTable(HWND editor);

/* The part of the paste that needs no clipboard (and so can be tested): turn tab-separated text into a table
 * at the selection. excel_source is TRUE when the copied cells came from Excel: its lines may then have
 * different numbers of cells (a title over several columns) and every missing cell is made empty. */
/* The same from Excel's own HTML, which knows the merged cells, fills, bold and alignment. */
ExcelPasteResult ExcelPasteInsertHtml(HWND editor, const char *html, size_t length);

ExcelPasteResult ExcelPasteInsertText(HWND editor, const WCHAR *text, size_t length, BOOL excel_source);

#endif

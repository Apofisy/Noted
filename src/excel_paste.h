#ifndef NOTED_EXCEL_PASTE_H
#define NOTED_EXCEL_PASTE_H

#include <windows.h>

typedef enum {
    EXCEL_PASTE_NOT_TABLE,
    EXCEL_PASTE_INSERTED,
    EXCEL_PASTE_FAILED
} ExcelPasteResult;

ExcelPasteResult TryPasteExcelTable(HWND editor);

#endif

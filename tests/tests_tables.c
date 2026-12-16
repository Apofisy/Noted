/* Tables in a note (src/tables.c), in a hidden RichEdit control like the note's. */
#include "tables.h"

#include <richedit.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static int g_failed, g_checks;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failed; printf("FAIL tables line %d: %s\n", __LINE__, #cond); } } while (0)

static BOOL Same(const TableData *t, int r, int c, const WCHAR *text) { return wcscmp(TableCell(t, r, c), text) == 0; }

static HWND NewEditor(void)
{
    LoadLibraryW(L"Msftedit.dll");
    HWND editor = CreateWindowExW(0, L"RICHEDIT50W", L"", WS_POPUP | ES_MULTILINE, 0, 0, 700, 500, NULL, NULL,
                                  GetModuleHandleW(NULL), NULL);
    return editor;
}

static void Caret(HWND editor, LONG cp)
{
    CHARRANGE at = { cp, cp };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&at);
}

static LONG CaretAt(HWND editor)
{
    CHARRANGE at;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&at);
    return at.cpMin;
}

static void MakeData(TableData *t, int rows, int cols, const WCHAR *const *texts)
{
    t->rows = rows;
    t->cols = cols;
    t->cells = (WCHAR **)calloc((size_t)rows * cols, sizeof(WCHAR *));
    for (int i = 0; i < rows * cols; ++i) t->cells[i] = texts[i] ? _wcsdup(texts[i]) : NULL;
}

static void TestEditing(void)
{
    HWND editor = NewEditor();
    CHECK(editor != NULL);
    if (!editor) return;
    SendMessageW(editor, EM_REPLACESEL, FALSE, (LPARAM)L"Before");
    static const WCHAR *const texts[] = { L"Name", L"Qty", L"Pears", L"3", L"Caff\u00E8", L"1\n2" };
    TableData data = { 0 };
    MakeData(&data, 3, 2, texts);
    CHECK(TableInsertData(editor, &data, TRUE));
    TableFree(&data);

    LONG start = 0, end = 0;
    int row = -1, col = -1, rows = 0, cols = 0;
    LONG first = CaretAt(editor);
    CHECK(TableAt(editor, first, &start, &end, &row, &col, &rows, &cols));
    CHECK(row == 0 && col == 0 && rows == 3 && cols == 2);
    CHECK(start == 7); /* "Before" and the new line */
    CHECK(!TableAt(editor, 2, NULL, NULL, NULL, NULL, NULL, NULL)); /* in "Before" */

    TableData read = { 0 };
    CHECK(TableRead(editor, first, &read));
    CHECK(read.rows == 3 && read.cols == 2);
    CHECK(Same(&read, 0, 0, L"Name") && Same(&read, 1, 0, L"Pears") && Same(&read, 2, 0, L"Caff\u00E8"));
    CHECK(Same(&read, 2, 1, L"1\n2"));
    TableFree(&read);

    /* the header row is bold */
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    Caret(editor, first + 1);
    SendMessageW(editor, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&format);
    CHECK((format.dwEffects & CFE_BOLD) != 0);

    /* a row below the first one, then a column right of the first */
    Caret(editor, first + 1);
    CHECK(TableEdit(editor, TABLE_ROW_BELOW));
    CHECK(TableAt(editor, CaretAt(editor), NULL, NULL, &row, &col, &rows, &cols));
    CHECK(rows == 4 && row == 1 && col == 0);
    CHECK(TableRead(editor, CaretAt(editor), &read));
    CHECK(Same(&read, 0, 0, L"Name") && Same(&read, 1, 0, L"") && Same(&read, 2, 0, L"Pears"));
    TableFree(&read);

    CHECK(TableEdit(editor, TABLE_COL_RIGHT));
    CHECK(TableAt(editor, CaretAt(editor), NULL, NULL, &row, &col, &rows, &cols));
    CHECK(cols == 3 && col == 1 && row == 1);
    CHECK(TableRead(editor, CaretAt(editor), &read));
    CHECK(read.cols == 3 && Same(&read, 0, 0, L"Name") && Same(&read, 0, 1, L"") && Same(&read, 0, 2, L"Qty"));
    CHECK(Same(&read, 3, 2, L"1\n2") && Same(&read, 2, 2, L"3"));
    TableFree(&read);

    /* the header is still bold after the table was rebuilt */
    CHECK(TableAt(editor, CaretAt(editor), &start, NULL, NULL, NULL, NULL, NULL));
    Caret(editor, start + 3);
    memset(&format, 0, sizeof(format));
    format.cbSize = sizeof(format);
    SendMessageW(editor, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&format);
    CHECK((format.dwEffects & CFE_BOLD) != 0);

    /* a column to the left of the first, then delete it again */
    Caret(editor, start + 3);
    CHECK(TableEdit(editor, TABLE_COL_LEFT));
    CHECK(TableRead(editor, CaretAt(editor), &read));
    CHECK(read.cols == 4 && Same(&read, 0, 0, L"") && Same(&read, 0, 1, L"Name"));
    TableFree(&read);
    CHECK(TableAt(editor, CaretAt(editor), NULL, NULL, &row, &col, NULL, NULL));
    CHECK(row == 0 && col == 0);
    CHECK(TableEdit(editor, TABLE_DELETE_COL));
    CHECK(TableRead(editor, CaretAt(editor), &read));
    CHECK(read.cols == 3 && Same(&read, 0, 0, L"Name") && Same(&read, 2, 0, L"Pears"));
    TableFree(&read);

    /* delete the empty row and the empty column */
    CHECK(TableAt(editor, CaretAt(editor), &start, NULL, NULL, NULL, NULL, NULL));
    Caret(editor, start + 2);
    CHECK(TableEdit(editor, TABLE_ROW_ABOVE));
    CHECK(TableAt(editor, CaretAt(editor), NULL, NULL, &row, NULL, &rows, NULL));
    CHECK(rows == 5 && row == 0);
    CHECK(TableEdit(editor, TABLE_DELETE_ROW));
    CHECK(TableRead(editor, CaretAt(editor), &read));
    CHECK(read.rows == 4 && Same(&read, 0, 0, L"Name"));
    TableFree(&read);

    /* select, then delete the whole table: the text around it stays */
    CHECK(TableEdit(editor, TABLE_SELECT));
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    CHECK(selection.cpMin == 7 && selection.cpMax > selection.cpMin);
    CHECK(TableEdit(editor, TABLE_DELETE));
    WCHAR text[64] = L"";
    GETTEXTEX get = { sizeof(text), GT_DEFAULT, 1200, NULL, NULL };
    SendMessageW(editor, EM_GETTEXTEX, (WPARAM)&get, (LPARAM)text);
    CHECK(wcsncmp(text, L"Before", 6) == 0);
    CHECK(!TableAt(editor, 7, NULL, NULL, NULL, NULL, NULL, NULL));
    DestroyWindow(editor);
}

static void TestDelimited(void)
{
    TableData t = { 0 };
    const WCHAR *csv = L"\uFEFFName;Price;Note\r\n\"Rossi, A.\";3,50;\"said \"\"hi\"\"\nand left\"\r\nBianchi;;\r\n\r\n";
    CHECK(TableParseDelimited(csv, wcslen(csv), &t));
    CHECK(t.rows == 3 && t.cols == 3);
    CHECK(Same(&t, 1, 0, L"Rossi, A.") && Same(&t, 1, 1, L"3,50") && Same(&t, 1, 2, L"said \"hi\"\nand left"));
    CHECK(Same(&t, 2, 0, L"Bianchi") && Same(&t, 2, 1, L""));
    WCHAR *tsv = TableToTsv(&t);
    CHECK(tsv && wcsncmp(tsv, L"Name\tPrice\tNote\r\nRossi, A.\t3,50\t\"said \"\"hi\"\"\nand left\"\r\n", 54) == 0);
    TableData back = { 0 };
    CHECK(tsv && TableParseDelimited(tsv, wcslen(tsv), &back));
    CHECK(back.rows == 3 && Same(&back, 1, 2, L"said \"hi\"\nand left"));
    free(tsv);
    TableFree(&back);
    char *html = TableToClipboardHtml(&t);
    CHECK(html && strstr(html, "<td>said &quot;hi&quot;<br>and left</td>") && strstr(html, "StartFragment:"));
    free(html);
    TableFree(&t);

    const WCHAR *commas = L"a,b\n1,2";
    CHECK(TableParseDelimited(commas, wcslen(commas), &t));
    CHECK(t.rows == 2 && t.cols == 2 && Same(&t, 1, 1, L"2"));
    TableFree(&t);
}

static void TestFiles(void)
{
    WCHAR dir[MAX_PATH], xlsx[MAX_PATH], csv[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    swprintf_s(xlsx, MAX_PATH, L"%sNotedTest-%lu.xlsx", dir, (unsigned long)GetCurrentProcessId());
    swprintf_s(csv, MAX_PATH, L"%sNotedTest-%lu.csv", dir, (unsigned long)GetCurrentProcessId());
    static const WCHAR *const texts[] = { L"Item", L"Amount", L"Caff\u00E8 & <latte>", L"2.5",
                                          L"two\nlines", L"007", NULL, L"-12" };
    TableData data = { 0 };
    MakeData(&data, 4, 2, texts);

    CHECK(TableSaveXlsx(&data, xlsx, TRUE));
    TableData back = { 0 };
    WCHAR *sheets = NULL;
    WCHAR error[300] = L"";
    CHECK(TableLoadFile(xlsx, 0, &back, &sheets, error, _countof(error)));
    if (error[0]) wprintf(L"  xlsx: %s\n", error);
    CHECK(back.rows == 4 && back.cols == 2);
    CHECK(Same(&back, 1, 0, L"Caff\u00E8 & <latte>") && Same(&back, 1, 1, L"2.5"));
    CHECK(Same(&back, 2, 0, L"two\nlines") && Same(&back, 2, 1, L"007"));
    CHECK(Same(&back, 3, 0, L"") && Same(&back, 3, 1, L"-12"));
    CHECK(sheets && wcscmp(sheets, L"Table") == 0);
    free(sheets);
    TableFree(&back);
    DeleteFileW(xlsx);

    CHECK(TableSaveCsv(&data, csv, L';'));
    CHECK(TableLoadFile(csv, 0, &back, NULL, error, _countof(error)));
    CHECK(back.rows == 4 && Same(&back, 1, 0, L"Caff\u00E8 & <latte>") && Same(&back, 2, 0, L"two\nlines"));
    TableFree(&back);
    DeleteFileW(csv);

    CHECK(!TableLoadFile(L"C:\\no such folder\\x.xls", 0, &back, NULL, error, _countof(error)) && error[0]);
    TableFree(&data);
}

int RunTableTests(int *checks)
{
    TestEditing();
    TestDelimited();
    TestFiles();
    *checks = g_checks;
    return g_failed;
}

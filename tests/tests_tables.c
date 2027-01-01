/* Tables in a note (src/tables.c), in a hidden RichEdit control like the note's. */
#include "tables.h"
#include "excel_paste.h"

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

typedef struct {
    char *data;
    size_t length, capacity;
} RtfSink;

static DWORD CALLBACK ToSink(DWORD_PTR cookie, LPBYTE buffer, LONG count, LONG *done)
{
    RtfSink *sink = (RtfSink *)cookie;
    size_t room = sink->capacity - 1 - sink->length;
    size_t take = (size_t)count < room ? (size_t)count : room;
    memcpy(sink->data + sink->length, buffer, take);
    sink->length += take;
    sink->data[sink->length] = '\0';
    *done = count;
    return 0;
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

/* Puts the cursor in cell (row, col) of the table. */
static BOOL Seek(HWND editor, int row, int col)
{
    for (LONG cp = 0; cp < 2000; ++cp) {
        int r = -1, c = -1;
        if (TableAt(editor, cp, NULL, NULL, &r, &c, NULL, NULL) && r == row && c == col) {
            Caret(editor, cp);
            /* a row boundary is not a place for the cursor: it moves off it */
            if (TableAt(editor, CaretAt(editor), NULL, NULL, &r, &c, NULL, NULL) && r == row && c == col) return TRUE;
        }
    }
    return FALSE;
}

static int CellsInRow(HWND editor, int row)
{
    int cols = 0;
    if (Seek(editor, row, 0)) TableAt(editor, CaretAt(editor), NULL, NULL, NULL, NULL, NULL, &cols);
    return cols;
}

/* Rows divided differently: one cell, two, one, three. */
static void TestSplitAndMerge(void)
{
    HWND editor = NewEditor();
    CHECK(editor != NULL);
    if (!editor) return;
    static const WCHAR *const texts[] = { L"Title", L"Left", L"Middle", L"Bottom" };
    TableData data = { 0 };
    MakeData(&data, 4, 1, texts);
    CHECK(TableInsertData(editor, &data, FALSE));
    TableFree(&data);

    CHECK(Seek(editor, 1, 0) && !TableHasMerges(editor, CaretAt(editor)));
    CHECK(TableEdit(editor, TABLE_SPLIT_CELL_2));
    CHECK(Seek(editor, 3, 0) && TableEdit(editor, TABLE_SPLIT_CELL_3));
    CHECK(CellsInRow(editor, 0) == 1 && CellsInRow(editor, 1) == 2);
    CHECK(CellsInRow(editor, 2) == 1 && CellsInRow(editor, 3) == 3);
    CHECK(Seek(editor, 0, 0) && TableHasMerges(editor, CaretAt(editor)));

    TableData read = { 0 };
    CHECK(TableRead(editor, CaretAt(editor), &read));
    CHECK(read.rows == 4 && read.cols == 3);
    CHECK(Same(&read, 1, 0, L"Left") && Same(&read, 1, 1, L"") && Same(&read, 3, 0, L"Bottom"));
    TableFree(&read);

    /* two cells with text become one, the words apart */
    CHECK(Seek(editor, 1, 1));
    SendMessageW(editor, EM_REPLACESEL, FALSE, (LPARAM)L"Right");
    CHECK(Seek(editor, 1, 0) && TableEdit(editor, TABLE_MERGE_CELL));
    CHECK(CellsInRow(editor, 1) == 1 && CellsInRow(editor, 3) == 3);
    CHECK(TableRead(editor, CaretAt(editor), &read));
    CHECK(Same(&read, 1, 0, L"Left Right"));
    TableFree(&read);
    CHECK(Seek(editor, 1, 0) && !TableEdit(editor, TABLE_MERGE_CELL)); /* nothing on its right */

    /* deleting a column from a row that is one cell across does not delete the table */
    CHECK(Seek(editor, 0, 0) && TableEdit(editor, TABLE_DELETE_COL));
    CHECK(CellsInRow(editor, 0) == 1 && CellsInRow(editor, 3) == 2);
    DestroyWindow(editor);
}

/* Text next to empty cells survives merging and deleting a column: once, an empty neighbour made the merge take
 * the wrong end-of-cell mark, and a left-out mark glued the text onto the one before ("\cellq"). */
static void TestEmptyNeighbours(void)
{
    static const WCHAR *const texts[] = { L"a", NULL, L"c", L"d", NULL, NULL, L"g", L"h", L"i", NULL, L"k", L"l" };
    static const int actions[] = { TABLE_MERGE_CELL, TABLE_MERGE_DOWN, TABLE_DELETE_COL };
    for (int a = 0; a < 3; ++a) {
        for (int at = 0; at < 12; ++at) {
            HWND editor = NewEditor();
            CHECK(editor != NULL);
            if (!editor) return;
            TableData data = { 0 };
            MakeData(&data, 3, 4, texts);
            CHECK(TableInsertData(editor, &data, FALSE));
            TableFree(&data);
            if (Seek(editor, at / 4, at % 4) && TableEdit(editor, actions[a])) {
                WCHAR page[256] = L"";
                GETTEXTEX get = { sizeof(page), GT_DEFAULT, 1200, NULL, NULL };
                SendMessageW(editor, EM_GETTEXTEX, (WPARAM)&get, (LPARAM)page);
                for (int i = 0; i < 12; ++i) {
                    if (!texts[i] || (actions[a] == TABLE_DELETE_COL && i % 4 == at % 4)) continue;
                    CHECK(wcsstr(page, texts[i]) != NULL);
                }
                /* every row has as many cells as it should */
                for (int r = 0; r < 3; ++r) {
                    int cells = 4;
                    if (actions[a] == TABLE_DELETE_COL || (actions[a] == TABLE_MERGE_CELL && r == at / 4)) cells = 3;
                    int found = 0; /* counted from any cell the cursor can be in (not one merged into the cell above) */
                    for (int c = 0; c < cells && !found; ++c) {
                        if (Seek(editor, r, c)) TableAt(editor, CaretAt(editor), NULL, NULL, NULL, NULL, NULL, &found);
                    }
                    CHECK(found == cells);
                }
            }
            DestroyWindow(editor);
        }
    }
}

/* Text read by position matches the positions after a table too, and a divider asked for anywhere in or
 * around a table lands outside its cells with every row still in place. */
static void TestDividerAndPositions(void)
{
    static const WCHAR *const texts[] = { L"a", L"b", NULL, L"d", L"e", L"f" };
    for (int title = 0; title < 2; ++title) {
        for (LONG cp = 0;; ++cp) {
            HWND editor = NewEditor();
            CHECK(editor != NULL);
            if (!editor) return;
            if (title) SendMessageW(editor, EM_REPLACESEL, FALSE, (LPARAM)L"title\r");
            TableData data = { 0 };
            MakeData(&data, 3, 2, texts);
            CHECK(TableInsertData(editor, &data, FALSE));
            TableFree(&data);
            GETTEXTLENGTHEX ask = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
            const LONG length = (LONG)SendMessageW(editor, EM_GETTEXTLENGTHEX, (WPARAM)&ask, 0);
            if (cp > length) {
                DestroyWindow(editor);
                break;
            }
            Caret(editor, cp);
            TableLeave(editor);
            SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)L"\r\x2500\r");

            WCHAR page[512];
            const LONG got = TableTextRange(editor, 0, -1, page);
            CHECK(got == (LONG)SendMessageW(editor, EM_GETTEXTLENGTHEX, (WPARAM)&ask, 0));
            const WCHAR *rule = wcschr(page, 0x2500);
            CHECK(rule != NULL);
            if (rule) {
                const LONG at = (LONG)(rule - page);
                WCHAR one[4] = L"";
                TEXTRANGEW range = { { at, at + 1 }, one };
                SendMessageW(editor, EM_GETTEXTRANGE, 0, (LPARAM)&range);
                CHECK(one[0] == 0x2500); /* index in the text == position in the note */
                CHECK(!TableAt(editor, at, NULL, NULL, NULL, NULL, NULL, NULL));
            }
            int rows = 0, found = 0;
            for (LONG i = 0; i < got && !found; ++i) found = TableAt(editor, i, NULL, NULL, NULL, NULL, &rows, NULL);
            CHECK(found && rows == 3);
            DestroyWindow(editor);
        }
    }
}

static BOOL TableRtfHas(HWND editor, const char *word, int times)
{
    static char rtf[20000];
    CHARRANGE keep, all = { 0, -1 };
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&keep);
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&all);
    RtfSink sink = { rtf, 0, sizeof(rtf) };
    EDITSTREAM stream = { 0 };
    stream.dwCookie = (DWORD_PTR)&sink;
    stream.pfnCallback = ToSink;
    SendMessageW(editor, EM_STREAMOUT, SF_RTF, (LPARAM)&stream);
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&keep);
    int found = 0;
    for (const char *p = strstr(rtf, word); p; p = strstr(p + 1, word)) ++found;
    if (found != times) printf("  %s: %d, not %d\n%s\n", word, found, times, rtf);
    return found == times;
}

/* Putting a table in with the cursor inside one makes a second table under it, never one within a cell. */
static void TestNoNesting(void)
{
    HWND editor = NewEditor();
    CHECK(editor != NULL);
    if (!editor) return;
    static const WCHAR *const texts[] = { L"a", L"b", L"c", L"d" };
    TableData data = { 0 };
    MakeData(&data, 2, 2, texts);
    CHECK(TableInsertData(editor, &data, FALSE));
    for (int i = 0; i < 3; ++i) CHECK(Seek(editor, 0, 1) && TableInsertData(editor, &data, FALSE));
    /* with everything selected (a table and text): it must come back, and without nesting */
    CHARRANGE all = { 0, -1 };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&all);
    CHECK(TableInsertData(editor, &data, FALSE));
    SendMessageW(editor, WM_SETTEXT, 0, (LPARAM)L"first line\rsecond");
    CHARRANGE line = { 0, 11 };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&line);
    CHECK(TableInsertData(editor, &data, FALSE));
    for (int i = 0; i < 3; ++i) CHECK(Seek(editor, 0, 1) && TableInsertData(editor, &data, FALSE));
    TableFree(&data);
    CHECK(TableRtfHas(editor, "\\itap2", 0));
    CHECK(TableRtfHas(editor, "\\nestrow", 0));
    CHECK(TableRtfHas(editor, "\\row", 8));
    DestroyWindow(editor);
}

/* A new empty table (Insert > Table): the asked rows and columns, none inside another. */
static void TestEmptyTable(void)
{
    HWND editor = NewEditor();
    CHECK(editor != NULL);
    if (!editor) return;
    TableData empty = { 0 };
    empty.rows = 6;
    empty.cols = 7;
    CHECK(TableInsertData(editor, &empty, FALSE));
    CHECK(TableRtfHas(editor, "\\row", 6));
    CHECK(TableRtfHas(editor, "\\nestrow", 0));
    int rows = 0, cols = 0;
    CHECK(TableAt(editor, CaretAt(editor), NULL, NULL, NULL, NULL, &rows, &cols));
    CHECK(rows == 6 && cols == 7);

    /* a second one, asked for from inside the first: a table of its own, with the cursor in it */
    TableData second = { 0 };
    second.rows = 5;
    second.cols = 1;
    CHECK(TableInsertData(editor, &second, FALSE));
    rows = cols = 0;
    LONG start = 0;
    CHECK(TableAt(editor, CaretAt(editor), &start, NULL, NULL, NULL, &rows, &cols));
    CHECK(rows == 5 && cols == 1);
    /* and one asked for on the empty line between the two keeps apart from both */
    CHARRANGE between = { start - 1, start - 1 };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&between);
    second.rows = 2;
    second.cols = 3;
    CHECK(TableInsertData(editor, &second, FALSE));
    rows = cols = 0;
    CHECK(TableAt(editor, CaretAt(editor), NULL, NULL, NULL, NULL, &rows, &cols));
    CHECK(rows == 2 && cols == 3);
    CHECK(TableRtfHas(editor, "\\row", 13));
    /* all three are still tables of their own */
    CHECK(TableAt(editor, 1, NULL, NULL, NULL, NULL, &rows, &cols) && rows == 6 && cols == 7);
    CHARRANGE last = { 0x7FFFFFFF, 0x7FFFFFFF };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&last);
    LONG at = CaretAt(editor);
    while (at > 0 && !TableAt(editor, at, NULL, NULL, NULL, NULL, &rows, &cols)) --at;
    CHECK(rows == 5 && cols == 1);
    DestroyWindow(editor);
}

/* As done by hand: a table after a title, typing in its first cells, then another one asked for from there. */
static void TestSecondTable(void)
{
    HWND editor = NewEditor();
    CHECK(editor != NULL);
    if (!editor) return;
    SendMessageW(editor, WM_SETTEXT, 0, (LPARAM)L"Title");
    CHARRANGE last = { 0x7FFFFFFF, 0x7FFFFFFF };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&last);
    TableData data = { 0 };
    data.rows = 6;
    data.cols = 7;
    CHECK(TableInsertData(editor, &data, FALSE));
    SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)L"a");
    CHECK(Seek(editor, 0, 3));
    data.rows = 5;
    data.cols = 1;
    CHECK(TableInsertData(editor, &data, FALSE));
    int rows = 0, cols = 0;
    LONG start = 0;
    CHECK(TableAt(editor, CaretAt(editor), &start, NULL, NULL, NULL, &rows, &cols) && rows == 5 && cols == 1);
    DestroyWindow(editor);
}

/* Merging in the four directions, and unmerging the ones above and below. */
static void TestMergeDirections(void)
{
    HWND editor = NewEditor();
    CHECK(editor != NULL);
    if (!editor) return;
    static const WCHAR *const texts[] = { L"a", L"b", L"c", L"d", L"e", L"f", L"g", L"h", L"i" };
    TableData data = { 0 };
    MakeData(&data, 3, 3, texts);
    CHECK(TableInsertData(editor, &data, FALSE));
    TableFree(&data);
    int rows = 0, cols = 0;
    TableData read = { 0 };
    CHECK(Seek(editor, 1, 1) && TableEdit(editor, TABLE_MERGE_UP));
    CHECK(TableRtfHas(editor, "\\clvmgf", 1) && TableRtfHas(editor, "\\clvmrg", 1));
    CHECK(TableRead(editor, CaretAt(editor), &read) && Same(&read, 1, 1, L"") && Same(&read, 1, 2, L"f"));
    CHECK(wcsstr(TableCell(&read, 0, 1), L"b") && wcsstr(TableCell(&read, 0, 1), L"e"));
    TableFree(&read);
    CHECK(Seek(editor, 0, 1) && TableEdit(editor, TABLE_MERGE_DOWN));      /* the block grows by one */
    CHECK(TableRtfHas(editor, "\\clvmgf", 1) && TableRtfHas(editor, "\\clvmrg", 2));
    CHECK(TableRead(editor, CaretAt(editor), &read) && Same(&read, 2, 1, L"") && Same(&read, 2, 2, L"i"));
    CHECK(wcsstr(TableCell(&read, 0, 1), L"h") != NULL);
    TableFree(&read);
    CHECK(Seek(editor, 0, 0) && !TableEdit(editor, TABLE_MERGE_UP));       /* nothing above the first row */
    CHECK(!TableEdit(editor, TABLE_UNMERGE));
    CHECK(Seek(editor, 0, 0) && TableEdit(editor, TABLE_ROW_BELOW));       /* a row inside the block joins it */
    CHECK(TableRtfHas(editor, "\\clvmrg", 3));
    CHECK(Seek(editor, 0, 0) && TableEdit(editor, TABLE_DELETE_ROW));      /* the block starts one row down */
    CHECK(TableRtfHas(editor, "\\clvmgf", 1) && TableRtfHas(editor, "\\clvmrg", 2));
    /* the block's words were in the deleted row: they are in the row that now starts it, once */
    CHECK(TableRead(editor, CaretAt(editor), &read) && read.rows == 3 && read.cols == 3);
    CHECK(wcsstr(TableCell(&read, 0, 1), L"b") && wcsstr(TableCell(&read, 0, 1), L"e") &&
          wcsstr(TableCell(&read, 0, 1), L"h"));
    CHECK(Same(&read, 1, 1, L"") && Same(&read, 2, 1, L""));
    CHECK(Same(&read, 1, 0, L"d") && Same(&read, 1, 2, L"f") && Same(&read, 2, 0, L"g") && Same(&read, 2, 2, L"i"));
    TableFree(&read);
    CHECK(Seek(editor, 0, 1) && TableEdit(editor, TABLE_UNMERGE));
    CHECK(TableRtfHas(editor, "\\clvmgf", 0) && TableRtfHas(editor, "\\clvmrg", 0));
    CHECK(Seek(editor, 1, 1) && TableEdit(editor, TABLE_MERGE_LEFT));
    CHECK(TableAt(editor, CaretAt(editor), NULL, NULL, NULL, NULL, &rows, &cols) && rows == 3 && cols == 2);
    CHECK(Seek(editor, 2, 0) && !TableEdit(editor, TABLE_MERGE_UP));       /* the cell above is wider */
    DestroyWindow(editor);
}
/* Deleting the row that holds a merged block's words, in a block of two rows. */
static void TestDeleteTopOfBlock(void)
{
    HWND editor = NewEditor();
    CHECK(editor != NULL);
    if (!editor) return;
    static const WCHAR *const texts[] = { L"a", L"one\ntwo", L"c", L"three", L"e", L"f" };
    TableData data = { 0 };
    MakeData(&data, 3, 2, texts);
    CHECK(TableInsertData(editor, &data, FALSE));
    TableFree(&data);
    TableData read = { 0 };
    CHECK(Seek(editor, 0, 1) && TableEdit(editor, TABLE_MERGE_DOWN));
    CHECK(Seek(editor, 0, 0) && TableEdit(editor, TABLE_DELETE_ROW));
    CHECK(TableRead(editor, CaretAt(editor), &read) && read.rows == 2 && read.cols == 2);
    CHECK(wcsstr(TableCell(&read, 0, 1), L"one") && wcsstr(TableCell(&read, 0, 1), L"two") &&
          wcsstr(TableCell(&read, 0, 1), L"three"));
    CHECK(Same(&read, 0, 0, L"c") && Same(&read, 1, 0, L"e") && Same(&read, 1, 1, L"f"));
    TableFree(&read);
    DestroyWindow(editor);
}

/* The moved words keep their look, and no other cell takes it. */
static void TestDeleteTopKeepsAll(void)
{
    HWND editor = NewEditor();
    CHECK(editor != NULL);
    if (!editor) return;
    static const WCHAR *const texts[] = { L"a", L"top", L"c", L"", L"e", L"f" };
    TableData data = { 0 };
    MakeData(&data, 3, 2, texts);
    CHECK(TableInsertData(editor, &data, FALSE));
    TableFree(&data);
    TableData read = { 0 };
    CHECK(Seek(editor, 0, 1) && TableEdit(editor, TABLE_MERGE_DOWN));
    CHECK(Seek(editor, 0, 1));
    CHARRANGE word;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&word);
    word.cpMax = word.cpMin + 3; /* "top" */
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&word);
    PARAFORMAT2 para = { 0 };
    para.cbSize = sizeof(para);
    para.dwMask = PFM_ALIGNMENT;
    para.wAlignment = PFA_CENTER;
    CHECK(SendMessageW(editor, EM_SETPARAFORMAT, 0, (LPARAM)&para));
    CHARFORMAT2W bold = { 0 };
    bold.cbSize = sizeof(bold);
    bold.dwMask = CFM_BOLD;
    bold.dwEffects = CFE_BOLD;
    CHECK(SendMessageW(editor, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&bold));
    CHECK(Seek(editor, 0, 0) && TableEdit(editor, TABLE_DELETE_ROW));
    CHECK(TableRead(editor, CaretAt(editor), &read) && read.rows == 2 && read.cols == 2);
    CHECK(wcsstr(TableCell(&read, 0, 1), L"top") != NULL);
    CHECK(Same(&read, 0, 0, L"c") && Same(&read, 1, 0, L"e") && Same(&read, 1, 1, L"f"));
    TableFree(&read);
    for (int row = 0; row < 2; ++row) {
        for (int col = 0; col < 2; ++col) {
            CHECK(Seek(editor, row, col));
            SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&word);
            word.cpMax = word.cpMin + 1;
            SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&word);
            para.dwMask = PFM_ALIGNMENT;
            SendMessageW(editor, EM_GETPARAFORMAT, 0, (LPARAM)&para);
            bold.dwMask = CFM_BOLD;
            SendMessageW(editor, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&bold);
            const BOOL moved = row == 0 && col == 1;
            CHECK((para.wAlignment == PFA_CENTER) == moved);
            CHECK(((bold.dwEffects & CFE_BOLD) != 0) == moved);
        }
    }
    DestroyWindow(editor);
}

/* A top row centred all through: the control then says so once, for the first cell only. */
static void TestDeleteTopOfCentredRow(void)
{
    HWND editor = NewEditor();
    CHECK(editor != NULL);
    if (!editor) return;
    static const WCHAR *const texts[] = { L"a", L"top", L"c", L"", L"e", L"f" };
    TableData data = { 0 };
    MakeData(&data, 3, 2, texts);
    CHECK(TableInsertData(editor, &data, FALSE));
    TableFree(&data);
    CHECK(Seek(editor, 0, 1) && TableEdit(editor, TABLE_MERGE_DOWN));
    PARAFORMAT2 para = { 0 };
    para.cbSize = sizeof(para);
    para.dwMask = PFM_ALIGNMENT;
    para.wAlignment = PFA_CENTER;
    for (int col = 0; col < 2; ++col) {
        CHECK(Seek(editor, 0, col) && SendMessageW(editor, EM_SETPARAFORMAT, 0, (LPARAM)&para));
    }
    CHECK(Seek(editor, 0, 0) && TableEdit(editor, TABLE_DELETE_ROW));
    CHECK(Seek(editor, 0, 1));
    para.wAlignment = 0;
    SendMessageW(editor, EM_GETPARAFORMAT, 0, (LPARAM)&para);
    CHECK(para.wAlignment == PFA_CENTER);
    CHECK(Seek(editor, 1, 1));
    SendMessageW(editor, EM_GETPARAFORMAT, 0, (LPARAM)&para);
    CHECK(para.wAlignment != PFA_CENTER);
    DestroyWindow(editor);
}

/* The OneNote-style commands: select, merge and delete what is selected, split, sort, header row, borders. */
static void TestMenuCommands(void)
{
    HWND editor = NewEditor();
    CHECK(editor != NULL);
    if (!editor) return;
    static const WCHAR *const texts[] = { L"Name", L"Qty", L"x", L"pear", L"10", L"p", L"apple", L"9", L"a", L"", L"1", L"e" };
    TableData data = { 0 };
    MakeData(&data, 4, 3, texts);
    CHECK(TableInsertData(editor, &data, TRUE));
    TableFree(&data);
    int rows = 0, cols = 0, r0 = 0, c0 = 0, r1 = 0, c1 = 0;
    TableData read = { 0 };
    CHECK(Seek(editor, 1, 1) && TableHasHeader(editor));
    CHECK(TableSort(editor, FALSE, FALSE) == TRUE);                         /* by Qty: 1, 9, 10 */
    CHECK(TableRead(editor, CaretAt(editor), &read) && Same(&read, 0, 1, L"Qty") && Same(&read, 1, 1, L"1"));
    CHECK(Same(&read, 2, 0, L"apple") && Same(&read, 3, 0, L"pear") && Same(&read, 1, 2, L"e"));
    TableFree(&read);
    CHECK(TableHasHeader(editor) && TableRtfHas(editor, "\\nestrow", 0));
    CHECK(Seek(editor, 1, 0) && TableSort(editor, TRUE, FALSE));            /* by Name: the empty one stays last */
    CHECK(TableRead(editor, CaretAt(editor), &read) && Same(&read, 1, 0, L"pear") && Same(&read, 2, 0, L"apple") &&
          Same(&read, 3, 1, L"1"));
    TableFree(&read);
    CHECK(TableToggleHeader(editor) && !TableHasHeader(editor));
    CHECK(TableToggleHeader(editor) && TableHasHeader(editor));
    CHECK(!TableBordersHidden(editor));
    CHECK(TableStyle(editor, TABLE_STYLE_BORDER_WIDTH, 0, 0) && TableBordersHidden(editor));
    CHECK(TableStyle(editor, TABLE_STYLE_BORDER_WIDTH, 0, 15) && !TableBordersHidden(editor));
    CHECK(Seek(editor, 1, 1) && TableEdit(editor, TABLE_SELECT_CELL));
    CHECK(TableSelected(editor, &r0, &c0, &r1, &c1) && r0 == 1 && r1 == 1 && c0 == 1 && c1 == 1);
    CHECK(Seek(editor, 2, 1) && TableEdit(editor, TABLE_SELECT_ROW));
    CHECK(TableSelected(editor, &r0, &c0, &r1, &c1) && r0 == 2 && r1 == 2 && c0 == 0 && c1 == 2);
    CHECK(TableMergeSelected(editor));
    CHECK(TableAt(editor, CaretAt(editor), NULL, NULL, NULL, NULL, &rows, &cols) && rows == 4 && cols == 1);
    CHECK(TableEdit(editor, TABLE_SPLIT_BASE + 3));
    CHECK(TableAt(editor, CaretAt(editor), NULL, NULL, NULL, NULL, &rows, &cols) && cols == 3);
    CHARRANGE two = { CaretAt(editor), 0 };
    CHECK(Seek(editor, 2, 0));
    two.cpMin = CaretAt(editor);
    CHECK(Seek(editor, 3, 0));
    two.cpMax = CaretAt(editor) + 1;
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&two);
    CHECK(!TableDeleteSelected(editor, TRUE));                              /* whole rows: not "all columns" */
    CHECK(TableDeleteSelected(editor, FALSE));
    CHECK(TableAt(editor, CaretAt(editor), NULL, NULL, NULL, NULL, &rows, &cols) && rows == 2);
    CHARRANGE across;
    CHECK(Seek(editor, 0, 0));
    across.cpMin = CaretAt(editor);
    CHECK(Seek(editor, 0, 1));
    across.cpMax = CaretAt(editor) + 1;
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&across);
    CHECK(TableDeleteSelected(editor, TRUE));
    CHECK(TableAt(editor, CaretAt(editor), NULL, NULL, NULL, NULL, &rows, &cols) && rows == 2 && cols == 1);
    DestroyWindow(editor);
}
static void TestStyles(void)
{
    HWND editor = NewEditor();
    CHECK(editor != NULL);
    if (!editor) return;
    static const WCHAR *const texts[] = { L"a", L"b", L"c", L"d" };
    TableData data = { 0 };
    MakeData(&data, 2, 2, texts);
    CHECK(TableInsertData(editor, &data, FALSE));
    TableFree(&data);

    CHECK(Seek(editor, 0, 1) && TableStyle(editor, TABLE_STYLE_FILL, RGB(255, 0, 0), 0));
    CHECK(TableRtfHas(editor, "\\clcbpat", 1));
    CHECK(TableStyle(editor, TABLE_STYLE_BORDER_COLOR, RGB(0, 0, 255), 0));
    CHECK(TableRtfHas(editor, "\\clcbpat", 1));
    CHECK(TableRtfHas(editor, "\\red0\\green0\\blue255", 1));
    CHECK(TableStyle(editor, TABLE_STYLE_BORDER_WIDTH, 0, 60));
    CHECK(TableRtfHas(editor, "\\brdrw60", 16));
    CHECK(TableStyle(editor, TABLE_STYLE_BORDER_WIDTH, 0, 0));
    CHECK(TableRtfHas(editor, "\\brdrw", 0));
    CHECK(Seek(editor, 0, 1) && TableStyle(editor, TABLE_STYLE_FILL, CLR_NONE, 0));
    CHECK(TableRtfHas(editor, "\\clcbpat", 0));
    TableData read = { 0 };
    CHECK(TableRead(editor, CaretAt(editor), &read));
    CHECK(Same(&read, 0, 0, L"a") && Same(&read, 1, 1, L"d"));
    TableFree(&read);
    DestroyWindow(editor);
}

/* A table like the one the Insert > Table menu makes (empty cells) in a note with text above it, with the
 * cursor somewhere else: delete a row, then a column, then more of both. */
static void TestEmptyTableInNote(void)
{
    HWND editor = NewEditor();
    CHECK(editor != NULL);
    if (!editor) return;
    WCHAR lines[200] = L"";
    for (int i = 1; i <= 14; ++i) {
        WCHAR one[16];
        swprintf_s(one, _countof(one), L"t%d\r", i);
        wcscat_s(lines, _countof(lines), one);
    }
    SendMessageW(editor, EM_REPLACESEL, FALSE, (LPARAM)lines);
    /* the table the Insert > Table menu makes: the control builds an empty one itself */
    TABLEROWPARMS row = { 0 };
    row.cbRow = (BYTE)sizeof(row);
    row.cbCell = (BYTE)sizeof(TABLECELLPARMS);
    row.cCell = 4;
    row.cRow = 6;
    row.dxCellMargin = 80;
    row.cpStartRow = -1;
    row.fIdentCells = 1;
    TABLECELLPARMS cell = { 0 };
    cell.dxWidth = 2000;
    cell.dxBrdrLeft = cell.dyBrdrTop = cell.dxBrdrRight = cell.dyBrdrBottom = 15;
    cell.crBrdrLeft = cell.crBrdrTop = cell.crBrdrRight = cell.crBrdrBottom = RGB(150, 150, 150);
    cell.crBackPat = cell.crForePat = (COLORREF)-9999997;
    CHECK(SendMessageW(editor, EM_INSERTTABLE, (WPARAM)&row, (LPARAM)&cell) == S_OK);
    {
        LONG probe = -1;
        for (LONG at = 0; at < 400 && probe < 0; ++at)
            if (TableAt(editor, at, NULL, NULL, NULL, NULL, NULL, NULL)) probe = at;
        CHECK(probe >= 0);
        Caret(editor, probe + 2);
        CHECK(TableAt(editor, CaretAt(editor), NULL, NULL, NULL, NULL, NULL, NULL));
    }

    LONG start = 0;
    int rows = 0, cols = 0;
    CHECK(TableAt(editor, CaretAt(editor), &start, NULL, NULL, NULL, &rows, &cols));
    CHECK(rows == 6 && cols == 4);
    for (int step = 0; step < 3; ++step) {
        /* put the cursor in the middle of the table, as a click there would */
        TableAt(editor, start + 2, NULL, NULL, NULL, NULL, &rows, &cols);
        LONG cell = -1;
        {
            TableData probe = { 0 };
            (void)probe;
        }
        Caret(editor, start + 2);
        CHECK(TableEdit(editor, TABLE_DELETE_ROW));
        int now = 0;
        CHECK(TableAt(editor, CaretAt(editor), NULL, NULL, NULL, NULL, &now, NULL) && now == rows - 1);
        (void)cell;
    }
    CHECK(TableAt(editor, CaretAt(editor), &start, NULL, NULL, NULL, &rows, &cols) && rows == 3);
    for (int step = 0; step < 3; ++step) {
        Caret(editor, start + 2);
        CHECK(TableEdit(editor, TABLE_DELETE_COL));
        int now = 0;
        CHECK(TableAt(editor, CaretAt(editor), NULL, NULL, NULL, NULL, NULL, &now) && now == 3 - step);
    }
    DestroyWindow(editor);
}

typedef struct { char *data; size_t length, at; } Blob;
static DWORD CALLBACK BlobOut(DWORD_PTR cookie, LPBYTE buffer, LONG count, LONG *done)
{
    Blob *b = (Blob *)cookie;
    b->data = (char *)realloc(b->data, b->length + (size_t)count);
    memcpy(b->data + b->length, buffer, (size_t)count);
    b->length += (size_t)count;
    *done = count;
    return 0;
}
static DWORD CALLBACK BlobIn(DWORD_PTR cookie, LPBYTE buffer, LONG count, LONG *done)
{
    Blob *b = (Blob *)cookie;
    size_t n = b->length - b->at < (size_t)count ? b->length - b->at : (size_t)count;
    memcpy(buffer, b->data + b->at, n);
    b->at += n;
    *done = (LONG)n;
    return 0;
}

/* The notebook page edits a table in a second, hidden copy of the note: the page's RTF is copied there, the
 * command runs, and the result is copied back. The table must survive both copies. */
static void TestTableAcrossCopies(void)
{
    HWND a = NewEditor(), b = NewEditor();
    CHECK(a && b);
    if (!a || !b) return;
    SendMessageW(a, EM_REPLACESEL, FALSE, (LPARAM)L"t1\rt2\rt3\r");
    TABLEROWPARMS row = { 0 };
    row.cbRow = (BYTE)sizeof(row);
    row.cbCell = (BYTE)sizeof(TABLECELLPARMS);
    row.cCell = 3;
    row.cRow = 4;
    row.dxCellMargin = 80;
    row.cpStartRow = -1;
    row.fIdentCells = 1;
    TABLECELLPARMS cell = { 0 };
    cell.dxWidth = 2000;
    cell.dxBrdrLeft = cell.dyBrdrTop = cell.dxBrdrRight = cell.dyBrdrBottom = 15;
    cell.crBackPat = cell.crForePat = (COLORREF)-9999997;
    CHECK(SendMessageW(a, EM_INSERTTABLE, (WPARAM)&row, (LPARAM)&cell) == S_OK);
    LONG probe = -1;
    for (LONG at = 0; at < 200 && probe < 0; ++at)
        if (TableAt(a, at, NULL, NULL, NULL, NULL, NULL, NULL)) probe = at;
    CHECK(probe >= 0);
    LONG start = 0;
    int rows = 0, cols = 0;
    CHECK(TableAt(a, probe + 2, &start, NULL, NULL, NULL, &rows, &cols) && rows == 4 && cols == 3);

    Blob blob = { 0 };
    EDITSTREAM out = { 0 };
    out.dwCookie = (DWORD_PTR)&blob;
    out.pfnCallback = BlobOut;
    SendMessageW(a, EM_STREAMOUT, SF_RTF, (LPARAM)&out);
    EDITSTREAM in = { 0 };
    in.dwCookie = (DWORD_PTR)&blob;
    in.pfnCallback = BlobIn;
    SendMessageW(b, EM_STREAMIN, SF_RTF, (LPARAM)&in);
    int brows = 0, bcols = 0;
    CHECK(TableAt(b, probe + 2, NULL, NULL, NULL, NULL, &brows, &bcols));
    CHECK(brows == 4 && bcols == 3);
    Caret(b, probe + 2);
    CHECK(TableEdit(b, TABLE_DELETE_ROW));
    CHECK(TableAt(b, CaretAt(b), NULL, NULL, NULL, NULL, &brows, NULL) && brows == 3);
    free(blob.data);
    DestroyWindow(a);
    DestroyWindow(b);
}

/* Excel's HTML for a sheet with a title over four columns and cells spanning several rows. */
static void TestExcelHtml(void)
{
    static const char html[] =
        "<html><head><style><!--td{color:black;font-weight:400;}\r\n.xl65{font-weight:700;text-align:center;"
        "background:#FBE2D5;}\r\n.xl66{font-weight:700;background:gray;}-->\r\n</style></head><body>"
        "<table><!--StartFragment--><col width=64><col width=171><col width=130><col width=147>"
        "<tr><td colspan=4 class=xl65>TEAM CONTACTS&nbsp;</td></tr>"
        "<tr><td rowspan=4 class=xl66>&nbsp;</td><td rowspan=2 class=xl66>Ops Team</td><td class=xl66>Phone</td><td>123</td></tr>"
        "<tr><td class=xl66>Email</td><td>a@b.c</td></tr>"
        "<tr><td rowspan=2 class=xl66>Manager</td><td>Phone</td><td>456 &amp; co</td></tr>"
        "<tr><td>Email</td><td>d@e.f</td></tr><!--EndFragment--></table></body></html>";
    HWND editor = NewEditor();
    CHECK(editor != NULL);
    if (!editor) return;
    CHECK(ExcelPasteInsertHtml(editor, html, sizeof(html) - 1) == EXCEL_PASTE_INSERTED);
    LONG at = -1;
    for (LONG cp = 0; cp < 200 && at < 0; ++cp)
        if (TableAt(editor, cp, NULL, NULL, NULL, NULL, NULL, NULL)) at = cp;
    int rows = 0, cols = 0;
    CHECK(at >= 0 && TableAt(editor, at, NULL, NULL, NULL, NULL, &rows, &cols));
    CHECK(rows == 5 && cols == 4);
    CHECK(TableHasMerges(editor, at));
    { CHARRANGE in_table = { at, at }; SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&in_table); }
    CHECK(TableFitWidth(editor, 4000));  /* a merged table can be resized */
    {
        Blob narrow = { 0 };
        EDITSTREAM o2 = { 0 };
        o2.dwCookie = (DWORD_PTR)&narrow;
        o2.pfnCallback = BlobOut;
        SendMessageW(editor, EM_STREAMOUT, SF_RTF, (LPARAM)&o2);
        narrow.data = (char *)realloc(narrow.data, narrow.length + 1);
        narrow.data[narrow.length] = 0;
        long far_edge = 0;
        for (const char *p = narrow.data; (p = strstr(p, "\\cellx")) != NULL; p += 6) {
            long v = strtol(p + 6, NULL, 10);
            if (v > far_edge) far_edge = v;
        }
        CHECK(far_edge >= 3900 && far_edge <= 4100);
        CHECK(strstr(narrow.data, "\\clmgf") != NULL && strstr(narrow.data, "TEAM CONTACTS") != NULL);
        free(narrow.data);
    }
    CHECK(TableFitWidth(editor, 8000));
    {
        /* one column edge moves, in every row it appears in; the table's right edge stays */
        Blob b1 = { 0 }, b2 = { 0 };
        EDITSTREAM o3 = { 0 };
        long first = 0x7fffffff, far_edge = 0, first_after = 0x7fffffff, far_after = 0;
        o3.pfnCallback = BlobOut;
        o3.dwCookie = (DWORD_PTR)&b1;
        SendMessageW(editor, EM_STREAMOUT, SF_RTF, (LPARAM)&o3);
        b1.data = (char *)realloc(b1.data, b1.length + 1);
        b1.data[b1.length] = 0;
        for (const char *p = b1.data; (p = strstr(p, "\\cellx")) != NULL; p += 6) {
            long v = strtol(p + 6, NULL, 10);
            if (v < first) first = v;
            if (v > far_edge) far_edge = v;
        }
        CHECK(TableMoveEdge(editor, at, first, 300));
        o3.dwCookie = (DWORD_PTR)&b2;
        SendMessageW(editor, EM_STREAMOUT, SF_RTF, (LPARAM)&o3);
        b2.data = (char *)realloc(b2.data, b2.length + 1);
        b2.data[b2.length] = 0;
        for (const char *p = b2.data; (p = strstr(p, "\\cellx")) != NULL; p += 6) {
            long v = strtol(p + 6, NULL, 10);
            if (v < first_after) first_after = v;
            if (v > far_after) far_after = v;
        }
        CHECK(first_after == first + 300);
        CHECK(far_after == far_edge);
        CHECK(strstr(b2.data, "\\clmgf") != NULL && strstr(b2.data, "TEAM CONTACTS") != NULL);
        free(b1.data);
        free(b2.data);
    }
    /* the text and the merges are still in the control: stream it out again */
    Blob blob = { 0 };
    EDITSTREAM out = { 0 };
    out.dwCookie = (DWORD_PTR)&blob;
    out.pfnCallback = BlobOut;
    SendMessageW(editor, EM_STREAMOUT, SF_RTF, (LPARAM)&out);
    blob.data = (char *)realloc(blob.data, blob.length + 1);
    blob.data[blob.length] = 0;
    CHECK(strstr(blob.data, "TEAM CONTACTS") && strstr(blob.data, "Ops Team") && strstr(blob.data, "456 & co"));
    CHECK(strstr(blob.data, "\\clmgf") != NULL);
    CHECK(strstr(blob.data, "\\clvmgf") != NULL);
    CHECK(strstr(blob.data, "\\clvmrg") != NULL);
    CHECK(strstr(blob.data, "\\clcbpat") != NULL);
    free(blob.data);
    DestroyWindow(editor);
}

/* A table as OneNote puts it on the clipboard: styles on the cells, paragraphs and bold text inside them. */
static void TestOneNoteHtml(void)
{
    static const char html[] =
        "<html><body><table border=1 cellspacing=0><tr>"
        "<td style='background-color:#FFD966;width:120px'><p style='margin:0'><span style='font-weight:bold'>Name</span></p></td>"
        "<td colspan=2 style='background-color:#C6E0B4'><p>Phone</p><p>Mobile</p></td></tr>"
        "<tr><td><p>Ann</p></td><td><p><span style='color:#FF0000'>123</span></p></td><td><p>456</p></td></tr>"
        "</table></body></html>";
    HWND editor = NewEditor();
    CHECK(editor != NULL);
    if (!editor) return;
    CHECK(ExcelPasteInsertHtml(editor, html, sizeof(html) - 1) == EXCEL_PASTE_INSERTED);
    Blob blob = { 0 };
    EDITSTREAM out = { 0 };
    out.dwCookie = (DWORD_PTR)&blob;
    out.pfnCallback = BlobOut;
    SendMessageW(editor, EM_STREAMOUT, SF_RTF, (LPARAM)&out);
    blob.data = (char *)realloc(blob.data, blob.length + 1);
    blob.data[blob.length] = 0;
    CHECK(strstr(blob.data, "Name") && strstr(blob.data, "Phone") && strstr(blob.data, "Mobile"));
    CHECK(strstr(blob.data, "\\clmgf") != NULL);                       /* the merged header */
    CHECK(strstr(blob.data, "\\red255\\green217\\blue102") != NULL);   /* #FFD966 */
    CHECK(strstr(blob.data, "\\b ") != NULL || strstr(blob.data, "\\b\\") != NULL); /* bold */
    CHECK(strstr(blob.data, "\\red255\\green0\\blue0") != NULL);       /* the red number */
    /* the table is as wide as the page, not squeezed into tall narrow columns */
    long widest = 0;
    for (const char *at = blob.data; (at = strstr(at, "\\cellx")) != NULL; at += 6) {
        long edge = strtol(at + 6, NULL, 10);
        if (edge > widest) widest = edge;
    }
    CHECK(widest >= 6000);
    free(blob.data);
    DestroyWindow(editor);

    /* spans far past the limit, in a cell that is not the first: their sum must not wrap around */
    static const char huge[] =
        "<html><body><table><tr><td>a</td><td colspan=2147483647 rowspan=2147483647>b</td></tr>"
        "<tr><td>c</td></tr></table></body></html>";
    editor = NewEditor();
    CHECK(editor != NULL);
    if (!editor) return;
    CHECK(ExcelPasteInsertHtml(editor, huge, sizeof(huge) - 1) == EXCEL_PASTE_INSERTED);
    DestroyWindow(editor);
}

/* Cells copied from Excel, as the clipboard's text gives them. */
static void TestExcelPaste(void)
{
    TableData read = { 0 };
    HWND editor = NewEditor();
    CHECK(editor != NULL);
    if (!editor) return;

    /* a title over two columns: Excel gives the covered cell as an empty one */
    const WCHAR *merged = L"Report\t\r\nName\tQty\r\nPears\t3\r\n";
    CHECK(ExcelPasteInsertText(editor, merged, wcslen(merged), TRUE) == EXCEL_PASTE_INSERTED);
    LONG at = -1;
    for (LONG cp = 0; cp < 100 && at < 0; ++cp)
        if (TableAt(editor, cp, NULL, NULL, NULL, NULL, NULL, NULL)) at = cp;
    CHECK(at >= 0 && TableRead(editor, at, &read));
    CHECK(read.rows == 3 && read.cols == 2);
    CHECK(Same(&read, 0, 0, L"Report") && Same(&read, 0, 1, L"") && Same(&read, 2, 1, L"3"));
    TableFree(&read);

    /* a title line with no tab at all (a single cell above two or more) */
    SetWindowTextW(editor, L"");
    const WCHAR *single = L"Report\r\nName\tQty\r\nPears\t3";
    CHECK(ExcelPasteInsertText(editor, single, wcslen(single), TRUE) == EXCEL_PASTE_INSERTED);
    at = -1;
    for (LONG cp = 0; cp < 100 && at < 0; ++cp)
        if (TableAt(editor, cp, NULL, NULL, NULL, NULL, NULL, NULL)) at = cp;
    CHECK(at >= 0 && TableRead(editor, at, &read));
    CHECK(read.rows == 3 && read.cols == 2 && Same(&read, 0, 0, L"Report") && Same(&read, 1, 1, L"Qty"));
    TableFree(&read);
    /* ...and the pasted table can be edited */
    Caret(editor, at + 2);
    CHECK(TableEdit(editor, TABLE_DELETE_ROW));
    CHECK(TableAt(editor, CaretAt(editor), NULL, NULL, NULL, NULL, &(int){ 0 }, NULL));

    /* every line starts with a tab: no blank column on the left */
    SetWindowTextW(editor, L"");
    const WCHAR *leading = L"\tName\tQty\r\n\tPears\t3\r\n";
    CHECK(ExcelPasteInsertText(editor, leading, wcslen(leading), TRUE) == EXCEL_PASTE_INSERTED);
    at = -1;
    for (LONG cp = 0; cp < 100 && at < 0; ++cp)
        if (TableAt(editor, cp, NULL, NULL, NULL, NULL, NULL, NULL)) at = cp;
    CHECK(at >= 0 && TableRead(editor, at, &read));
    CHECK(read.rows == 2 && read.cols == 2 && Same(&read, 0, 0, L"Name") && Same(&read, 1, 0, L"Pears"));
    TableFree(&read);

    /* not from Excel: paragraphs around a table stay as they are, and plain text is no table */
    SetWindowTextW(editor, L"");
    CHECK(ExcelPasteInsertText(editor, single, wcslen(single), FALSE) == EXCEL_PASTE_NOT_TABLE);
    const WCHAR *prose = L"just some words\r\nand more";
    CHECK(ExcelPasteInsertText(editor, prose, wcslen(prose), TRUE) == EXCEL_PASTE_NOT_TABLE);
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

static BOOL Shows(double value, const WCHAR *code, const WCHAR *expected)
{
    WCHAR out[100] = L"";
    BOOL ok = TableFormatNumber(value, code, L".", L",", out, _countof(out)) && wcscmp(out, expected) == 0;
    if (!ok) wprintf(L"  format %s: got \"%s\"\n", code, out);
    return ok;
}

static void TestNumberFormats(void)
{
    CHECK(Shows(1250, L"\"\u00A3\"#,##0.00", L"\u00A31,250.00"));
    CHECK(Shows(-1250, L"[$\u00A3-809]#,##0.00", L"-\u00A31,250.00"));
    CHECK(Shows(0.625, L"0.00%", L"62.50%"));
    CHECK(Shows(0.37500000000000006, L"0%", L"38%"));
    CHECK(Shows(1234567.5, L"#,##0.00", L"1,234,567.50"));
    CHECK(Shows(-5, L"#,##0;(#,##0)", L"(5)"));
    CHECK(Shows(2500000, L"#,##0.0,,\"M\"", L"2.5M"));
    CHECK(Shows(7, L"000", L"007"));
    CHECK(Shows(2.5, L"#.##", L"2.5"));
    CHECK(Shows(0, L"_-\u00A3* #,##0.00_-;-\u00A3* #,##0.00_-;_-\u00A3* \"-\"??_-;_-@_-", L"\u00A3-"));
    WCHAR out[50];
    CHECK(!TableFormatNumber(1.5, L"General", L".", L",", out, _countof(out)));
    CHECK(!TableFormatNumber(1.5, L"# ?/?", L".", L",", out, _countof(out)));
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
    TestEmptyTableInNote();
    TestTableAcrossCopies();
    TestExcelPaste();
    TestExcelHtml();
    TestOneNoteHtml();
    TestDelimited();
    TestNumberFormats();
    TestSplitAndMerge();
    TestEmptyNeighbours();
    TestDividerAndPositions();
    TestNoNesting();
    TestEmptyTable();
    TestSecondTable();
    TestMergeDirections();
    TestDeleteTopOfBlock();
    TestDeleteTopKeepsAll();
    TestDeleteTopOfCentredRow();
    TestMenuCommands();
    TestStyles();
    TestFiles();
    *checks = g_checks;
    return g_failed;
}

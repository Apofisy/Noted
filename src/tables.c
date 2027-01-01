/* Tables in a note: see tables.h.
 *
 * In the control a table row is  U+FFF9 CR  cell U+0007  cell U+0007 ...  U+FFFB CR  (the raw text), and in
 * RTF it is  \trowd <row and cell properties, each cell's ending in \cellxN> <cell content \cell>... \row.
 * Rows and columns are added and removed by editing that RTF, so what is in the cells keeps its look. */
#include "tables.h"

#include <ctype.h>
#include <richedit.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define ROW_START 0xFFF9
#define ROW_END 0xFFFB
#define CELL_END 0x0007
#define MAX_ROWS 2000
#define MAX_COLS 63 /* the most cells the control allows in a row */

/* ---- Small helpers --------------------------------------------------------------------------------------- */
typedef struct {
    char *data;
    size_t length;
    size_t capacity;
    BOOL failed;
} Bytes;

static void Put(Bytes *b, const void *data, size_t length)
{
    if (b->failed || !length) return;
    if (b->length + length + 1 > b->capacity) {
        size_t capacity = b->capacity ? b->capacity : 4096;
        while (capacity < b->length + length + 1) capacity *= 2;
        char *grown = (char *)realloc(b->data, capacity);
        if (!grown) {
            b->failed = TRUE;
            return;
        }
        b->data = grown;
        b->capacity = capacity;
    }
    memcpy(b->data + b->length, data, length);
    b->length += length;
    b->data[b->length] = '\0';
}

static void PutS(Bytes *b, const char *text) { Put(b, text, strlen(text)); }

static void PutF(Bytes *b, const char *format, long long value)
{
    char number[48];
    int n = snprintf(number, sizeof(number), format, value);
    if (n > 0) Put(b, number, (size_t)n);
}

/* UTF-8 of a wide string (the caller frees it). */
static char *Utf8(const WCHAR *text, int length)
{
    if (length < 0) length = (int)wcslen(text);
    int size = WideCharToMultiByte(CP_UTF8, 0, text, length, NULL, 0, NULL, NULL);
    char *out = (char *)malloc((size_t)size + 1);
    if (!out) return NULL;
    WideCharToMultiByte(CP_UTF8, 0, text, length, out, size, NULL, NULL);
    out[size] = '\0';
    return out;
}

static WCHAR *Wide(const char *text, int length)
{
    if (length < 0) length = (int)strlen(text);
    int size = MultiByteToWideChar(CP_UTF8, 0, text, length, NULL, 0);
    WCHAR *out = (WCHAR *)malloc(((size_t)size + 1) * sizeof(WCHAR));
    if (!out) return NULL;
    MultiByteToWideChar(CP_UTF8, 0, text, length, out, size);
    out[size] = L'\0';
    return out;
}

void TableFree(TableData *table)
{
    if (!table) return;
    if (table->cells) {
        for (int i = 0; i < table->rows * table->cols; ++i) free(table->cells[i]);
    }
    free(table->cells);
    free(table->merges);
    memset(table, 0, sizeof(*table));
}

const WCHAR *TableCell(const TableData *table, int row, int col)
{
    if (!table || !table->cells || row < 0 || col < 0 || row >= table->rows || col >= table->cols) return L"";
    const WCHAR *text = table->cells[row * table->cols + col];
    return text ? text : L"";
}

/* A grid being filled cell by cell (rows may have different lengths until it is finished). */
typedef struct {
    WCHAR ***rows;   /* rows[r][c] */
    int *lengths;
    int count;
    int capacity;
    int widest;
} Grid;

static BOOL GridSet(Grid *g, int row, int col, WCHAR *text)
{
    if (row >= MAX_ROWS || col >= MAX_COLS) {
        free(text);
        return TRUE; /* too far: left out */
    }
    while (row >= g->count) {
        if (g->count == g->capacity) {
            int capacity = g->capacity ? g->capacity * 2 : 16;
            WCHAR ***rows = (WCHAR ***)realloc(g->rows, (size_t)capacity * sizeof(*rows));
            int *lengths = (int *)realloc(g->lengths, (size_t)capacity * sizeof(int));
            if (rows) g->rows = rows;
            if (lengths) g->lengths = lengths;
            if (!rows || !lengths) {
                free(text);
                return FALSE;
            }
            g->capacity = capacity;
        }
        g->rows[g->count] = NULL;
        g->lengths[g->count] = 0;
        ++g->count;
    }
    if (col >= g->lengths[row]) {
        WCHAR **cells = (WCHAR **)realloc(g->rows[row], (size_t)(col + 1) * sizeof(WCHAR *));
        if (!cells) {
            free(text);
            return FALSE;
        }
        for (int i = g->lengths[row]; i <= col; ++i) cells[i] = NULL;
        g->rows[row] = cells;
        g->lengths[row] = col + 1;
    }
    free(g->rows[row][col]);
    g->rows[row][col] = text;
    if (col + 1 > g->widest) g->widest = col + 1;
    return TRUE;
}

/* The grid as a table: empty rows and columns at the end are dropped. */
static BOOL GridFinish(Grid *g, TableData *table)
{
    memset(table, 0, sizeof(*table));
    int rows = g->count, cols = 0;
    while (rows > 0) {
        BOOL any = FALSE;
        for (int c = 0; c < g->lengths[rows - 1]; ++c) any |= g->rows[rows - 1][c] && g->rows[rows - 1][c][0];
        if (any) break;
        --rows;
    }
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < g->lengths[r]; ++c) {
            if (g->rows[r][c] && g->rows[r][c][0] && c + 1 > cols) cols = c + 1;
        }
    }
    BOOL ok = rows > 0 && cols > 0;
    if (ok) {
        table->cells = (WCHAR **)calloc((size_t)rows * cols, sizeof(WCHAR *));
        ok = table->cells != NULL;
    }
    for (int r = 0; r < g->count; ++r) {
        for (int c = 0; c < g->lengths[r]; ++c) {
            if (ok && r < rows && c < cols) {
                table->cells[r * cols + c] = g->rows[r][c];
            } else {
                free(g->rows[r][c]);
            }
        }
        free(g->rows[r]);
    }
    free(g->rows);
    free(g->lengths);
    memset(g, 0, sizeof(*g));
    if (ok) {
        table->rows = rows;
        table->cols = cols;
    }
    return ok;
}

/* ---- Finding the table in the control ------------------------------------------------------------------- */
static WCHAR *RawText(HWND editor, LONG *length)
{
    GETTEXTLENGTHEX ask = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    LONG n = (LONG)SendMessageW(editor, EM_GETTEXTLENGTHEX, (WPARAM)&ask, 0);
    if (n < 0) n = 0;
    WCHAR *text = (WCHAR *)malloc(((size_t)n + 2) * sizeof(WCHAR));
    if (!text) return NULL;
    GETTEXTEX get = { 0 };
    get.cb = (DWORD)(((size_t)n + 2) * sizeof(WCHAR));
    get.flags = 4; /* GT_RAWTEXT: the table marks as they are */
    get.codepage = 1200;
    LONG got = (LONG)SendMessageW(editor, EM_GETTEXTEX, (WPARAM)&get, (LPARAM)text);
    if (got < 0) got = 0;
    if (got > n + 1) got = n + 1;
    text[got] = L'\0';
    *length = got;
    return text;
}

/* The end (the index of U+FFFB) of the row starting at `start` (the index of U+FFF9), or -1. */
static LONG RowEndFrom(const WCHAR *t, LONG length, LONG start)
{
    int depth = 0;
    for (LONG i = start + 1; i < length; ++i) {
        if (t[i] == ROW_START) {
            ++depth;
        } else if (t[i] == ROW_END) {
            if (depth == 0) return i;
            --depth;
        }
    }
    return -1;
}

/* The start of the row that ends (U+FFFB) at `end`, or -1. */
static LONG RowStartFrom(const WCHAR *t, LONG end)
{
    int depth = 0;
    for (LONG i = end - 1; i >= 0; --i) {
        if (t[i] == ROW_END) {
            ++depth;
        } else if (t[i] == ROW_START) {
            if (depth == 0) return i;
            --depth;
        }
    }
    return -1;
}

typedef struct {
    LONG start, end;   /* the whole table */
    LONG *rows;        /* the start of each row (U+FFF9) */
    int count;
    int row, col;      /* where cp is */
} TableMap;

static void FreeMap(TableMap *map)
{
    free(map->rows);
    memset(map, 0, sizeof(*map));
}

/* The cells of one row: their content runs from starts[i] to ends[i] (the U+0007). Returns how many. */
static int RowCells(const WCHAR *t, LONG length, LONG row_start, LONG *starts, LONG *ends, int capacity)
{
    LONG row_end = RowEndFrom(t, length, row_start);
    if (row_end < 0) return 0;
    int count = 0, depth = 0;
    LONG cell = row_start + 2; /* past U+FFF9 and its CR */
    for (LONG i = cell; i < row_end; ++i) {
        if (t[i] == ROW_START) {
            ++depth;
        } else if (t[i] == ROW_END) {
            --depth;
        } else if (t[i] == CELL_END && depth == 0) {
            if (count < capacity) {
                starts[count] = cell;
                ends[count] = i;
            }
            ++count;
            cell = i + 1;
        }
    }
    return count < capacity ? count : capacity;
}

static BOOL MapTable(const WCHAR *t, LONG length, LONG cp, TableMap *map)
{
    memset(map, 0, sizeof(*map));
    if (cp > length) cp = length;
    /* the row cp is in: back to a U+FFF9 not closed before cp */
    int depth = 0;
    LONG row = -1;
    for (LONG i = cp - 1; i >= 0; --i) {
        if (t[i] == ROW_END) {
            ++depth;
        } else if (t[i] == ROW_START) {
            if (depth == 0) {
                row = i;
                break;
            }
            --depth;
        }
    }
    if (row < 0 && cp < length && t[cp] == ROW_START) row = cp; /* just before a row: that row */
    if (row < 0) return FALSE;
    LONG row_end = RowEndFrom(t, length, row);
    if (row_end < 0 || cp > row_end) return FALSE;
    /* the first row: previous rows joined to this one */
    LONG first = row;
    while (first >= 2 && t[first - 2] == ROW_END && t[first - 1] == L'\r') {
        LONG previous = RowStartFrom(t, first - 2);
        if (previous < 0) break;
        first = previous;
    }
    int capacity = 16;
    map->rows = (LONG *)malloc((size_t)capacity * sizeof(LONG));
    if (!map->rows) return FALSE;
    LONG at = first;
    while (at < length && t[at] == ROW_START) {
        LONG end = RowEndFrom(t, length, at);
        if (end < 0) break;
        if (map->count == capacity) {
            capacity *= 2;
            LONG *grown = (LONG *)realloc(map->rows, (size_t)capacity * sizeof(LONG));
            if (!grown) {
                FreeMap(map);
                return FALSE;
            }
            map->rows = grown;
        }
        if (at == row) map->row = map->count;
        map->rows[map->count++] = at;
        at = end + 1;
        if (at < length && t[at] == L'\r') ++at;
    }
    map->start = first;
    map->end = at;
    /* the cell cp is in */
    LONG starts[MAX_COLS + 1], ends[MAX_COLS + 1];
    int cells = RowCells(t, length, row, starts, ends, MAX_COLS + 1);
    map->col = 0;
    for (int i = 0; i < cells; ++i) {
        if (cp >= starts[i]) map->col = i;
    }
    return map->count > 0;
}

BOOL TableAt(HWND editor, LONG cp, LONG *start, LONG *end, int *row, int *col, int *rows, int *cols)
{
    LONG length = 0;
    WCHAR *t = RawText(editor, &length);
    if (!t) return FALSE;
    TableMap map;
    BOOL ok = MapTable(t, length, cp, &map);
    if (ok) {
        if (start) *start = map.start;
        if (end) *end = map.end;
        if (row) *row = map.row;
        if (col) *col = map.col;
        if (rows) *rows = map.count;
        if (cols) {
            LONG s[MAX_COLS + 1], e[MAX_COLS + 1];
            *cols = RowCells(t, length, map.rows[map.row], s, e, MAX_COLS + 1);
        }
    }
    FreeMap(&map);
    free(t);
    return ok;
}

/* The text of a cell: paragraphs and line breaks become '\n'; pictures and nested table marks are left out. */
static WCHAR *CellText(const WCHAR *t, LONG from, LONG to)
{
    WCHAR *out = (WCHAR *)malloc(((size_t)(to - from) + 1) * sizeof(WCHAR));
    if (!out) return NULL;
    size_t n = 0;
    for (LONG i = from; i < to; ++i) {
        WCHAR c = t[i];
        if (c == L'\r' || c == 0x0B) {
            if (n && out[n - 1] != L'\n') out[n++] = L'\n';
        } else if (c == CELL_END) {
            out[n++] = L' ';
        } else if (c != 0xFFFC && c != 0xFFFF && c != ROW_START && c != ROW_END) { /* FFFF: a cell merged away */
            out[n++] = c;
        }
    }
    while (n && (out[n - 1] == L'\n' || out[n - 1] == L' ')) --n;
    out[n] = L'\0';
    return out;
}

BOOL TableRead(HWND editor, LONG cp, TableData *table)
{
    memset(table, 0, sizeof(*table));
    LONG length = 0;
    WCHAR *t = RawText(editor, &length);
    if (!t) return FALSE;
    TableMap map;
    BOOL ok = MapTable(t, length, cp, &map);
    Grid grid = { 0 };
    for (int r = 0; ok && r < map.count; ++r) {
        LONG starts[MAX_COLS + 1], ends[MAX_COLS + 1];
        int cells = RowCells(t, length, map.rows[r], starts, ends, MAX_COLS + 1);
        for (int c = 0; ok && c < cells; ++c) ok = GridSet(&grid, r, c, CellText(t, starts[c], ends[c]));
        if (ok && cells == 0) ok = GridSet(&grid, r, 0, NULL);
    }
    if (ok) {
        /* keep empty rows and columns inside the table: fill to the full size */
        int rows = map.count, cols = grid.widest;
        TableData out = { 0 };
        out.cells = (WCHAR **)calloc((size_t)rows * (cols ? cols : 1), sizeof(WCHAR *));
        ok = out.cells != NULL && cols > 0;
        for (int r = 0; r < grid.count; ++r) {
            for (int c = 0; c < grid.lengths[r]; ++c) {
                if (ok && r < rows && c < cols) out.cells[r * cols + c] = grid.rows[r][c];
                else free(grid.rows[r][c]);
            }
            free(grid.rows[r]);
        }
        free(grid.rows);
        free(grid.lengths);
        if (ok) {
            out.rows = rows;
            out.cols = cols;
            *table = out;
        } else {
            free(out.cells);
        }
    } else {
        for (int r = 0; r < grid.count; ++r) {
            for (int c = 0; c < grid.lengths[r]; ++c) free(grid.rows[r][c]);
            free(grid.rows[r]);
        }
        free(grid.rows);
        free(grid.lengths);
    }
    FreeMap(&map);
    free(t);
    return ok;
}

/* ---- RTF in and out -------------------------------------------------------------------------------------- */
static DWORD CALLBACK RtfOut(DWORD_PTR cookie, LPBYTE buffer, LONG count, LONG *done)
{
    Bytes *b = (Bytes *)cookie;
    Put(b, buffer, (size_t)count);
    *done = count;
    return b->failed ? 1 : 0;
}

typedef struct {
    const char *data;
    size_t length;
    size_t at;
} Reader;

static DWORD CALLBACK RtfIn(DWORD_PTR cookie, LPBYTE buffer, LONG count, LONG *done)
{
    Reader *r = (Reader *)cookie;
    size_t n = r->length - r->at;
    if (n > (size_t)count) n = (size_t)count;
    memcpy(buffer, r->data + r->at, n);
    r->at += n;
    *done = (LONG)n;
    return 0;
}

static BOOL StreamInSelection(HWND editor, const char *rtf, size_t length)
{
    Reader reader = { rtf, length, 0 };
    EDITSTREAM stream = { 0 };
    stream.dwCookie = (DWORD_PTR)&reader;
    stream.pfnCallback = RtfIn;
    SendMessageW(editor, EM_STREAMIN, SF_RTF | SFF_SELECTION, (LPARAM)&stream);
    return stream.dwError == 0;
}

/* The start of the content of cell (row, col) of the table starting at `start`, or -1. */
static LONG CellPosition(HWND editor, LONG start, int row, int col)
{
    LONG length = 0;
    WCHAR *t = RawText(editor, &length);
    if (!t) return -1;
    LONG result = -1;
    TableMap map;
    if (MapTable(t, length, start + 2, &map)) {
        if (row >= map.count) row = map.count - 1;
        if (row < 0) row = 0;
        LONG starts[MAX_COLS + 1], ends[MAX_COLS + 1];
        int cells = RowCells(t, length, map.rows[row], starts, ends, MAX_COLS + 1);
        if (cells > 0) {
            if (col >= cells) col = cells - 1;
            if (col < 0) col = 0;
            result = starts[col];
        }
        FreeMap(&map);
    }
    free(t);
    return result;
}

static void PutCaret(HWND editor, LONG cp)
{
    if (cp < 0) return;
    CHARRANGE at = { cp, cp };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&at);
    SendMessageW(editor, EM_SCROLLCARET, 0, 0);
}

/* One token of RTF: a control word (its name and number), a control symbol, a brace or text. */
typedef struct {
    size_t begin, end;      /* the whole token, with the space that ends a control word */
    char name[32];          /* control word without the backslash; "" for others */
    size_t number_at;       /* where its number starts (or the end of the name) */
    char kind;              /* 'w' word, 's' symbol, '{', '}', 't' text */
} Token;

static size_t NextToken(const char *s, size_t length, size_t at, Token *k)
{
    memset(k, 0, sizeof(*k));
    k->begin = at;
    if (at >= length) return at;
    char c = s[at];
    if (c == '{' || c == '}') {
        k->kind = c;
        k->end = at + 1;
        return k->end;
    }
    if (c == '\\' && at + 1 < length) {
        char d = s[at + 1];
        if ((d >= 'a' && d <= 'z') || (d >= 'A' && d <= 'Z')) {
            size_t i = at + 1, n = 0;
            while (i < length && ((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'Z'))) {
                if (n + 1 < sizeof(k->name)) k->name[n++] = s[i];
                ++i;
            }
            k->name[n] = '\0';
            k->number_at = i;
            if (i < length && s[i] == '-') ++i;
            while (i < length && s[i] >= '0' && s[i] <= '9') ++i;
            if (i < length && s[i] == ' ') ++i;
            k->kind = 'w';
            k->end = i;
            return i;
        }
        k->kind = 's';
        k->end = at + 2;
        if (d == '\'' && at + 3 < length) k->end = at + 4;
        return k->end;
    }
    size_t i = at;
    while (i < length && s[i] != '\\' && s[i] != '{' && s[i] != '}') ++i;
    k->kind = 't';
    k->end = i;
    return i;
}

typedef struct {
    size_t begin, end;         /* \trowd ... \row (and the space or line break after it) */
    size_t defs_begin;         /* the first cell's properties */
    int count;                 /* cells */
    size_t def_begin[MAX_COLS], def_x[MAX_COLS], def_end[MAX_COLS]; /* def_x: where the \cellx number is */
    long x[MAX_COLS];          /* \cellx: the right edge of each cell */
    size_t content_begin;      /* after the last \cellx */
    size_t cell_end[MAX_COLS]; /* after each \cell */
    int cells;                 /* \cell seen */
    long left;                 /* \trleft */
} RtfRow;

/* The rows of the table in `rtf` (as the control writes it). Returns how many, 0 if it is not as expected. */
static int ParseRows(const char *s, size_t length, RtfRow *rows, int capacity)
{
    int count = 0, depth = 0, row_depth = -1;
    RtfRow *row = NULL;
    BOOL in_defs = FALSE;
    Token k;
    for (size_t at = 0; at < length;) {
        at = NextToken(s, length, at, &k);
        if (k.end == k.begin) break;
        if (k.kind == '{') {
            ++depth;
            continue;
        }
        if (k.kind == '}') {
            --depth;
            continue;
        }
        if (k.kind != 'w') continue;
        if (strcmp(k.name, "trowd") == 0 && (!row || row_depth == depth)) {
            if (row) return 0; /* a \trowd inside a row: not a table we understand */
            if (count == capacity) return 0;
            row = &rows[count];
            memset(row, 0, sizeof(*row));
            row->begin = k.begin;
            row_depth = depth;
            in_defs = TRUE;
            row->defs_begin = 0;
            continue;
        }
        if (!row || depth != row_depth) continue;
        if (in_defs) {
            BOOL cell_word = strncmp(k.name, "cl", 2) == 0 || strcmp(k.name, "cellx") == 0;
            if (strcmp(k.name, "trleft") == 0) row->left = atol(s + k.number_at);
            if (cell_word && row->count < MAX_COLS) {
                if (row->def_begin[row->count] == 0) {
                    row->def_begin[row->count] = k.begin;
                    if (!row->defs_begin) row->defs_begin = k.begin;
                }
                if (strcmp(k.name, "cellx") == 0) {
                    row->def_x[row->count] = k.number_at;
                    row->x[row->count] = atol(s + k.number_at);
                    row->def_end[row->count] = k.end;
                    row->content_begin = k.end;
                    ++row->count;
                }
                continue;
            }
            if (strcmp(k.name, "cell") == 0 || strcmp(k.name, "pard") == 0 || strcmp(k.name, "intbl") == 0) {
                in_defs = FALSE; /* the contents begin */
                if (!row->count) return 0;
            } else {
                continue;
            }
        }
        if (strcmp(k.name, "cell") == 0) {
            if (row->cells < MAX_COLS) row->cell_end[row->cells] = k.end;
            ++row->cells;
        } else if (strcmp(k.name, "row") == 0) {
            row->end = k.end;
            while (row->end < length && (s[row->end] == '\r' || s[row->end] == '\n')) ++row->end;
            if (row->cells != row->count || row->count == 0) return 0;
            ++count;
            row = NULL;
            row_depth = -1;
        }
    }
    return row ? 0 : count;
}

/* The cell properties of one row with the edges moved: widths[] are the new cell widths. */
static void PutDefs(Bytes *b, const char *s, const RtfRow *row, const int *order, const long *widths, int n)
{
    long x = row->left;
    for (int i = 0; i < n; ++i) {
        int from = order[i];
        x += widths[i];
        Put(b, s + row->def_begin[from], row->def_x[from] - row->def_begin[from]);
        PutF(b, "%lld ", (long long)x);
    }
}

static void PutContent(Bytes *b, const char *s, const RtfRow *row, int cell)
{
    size_t from = cell == 0 ? row->content_begin : row->cell_end[cell - 1];
    /* The space that ends a control word belongs to the mark before the cell, and that mark may have been left out
     * (a column deleted, cells merged): without one, "\cell" and the text "q" would read as "\cellq". */
    const char next = from < row->cell_end[cell] ? s[from] : '\\';
    if (next != '\\' && next != '{' && next != '}' && next != '\r' && next != '\n' && !b->failed) {
        size_t n = b->length;
        while (n && (isalnum((unsigned char)b->data[n - 1]) || b->data[n - 1] == '-')) --n;
        if (n && n < b->length && b->data[n - 1] == '\\') Put(b, " ", 1);
    }
    Put(b, s + from, row->cell_end[cell] - from);
}

/* ---- Cells merged one above the other ---------------------------------------------------------------------- */
enum { CELL_TOP = 1, CELL_BELOW = 2, CELL_SIDEWAYS = 4 }; /* \clvmgf, \clvmrg, \clmgf or \clmrg */

static int CellFlags(const char *s, const RtfRow *row, int cell)
{
    int flags = 0;
    Token k;
    for (size_t at = row->def_begin[cell]; at < row->def_x[cell];) {
        at = NextToken(s, row->def_x[cell], at, &k);
        if (k.end == k.begin) break;
        if (k.kind != 'w') continue;
        if (strcmp(k.name, "clvmgf") == 0) flags |= CELL_TOP;
        else if (strcmp(k.name, "clvmrg") == 0) flags |= CELL_BELOW;
        else if (strcmp(k.name, "clmgf") == 0 || strcmp(k.name, "clmrg") == 0) flags |= CELL_SIDEWAYS;
    }
    return flags;
}

/* The cell of `row` in the same place, and as wide, as cell `cell` of `like`; -1 when there is none. */
static int SameCell(const RtfRow *row, const RtfRow *like, int cell)
{
    long left = cell ? like->x[cell - 1] : like->left, right = like->x[cell];
    for (int i = 0; i < row->count; ++i) {
        long l = i ? row->x[i - 1] : row->left;
        if (labs(l - left) <= 30 && labs(row->x[i] - right) <= 30) return i;
    }
    return -1;
}

/* The first and last row of the merged block that cell (row, cell) is in (both `row` when it is in none). */
static void MergedBlock(const char *s, const RtfRow *rows, int count, int row, int cell, int *top, int *bottom)
{
    int r = row, i = cell;
    while (r > 0 && (CellFlags(s, &rows[r], i) & CELL_BELOW)) {
        int j = SameCell(&rows[r - 1], &rows[r], i);
        if (j < 0 || !(CellFlags(s, &rows[r - 1], j) & (CELL_TOP | CELL_BELOW))) break;
        --r;
        i = j;
    }
    *top = r;
    r = row;
    i = cell;
    while (r + 1 < count) {
        int j = SameCell(&rows[r + 1], &rows[r], i);
        if (j < 0 || !(CellFlags(s, &rows[r + 1], j) & CELL_BELOW)) break;
        ++r;
        i = j;
    }
    *bottom = r;
}

/* A row written again with the merge marks in `marks` (-1: as it is; else 0, CELL_TOP or CELL_BELOW) and, where
 * `content` has one, other content for a cell. */
static void PutRow(Bytes *out, const char *s, const RtfRow *x, const int *marks, const Bytes *content)
{
    size_t done = x->begin;
    for (int i = 0; i < x->count; ++i) {
        Put(out, s + done, x->def_begin[i] - done);
        if (marks[i] == CELL_TOP) PutS(out, "\\clvmgf");
        else if (marks[i] == CELL_BELOW) PutS(out, "\\clvmrg");
        Token k;
        for (size_t at = x->def_begin[i]; at < x->def_x[i];) {
            size_t next = NextToken(s, x->def_x[i], at, &k);
            if (k.end == k.begin) break;
            if (marks[i] < 0 || k.kind != 'w' || (strcmp(k.name, "clvmgf") != 0 && strcmp(k.name, "clvmrg") != 0)) {
                Put(out, s + k.begin, k.end - k.begin);
            }
            at = next;
        }
        done = x->def_x[i];
    }
    Put(out, s + done, x->content_begin - done);
    for (int i = 0; i < x->count; ++i) {
        if (content && content[i].data) Put(out, content[i].data, content[i].length);
        else PutContent(out, s, x, i);
    }
    Put(out, s + x->cell_end[x->count - 1], x->end - x->cell_end[x->count - 1]);
}

/* Where the content of a cell starts, and where its \cell mark does. */
static void CellSpan(const char *s, const RtfRow *x, int cell, size_t *from, size_t *mark)
{
    *from = cell == 0 ? x->content_begin : x->cell_end[cell - 1];
    /* from just before the end: at the end itself the next cell begins, which may be another \cell */
    size_t m = x->cell_end[cell] - 5;
    while (m > *from && !(strncmp(s + m, "\\cell", 5) == 0 && !(s[m + 5] >= 'a' && s[m + 5] <= 'z'))) --m;
    *mark = m;
}

/* Of a cell's content without its words, only the formatting: the cells after it may rely on it. */
static void PutFormatting(Bytes *b, const char *s, size_t from, size_t mark)
{
    Token k;
    for (size_t at = from; at < mark;) {
        at = NextToken(s, mark, at, &k);
        if (k.end == k.begin) break;
        BOOL keep = k.kind == '{' || k.kind == '}' ||
                    (k.kind == 'w' && strcmp(k.name, "line") && strcmp(k.name, "tab") && strcmp(k.name, "par") &&
                     strcmp(k.name, "u"));
        if (keep) Put(b, s + k.begin, k.end - k.begin);
    }
}

/* The formatting words that stay in force after a piece of content: those outside any group of its own. */
static void PutState(Bytes *b, const char *s, size_t from, size_t mark)
{
    Token k;
    int depth = 0;
    for (size_t at = from; at < mark;) {
        at = NextToken(s, mark, at, &k);
        if (k.end == k.begin) break;
        if (k.kind == '{') ++depth;
        else if (k.kind == '}') --depth;
        else if (k.kind == 'w' && depth == 0 && strcmp(k.name, "line") && strcmp(k.name, "tab") &&
                 strcmp(k.name, "par") && strcmp(k.name, "u")) {
            Put(b, s + k.begin, k.end - k.begin);
            if (s[k.end - 1] != ' ') PutS(b, " ");
        }
    }
}

/* The content of cell `to` of row `x` when the row above it, whose cell `from_cell` holds the words of the
 * merged block, is deleted. The words come down in a group of their own, with the \cell mark inside so
 * that their alignment holds, and what the cells after them had in force is set again afterwards. */
static void PutMoved(Bytes *b, const char *s, const RtfRow *above, int from_cell, const RtfRow *x, int to)
{
    size_t from, mark;
    PutS(b, "{\\pard\\intbl\\b0\\i0\\ulnone\\strike0 ");
    for (int c = 0; c < from_cell; ++c) {
        CellSpan(s, above, c, &from, &mark);
        PutState(b, s, from, mark);
    }
    CellSpan(s, above, from_cell, &from, &mark);
    Put(b, s + from, mark - from);
    PutS(b, "\\cell }");
    CellSpan(s, x, to, &from, &mark);
    PutState(b, s, from, mark);
}

/* The merge or unmerge of the cursor's cell, upwards or downwards, written into `out`. */
static BOOL MergeRows(Bytes *out, const char *s, const RtfRow *rows, int count, const TableData *texts, int action,
                      int row, int col, int *caret_row, int *caret_col)
{
    if (col >= rows[row].count) return FALSE;
    int top = row, bottom = row;
    MergedBlock(s, rows, count, row, col, &top, &bottom);
    if (action == TABLE_UNMERGE) {
        if (top == bottom) return FALSE;
    } else if (action == TABLE_MERGE_UP) {
        if (top == 0) return FALSE;
        int i = SameCell(&rows[top], &rows[row], col);
        int j = i < 0 ? -1 : SameCell(&rows[top - 1], &rows[top], i);
        if (j < 0) return FALSE;
        int other_top = 0, other_bottom = 0;
        MergedBlock(s, rows, count, top - 1, j, &other_top, &other_bottom);
        top = other_top;
    } else {
        if (bottom + 1 >= count) return FALSE;
        int i = SameCell(&rows[bottom], &rows[row], col);
        int j = i < 0 ? -1 : SameCell(&rows[bottom + 1], &rows[bottom], i);
        if (j < 0) return FALSE;
        int other_top = 0, other_bottom = 0;
        MergedBlock(s, rows, count, bottom + 1, j, &other_top, &other_bottom);
        bottom = other_bottom;
    }
    /* the words of the whole block, gathered into its top cell */
    Bytes first = { 0 };
    BOOL has_text = FALSE;
    for (int r = top; r <= bottom && action != TABLE_UNMERGE; ++r) {
        int i = SameCell(&rows[r], &rows[row], col);
        if (i < 0 || (CellFlags(s, &rows[r], i) & CELL_SIDEWAYS)) {
            free(first.data);
            return FALSE;
        }
        size_t from, mark;
        CellSpan(s, &rows[r], i, &from, &mark);
        const BOOL text = *TableCell(texts, r, i) != L'\0';
        if (r == top) {
            Put(&first, s + from, mark - from);
        } else if (text) {
            if (strncmp(s + from, "\\pard", 5) == 0) from += 5;
            if (strncmp(s + from, "\\intbl", 6) == 0) from += 6;
            if (s[from] == ' ') ++from; /* the space that ended the word just skipped */
            if (has_text) PutS(&first, "\\line ");
            PutS(&first, "{");
            Put(&first, s + from, mark - from);
            PutS(&first, "}");
        }
        has_text = has_text || text;
    }
    if (first.data) PutS(&first, "\\cell ");
    Put(out, s, rows[0].begin);
    for (int r = 0; r < count; ++r) {
        const RtfRow *x = &rows[r];
        int i = r >= top && r <= bottom ? SameCell(x, &rows[row], col) : -1;
        if (i < 0) {
            Put(out, s + x->begin, x->end - x->begin);
            continue;
        }
        int marks[MAX_COLS];
        Bytes content[MAX_COLS];
        memset(content, 0, sizeof(content));
        for (int c = 0; c < x->count; ++c) marks[c] = -1;
        marks[i] = action == TABLE_UNMERGE ? 0 : r == top ? CELL_TOP : CELL_BELOW;
        if (action != TABLE_UNMERGE && r == top) {
            content[i] = first;
            *caret_row = r;
            *caret_col = i;
        } else if (action != TABLE_UNMERGE && *TableCell(texts, r, i)) {
            /* its words have moved: only the formatting stays, for the cells after it */
            size_t from, mark;
            CellSpan(s, x, i, &from, &mark);
            PutFormatting(&content[i], s, from, mark);
            PutS(&content[i], "\\cell ");
        }
        PutRow(out, s, x, marks, content);
        if (content[i].data != first.data) free(content[i].data);
    }
    free(first.data);
    return TRUE;
}

BOOL TableHasMerges(HWND editor, LONG cp)
{
    LONG start = 0, end = 0;
    if (!TableAt(editor, cp, &start, &end, NULL, NULL, NULL, NULL)) return FALSE;
    CHARRANGE keep, all = { start, end };
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&keep);
    SendMessageW(editor, WM_SETREDRAW, FALSE, 0);
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&all);
    Bytes rtf = { 0 };
    EDITSTREAM stream = { 0 };
    stream.dwCookie = (DWORD_PTR)&rtf;
    stream.pfnCallback = RtfOut;
    SendMessageW(editor, EM_STREAMOUT, SF_RTF | SFF_SELECTION, (LPARAM)&stream);
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&keep);
    SendMessageW(editor, WM_SETREDRAW, TRUE, 0);
    BOOL merged = FALSE;
    if (rtf.data && !rtf.failed) {
        long row_edges[MAX_COLS], first_edges[MAX_COLS];
        int cells = 0, first_cells = -1;
        for (size_t i = 0; i + 8 < rtf.length && !merged; ++i) {
            if (strncmp(rtf.data + i, "\\trowd", 6) == 0) cells = 0;
            else if (strncmp(rtf.data + i, "\\cellx", 6) == 0 && cells < MAX_COLS) row_edges[cells++] = atol(rtf.data + i + 6);
            else if (strncmp(rtf.data + i, "\\row", 4) == 0 && !(rtf.data[i + 4] >= 'a' && rtf.data[i + 4] <= 'z')) {
                if (first_cells < 0) {
                    first_cells = cells;
                    memcpy(first_edges, row_edges, (size_t)cells * sizeof(long));
                } else if (cells != first_cells || memcmp(first_edges, row_edges, (size_t)cells * sizeof(long)) != 0) {
                    merged = TRUE;
                }
            }
            if (rtf.data[i] != '\\' || rtf.data[i + 1] != 'c' || rtf.data[i + 2] != 'l') continue;
            const char *w = rtf.data + i + 3;
            merged = strncmp(w, "mgf", 3) == 0 || strncmp(w, "mrg", 3) == 0 || strncmp(w, "vmgf", 4) == 0 || strncmp(w, "vmrg", 4) == 0;
        }
    }
    free(rtf.data);
    return merged;
}

BOOL TableFitWidth(HWND editor, long target_twips)
{
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    LONG start = 0, end = 0;
    if (target_twips < 1440 || !TableAt(editor, selection.cpMin, &start, &end, NULL, NULL, NULL, NULL)) return FALSE;
    CHARRANGE all = { start, end };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&all);
    Bytes rtf = { 0 };
    EDITSTREAM stream = { 0 };
    stream.dwCookie = (DWORD_PTR)&rtf;
    stream.pfnCallback = RtfOut;
    SendMessageW(editor, EM_STREAMOUT, SF_RTF | SFF_SELECTION, (LPARAM)&stream);
    BOOL ok = FALSE;
    Bytes out = { 0 };
    if (rtf.data && !rtf.failed) {
        long left = 0x7fffffff, right = 0;
        for (size_t i = 0; i + 8 < rtf.length; ++i) {
            if (rtf.data[i] != '\\') continue;
            if (strncmp(rtf.data + i, "\\trleft", 7) == 0) {
                long v = atol(rtf.data + i + 7);
                if (v < left) left = v;
            } else if (strncmp(rtf.data + i, "\\cellx", 6) == 0) {
                long v = atol(rtf.data + i + 6);
                if (v > right) right = v;
            }
        }
        if (left == 0x7fffffff) left = 0;
        long width = right - left;
        if (width > 0 && right > 0) {
            size_t at = 0;
            for (size_t i = 0; i < rtf.length; ++i) {
                if (rtf.data[i] == '\\' && i + 8 < rtf.length && strncmp(rtf.data + i, "\\cellx", 6) == 0) {
                    Put(&out, rtf.data + at, i + 6 - at);
                    char *num_end = NULL;
                    long v = strtol(rtf.data + i + 6, &num_end, 10);
                    long moved = left + (long)((long long)(v - left) * target_twips / width);
                    PutF(&out, "%ld", moved);
                    at = (size_t)(num_end - rtf.data);
                    i = at - 1;
                }
            }
            Put(&out, rtf.data + at, rtf.length - at);
            ok = !out.failed && out.length > 0;
        }
    }
    if (ok) {
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&all);
        ok = StreamInSelection(editor, out.data, out.length);
        CHARRANGE caret = { start, start };
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&caret);
    } else {
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&selection);
    }
    free(out.data);
    free(rtf.data);
    return ok;
}

/* The distinct column edges (\cellx values) of the table that holds `cp`, sorted, with its left and gap. */
static BOOL TableEdges(HWND editor, LONG cp, LONG *start, LONG *end, long *edges, int *count, long *left, long *gap, Bytes *rtf)
{
    if (!TableAt(editor, cp, start, end, NULL, NULL, NULL, NULL)) return FALSE;
    CHARRANGE keep, all = { *start, *end };
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&keep);
    SendMessageW(editor, WM_SETREDRAW, FALSE, 0);
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&all);
    EDITSTREAM stream = { 0 };
    stream.dwCookie = (DWORD_PTR)rtf;
    stream.pfnCallback = RtfOut;
    SendMessageW(editor, EM_STREAMOUT, SF_RTF | SFF_SELECTION, (LPARAM)&stream);
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&keep);
    SendMessageW(editor, WM_SETREDRAW, TRUE, 0);
    if (!rtf->data || rtf->failed) return FALSE;
    int n = 0;
    *left = 0x7fffffff;
    *gap = 108;
    BOOL gap_seen = FALSE;
    for (size_t i = 0; i + 8 < rtf->length; ++i) {
        if (rtf->data[i] != '\\') continue;
        if (strncmp(rtf->data + i, "\\trleft", 7) == 0) {
            long v = atol(rtf->data + i + 7);
            if (v < *left) *left = v;
        } else if (!gap_seen && strncmp(rtf->data + i, "\\trgaph", 7) == 0) {
            *gap = atol(rtf->data + i + 7);
            gap_seen = TRUE;
        } else if (strncmp(rtf->data + i, "\\cellx", 6) == 0) {
            long v = atol(rtf->data + i + 6);
            int at = 0;
            while (at < n && edges[at] < v) ++at;
            if (at < n && edges[at] == v) continue;
            if (n >= MAX_COLS * 2) continue;
            memmove(edges + at + 1, edges + at, (size_t)(n - at) * sizeof(long));
            edges[at] = v;
            ++n;
        }
    }
    if (*left == 0x7fffffff) *left = 0;
    *count = n;
    return n > 0;
}

BOOL TableEdgeNear(HWND editor, int x, int y, double within, long *edge_twips, LONG *table_cp)
{
    POINT at = { x, y };
    LRESULT hit = SendMessageW(editor, EM_CHARFROMPOS, 0, (LPARAM)&at);
    if (hit < 0) return FALSE;
    LONG start = 0, end = 0;
    long edges[MAX_COLS * 2 + 2], left = 0, gap = 108;
    int n = 0;
    Bytes rtf = { 0 };
    BOOL ok = TableEdges(editor, (LONG)hit, &start, &end, edges, &n, &left, &gap, &rtf);
    int row = 0, rows = 0;
    if (ok && TableAt(editor, (LONG)hit, NULL, NULL, &row, NULL, &rows, NULL) && rows > 0) {
        RtfRow *parsed = (RtfRow *)calloc((size_t)rows + 4, sizeof(RtfRow));
        int count = parsed ? ParseRows(rtf.data, rtf.length, parsed, rows + 4) : 0;
        if (count == rows && row < count) {
            /* a divider of another row is not one that can be grabbed here */
            n = parsed[row].count;
            for (int i = 0; i < n; ++i) edges[i] = parsed[row].x[i];
        }
        free(parsed);
    }
    free(rtf.data);
    if (!ok) return FALSE;
    POINT origin = { 0, 0 };
    SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&origin, start);
    HDC dc = GetDC(NULL);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc) ReleaseDC(NULL, dc);
    double per_twip = (double)dpi / 1440.0;
    double border_left = origin.x - gap * per_twip;
    int best = -1;
    double best_gap = within;
    for (int i = 0; i < n; ++i) {
        double px = border_left + (edges[i] - left) * per_twip;
        double d = fabs(px - x);
        if (d < best_gap) { best_gap = d; best = i; }
    }
    if (best < 0) return FALSE;
    *edge_twips = edges[best];
    *table_cp = start;
    return TRUE;
}

BOOL TableEdgeAtPoint(HWND editor, int x, int y, long *edge_twips, LONG *table_cp)
{
    return TableEdgeNear(editor, x, y, 8.5, edge_twips, table_cp);
}

BOOL TableMoveEdge(HWND editor, LONG table_cp, long edge_twips, long delta_twips)
{
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    LONG start = 0, end = 0;
    long edges[MAX_COLS * 2 + 2], left = 0, gap = 108;
    int n = 0;
    Bytes rtf = { 0 };
    BOOL ok = TableEdges(editor, table_cp, &start, &end, edges, &n, &left, &gap, &rtf);
    Bytes out = { 0 };
    if (ok) {
        int idx = -1;
        for (int i = 0; i < n; ++i) if (edges[i] == edge_twips) idx = i;
        ok = idx >= 0;
        if (ok) {
            long lowest = (idx > 0 ? edges[idx - 1] : left) + 300;
            long highest = idx + 1 < n ? edges[idx + 1] - 300 : 0x7fffffff;
            /* The neighbours that limit it are those in the rows that have this divider, not dividers of
             * other rows: find them row by row. */
            long near_left = left, near_right = 0x7fffffff, previous = left;
            BOOL after_edge = FALSE;
            for (size_t i = 0; i + 8 < rtf.length; ++i) {
                if (strncmp(rtf.data + i, "\\trowd", 6) == 0) {
                    previous = left;
                    after_edge = FALSE;
                } else if (strncmp(rtf.data + i, "\\cellx", 6) == 0) {
                    long v = atol(rtf.data + i + 6);
                    if (v == edge_twips && previous > near_left) near_left = previous;
                    if (after_edge && v < near_right) near_right = v;
                    after_edge = v == edge_twips;
                    previous = v;
                }
            }
            lowest = near_left + 300;
            highest = near_right == 0x7fffffff ? 0x7fffffff : near_right - 300;
            long moved = edge_twips + delta_twips;
            if (moved < lowest) moved = lowest;
            if (moved > highest) moved = highest;
            if (moved == edge_twips) ok = FALSE;
            else {
                size_t at = 0;
                for (size_t i = 0; i + 8 < rtf.length; ++i) {
                    if (rtf.data[i] == '\\' && strncmp(rtf.data + i, "\\cellx", 6) == 0) {
                        char *num_end = NULL;
                        long v = strtol(rtf.data + i + 6, &num_end, 10);
                        if (v == edge_twips) {
                            Put(&out, rtf.data + at, i + 6 - at);
                            PutF(&out, "%ld", moved);
                            at = (size_t)(num_end - rtf.data);
                            i = at - 1;
                        }
                    }
                }
                Put(&out, rtf.data + at, rtf.length - at);
                ok = !out.failed && out.length > 0;
            }
        }
    }
    if (ok) {
        CHARRANGE all = { start, end };
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&all);
        ok = StreamInSelection(editor, out.data, out.length);
        CHARRANGE caret = { start, start };
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&caret);
    } else {
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&selection);
    }
    free(out.data);
    free(rtf.data);
    return ok;
}

static int CellFlags(const char *s, const RtfRow *row, int cell);

BOOL TableEdit(HWND editor, int action)
{
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    LONG start = 0, end = 0;
    int row = 0, col = 0, rows = 0, cols = 0;
    if (!TableAt(editor, selection.cpMin, &start, &end, &row, &col, &rows, &cols)) return FALSE;
    if (action == TABLE_SELECT) {
        CHARRANGE all = { start, end };
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&all);
        return TRUE;
    }
    if (action == TABLE_SELECT_ROW || action == TABLE_SELECT_CELL) {
        int r0 = 0, c0 = 0, r1 = 0, c1 = 0;
        LONG length = 0;
        WCHAR *t = TableSelected(editor, &r0, &c0, &r1, &c1) ? RawText(editor, &length) : NULL;
        TableMap map;
        if (!t || !MapTable(t, length, start + 2, &map)) {
            free(t);
            return FALSE;
        }
        CHARRANGE pick = { map.rows[r0], r1 + 1 < map.count ? map.rows[r1 + 1] : map.end };
        if (action == TABLE_SELECT_CELL) {
            LONG starts[MAX_COLS + 1], ends[MAX_COLS + 1];
            int cells = RowCells(t, length, map.rows[row], starts, ends, MAX_COLS + 1);
            if (col < cells) pick.cpMin = starts[col], pick.cpMax = ends[col];
        }
        FreeMap(&map);
        free(t);
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&pick);
        return TRUE;
    }
    if (action == TABLE_MERGE_LEFT) { /* the same as merging right from the cell before */
        if (col == 0) return FALSE;
        PutCaret(editor, CellPosition(editor, start, row, col - 1));
        if (TableEdit(editor, TABLE_MERGE_CELL)) return TRUE;
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&selection);
        return FALSE;
    }
    const BOOL updown = action == TABLE_MERGE_UP || action == TABLE_MERGE_DOWN || action == TABLE_UNMERGE;
    TableData texts = { 0 };
    if (updown && !TableRead(editor, selection.cpMin, &texts)) return FALSE;
    if (action == TABLE_DELETE || (action == TABLE_DELETE_ROW && rows <= 1) ||
        (action == TABLE_DELETE_COL && cols <= 1 && !TableHasMerges(editor, start))) {
        CHARRANGE all = { start, end };
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&all);
        SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)L"");
        return TRUE;
    }
    /* what is in the cells, for merging two without gluing their words */
    BOOL both_have_text = FALSE;
    if (action == TABLE_MERGE_CELL) {
        TableData now = { 0 };
        if (TableRead(editor, selection.cpMin, &now)) {
            both_have_text = *TableCell(&now, row, col) && *TableCell(&now, row, col + 1);
        }
        TableFree(&now);
    }
    /* the table as RTF */
    CHARRANGE all = { start, end };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&all);
    Bytes rtf = { 0 };
    EDITSTREAM stream = { 0 };
    stream.dwCookie = (DWORD_PTR)&rtf;
    stream.pfnCallback = RtfOut;
    SendMessageW(editor, EM_STREAMOUT, SF_RTF | SFF_SELECTION, (LPARAM)&stream);
    int capacity = rows + 4;
    RtfRow *parsed = (RtfRow *)calloc((size_t)capacity, sizeof(RtfRow));
    int count = parsed && rtf.data && !rtf.failed ? ParseRows(rtf.data, rtf.length, parsed, capacity) : 0;
    BOOL ok = count == rows && row < count;
    Bytes out = { 0 };
    int caret_row = row, caret_col = col;
    if (ok && updown) {
        ok = MergeRows(&out, rtf.data, parsed, count, &texts, action, row, col, &caret_row, &caret_col);
        PutS(&out, "}");
        ok = ok && !out.failed;
    } else if (ok) {
        const char *s = rtf.data;
        Put(&out, s, parsed[0].begin); /* the fonts and colours */
        for (int r = 0; r < count; ++r) {
            const RtfRow *x = &parsed[r];
            int c = col < x->count ? col : x->count - 1;
            long widths[MAX_COLS + 1];
            int order[MAX_COLS + 1];
            long total = x->x[x->count - 1] - x->left;
            if (action == TABLE_ROW_ABOVE || action == TABLE_ROW_BELOW) {
                if (r == row && action == TABLE_ROW_BELOW) Put(&out, s + x->begin, x->end - x->begin);
                if (r == row) {
                    /* a copy of this row with empty cells; inside a merged block the new cell is part of it */
                    const int below = action == TABLE_ROW_ABOVE ? row : row + 1;
                    int marks[MAX_COLS];
                    for (int i = 0; i < x->count; ++i) {
                        int j = below < count ? SameCell(&parsed[below], x, i) : -1;
                        marks[i] = j >= 0 && (CellFlags(s, &parsed[below], j) & CELL_BELOW) ? CELL_BELOW : 0;
                    }
                    Bytes copy = { 0 };
                    PutRow(&copy, s, x, marks, NULL);
                    const char *cells = copy.data ? strstr(copy.data, "\\pard") : NULL;
                    if (cells) Put(&out, copy.data, (size_t)(cells - copy.data));
                    else Put(&out, s + x->begin, x->content_begin - x->begin);
                    free(copy.data);
                    PutS(&out, "\\pard\\intbl");
                    for (int i = 0; i < x->count; ++i) PutS(&out, "\\cell");
                    PutS(&out, "\\row\r\n");
                }
                if (!(r == row && action == TABLE_ROW_BELOW)) Put(&out, s + x->begin, x->end - x->begin);
                caret_row = action == TABLE_ROW_ABOVE ? row : row + 1;
            } else if (action == TABLE_DELETE_ROW) {
                if (r == row + 1) { /* a block that started on the deleted row now starts here */
                    int marks[MAX_COLS];
                    Bytes moved[MAX_COLS]; /* the block's words were in the deleted row: they come down */
                    memset(moved, 0, sizeof(moved));
                    for (int i = 0; i < x->count; ++i) {
                        int j = SameCell(&parsed[row], x, i);
                        marks[i] = (CellFlags(s, x, i) & CELL_BELOW) && j >= 0 &&
                                   (CellFlags(s, &parsed[row], j) & CELL_TOP) ? CELL_TOP : -1;
                        if (marks[i] != CELL_TOP) continue;
                        PutMoved(&moved[i], s, &parsed[row], j, x, i);
                        if (moved[i].failed) out.failed = TRUE;
                    }
                    PutRow(&out, s, x, marks, moved);
                    for (int i = 0; i < x->count; ++i) free(moved[i].data);
                } else if (r != row) {
                    Put(&out, s + x->begin, x->end - x->begin);
                }
                caret_row = row < count - 1 ? row : row - 1;
            } else if (action == TABLE_COL_LEFT || action == TABLE_COL_RIGHT) {
                if (x->count >= MAX_COLS) {
                    ok = FALSE;
                    break;
                }
                int at = action == TABLE_COL_LEFT ? c : c + 1; /* where the new cell goes */
                long added = x->x[c] - (c ? x->x[c - 1] : x->left);
                int n = 0;
                for (int i = 0; i <= x->count; ++i) {
                    if (i == at) {
                        order[n] = c;
                        widths[n++] = added;
                    }
                    if (i < x->count) {
                        order[n] = i;
                        widths[n++] = x->x[i] - (i ? x->x[i - 1] : x->left);
                    }
                }
                /* the table keeps its width: every column gives a little room */
                long sum = 0;
                for (int i = 0; i < n; ++i) {
                    widths[i] = total > 0 ? (long)((long long)widths[i] * total / (total + added)) : widths[i];
                    if (widths[i] < 200) widths[i] = 200;
                    sum += widths[i];
                }
                widths[n - 1] += total - sum > 0 ? total - sum : 0;
                /* cells already at their narrowest could not give: the widest ones do, so the row is no wider
                 * than the rest of the table */
                while (sum > total) {
                    int widest = 0;
                    for (int i = 1; i < n; ++i) {
                        if (widths[i] > widths[widest]) widest = i;
                    }
                    const long spare = widths[widest] - 200;
                    if (spare <= 0) break;
                    const long take = spare < sum - total ? spare : sum - total;
                    widths[widest] -= take;
                    sum -= take;
                }
                Put(&out, s + x->begin, x->defs_begin - x->begin);
                PutDefs(&out, s, x, order, widths, n);
                PutS(&out, "\r\n");
                for (int i = 0; i <= x->count; ++i) {
                    if (i == at) PutS(&out, i == 0 ? "\\pard\\intbl\\cell " : "\\cell ");
                    if (i < x->count) PutContent(&out, s, x, i);
                }
                Put(&out, s + x->cell_end[x->count - 1], x->end - x->cell_end[x->count - 1]);
                caret_col = at;
            } else if (action == TABLE_DELETE_COL) {
                int n = 0;
                long removed = x->x[c] - (c ? x->x[c - 1] : x->left), sum = 0;
                for (int i = 0; i < x->count; ++i) {
                    if (i == c) continue;
                    order[n] = i;
                    long w = x->x[i] - (i ? x->x[i - 1] : x->left);
                    widths[n] = total - removed > 0 ? (long)((long long)w * total / (total - removed)) : w;
                    sum += widths[n++];
                }
                if (n == 0) { /* a row that is one cell across stays */
                    Put(&out, s + x->begin, x->end - x->begin);
                    continue;
                }
                widths[n - 1] += total - sum > 0 ? total - sum : 0;
                Put(&out, s + x->begin, x->defs_begin - x->begin);
                PutDefs(&out, s, x, order, widths, n);
                PutS(&out, "\r\n");
                BOOL first = TRUE;
                for (int i = 0; i < x->count; ++i) {
                    if (i == c) continue;
                    if (first) {
                        /* the first cell starts its paragraph in the table */
                        size_t from = i == 0 ? x->content_begin : x->cell_end[i - 1];
                        if (strncmp(s + from, "\\pard", 5) != 0) PutS(&out, "\\pard\\intbl ");
                        first = FALSE;
                    }
                    PutContent(&out, s, x, i);
                }
                Put(&out, s + x->cell_end[x->count - 1], x->end - x->cell_end[x->count - 1]);
                caret_col = col < x->count - 1 ? col : col > 0 ? col - 1 : 0;
            } else if (action == TABLE_SPLIT_CELL_2 || action == TABLE_SPLIT_CELL_3 || action == TABLE_MERGE_CELL ||
                       action > TABLE_SPLIT_BASE) {
                if (r != row) {
                    Put(&out, s + x->begin, x->end - x->begin);
                    continue;
                }
                const BOOL merge = action == TABLE_MERGE_CELL;
                const int pieces = action > TABLE_SPLIT_BASE ? action - TABLE_SPLIT_BASE : action == TABLE_SPLIT_CELL_3 ? 3 : 2;
                /* cells that are part of a merged block are left as they are */
                for (int i = c; i <= c + (merge ? 1 : 0) && i < x->count; ++i) {
                    for (size_t p = x->def_begin[i]; p + 3 < x->def_x[i]; ++p) {
                        if (strncmp(s + p, "mgf", 3) == 0 || strncmp(s + p, "mrg", 3) == 0) ok = FALSE;
                    }
                }
                long width = x->x[c] - (c ? x->x[c - 1] : x->left);
                if (merge ? c + 1 >= x->count : (width / pieces < 300 || x->count + pieces - 1 > MAX_COLS)) ok = FALSE;
                if (!ok) break;
                int n = 0;
                for (int i = 0; i < x->count; ++i) {
                    long w = x->x[i] - (i ? x->x[i - 1] : x->left);
                    if (merge && i == c) {
                        order[n] = i;
                        widths[n++] = w + x->x[i + 1] - x->x[i];
                        ++i;
                    } else if (!merge && i == c) {
                        for (int k = 0; k < pieces; ++k) {
                            order[n] = i;
                            widths[n++] = k == pieces - 1 ? w - (w / pieces) * (pieces - 1) : w / pieces;
                        }
                    } else {
                        order[n] = i;
                        widths[n++] = w;
                    }
                }
                Put(&out, s + x->begin, x->defs_begin - x->begin);
                PutDefs(&out, s, x, order, widths, n);
                PutS(&out, "\r\n");
                for (int i = 0; i < x->count; ++i) {
                    if (merge && i == c) {
                        size_t from, mark;
                        CellSpan(s, x, i, &from, &mark);
                        Put(&out, s + from, mark - from);
                        if (both_have_text) PutS(&out, "{ }");
                        continue;
                    }
                    PutContent(&out, s, x, i);
                    if (!merge && i == c) {
                        for (int k = 1; k < pieces; ++k) PutS(&out, "\\cell ");
                    }
                }
                Put(&out, s + x->cell_end[x->count - 1], x->end - x->cell_end[x->count - 1]);
                caret_col = c;
            } else {
                ok = FALSE;
                break;
            }
        }
        PutS(&out, "}");
        ok = ok && !out.failed;
    }
    if (ok) {
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&all);
        ok = StreamInSelection(editor, out.data, out.length);
        if (ok) PutCaret(editor, CellPosition(editor, start, caret_row, caret_col));
    } else {
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&selection);
    }
    TableFree(&texts);
    free(out.data);
    free(parsed);
    free(rtf.data);
    return ok;
}

/* ---- The selection ---------------------------------------------------------------------------------------- */
BOOL TableSelected(HWND editor, int *row, int *col, int *last_row, int *last_col)
{
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    LONG end = 0;
    int cols = 0;
    if (!TableAt(editor, selection.cpMin, NULL, &end, row, col, NULL, &cols)) return FALSE;
    *last_row = *row;
    *last_col = *col;
    if (selection.cpMax > selection.cpMin) {
        /* the last place in the selection that is in a cell: the marks between rows are not */
        for (LONG to = selection.cpMax - 1 < end ? selection.cpMax - 1 : end - 1; to > selection.cpMin; --to) {
            int r = 0, c = 0;
            if (TableAt(editor, to, NULL, NULL, &r, &c, NULL, NULL)) {
                *last_row = r;
                *last_col = c;
                break;
            }
        }
    }
    if (*last_row != *row) {
        *col = 0;
        *last_col = cols > 0 ? cols - 1 : 0;
    } else if (*last_col < *col) {
        int swap = *col;
        *col = *last_col;
        *last_col = swap;
    }
    return TRUE;
}

static BOOL CaretToCell(HWND editor, int row, int col)
{
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    LONG start = 0;
    if (!TableAt(editor, selection.cpMin, &start, NULL, NULL, NULL, NULL, NULL)) return FALSE;
    LONG at = CellPosition(editor, start, row, col);
    PutCaret(editor, at);
    return at >= 0;
}

/* ---- Several changes, one undo step ------------------------------------------------------------------------- */
static void RangeRtf(HWND editor, CHARRANGE range, Bytes *rtf)
{
    EDITSTREAM stream = { 0 };
    stream.dwCookie = (DWORD_PTR)rtf;
    stream.pfnCallback = RtfOut;
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&range);
    SendMessageW(editor, EM_STREAMOUT, SF_RTF | SFF_SELECTION, (LPARAM)&stream);
}

/* The same change to the cursor's table `times` over, which one Ctrl+Z takes back whole: it is worked out on a
 * copy of the table in a text box nobody sees, and the finished table then replaces the old one in one go. */
static BOOL Repeated(HWND editor, int action, int times)
{
    if (times == 1) return TableEdit(editor, action);
    CHARRANGE caret, table;
    int row = 0, col = 0;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&caret);
    if (!TableAt(editor, caret.cpMin, &table.cpMin, &table.cpMax, &row, &col, NULL, NULL)) return FALSE;
    WCHAR class_name[64] = L"";
    GetClassNameW(editor, class_name, (int)(sizeof(class_name) / sizeof(class_name[0])));
    HWND copy = CreateWindowExW(0, class_name, L"", WS_POPUP | ES_MULTILINE, 0, 0, 700, 500, NULL, NULL,
                                GetModuleHandleW(NULL), NULL);
    if (!copy) return FALSE;
    SendMessageW(copy, EM_EXLIMITTEXT, 0, 0x7FFFFFFE);
    Bytes before = { 0 }, after = { 0 };
    RangeRtf(editor, table, &before);
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&caret);
    int done = 0;
    BOOL left = FALSE;
    if (before.data && !before.failed && StreamInSelection(copy, before.data, before.length)) {
        PutCaret(copy, CellPosition(copy, 0, row, col));
        while (done < times && TableEdit(copy, action)) ++done;
        CHARRANGE result, at;
        SendMessageW(copy, EM_EXGETSEL, 0, (LPARAM)&at);
        TableAt(copy, at.cpMin, NULL, NULL, &row, &col, NULL, NULL);
        left = TableAt(copy, 2, &result.cpMin, &result.cpMax, NULL, NULL, NULL, NULL);
        if (done && left) RangeRtf(copy, result, &after);
    }
    DestroyWindow(copy);
    BOOL ok = done > 0;
    if (ok && !left) {
        ok = TableEdit(editor, TABLE_DELETE); /* nothing of it is left */
    } else if (ok) {
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&table);
        ok = after.data && !after.failed && StreamInSelection(editor, after.data, after.length);
        if (ok) PutCaret(editor, CellPosition(editor, table.cpMin, row, col));
        else SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&caret);
    }
    free(before.data);
    free(after.data);
    return ok;
}

BOOL TableMergeSelected(HWND editor)
{
    int row = 0, col = 0, last_row = 0, last_col = 0;
    if (!TableSelected(editor, &row, &col, &last_row, &last_col) || row != last_row || col >= last_col) return FALSE;
    if (!CaretToCell(editor, row, col)) return FALSE;
    return Repeated(editor, TABLE_MERGE_CELL, last_col - col);
}

BOOL TableDeleteSelected(HWND editor, BOOL columns)
{
    int row = 0, col = 0, last_row = 0, last_col = 0;
    if (!TableSelected(editor, &row, &col, &last_row, &last_col)) return FALSE;
    if (columns && row != last_row) return FALSE; /* whole rows are selected: that would be every column */
    const int count = columns ? last_col - col + 1 : last_row - row + 1;
    if (!CaretToCell(editor, row, col)) return FALSE;
    /* all of them: that is the table */
    int rows = 0, cols = 0;
    CHARRANGE at;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&at);
    TableAt(editor, at.cpMin, NULL, NULL, NULL, NULL, &rows, &cols);
    if (count >= (columns ? cols : rows) && !(columns && TableHasMerges(editor, at.cpMin))) {
        return TableEdit(editor, TABLE_DELETE);
    }
    return Repeated(editor, columns ? TABLE_DELETE_COL : TABLE_DELETE_ROW, count);
}

/* ---- Header row, borders shown or not ---------------------------------------------------------------------- */
/* Reads, or sets, bold in the cells of the first row. Read: TRUE when every cell with words in it is bold (in an
 * empty row, when typing would be). */
static BOOL FirstRowBold(HWND editor, BOOL set, BOOL on)
{
    CHARRANGE keep;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&keep);
    LONG length = 0;
    WCHAR *t = RawText(editor, &length);
    if (!t) return FALSE;
    TableMap map;
    if (!MapTable(t, length, keep.cpMin, &map)) {
        free(t);
        return FALSE;
    }
    LONG starts[MAX_COLS + 1], ends[MAX_COLS + 1];
    int cells = RowCells(t, length, map.rows[0], starts, ends, MAX_COLS + 1);
    FreeMap(&map);
    free(t);
    BOOL words = FALSE;
    for (int i = 0; i < cells; ++i) words = words || ends[i] > starts[i];
    BOOL bold = cells > 0;
    SendMessageW(editor, WM_SETREDRAW, FALSE, 0);
    if (set && cells > 0) { /* the row as a whole, so that one Ctrl+Z undoes it */
        CHARRANGE range = { starts[0], ends[cells - 1] + 1 };
        CHARFORMAT2W format;
        memset(&format, 0, sizeof(format));
        format.cbSize = sizeof(format);
        format.dwMask = CFM_BOLD;
        format.dwEffects = on ? CFE_BOLD : 0;
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&range);
        SendMessageW(editor, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&format);
    }
    for (int i = 0; !set && i < cells; ++i) {
        if (words && ends[i] == starts[i]) continue;
        CHARRANGE range = { starts[i], !words ? ends[i] + 1 : ends[i] };
        CHARFORMAT2W format;
        memset(&format, 0, sizeof(format));
        format.cbSize = sizeof(format);
        format.dwMask = CFM_BOLD;
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&range);
        SendMessageW(editor, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&format);
        bold = bold && (format.dwMask & CFM_BOLD) && (format.dwEffects & CFE_BOLD);
    }
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&keep);
    SendMessageW(editor, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(editor, NULL, TRUE);
    return set ? cells > 0 : bold;
}

BOOL TableHasHeader(HWND editor) { return FirstRowBold(editor, FALSE, FALSE); }

BOOL TableToggleHeader(HWND editor) { return FirstRowBold(editor, TRUE, !TableHasHeader(editor)); }

/* The table at the cursor as RTF (the selection stays as it was). */
static BOOL TableRtf(HWND editor, Bytes *rtf)
{
    CHARRANGE keep, all;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&keep);
    if (!TableAt(editor, keep.cpMin, &all.cpMin, &all.cpMax, NULL, NULL, NULL, NULL)) return FALSE;
    SendMessageW(editor, WM_SETREDRAW, FALSE, 0);
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&all);
    EDITSTREAM stream = { 0 };
    stream.dwCookie = (DWORD_PTR)rtf;
    stream.pfnCallback = RtfOut;
    SendMessageW(editor, EM_STREAMOUT, SF_RTF | SFF_SELECTION, (LPARAM)&stream);
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&keep);
    SendMessageW(editor, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(editor, NULL, TRUE);
    return rtf->data && !rtf->failed;
}

BOOL TableBordersHidden(HWND editor)
{
    Bytes rtf = { 0 };
    BOOL hidden = TableRtf(editor, &rtf) && strstr(rtf.data, "\\brdrs") == NULL;
    free(rtf.data);
    return hidden;
}

/* ---- Sorting ----------------------------------------------------------------------------------------------- */
/* The formatting words in force at a place in the RTF: a row that moves has to take them along. */
typedef struct {
    char name[24][12];
    char word[24][20];
    int count;
} RtfState;

static void StateRead(RtfState *state, const char *s, const Token *k)
{
    static const char *const kept[] = { "f", "fs", "cf", "highlight", "b", "i", "ul", "ulnone", "strike", "super",
                                        "sub", "nosupersub", "qc", "qr", "ql", "qj", "li", "ri", "fi" };
    const BOOL plain = strcmp(k->name, "plain") == 0, pard = strcmp(k->name, "pard") == 0;
    if (plain || pard) {
        int n = 0;
        for (int i = 0; i < state->count; ++i) {
            const char *name = state->name[i];
            const BOOL paragraph = name[0] == 'q' || strcmp(name, "li") == 0 || strcmp(name, "ri") == 0 ||
                                   strcmp(name, "fi") == 0;
            if (paragraph == pard) continue; /* this one is reset */
            if (n != i) {
                strcpy_s(state->name[n], sizeof(state->name[n]), name);
                strcpy_s(state->word[n], sizeof(state->word[n]), state->word[i]);
            }
            ++n;
        }
        state->count = n;
        return;
    }
    for (size_t i = 0; i < sizeof(kept) / sizeof(kept[0]); ++i) {
        if (strcmp(k->name, kept[i]) != 0) continue;
        const char *name = strcmp(k->name, "ulnone") == 0 ? "ul" : strcmp(k->name, "nosupersub") == 0 ? "sub"
                           : strcmp(k->name, "super") == 0 ? "sub" : k->name;
        if (name[0] == 'q') name = "qc"; /* one alignment at a time */
        int at = 0;
        while (at < state->count && strcmp(state->name[at], name) != 0) ++at;
        if (at == 24) return;
        if (at == state->count) ++state->count;
        strcpy_s(state->name[at], sizeof(state->name[at]), name);
        size_t length = k->end - k->begin;
        if (length >= sizeof(state->word[at])) length = sizeof(state->word[at]) - 1;
        memcpy(state->word[at], s + k->begin, length);
        state->word[at][length] = '\0';
        return;
    }
}

static int CompareCells(const WCHAR *a, const WCHAR *b, BOOL descending)
{
    if (!*a || !*b) return !*a - !*b; /* empty ones last, either way */
    int order = CompareStringEx(LOCALE_NAME_USER_DEFAULT, LINGUISTIC_IGNORECASE | SORT_DIGITSASNUMBERS, a, -1, b, -1,
                                NULL, NULL, 0) - CSTR_EQUAL;
    return descending ? -order : order;
}

BOOL TableSort(HWND editor, BOOL descending, BOOL selected_only)
{
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    LONG start = 0, end = 0;
    int row = 0, col = 0, rows = 0, first = 0, last = 0, c0 = 0;
    if (!TableAt(editor, selection.cpMin, &start, &end, NULL, &col, &rows, NULL)) return FALSE;
    if (!TableSelected(editor, &row, &c0, &last, &first)) return FALSE;
    first = selected_only ? row : 0;
    if (!selected_only) last = rows - 1;
    if (first == 0 && TableHasHeader(editor)) first = 1;
    if (first >= last) return TRUE; /* nothing to reorder */
    TableData texts = { 0 };
    if (!TableRead(editor, selection.cpMin, &texts)) return FALSE;
    Bytes rtf = { 0 }, out = { 0 };
    RtfRow *parsed = (RtfRow *)calloc((size_t)rows + 4, sizeof(RtfRow));
    int *order = (int *)malloc((size_t)rows * sizeof(int));
    RtfState *states = (RtfState *)calloc((size_t)rows * MAX_COLS, sizeof(RtfState));
    BOOL ok = parsed && order && states && TableRtf(editor, &rtf) &&
              ParseRows(rtf.data, rtf.length, parsed, rows + 4) == rows;
    for (int r = 0; ok && r < rows; ++r) {
        for (int i = 0; i < parsed[r].count; ++i) {
            if (CellFlags(rtf.data, &parsed[r], i)) ok = FALSE; /* merged cells cannot move */
        }
    }
    if (ok) {
        const char *s = rtf.data;
        /* what is in force where each cell starts */
        RtfState now = { 0 };
        int depth = 0, r = 0, i = 0;
        Token k;
        for (size_t at = 0; at < rtf.length && r < rows;) {
            if (at >= parsed[r].content_begin && i == 0) states[r * MAX_COLS] = now, i = 1;
            at = NextToken(s, rtf.length, at, &k);
            if (k.end == k.begin) break;
            if (k.kind == '{') ++depth;
            else if (k.kind == '}') --depth;
            else if (k.kind == 'w' && depth <= 1) StateRead(&now, s, &k);
            if (i > 0 && i < parsed[r].count && at >= parsed[r].cell_end[i - 1]) states[r * MAX_COLS + i] = now, ++i;
            if (at >= parsed[r].end) ++r, i = 0;
        }
        for (int n = 0; n < rows; ++n) order[n] = n;
        for (int n = first + 1; n <= last; ++n) { /* insertion sort: equal rows keep their order */
            const int moved = order[n];
            int at = n;
            while (at > first && CompareCells(TableCell(&texts, moved, col), TableCell(&texts, order[at - 1], col),
                                              descending) < 0) {
                order[at] = order[at - 1];
                --at;
            }
            order[at] = moved;
        }
        Put(&out, s, parsed[0].begin);
        for (int n = 0; n < rows; ++n) {
            const RtfRow *x = &parsed[order[n]];
            Put(&out, s + x->begin, x->content_begin - x->begin);
            for (int c = 0; c < x->count; ++c) {
                const RtfState *state = &states[order[n] * MAX_COLS + c];
                PutS(&out, "\\pard\\intbl\\plain ");
                for (int w = 0; w < state->count; ++w) {
                    PutS(&out, state->word[w]);
                    if (state->word[w][strlen(state->word[w]) - 1] != ' ') PutS(&out, " ");
                }
                PutContent(&out, s, x, c);
            }
            Put(&out, s + x->cell_end[x->count - 1], x->end - x->cell_end[x->count - 1]);
        }
        PutS(&out, "}");
        ok = !out.failed;
    }
    if (ok) {
        CHARRANGE all = { start, end };
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&all);
        ok = StreamInSelection(editor, out.data, out.length);
        if (ok) PutCaret(editor, CellPosition(editor, start, first, col));
    }
    TableFree(&texts);
    free(states);
    free(order);
    free(parsed);
    free(out.data);
    free(rtf.data);
    return ok;
}

/* ---- Cell colours and borders----------------------------------------------------------------------------- */
/* The place of `color` in the colour table of the RTF header, adding it when it is new. */
static int ColorNumber(Bytes *head, COLORREF color)
{
    char entry[48];
    snprintf(entry, sizeof(entry), "\\red%d\\green%d\\blue%d;", GetRValue(color), GetGValue(color), GetBValue(color));
    const char *table = head->data ? strstr(head->data, "{\\colortbl") : NULL;
    Bytes out = { 0 };
    int number = 0;
    if (table) {
        const char *close = strchr(table, '}');
        if (!close) return 0;
        const char *p = strchr(table, ';'); /* entry 0, the automatic colour */
        for (int i = 1; p && p < close; ++i) {
            const char *next = strchr(p + 1, ';');
            if (!next || next > close) break;
            const char *start = p + 1;
            while (*start == '\r' || *start == '\n' || *start == ' ') ++start;
            if ((size_t)(next + 1 - start) == strlen(entry) && strncmp(start, entry, strlen(entry)) == 0) return i;
            p = next;
        }
        for (const char *q = table; q < close; ++q) number += *q == ';';
        Put(&out, head->data, (size_t)(close - head->data));
        PutS(&out, entry);
        Put(&out, close, head->length - (size_t)(close - head->data));
    } else {
        number = 1;
        Put(&out, head->data, head->length);
        PutS(&out, "{\\colortbl ;");
        PutS(&out, entry);
        PutS(&out, "}");
    }
    if (out.failed) {
        free(out.data);
        return 0;
    }
    free(head->data);
    *head = out;
    return number;
}

static BOOL IsBorderWord(const char *name)
{
    return strncmp(name, "clbrdr", 6) == 0 || strncmp(name, "brdr", 4) == 0;
}

BOOL TableStyle(HWND editor, int what, COLORREF color, int twips)
{
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    LONG start = 0, end = 0;
    int row = 0, col = 0, rows = 0;
    if (!TableAt(editor, selection.cpMin, &start, &end, &row, &col, &rows, NULL)) return FALSE;
    /* the cells the selection runs over */
    int last_row = row, last_col = col;
    if (selection.cpMax > selection.cpMin) {
        LONG to = selection.cpMax - 1 < end ? selection.cpMax - 1 : end - 1;
        int r = 0, c = 0;
        if (TableAt(editor, to, NULL, NULL, &r, &c, NULL, NULL)) last_row = r, last_col = c;
    }
    if (last_col < col) {
        int swap = col;
        col = last_col;
        last_col = swap;
    }
    CHARRANGE all = { start, end };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&all);
    Bytes rtf = { 0 };
    EDITSTREAM stream = { 0 };
    stream.dwCookie = (DWORD_PTR)&rtf;
    stream.pfnCallback = RtfOut;
    SendMessageW(editor, EM_STREAMOUT, SF_RTF | SFF_SELECTION, (LPARAM)&stream);
    RtfRow *parsed = (RtfRow *)calloc((size_t)rows + 4, sizeof(RtfRow));
    int count = parsed && rtf.data && !rtf.failed ? ParseRows(rtf.data, rtf.length, parsed, rows + 4) : 0;
    BOOL ok = count == rows && row < count;
    Bytes head = { 0 }, out = { 0 };
    if (ok) {
        const char *s = rtf.data;
        /* how the borders look now, to keep what is not being changed */
        int width = 15, shade = -1;
        for (size_t p = parsed[0].defs_begin; p + 8 < parsed[0].def_x[0]; ++p) {
            if (strncmp(s + p, "\\brdrw", 6) == 0) width = atoi(s + p + 6);
            if (strncmp(s + p, "\\brdrcf", 7) == 0) shade = atoi(s + p + 7);
        }
        Put(&head, s, parsed[0].begin);
        int fill = what == TABLE_STYLE_FILL && color != CLR_NONE ? ColorNumber(&head, color) : 0;
        if (what == TABLE_STYLE_BORDER_COLOR) shade = ColorNumber(&head, color);
        else if (shade < 0) shade = ColorNumber(&head, RGB(150, 150, 150));
        if (what == TABLE_STYLE_BORDER_WIDTH) width = twips > 75 ? 75 : twips;
        if (what == TABLE_STYLE_BORDER_COLOR && width <= 0) width = 15;
        Put(&out, head.data, head.length);
        for (int r = 0; r < count; ++r) {
            const RtfRow *x = &parsed[r];
            Put(&out, s + x->begin, x->defs_begin - x->begin);
            for (int i = 0; i < x->count; ++i) {
                const BOOL chosen = what != TABLE_STYLE_FILL || (r >= row && r <= last_row && i >= col && i <= last_col);
                Token k;
                size_t at = x->def_begin[i], cellx = x->def_end[i];
                while (at < x->def_x[i]) {
                    size_t next = NextToken(s, x->def_x[i], at, &k);
                    if (k.end == k.begin) break;
                    if (k.kind == 'w' && strcmp(k.name, "cellx") == 0) {
                        cellx = k.begin;
                        break;
                    }
                    BOOL drop = FALSE;
                    if (k.kind == 'w' && chosen) {
                        drop = what == TABLE_STYLE_FILL ? strcmp(k.name, "clcbpat") == 0 || strcmp(k.name, "clshdng") == 0
                                                        : IsBorderWord(k.name);
                    }
                    if (!drop) Put(&out, s + k.begin, k.end - k.begin);
                    at = next;
                }
                if (what != TABLE_STYLE_FILL && width > 0) {
                    static const char *const side[] = { "\\clbrdrl", "\\clbrdrt", "\\clbrdrr", "\\clbrdrb" };
                    for (int b = 0; b < 4; ++b) {
                        PutS(&out, side[b]);
                        PutF(&out, "\\brdrw%lld", width);
                        PutF(&out, "\\brdrs\\brdrcf%lld ", shade);
                    }
                }
                if (chosen && fill) PutF(&out, "\\clcbpat%lld", fill);
                Put(&out, s + cellx, x->def_end[i] - cellx);
            }
            Put(&out, s + x->content_begin, x->end - x->content_begin);
        }
        PutS(&out, "}");
        ok = !out.failed && !head.failed;
    }
    if (ok) {
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&all);
        ok = StreamInSelection(editor, out.data, out.length);
        if (ok) PutCaret(editor, CellPosition(editor, start, row, col));
    } else {
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&selection);
    }
    free(head.data);
    free(out.data);
    free(parsed);
    free(rtf.data);
    return ok;
}

/* ---- A new table from data -------------------------------------------------------------------------------- */
static void PutRtfText(Bytes *b, const WCHAR *text)
{
    for (const WCHAR *p = text; p && *p; ++p) {
        WCHAR c = *p;
        if (c == L'\\' || c == L'{' || c == L'}') {
            char escaped[2] = { '\\', (char)c };
            Put(b, escaped, 2);
        } else if (c == L'\n') {
            PutS(b, "\\line ");
        } else if (c == L'\t') {
            PutS(b, "\\tab ");
        } else if (c == L'\r') {
            continue;
        } else if (c >= 0x20 && c < 0x7F) {
            char ascii = (char)c;
            Put(b, &ascii, 1);
        } else if (c >= 0x20) {
            PutF(b, "\\u%lld?", (long long)(short)c);
        }
    }
}

static const TableMerge *MergeAt(const TableData *table, int row, int col)
{
    for (int i = 0; i < table->merge_count; ++i) {
        const TableMerge *m = &table->merges[i];
        if (row >= m->row && row < m->row + m->rows && col >= m->col && col < m->col + m->cols) return m;
    }
    return NULL;
}

/* The right edge of every column, in twips: each column as wide as what is in it, the table `total` wide, and no
 * word broken while there is room for the longest one of every column. */
static void ColumnEdges(HWND editor, const TableData *table, BOOL header, long total, long *edges)
{
    double natural[MAX_COLS], least[MAX_COLS], natural_sum = 0, least_sum = 0;
    HDC dc = GetDC(editor);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSY) : 0;
    if (dpi <= 0) dpi = 96;
    HFONT font = CreateFontW(-MulDiv(11, dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0,
                             L"Segoe UI");
    HGDIOBJ old = dc && font ? SelectObject(dc, font) : NULL;
    for (int c = 0; c < table->cols; ++c) {
        int line_px = 0, word_px = 0;
        for (int r = 0; dc && r < table->rows; ++r) {
            const TableMerge *m = MergeAt(table, r, c);
            if (m && m->cols > 1) continue; /* a title across columns has room enough */
            const WCHAR *at = TableCell(table, r, c);
            const int extra = header && r == 0 ? 108 : 100; /* per cent: the header is bold */
            while (*at) {
                size_t length = wcscspn(at, L"\n");
                SIZE size = { 0 };
                GetTextExtentPoint32W(dc, at, (int)(length > 200 ? 200 : length), &size);
                if (size.cx * extra / 100 > line_px) line_px = size.cx * extra / 100;
                for (size_t i = 0; i < length;) {
                    size_t word = 0;
                    while (i + word < length && at[i + word] != L' ') ++word;
                    GetTextExtentPoint32W(dc, at + i, (int)(word > 40 ? 40 : word), &size);
                    if (size.cx * extra / 100 > word_px) word_px = size.cx * extra / 100;
                    i += word + 1;
                }
                at += length + (at[length] ? 1 : 0);
            }
        }
        /* cell margins and borders */
        natural[c] = line_px * 1440.0 / dpi + 300;
        least[c] = word_px * 1440.0 / dpi + 300;
        natural_sum += natural[c];
        least_sum += least[c];
    }
    if (old) SelectObject(dc, old);
    if (font) DeleteObject(font);
    if (dc) ReleaseDC(editor, dc);
    double run = 0;
    for (int c = 0; c < table->cols; ++c) {
        double width;
        if (natural_sum <= total) width = natural[c] * total / natural_sum;
        else if (least_sum < total) width = least[c] + (natural[c] - least[c]) * (total - least_sum) / (natural_sum - least_sum);
        else width = least[c] * total / least_sum;
        run += width;
        edges[c] = c == table->cols - 1 ? total : (long)run;
    }
}

LONG TableTextRange(HWND editor, LONG from, LONG to, WCHAR *out)
{
    GETTEXTLENGTHEX ask = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    LONG length = (LONG)SendMessageW(editor, EM_GETTEXTLENGTHEX, (WPARAM)&ask, 0);
    if (from < 0) from = 0;
    if (to < 0 || to > length) to = length;
    out[0] = L'\0';
    if (to <= from) return 0;
    TEXTRANGEW range = { { from, to }, out };
    LONG got = (LONG)SendMessageW(editor, EM_GETTEXTRANGE, 0, (LPARAM)&range);
    if (got == to - from) return got; /* no table in here */
    LONG all = 0;
    WCHAR *text = RawText(editor, &all);
    if (!text) return got > 0 ? got : 0;
    if (to > all) to = all;
    LONG count = 0;
    for (LONG i = from; i < to; ++i) {
        const WCHAR c = text[i];
        out[count++] = c == 0xFFF9 || c == 0xFFFB || c == 7 ? L'\t' : c;
    }
    out[count] = L'\0';
    free(text);
    return count;
}

LONG TableTextCellLines(HWND editor, LONG length, WCHAR *out)
{
    LONG got = TableTextRange(editor, 0, length, out);
    LONG all = 0;
    WCHAR *raw = got > 0 ? RawText(editor, &all) : NULL;
    if (!raw) return got;
    int depth = 0; /* a row starts with U+FFF9 and ends with U+FFFB, each followed by \r */
    for (LONG i = 0; i < got && i < all; ++i) {
        if (raw[i] == 0xFFF9) ++depth;
        else if (raw[i] == 0xFFFB && depth) --depth;
        else if (depth && (raw[i] == L'\r' || raw[i] == L'\v') && i && raw[i - 1] != 0xFFF9 && raw[i - 1] != 0xFFFB) {
            out[i] = L' ';
        }
    }
    free(raw);
    return got;
}

void TableLeave(HWND editor)
{
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    LONG end = 0;
    if (!TableAt(editor, selection.cpMax, NULL, &end, NULL, NULL, NULL, NULL) &&
        !TableAt(editor, selection.cpMin, NULL, &end, NULL, NULL, NULL, NULL)) return;
    CHARRANGE after = { end, end };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&after);
}

void TableStepOutside(HWND editor)
{
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    LONG end = 0;
    if (!TableAt(editor, selection.cpMin, NULL, &end, NULL, NULL, NULL, NULL)) return;
    CHARRANGE after = { end, end };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&after);
    SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)L"\r");
}

BOOL TableInsertData(HWND editor, const TableData *table, BOOL header)
{
    if (!table || table->rows < 1 || table->cols < 1 || table->cols > MAX_COLS) return FALSE;
    TableStepOutside(editor);
    RECT room;
    GetClientRect(editor, &room);
    UINT dpi = GetDpiForWindow(editor);
    if (!dpi) dpi = 96;
    long total = (long)((room.right - room.left - 48) * 1440LL / dpi);
    if (total < table->cols * 700) total = table->cols * 700;
    if (total > 15000 && table->cols * 700 <= 15000) total = 15000;
    long edges[MAX_COLS];
    ColumnEdges(editor, table, header, total, edges);
    /* A table starts on a line of its own, and rows that touch are one table, so it needs an empty line between it
     * and a table above or below. Those line breaks go in with the table, so that one Ctrl+Z takes it all back. */
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    LONG line = (LONG)SendMessageW(editor, EM_EXLINEFROMCHAR, 0, selection.cpMin);
    LONG line_start = (LONG)SendMessageW(editor, EM_LINEINDEX, (WPARAM)line, 0);
    const BOOL break_before = selection.cpMin != line_start ||
        (selection.cpMin > 1 && TableAt(editor, selection.cpMin - 2, NULL, NULL, NULL, NULL, NULL, NULL));
    const BOOL break_after = selection.cpMin == selection.cpMax &&
        TableAt(editor, selection.cpMin + 1, NULL, NULL, NULL, NULL, NULL, NULL);
    Bytes b = { 0 };
    PutS(&b, "{\\rtf1\\ansi\\ansicpg1252\\deff0\\uc1{\\fonttbl{\\f0\\fnil Segoe UI;}}"
             "{\\colortbl ;\\red150\\green150\\blue150;}\\viewkind4\r\n");
    if (break_before) PutS(&b, "\\pard\\f0\\fs22\\par\r\n");
    for (int r = 0; r < table->rows; ++r) {
        PutS(&b, "\\trowd\\trgaph80\\trpaddl80\\trpaddr80\\trpaddfl3\\trpaddfr3\r\n");
        for (int c = 0; c < table->cols; ++c) {
            const TableMerge *m = MergeAt(table, r, c);
            if (m && m->cols > 1) PutS(&b, c == m->col ? "\\clmgf" : "\\clmrg");
            if (m && m->rows > 1) PutS(&b, r == m->row ? "\\clvmgf" : "\\clvmrg");
            PutS(&b, "\\clbrdrl\\brdrw15\\brdrs\\brdrcf1\\clbrdrt\\brdrw15\\brdrs\\brdrcf1"
                     "\\clbrdrr\\brdrw15\\brdrs\\brdrcf1\\clbrdrb\\brdrw15\\brdrs\\brdrcf1 \\cellx");
            PutF(&b, "%lld", (long long)edges[c]);
        }
        PutS(&b, "\r\n\\pard\\intbl\\f0\\fs22 ");
        BOOL bold = header && r == 0 && table->rows > 1;
        for (int c = 0; c < table->cols; ++c) {
            if (bold) PutS(&b, "\\b ");
            PutRtfText(&b, TableCell(table, r, c));
            PutS(&b, bold ? "\\b0\\cell " : "\\cell ");
        }
        PutS(&b, "\\row\r\n");
    }
    if (break_after) PutS(&b, "\\pard\\f0\\fs22\\par\r\n");
    PutS(&b, "}");
    if (b.failed) {
        free(b.data);
        return FALSE;
    }
    BOOL ok = StreamInSelection(editor, b.data, b.length);
    free(b.data);
    if (ok) PutCaret(editor, CellPosition(editor, selection.cpMin + (break_before ? 1 : 0), 0, 0));
    return ok;
}

/* ---- CSV and tab separated text --------------------------------------------------------------------------- */
BOOL TableParseDelimited(const WCHAR *text, size_t length, TableData *table)
{
    memset(table, 0, sizeof(*table));
    if (!text) return FALSE;
    if (length && text[0] == 0xFEFF) {
        ++text;
        --length;
    }
    /* the separator: tab, else the more common of ; and , in the first line (outside quotes) */
    size_t tabs = 0, semis = 0, commas = 0;
    BOOL quoted = FALSE;
    for (size_t i = 0; i < length; ++i) {
        WCHAR c = text[i];
        if (c == L'"') quoted = !quoted;
        if (quoted) continue;
        if (c == L'\r' || c == L'\n') break;
        tabs += c == L'\t';
        semis += c == L';';
        commas += c == L',';
    }
    WCHAR separator = tabs ? L'\t' : semis > commas ? L';' : L',';
    Grid grid = { 0 };
    WCHAR *cell = (WCHAR *)malloc((length + 1) * sizeof(WCHAR));
    if (!cell) return FALSE;
    size_t n = 0;
    int row = 0, col = 0;
    BOOL ok = TRUE, at_start = TRUE;
    quoted = FALSE;
    for (size_t i = 0; ok && i <= length; ++i) {
        WCHAR c = i < length ? text[i] : L'\n';
        if (quoted) {
            if (c == L'"' && i + 1 < length && text[i + 1] == L'"') {
                cell[n++] = L'"';
                ++i;
            } else if (c == L'"') {
                quoted = FALSE;
            } else if (c != L'\r' && i < length) {
                cell[n++] = c;
            } else if (i == length) {
                quoted = FALSE;
                --i; /* an unclosed quote: the file ends the cell */
            }
            continue;
        }
        if (c == L'"' && at_start) {
            quoted = TRUE;
            at_start = FALSE;
            continue;
        }
        if (c == separator || c == L'\n' || c == L'\r') {
            cell[n] = L'\0';
            WCHAR *copy = n ? _wcsdup(cell) : NULL;
            ok = GridSet(&grid, row, col, copy);
            n = 0;
            at_start = TRUE;
            if (c == separator) {
                ++col;
            } else {
                if (c == L'\r' && i + 1 < length && text[i + 1] == L'\n') ++i;
                ++row;
                col = 0;
            }
            continue;
        }
        cell[n++] = c;
        at_start = FALSE;
    }
    free(cell);
    if (!ok) {
        GridFinish(&grid, table);
        TableFree(table);
        return FALSE;
    }
    return GridFinish(&grid, table);
}

static WCHAR *ReadTextFile(const WCHAR *path, size_t *length)
{
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return NULL;
    LARGE_INTEGER size = { 0 };
    char *bytes = NULL;
    DWORD got = 0;
    if (GetFileSizeEx(file, &size) && size.QuadPart < 64LL * 1024 * 1024) {
        bytes = (char *)malloc((size_t)size.QuadPart + 2);
        if (bytes && !ReadFile(file, bytes, (DWORD)size.QuadPart, &got, NULL)) got = 0;
    }
    CloseHandle(file);
    if (!bytes) return NULL;
    bytes[got] = 0;
    bytes[got + 1] = 0;
    WCHAR *text = NULL;
    if (got >= 2 && (BYTE)bytes[0] == 0xFF && (BYTE)bytes[1] == 0xFE) { /* UTF-16 */
        size_t n = (got - 2) / 2;
        text = (WCHAR *)malloc((n + 1) * sizeof(WCHAR));
        if (text) {
            memcpy(text, bytes + 2, n * sizeof(WCHAR));
            text[n] = L'\0';
            *length = n;
        }
    } else {
        const char *from = bytes;
        int n = (int)got;
        if (n >= 3 && (BYTE)from[0] == 0xEF && (BYTE)from[1] == 0xBB && (BYTE)from[2] == 0xBF) {
            from += 3;
            n -= 3;
        }
        UINT page = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, from, n, NULL, 0) > 0 || n == 0 ? CP_UTF8 : CP_ACP;
        int wide = MultiByteToWideChar(page, 0, from, n, NULL, 0);
        text = (WCHAR *)malloc(((size_t)wide + 1) * sizeof(WCHAR));
        if (text) {
            MultiByteToWideChar(page, 0, from, n, text, wide);
            text[wide] = L'\0';
            *length = (size_t)wide;
        }
    }
    free(bytes);
    return text;
}

/* ---- Excel workbooks (.xlsx: a zip of XML files) ---------------------------------------------------------- */
static char *ReadWholeFile(const WCHAR *path, size_t *length)
{
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return NULL;
    LARGE_INTEGER size = { 0 };
    char *data = NULL;
    DWORD got = 0;
    if (GetFileSizeEx(file, &size) && size.QuadPart < 256LL * 1024 * 1024) {
        data = (char *)malloc((size_t)size.QuadPart + 1);
        if (data && !ReadFile(file, data, (DWORD)size.QuadPart, &got, NULL)) got = 0;
        if (data) data[got] = '\0';
    }
    CloseHandle(file);
    if (length) *length = got;
    return data;
}

static void DeleteTree(const WCHAR *dir)
{
    WCHAR pattern[MAX_PATH * 2];
    swprintf_s(pattern, _countof(pattern), L"%s\\*", dir);
    WIN32_FIND_DATAW found;
    HANDLE find = FindFirstFileW(pattern, &found);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(found.cFileName, L".") == 0 || wcscmp(found.cFileName, L"..") == 0) continue;
            WCHAR path[MAX_PATH * 2];
            swprintf_s(path, _countof(path), L"%s\\%s", dir, found.cFileName);
            if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) DeleteTree(path);
            else DeleteFileW(path);
        } while (FindNextFileW(find, &found));
        FindClose(find);
    }
    RemoveDirectoryW(dir);
}

/* Unpacks the workbook with tar.exe, which comes with Windows 10 and 11 and reads zip files. */
static BOOL Unzip(const WCHAR *zip, const WCHAR *dir)
{
    WCHAR tar[MAX_PATH];
    UINT n = GetSystemDirectoryW(tar, MAX_PATH);
    if (!n || n > MAX_PATH - 10) return FALSE;
    wcscat_s(tar, MAX_PATH, L"\\tar.exe");
    if (GetFileAttributesW(tar) == INVALID_FILE_ATTRIBUTES) return FALSE;
    WCHAR command[MAX_PATH * 4];
    swprintf_s(command, _countof(command), L"\"%s\" -xf \"%s\" -C \"%s\"", tar, zip, dir);
    STARTUPINFOW startup = { sizeof(startup) };
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION process = { 0 };
    if (!CreateProcessW(tar, command, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, dir, &startup, &process)) return FALSE;
    BOOL done = WaitForSingleObject(process.hProcess, 60000) == WAIT_OBJECT_0;
    if (!done) TerminateProcess(process.hProcess, 1);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return done;
}

/* XML text with its entities (&amp; &#233; ...) and Excel's _xHHHH_ escapes turned back into characters. */
static WCHAR *XmlText(const char *from, const char *to)
{
    size_t n = (size_t)(to - from);
    char *plain = (char *)malloc(n + 1);
    if (!plain) return NULL;
    size_t k = 0;
    for (const char *p = from; p < to;) {
        if (*p == '&') {
            const char *semi = memchr(p, ';', (size_t)(to - p));
            if (semi && semi - p < 12) {
                unsigned long code = 0;
                if (p[1] == '#') code = p[2] == 'x' || p[2] == 'X' ? strtoul(p + 3, NULL, 16) : strtoul(p + 2, NULL, 10);
                else if (strncmp(p, "&amp;", 5) == 0) code = '&';
                else if (strncmp(p, "&lt;", 4) == 0) code = '<';
                else if (strncmp(p, "&gt;", 4) == 0) code = '>';
                else if (strncmp(p, "&quot;", 6) == 0) code = '"';
                else if (strncmp(p, "&apos;", 6) == 0) code = '\'';
                if (code) {
                    WCHAR wide[2];
                    int count = 1;
                    if (code > 0xFFFF) {
                        code -= 0x10000;
                        wide[0] = (WCHAR)(0xD800 + (code >> 10));
                        wide[1] = (WCHAR)(0xDC00 + (code & 0x3FF));
                        count = 2;
                    } else {
                        wide[0] = (WCHAR)code;
                    }
                    k += (size_t)WideCharToMultiByte(CP_UTF8, 0, wide, count, plain + k, (int)(n - k), NULL, NULL);
                    p = semi + 1;
                    continue;
                }
            }
        }
        plain[k++] = *p++;
    }
    plain[k] = '\0';
    WCHAR *text = Wide(plain, (int)k);
    free(plain);
    if (!text) return NULL;
    /* _x000D_ and the like */
    WCHAR *w = text;
    for (WCHAR *r = text; *r;) {
        unsigned code = 0;
        if (r[0] == L'_' && r[1] == L'x' && iswxdigit(r[2]) && iswxdigit(r[3]) && iswxdigit(r[4]) &&
            iswxdigit(r[5]) && r[6] == L'_' && swscanf_s(r + 2, L"%4x", &code) == 1) {
            if (code != 0x0D) *w++ = (WCHAR)code;
            r += 7;
        } else {
            *w++ = *r++;
        }
    }
    *w = L'\0';
    return text;
}

/* The value of attribute `name` in the tag that starts at `tag` (up to its '>'). */
static BOOL Attribute(const char *tag, const char *name, const char **value, size_t *length)
{
    size_t n = strlen(name);
    const char *end = strchr(tag, '>');
    if (!end) return FALSE;
    for (const char *p = tag + 1; p + n + 2 < end; ++p) {
        if ((p[-1] == ' ' || p[-1] == '\t' || p[-1] == '\n' || p[-1] == '\r') && strncmp(p, name, n) == 0 &&
            p[n] == '=' && (p[n + 1] == '"' || p[n + 1] == '\'')) {
            char quote = p[n + 1];
            const char *close = memchr(p + n + 2, quote, (size_t)(end - (p + n + 2)));
            if (!close) return FALSE;
            *value = p + n + 2;
            *length = (size_t)(close - *value);
            return TRUE;
        }
    }
    return FALSE;
}

/* The next element named `name` at or after `from` (not one whose name only starts the same). */
static const char *FindTag(const char *from, const char *limit, const char *name)
{
    size_t n = strlen(name);
    for (const char *p = from; p && (!limit || p < limit); ++p) {
        p = strchr(p, '<');
        if (!p || (limit && p >= limit)) return NULL;
        if (strncmp(p + 1, name, n) == 0 && (p[n + 1] == ' ' || p[n + 1] == '>' || p[n + 1] == '/' ||
                                              p[n + 1] == '\t' || p[n + 1] == '\r' || p[n + 1] == '\n')) {
            return p;
        }
    }
    return NULL;
}

/* All the <t> texts inside [from, to) joined (rich text runs), leaving out phonetic hints (<rPh>). */
static WCHAR *JoinedText(const char *from, const char *to)
{
    Bytes b = { 0 };
    for (const char *p = from; p && p < to;) {
        const char *t = FindTag(p, to, "t");
        const char *ph = FindTag(p, to, "rPh");
        if (ph && (!t || ph < t)) {
            const char *close = strstr(ph, "</rPh>");
            p = close ? close + 6 : NULL;
            continue;
        }
        if (!t) break;
        const char *open_end = strchr(t, '>');
        if (!open_end) break;
        if (open_end[-1] == '/') {
            p = open_end + 1;
            continue;
        }
        const char *close = strstr(open_end, "</t>");
        if (!close || close > to) break;
        Put(&b, open_end + 1, (size_t)(close - open_end - 1));
        p = close + 4;
    }
    WCHAR *text = b.data ? XmlText(b.data, b.data + b.length) : _wcsdup(L"");
    free(b.data);
    return text;
}

static BOOL IsDateFormat(int id, const char *code)
{
    if ((id >= 14 && id <= 22) || (id >= 45 && id <= 47)) return TRUE;
    if (!code) return FALSE;
    BOOL quoted = FALSE, bracket = FALSE;
    for (const char *p = code; *p; ++p) {
        if (*p == '"') quoted = !quoted;
        else if (*p == '[') bracket = TRUE;
        else if (*p == ']') bracket = FALSE;
        else if (*p == '\\') ++p;
        else if (!quoted && !bracket && strchr("dDmMyYhHsS", *p)) return _strnicmp(code, "General", 7) != 0;
        if (!*p) break;
    }
    return FALSE;
}

/* An Excel date (days since 30 December 1899; in 1904 workbooks since 1 January 1904) as text. */
static WCHAR *DateText(double serial, BOOL date1904, BOOL with_time)
{
    if (date1904) serial += 1462;
    if (serial < 0 || serial > 2958465) return NULL;
    SYSTEMTIME base = { 1899, 12, 0, 30, 0, 0, 0, 0 };
    FILETIME file;
    SystemTimeToFileTime(&base, &file);
    ULARGE_INTEGER value;
    value.LowPart = file.dwLowDateTime;
    value.HighPart = file.dwHighDateTime;
    value.QuadPart += (ULONGLONG)(serial * 864000000000.0 + 0.5);
    file.dwLowDateTime = value.LowPart;
    file.dwHighDateTime = value.HighPart;
    SYSTEMTIME when;
    FileTimeToSystemTime(&file, &when);
    WCHAR text[96] = L"";
    BOOL whole_day = when.wHour == 0 && when.wMinute == 0 && when.wSecond == 0;
    if (serial >= 1.0) GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &when, NULL, text, 64, NULL);
    if (with_time && (!whole_day || serial < 1.0)) {
        size_t used = wcslen(text);
        if (used) text[used++] = L' ';
        GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &when, NULL, text + used, (int)(96 - used));
    }
    return _wcsdup(text);
}

static WCHAR *NumberText(const char *value)
{
    double number = strtod(value, NULL);
    char text[64];
    snprintf(text, sizeof(text), "%.15g", number);
    return Wide(text, -1);
}

BOOL TableFormatNumber(double value, const WCHAR *code, const WCHAR *decimal, const WCHAR *thousands, WCHAR *out,
                       size_t capacity)
{
    if (!code || !*code || !out || !capacity || !isfinite(value) || fabs(value) >= 1e15) return FALSE;
    /* "positive;negative;zero;text": the part for this number */
    const WCHAR *part[4] = { code };
    int parts = 1, quoted = 0;
    for (const WCHAR *p = code; *p && parts < 4; ++p) {
        if (*p == L'"') quoted = !quoted;
        else if (*p == L'\\' && p[1]) ++p;
        else if (*p == L';' && !quoted) part[parts++] = p + 1;
    }
    int use = value < 0 && parts > 1 ? 1 : value == 0 && parts > 2 ? 2 : 0;
    BOOL sign = value < 0 && use == 0; /* a part of its own says how a negative looks */

    WCHAR before[64] = L"", after[64] = L"";
    size_t nb = 0, na = 0;
    int whole = 0, least = 0, most = 0, scale = 0, commas = 0;
    BOOL digits = FALSE, point = FALSE, grouped = FALSE, percent = FALSE;
#define LITERAL(ch) do { if (digits) { if (na < 63) after[na++] = (ch); } else if (nb < 63) before[nb++] = (ch); } while (0)
    for (const WCHAR *p = part[use]; *p && *p != L';'; ++p) {
        WCHAR c = *p;
        if (c == L'"') {
            for (++p; *p && *p != L'"'; ++p) LITERAL(*p);
            if (!*p) break;
        } else if (c == L'\\') {
            if (!p[1]) break;
            ++p;
            LITERAL(*p);
        } else if (c == L'_') { /* a space as wide as the next character */
            if (!p[1]) break;
            ++p;
        } else if (c == L'*') { /* fill the cell with the next character */
            if (!p[1]) break;
            ++p;
        } else if (c == L'[') { /* [$£-809] is a currency sign; colours and conditions are left out */
            const WCHAR *end = wcschr(p, L']');
            if (!end) break;
            if (p[1] == L'$') {
                for (const WCHAR *q = p + 2; q < end && *q != L'-'; ++q) LITERAL(*q);
            }
            p = end;
        } else if (c == L'0' || c == L'#' || c == L'?') {
            if (commas) grouped = TRUE, commas = 0;
            digits = TRUE;
            if (point) {
                ++most;
                if (c == L'0') least = most;
            } else if (c == L'0') {
                ++whole;
            }
        } else if (c == L'.') {
            point = TRUE;
        } else if (c == L',' && digits) {
            ++commas;
        } else if (c == L'%') {
            percent = TRUE;
            LITERAL(c);
        } else if (c == L'/' || c == L'@' || ((c == L'E' || c == L'e') && (p[1] == L'+' || p[1] == L'-')) ||
                   _wcsnicmp(p, L"General", 7) == 0) {
            return FALSE;
        } else {
            LITERAL(c);
        }
    }
#undef LITERAL
    scale = commas; /* commas after the last digit divide by a thousand each */
    double number = fabs(value);
    if (percent) number *= 100.0;
    while (scale-- > 0) number /= 1000.0;
    if (most > 15) most = 15;
    if (least > most) least = most;
    WCHAR text[96] = L"";
    if (digits) {
        /* a hair up, so that 2.675 shows as 2.68 as it does in Excel */
        swprintf_s(text, _countof(text), L"%.*f", most, number * (1.0 + 4e-16));
    }
    WCHAR *dot = wcschr(text, L'.');
    int int_len = (int)(dot ? (size_t)(dot - text) : wcslen(text));
    WCHAR fraction[24] = L"";
    if (dot) wcscpy_s(fraction, _countof(fraction), dot + 1);
    int f = (int)wcslen(fraction);
    while (f > least && fraction[f - 1] == L'0') fraction[--f] = 0;
    if (whole == 0 && int_len == 1 && text[0] == L'0') int_len = 0;
    WCHAR body[128] = L"";
    size_t n = 0;
    for (int i = int_len; i < whole && n < 100; ++i) body[n++] = L'0';
    for (int i = 0; i < int_len && n < 100; ++i) {
        if (grouped && i && (int_len - i) % 3 == 0) {
            for (const WCHAR *t = thousands; *t && n < 100; ++t) body[n++] = *t;
        }
        body[n++] = text[i];
    }
    body[n] = 0;
    if (f) {
        wcscat_s(body, _countof(body), decimal);
        wcscat_s(body, _countof(body), fraction);
    }
    before[nb] = 0;
    after[na] = 0;
    _snwprintf_s(out, capacity, _TRUNCATE, L"%s%s%s%s", sign ? L"-" : L"", before, body, after);
    return TRUE;
}

/* The format codes Excel does not write into the workbook because every copy of it knows them. */
static const WCHAR *BuiltInFormat(int id)
{
    switch (id) {
    case 1: return L"0";
    case 2: return L"0.00";
    case 3: return L"#,##0";
    case 4: return L"#,##0.00";
    case 9: return L"0%";
    case 10: return L"0.00%";
    case 37: case 38: return L"#,##0;(#,##0)";
    case 39: case 40: return L"#,##0.00;(#,##0.00)";
    default: return NULL;
    }
}

/* <mergeCell ref="A1:E1"/>: the merged blocks of the sheet, cut to the part that was read. */
static void ReadMerges(const char *data, TableData *table)
{
    for (const char *p = FindTag(data, NULL, "mergeCell"); p; p = FindTag(p + 1, NULL, "mergeCell")) {
        const char *ref;
        size_t length;
        if (!Attribute(p, "ref", &ref, &length)) continue;
        int col[2] = { 0, 0 }, row[2] = { 0, 0 };
        size_t i = 0;
        for (int end = 0; end < 2; ++end) {
            while (i < length && ref[i] >= 'A' && ref[i] <= 'Z' && col[end] < 100000) col[end] = col[end] * 26 + (ref[i++] - 'A' + 1);
            while (i < length && ref[i] >= '0' && ref[i] <= '9' && row[end] < 1000000) row[end] = row[end] * 10 + (ref[i++] - '0');
            if (i < length && ref[i] == ':') ++i;
        }
        TableMerge m = { row[0] - 1, col[0] - 1, row[1] - row[0] + 1, col[1] - col[0] + 1 };
        if (m.row < 0 || m.col < 0 || m.row >= table->rows || m.col >= table->cols) continue;
        if (m.rows > table->rows - m.row) m.rows = table->rows - m.row;
        if (m.cols > table->cols - m.col) m.cols = table->cols - m.col;
        if (m.rows < 1 || m.cols < 1 || (m.rows == 1 && m.cols == 1) || table->merge_count >= 2000) continue;
        TableMerge *grown = (TableMerge *)realloc(table->merges, (size_t)(table->merge_count + 1) * sizeof(*grown));
        if (!grown) return;
        table->merges = grown;
        table->merges[table->merge_count++] = m;
    }
}

static void SetError(WCHAR *error, size_t capacity, const WCHAR *text)
{
    if (error && capacity) wcscpy_s(error, capacity, text);
}

static BOOL LoadXlsx(const WCHAR *path, int sheet, TableData *table, WCHAR **sheet_names, WCHAR *error,
                     size_t error_capacity)
{
    WCHAR dir[MAX_PATH];
    WCHAR temp[MAX_PATH];
    if (!GetTempPathW(MAX_PATH, temp)) return FALSE;
    swprintf_s(dir, MAX_PATH, L"%sNoted-xlsx-%08lX", temp, (unsigned long)GetTickCount());
    CreateDirectoryW(dir, NULL);
    BOOL ok = FALSE;
    char *workbook = NULL, *rels = NULL, *shared = NULL, *styles = NULL, *data = NULL;
    WCHAR **strings = NULL;
    int string_count = 0;
    int *xf_formats = NULL, xf_count = 0;
    BOOL *date_ids = NULL;
    WCHAR **codes = NULL; /* the number format of each cell style, NULL for a plain number */
    WCHAR decimal[8] = L".", thousands[8] = L",";
    GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_SDECIMAL, decimal, _countof(decimal));
    GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_STHOUSAND, thousands, _countof(thousands));
    Grid grid = { 0 };
    if (!Unzip(path, dir)) {
        SetError(error, error_capacity, L"Noted could not open the workbook (reading Excel files needs Windows 10 "
                                        L"or later). In Excel, save the sheet as a CSV file and import that.");
        goto done;
    }
    WCHAR file[MAX_PATH * 2];
    swprintf_s(file, _countof(file), L"%s\\xl\\workbook.xml", dir);
    workbook = ReadWholeFile(file, NULL);
    swprintf_s(file, _countof(file), L"%s\\xl\\_rels\\workbook.xml.rels", dir);
    rels = ReadWholeFile(file, NULL);
    if (!workbook && !rels && error && error_capacity && !error[0]) {
        SetError(error, error_capacity, L"This file is not an Excel workbook (.xlsx), or it is damaged.");
    }
    if (!workbook || !rels) {
        SetError(error, error_capacity, L"This file is not an Excel workbook (.xlsx).");
        goto done;
    }
    BOOL date1904 = strstr(workbook, "date1904=\"1\"") || strstr(workbook, "date1904=\"true\"");
    /* the sheets, in order */
    Bytes names = { 0 };
    char target[MAX_PATH] = "";
    int index = 0;
    for (const char *p = FindTag(workbook, NULL, "sheet"); p; p = FindTag(p + 1, NULL, "sheet"), ++index) {
        const char *value;
        size_t length;
        if (Attribute(p, "name", &value, &length)) {
            WCHAR *name = XmlText(value, value + length);
            char *utf8 = name ? Utf8(name, -1) : NULL;
            if (names.length) PutS(&names, "\n");
            if (utf8) PutS(&names, utf8);
            free(utf8);
            free(name);
        }
        if (index == sheet && Attribute(p, "r:id", &value, &length) && length < 64) {
            char id[64];
            memcpy(id, value, length);
            id[length] = '\0';
            for (const char *r = FindTag(rels, NULL, "Relationship"); r; r = FindTag(r + 1, NULL, "Relationship")) {
                const char *rid, *where;
                size_t rid_length, where_length;
                if (Attribute(r, "Id", &rid, &rid_length) && rid_length == strlen(id) &&
                    strncmp(rid, id, rid_length) == 0 && Attribute(r, "Target", &where, &where_length) &&
                    where_length < sizeof(target)) {
                    memcpy(target, where, where_length);
                    target[where_length] = '\0';
                }
            }
        }
    }
    if (sheet_names) *sheet_names = names.data ? Wide(names.data, (int)names.length) : NULL;
    free(names.data);
    if (!target[0]) {
        SetError(error, error_capacity, L"Noted could not find that sheet in the workbook.");
        goto done;
    }
    /* "worksheets/sheet1.xml" is next to workbook.xml; "/xl/worksheets/sheet1.xml" is from the top */
    WCHAR *wide_target = Wide(target[0] == '/' ? target + 1 : target, -1);
    if (!wide_target) goto done;
    for (WCHAR *c = wide_target; *c; ++c) {
        if (*c == L'/') *c = L'\\';
    }
    swprintf_s(file, _countof(file), target[0] == '/' ? L"%s\\%s" : L"%s\\xl\\%s", dir, wide_target);
    free(wide_target);
    data = ReadWholeFile(file, NULL);
    if (!data) {
        SetError(error, error_capacity, L"Noted could not read that sheet of the workbook.");
        goto done;
    }
    /* the shared texts */
    swprintf_s(file, _countof(file), L"%s\\xl\\sharedStrings.xml", dir);
    shared = ReadWholeFile(file, NULL);
    if (shared) {
        int capacity = 0;
        for (const char *p = FindTag(shared, NULL, "si"); p; p = FindTag(p + 1, NULL, "si")) {
            const char *close = strstr(p, "</si>");
            const char *open_end = strchr(p, '>');
            if (!open_end) break;
            if (string_count == capacity) {
                capacity = capacity ? capacity * 2 : 256;
                WCHAR **grown = (WCHAR **)realloc(strings, (size_t)capacity * sizeof(WCHAR *));
                if (!grown) goto done;
                strings = grown;
            }
            strings[string_count++] = open_end[-1] == '/' || !close ? _wcsdup(L"") : JoinedText(open_end, close);
            if (close) p = close;
        }
    }
    /* which cell styles show a date */
    swprintf_s(file, _countof(file), L"%s\\xl\\styles.xml", dir);
    styles = ReadWholeFile(file, NULL);
    if (styles) {
        const char *xfs = FindTag(styles, NULL, "cellXfs");
        const char *xfs_end = xfs ? strstr(xfs, "</cellXfs>") : NULL;
        int capacity = 0;
        for (const char *p = xfs ? FindTag(xfs + 1, xfs_end, "xf") : NULL; p; p = FindTag(p + 1, xfs_end, "xf")) {
            const char *value;
            size_t length;
            int id = Attribute(p, "numFmtId", &value, &length) ? atoi(value) : 0;
            if (xf_count == capacity) {
                capacity = capacity ? capacity * 2 : 64;
                int *grown = (int *)realloc(xf_formats, (size_t)capacity * sizeof(int));
                BOOL *dates = (BOOL *)realloc(date_ids, (size_t)capacity * sizeof(BOOL));
                if (grown) xf_formats = grown;
                if (dates) date_ids = dates;
                if (!grown || !dates) goto done;
            }
            xf_formats[xf_count] = id;
            date_ids[xf_count] = IsDateFormat(id, NULL);
            ++xf_count;
        }
        codes = xf_count ? (WCHAR **)calloc((size_t)xf_count, sizeof(WCHAR *)) : NULL;
        for (int i = 0; codes && i < xf_count; ++i) {
            const WCHAR *built_in = BuiltInFormat(xf_formats[i]);
            if (built_in) codes[i] = _wcsdup(built_in);
        }
        for (const char *p = FindTag(styles, NULL, "numFmt"); p; p = FindTag(p + 1, NULL, "numFmt")) {
            const char *value, *code;
            size_t length, code_length;
            if (!Attribute(p, "numFmtId", &value, &length) || !Attribute(p, "formatCode", &code, &code_length)) continue;
            int id = atoi(value);
            WCHAR *wide_code = XmlText(code, code + code_length);
            char *plain = wide_code ? Utf8(wide_code, -1) : NULL;
            BOOL is_date = plain && IsDateFormat(0, plain);
            for (int i = 0; i < xf_count; ++i) {
                if (xf_formats[i] != id) continue;
                date_ids[i] = is_date;
                if (codes) {
                    free(codes[i]);
                    codes[i] = !is_date && wide_code ? _wcsdup(wide_code) : NULL;
                }
            }
            free(plain);
            free(wide_code);
        }
    }
    /* the cells */
    const char *sheet_data = FindTag(data, NULL, "sheetData");
    int row_number = -1;
    for (const char *r = sheet_data ? FindTag(sheet_data, NULL, "row") : NULL; r; r = FindTag(r + 1, NULL, "row")) {
        const char *value;
        size_t length;
        row_number = Attribute(r, "r", &value, &length) ? atoi(value) - 1 : row_number + 1;
        const char *row_open_end = strchr(r, '>');
        if (!row_open_end) break;
        if (row_open_end[-1] == '/') continue;
        const char *row_end = strstr(row_open_end, "</row>");
        if (!row_end) break;
        int col_number = -1;
        for (const char *c = FindTag(row_open_end, row_end, "c"); c; c = FindTag(c + 1, row_end, "c")) {
            const char *ref;
            size_t ref_length;
            if (Attribute(c, "r", &ref, &ref_length)) {
                col_number = 0;
                for (size_t i = 0; i < ref_length && ref[i] >= 'A' && ref[i] <= 'Z'; ++i) {
                    col_number = col_number * 26 + (ref[i] - 'A' + 1);
                }
                --col_number;
            } else {
                ++col_number;
            }
            const char *open_end = strchr(c, '>');
            if (!open_end || open_end[-1] == '/') continue;
            const char *close = strstr(open_end, "</c>");
            if (!close || close > row_end) break;
            char type[16] = "";
            const char *t_value;
            size_t t_length;
            if (Attribute(c, "t", &t_value, &t_length) && t_length < sizeof(type)) {
                memcpy(type, t_value, t_length);
                type[t_length] = '\0';
            }
            const char *s_value;
            size_t s_length;
            int style = Attribute(c, "s", &s_value, &s_length) ? atoi(s_value) : 0;
            WCHAR *text = NULL;
            if (strcmp(type, "inlineStr") == 0) {
                text = JoinedText(open_end, close);
            } else {
                const char *v = FindTag(open_end, close, "v");
                const char *v_open_end = v ? strchr(v, '>') : NULL;
                const char *v_close = v_open_end ? strstr(v_open_end, "</v>") : NULL;
                if (!v_close || v_close > close) continue;
                size_t v_length = (size_t)(v_close - v_open_end - 1);
                char raw[128];
                if (strcmp(type, "s") == 0) {
                    int k = atoi(v_open_end + 1);
                    text = k >= 0 && k < string_count && strings[k] ? _wcsdup(strings[k]) : NULL;
                } else if (strcmp(type, "str") == 0 || strcmp(type, "e") == 0) {
                    text = XmlText(v_open_end + 1, v_close);
                } else if (strcmp(type, "b") == 0) {
                    text = _wcsdup(v_open_end[1] == '1' ? L"TRUE" : L"FALSE");
                } else if (v_length < sizeof(raw)) {
                    memcpy(raw, v_open_end + 1, v_length);
                    raw[v_length] = '\0';
                    if (style >= 0 && style < xf_count && date_ids[style]) {
                        text = DateText(strtod(raw, NULL), date1904, TRUE);
                    }
                    WCHAR shown[200];
                    if (!text && codes && style >= 0 && style < xf_count && (!type[0] || strcmp(type, "n") == 0) &&
                        TableFormatNumber(strtod(raw, NULL), codes[style], decimal, thousands, shown, _countof(shown))) {
                        text = _wcsdup(shown);
                    }
                    if (!text) text = NumberText(raw);
                }
            }
            if (text && row_number >= 0 && col_number >= 0 && !GridSet(&grid, row_number, col_number, text)) goto done;
        }
    }
    ok = GridFinish(&grid, table);
    if (!ok) SetError(error, error_capacity, L"That sheet is empty.");
    else ReadMerges(data, table);
done:
    if (grid.rows) {
        TableData dropped;
        GridFinish(&grid, &dropped);
        TableFree(&dropped);
    }
    for (int i = 0; i < string_count; ++i) free(strings[i]);
    free(strings);
    for (int i = 0; codes && i < xf_count; ++i) free(codes[i]);
    free(codes);
    free(xf_formats);
    free(date_ids);
    free(workbook);
    free(rels);
    free(shared);
    free(styles);
    free(data);
    DeleteTree(dir);
    return ok;
}

BOOL TableLoadFile(const WCHAR *path, int sheet, TableData *table, WCHAR **sheet_names, WCHAR *error,
                   size_t error_capacity)
{
    memset(table, 0, sizeof(*table));
    if (sheet_names) *sheet_names = NULL;
    if (error && error_capacity) error[0] = L'\0';
    const WCHAR *dot = wcsrchr(path, L'.');
    if (dot && (_wcsicmp(dot, L".xlsx") == 0 || _wcsicmp(dot, L".xlsm") == 0)) {
        return LoadXlsx(path, sheet, table, sheet_names, error, error_capacity);
    }
    if (dot && _wcsicmp(dot, L".xls") == 0) {
        SetError(error, error_capacity, L"This is an old Excel file (.xls). Open it in Excel and save it as an "
                                        L"Excel workbook (.xlsx) or a CSV file, then import that.");
        return FALSE;
    }
    size_t length = 0;
    WCHAR *text = ReadTextFile(path, &length);
    if (!text) {
        SetError(error, error_capacity, L"Noted could not read that file.");
        return FALSE;
    }
    BOOL ok = TableParseDelimited(text, length, table);
    free(text);
    if (!ok) SetError(error, error_capacity, L"There is no table in that file.");
    return ok;
}

/* ---- Out to the clipboard and to files -------------------------------------------------------------------- */
static BOOL NeedsQuotes(const WCHAR *text, WCHAR separator)
{
    for (const WCHAR *p = text; *p; ++p) {
        if (*p == separator || *p == L'"' || *p == L'\n' || *p == L'\r') return TRUE;
    }
    return FALSE;
}

static WCHAR *Delimited(const TableData *table, WCHAR separator, const WCHAR *line_end)
{
    size_t capacity = 64;
    for (int i = 0; i < table->rows * table->cols; ++i) capacity += (table->cells[i] ? wcslen(table->cells[i]) * 2 : 0) + 4;
    capacity += (size_t)table->rows * 2;
    WCHAR *out = (WCHAR *)malloc(capacity * sizeof(WCHAR));
    if (!out) return NULL;
    size_t n = 0;
    for (int r = 0; r < table->rows; ++r) {
        for (int c = 0; c < table->cols; ++c) {
            const WCHAR *text = TableCell(table, r, c);
            if (c) out[n++] = separator;
            BOOL quote = NeedsQuotes(text, separator);
            if (quote) out[n++] = L'"';
            for (const WCHAR *p = text; *p; ++p) {
                if (*p == L'"' && quote) out[n++] = L'"';
                out[n++] = *p;
            }
            if (quote) out[n++] = L'"';
        }
        for (const WCHAR *e = line_end; *e; ++e) out[n++] = *e;
    }
    out[n] = L'\0';
    return out;
}

WCHAR *TableToTsv(const TableData *table) { return table && table->cells ? Delimited(table, L'\t', L"\r\n") : NULL; }

static void PutXml(Bytes *b, const WCHAR *text, BOOL breaks)
{
    char *utf8 = Utf8(text, -1);
    if (!utf8) return;
    for (const char *p = utf8; *p; ++p) {
        if (*p == '&') PutS(b, "&amp;");
        else if (*p == '<') PutS(b, "&lt;");
        else if (*p == '>') PutS(b, "&gt;");
        else if (*p == '"') PutS(b, "&quot;");
        else if (*p == '\n' && breaks) PutS(b, "<br>");
        else if ((unsigned char)*p < 0x20 && *p != '\n' && *p != '\t') continue;
        else Put(b, p, 1);
    }
    free(utf8);
}

char *TableToClipboardHtml(const TableData *table)
{
    if (!table || !table->cells) return NULL;
    Bytes body = { 0 };
    PutS(&body, "<html><body>\r\n<!--StartFragment--><table border=1 cellspacing=0>");
    for (int r = 0; r < table->rows; ++r) {
        PutS(&body, "<tr>");
        for (int c = 0; c < table->cols; ++c) {
            PutS(&body, "<td>");
            PutXml(&body, TableCell(table, r, c), TRUE);
            PutS(&body, "</td>");
        }
        PutS(&body, "</tr>");
    }
    PutS(&body, "</table><!--EndFragment-->\r\n</body></html>");
    if (body.failed) {
        free(body.data);
        return NULL;
    }
    const char *header_format = "Version:0.9\r\nStartHTML:%010d\r\nEndHTML:%010d\r\nStartFragment:%010d\r\n"
                                "EndFragment:%010d\r\n";
    char header[160];
    int header_length = snprintf(header, sizeof(header), header_format, 0, 0, 0, 0);
    const char *start = strstr(body.data, "<!--StartFragment-->") + 20;
    const char *end = strstr(body.data, "<!--EndFragment-->");
    snprintf(header, sizeof(header), header_format, header_length, header_length + (int)body.length,
             header_length + (int)(start - body.data), header_length + (int)(end - body.data));
    char *out = (char *)malloc((size_t)header_length + body.length + 1);
    if (out) {
        memcpy(out, header, (size_t)header_length);
        memcpy(out + header_length, body.data, body.length + 1);
    }
    free(body.data);
    return out;
}

static BOOL WriteBytes(const WCHAR *path, const void *data, size_t length)
{
    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    DWORD written = 0;
    BOOL ok = WriteFile(file, data, (DWORD)length, &written, NULL) && written == length;
    CloseHandle(file);
    if (!ok) DeleteFileW(path);
    return ok;
}

BOOL TableSaveCsv(const TableData *table, const WCHAR *path, WCHAR separator)
{
    if (!table || !table->cells) return FALSE;
    WCHAR *text = Delimited(table, separator, L"\r\n");
    char *utf8 = text ? Utf8(text, -1) : NULL;
    free(text);
    if (!utf8) return FALSE;
    size_t length = strlen(utf8);
    char *with_bom = (char *)malloc(length + 3);
    BOOL ok = FALSE;
    if (with_bom) {
        static const unsigned char bom[3] = { 0xEF, 0xBB, 0xBF }; /* so Excel reads it as UTF-8 */
        memcpy(with_bom, bom, 3);
        memcpy(with_bom + 3, utf8, length);
        ok = WriteBytes(path, with_bom, length + 3);
        free(with_bom);
    }
    free(utf8);
    return ok;
}

/* A plain number that Excel should see as a number (not "007", not a phone number). */
static BOOL IsNumber(const WCHAR *text)
{
    const WCHAR *p = text;
    if (*p == L'-') ++p;
    if (!iswdigit(*p)) return FALSE;
    if (p[0] == L'0' && iswdigit(p[1])) return FALSE;
    int digits = 0;
    while (iswdigit(*p)) {
        ++p;
        ++digits;
    }
    if (*p == L'.') {
        ++p;
        if (!iswdigit(*p)) return FALSE;
        while (iswdigit(*p)) {
            ++p;
            ++digits;
        }
    }
    return *p == L'\0' && digits <= 15;
}

static unsigned long Crc32(const BYTE *data, size_t length)
{
    static unsigned long table[256];
    static BOOL ready = FALSE;
    if (!ready) {
        for (unsigned long i = 0; i < 256; ++i) {
            unsigned long c = i;
            for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320UL ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        ready = TRUE;
    }
    unsigned long crc = 0xFFFFFFFFUL;
    for (size_t i = 0; i < length; ++i) crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFUL;
}

static void Put16(Bytes *b, unsigned v)
{
    BYTE x[2] = { (BYTE)v, (BYTE)(v >> 8) };
    Put(b, x, 2);
}

static void Put32(Bytes *b, unsigned long v)
{
    BYTE x[4] = { (BYTE)v, (BYTE)(v >> 8), (BYTE)(v >> 16), (BYTE)(v >> 24) };
    Put(b, x, 4);
}

typedef struct {
    const char *name;
    const char *data;
    size_t length;
} ZipPart;

/* A zip file with its parts stored as they are (Excel reads that fine). */
static BOOL WriteZip(const WCHAR *path, const ZipPart *parts, int count)
{
    Bytes zip = { 0 }, directory = { 0 };
    SYSTEMTIME now;
    GetLocalTime(&now);
    unsigned dos_time = (unsigned)(now.wHour << 11 | now.wMinute << 5 | now.wSecond / 2);
    unsigned dos_date = (unsigned)((now.wYear - 1980) << 9 | now.wMonth << 5 | now.wDay);
    for (int i = 0; i < count; ++i) {
        unsigned long crc = Crc32((const BYTE *)parts[i].data, parts[i].length);
        unsigned long offset = (unsigned long)zip.length;
        size_t name_length = strlen(parts[i].name);
        Put32(&zip, 0x04034B50UL);
        Put16(&zip, 20);
        Put16(&zip, 0x0800); /* names in UTF-8 */
        Put16(&zip, 0);      /* stored */
        Put16(&zip, dos_time);
        Put16(&zip, dos_date);
        Put32(&zip, crc);
        Put32(&zip, (unsigned long)parts[i].length);
        Put32(&zip, (unsigned long)parts[i].length);
        Put16(&zip, (unsigned)name_length);
        Put16(&zip, 0);
        Put(&zip, parts[i].name, name_length);
        Put(&zip, parts[i].data, parts[i].length);
        Put32(&directory, 0x02014B50UL);
        Put16(&directory, 20);
        Put16(&directory, 20);
        Put16(&directory, 0x0800);
        Put16(&directory, 0);
        Put16(&directory, dos_time);
        Put16(&directory, dos_date);
        Put32(&directory, crc);
        Put32(&directory, (unsigned long)parts[i].length);
        Put32(&directory, (unsigned long)parts[i].length);
        Put16(&directory, (unsigned)name_length);
        Put16(&directory, 0);
        Put16(&directory, 0);
        Put16(&directory, 0);
        Put16(&directory, 0);
        Put32(&directory, 0);
        Put32(&directory, offset);
        Put(&directory, parts[i].name, name_length);
    }
    unsigned long directory_at = (unsigned long)zip.length;
    Put(&zip, directory.data, directory.length);
    Put32(&zip, 0x06054B50UL);
    Put16(&zip, 0);
    Put16(&zip, 0);
    Put16(&zip, (unsigned)count);
    Put16(&zip, (unsigned)count);
    Put32(&zip, (unsigned long)directory.length);
    Put32(&zip, directory_at);
    Put16(&zip, 0);
    BOOL ok = !zip.failed && !directory.failed && WriteBytes(path, zip.data, zip.length);
    free(zip.data);
    free(directory.data);
    return ok;
}

static void ColumnName(int col, char *name)
{
    char reversed[8];
    int n = 0;
    ++col;
    while (col > 0 && n < 7) {
        int rest = (col - 1) % 26;
        reversed[n++] = (char)('A' + rest);
        col = (col - 1) / 26;
    }
    for (int i = 0; i < n; ++i) name[i] = reversed[n - 1 - i];
    name[n] = '\0';
}

BOOL TableSaveXlsx(const TableData *table, const WCHAR *path, BOOL header)
{
    if (!table || !table->cells || table->rows < 1 || table->cols < 1) return FALSE;
    Bytes sheet = { 0 };
    PutS(&sheet, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n"
                 "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\"><cols>");
    for (int c = 0; c < table->cols; ++c) {
        size_t widest = 6;
        for (int r = 0; r < table->rows; ++r) {
            const WCHAR *text = TableCell(table, r, c);
            size_t line = 0;
            for (const WCHAR *p = text;; ++p) {
                if (!*p || *p == L'\n') {
                    if (line > widest) widest = line;
                    line = 0;
                    if (!*p) break;
                } else {
                    ++line;
                }
            }
        }
        if (widest > 60) widest = 60;
        PutF(&sheet, "<col min=\"%lld\"", (long long)c + 1);
        PutF(&sheet, " max=\"%lld\"", (long long)c + 1);
        PutF(&sheet, " width=\"%lld\" customWidth=\"1\"/>", (long long)widest + 2);
    }
    PutS(&sheet, "</cols><sheetData>");
    for (int r = 0; r < table->rows; ++r) {
        PutF(&sheet, "<row r=\"%lld\">", (long long)r + 1);
        for (int c = 0; c < table->cols; ++c) {
            const WCHAR *text = TableCell(table, r, c);
            if (!text[0]) continue;
            char where[16];
            ColumnName(c, where);
            PutS(&sheet, "<c r=\"");
            PutS(&sheet, where);
            PutF(&sheet, "%lld\"", (long long)r + 1);
            BOOL bold = header && r == 0 && table->rows > 1;
            BOOL wrap = wcschr(text, L'\n') != NULL;
            if (bold) PutS(&sheet, " s=\"1\"");
            else if (wrap) PutS(&sheet, " s=\"2\"");
            if (IsNumber(text) && !bold) {
                PutS(&sheet, "><v>");
                PutXml(&sheet, text, FALSE);
                PutS(&sheet, "</v></c>");
            } else {
                PutS(&sheet, " t=\"inlineStr\"><is><t xml:space=\"preserve\">");
                PutXml(&sheet, text, FALSE);
                PutS(&sheet, "</t></is></c>");
            }
        }
        PutS(&sheet, "</row>");
    }
    PutS(&sheet, "</sheetData></worksheet>");
    if (sheet.failed) {
        free(sheet.data);
        return FALSE;
    }
    static const char types[] =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n"
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/xl/workbook.xml\" "
        "ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
        "<Override PartName=\"/xl/worksheets/sheet1.xml\" "
        "ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>"
        "<Override PartName=\"/xl/styles.xml\" "
        "ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/></Types>";
    static const char root_rels[] =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" "
        "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" "
        "Target=\"xl/workbook.xml\"/></Relationships>";
    static const char workbook[] =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n"
        "<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" "
        "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">"
        "<sheets><sheet name=\"Table\" sheetId=\"1\" r:id=\"rId1\"/></sheets></workbook>";
    static const char workbook_rels[] =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" "
        "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" "
        "Target=\"worksheets/sheet1.xml\"/>"
        "<Relationship Id=\"rId2\" "
        "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" "
        "Target=\"styles.xml\"/></Relationships>";
    static const char styles[] =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n"
        "<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
        "<fonts count=\"2\"><font><sz val=\"11\"/><name val=\"Calibri\"/></font>"
        "<font><b/><sz val=\"11\"/><name val=\"Calibri\"/></font></fonts>"
        "<fills count=\"2\"><fill><patternFill patternType=\"none\"/></fill>"
        "<fill><patternFill patternType=\"gray125\"/></fill></fills>"
        "<borders count=\"1\"><border><left/><right/><top/><bottom/><diagonal/></border></borders>"
        "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>"
        "<cellXfs count=\"3\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/>"
        "<xf numFmtId=\"0\" fontId=\"1\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyFont=\"1\"/>"
        "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyAlignment=\"1\">"
        "<alignment wrapText=\"1\" vertical=\"top\"/></xf></cellXfs>"
        "<cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles></styleSheet>";
    ZipPart parts[] = {
        { "[Content_Types].xml", types, sizeof(types) - 1 },
        { "_rels/.rels", root_rels, sizeof(root_rels) - 1 },
        { "xl/workbook.xml", workbook, sizeof(workbook) - 1 },
        { "xl/_rels/workbook.xml.rels", workbook_rels, sizeof(workbook_rels) - 1 },
        { "xl/styles.xml", styles, sizeof(styles) - 1 },
        { "xl/worksheets/sheet1.xml", sheet.data, sheet.length },
    };
    BOOL ok = WriteZip(path, parts, (int)_countof(parts));
    free(sheet.data);
    return ok;
}

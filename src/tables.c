/* Tables in a note: see tables.h.
 *
 * In the control a table row is  U+FFF9 CR  cell U+0007  cell U+0007 ...  U+FFFB CR  (the raw text), and in
 * RTF it is  \trowd <row and cell properties, each cell's ending in \cellxN> <cell content \cell>... \row.
 * Rows and columns are added and removed by editing that RTF, so what is in the cells keeps its look. */
#include "tables.h"

#include <richedit.h>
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
        } else if (c != 0xFFFC && c != ROW_START && c != ROW_END) {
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
    Put(b, s + from, row->cell_end[cell] - from);
}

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
    if (action == TABLE_DELETE || (action == TABLE_DELETE_ROW && rows <= 1) ||
        (action == TABLE_DELETE_COL && cols <= 1)) {
        CHARRANGE all = { start, end };
        SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&all);
        SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)L"");
        return TRUE;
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
    if (ok) {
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
                    /* a copy of this row with empty cells */
                    Put(&out, s + x->begin, x->content_begin - x->begin);
                    PutS(&out, "\\pard\\intbl");
                    for (int i = 0; i < x->count; ++i) PutS(&out, "\\cell");
                    PutS(&out, "\\row\r\n");
                }
                if (!(r == row && action == TABLE_ROW_BELOW)) Put(&out, s + x->begin, x->end - x->begin);
                caret_row = action == TABLE_ROW_ABOVE ? row : row + 1;
            } else if (action == TABLE_DELETE_ROW) {
                if (r != row) Put(&out, s + x->begin, x->end - x->begin);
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
                if (n == 0) {
                    ok = FALSE;
                    break;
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
                caret_col = col < x->count - 1 ? col : col - 1;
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

BOOL TableInsertData(HWND editor, const TableData *table, BOOL header)
{
    if (!table || table->rows < 1 || table->cols < 1 || table->cols > MAX_COLS) return FALSE;
    RECT room;
    GetClientRect(editor, &room);
    UINT dpi = GetDpiForWindow(editor);
    if (!dpi) dpi = 96;
    long total = (long)((room.right - room.left - 48) * 1440LL / dpi);
    if (total < table->cols * 700) total = table->cols * 700;
    if (total > 15000 && table->cols * 700 <= 15000) total = 15000;
    Bytes b = { 0 };
    PutS(&b, "{\\rtf1\\ansi\\ansicpg1252\\deff0\\uc1{\\fonttbl{\\f0\\fnil Segoe UI;}}"
             "{\\colortbl ;\\red150\\green150\\blue150;}\\viewkind4\r\n");
    for (int r = 0; r < table->rows; ++r) {
        PutS(&b, "\\trowd\\trgaph80\\trpaddl80\\trpaddr80\\trpaddfl3\\trpaddfr3\r\n");
        for (int c = 0; c < table->cols; ++c) {
            PutS(&b, "\\clbrdrl\\brdrw15\\brdrs\\brdrcf1\\clbrdrt\\brdrw15\\brdrs\\brdrcf1"
                     "\\clbrdrr\\brdrw15\\brdrs\\brdrcf1\\clbrdrb\\brdrw15\\brdrs\\brdrcf1 \\cellx");
            PutF(&b, "%lld", (long long)((long long)total * (c + 1) / table->cols));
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
    PutS(&b, "}");
    if (b.failed) {
        free(b.data);
        return FALSE;
    }
    /* a table starts on a line of its own */
    CHARRANGE selection;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    LONG line = (LONG)SendMessageW(editor, EM_EXLINEFROMCHAR, 0, selection.cpMin);
    LONG line_start = (LONG)SendMessageW(editor, EM_LINEINDEX, (WPARAM)line, 0);
    if (selection.cpMin != line_start) {
        SendMessageW(editor, EM_REPLACESEL, TRUE, (LPARAM)L"\r");
        SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&selection);
    }
    BOOL ok = StreamInSelection(editor, b.data, b.length);
    free(b.data);
    if (ok) PutCaret(editor, CellPosition(editor, selection.cpMin, 0, 0));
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
        for (const char *p = FindTag(styles, NULL, "numFmt"); p; p = FindTag(p + 1, NULL, "numFmt")) {
            const char *value, *code;
            size_t length, code_length;
            if (!Attribute(p, "numFmtId", &value, &length) || !Attribute(p, "formatCode", &code, &code_length)) continue;
            int id = atoi(value);
            WCHAR *wide_code = XmlText(code, code + code_length);
            char *plain = wide_code ? Utf8(wide_code, -1) : NULL;
            BOOL is_date = plain && IsDateFormat(0, plain);
            for (int i = 0; i < xf_count; ++i) {
                if (xf_formats[i] == id) date_ids[i] = is_date;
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
                    if (!text) text = NumberText(raw);
                }
            }
            if (text && row_number >= 0 && col_number >= 0 && !GridSet(&grid, row_number, col_number, text)) goto done;
        }
    }
    ok = GridFinish(&grid, table);
    if (!ok) SetError(error, error_capacity, L"That sheet is empty.");
done:
    if (grid.rows) {
        TableData dropped;
        GridFinish(&grid, &dropped);
        TableFree(&dropped);
    }
    for (int i = 0; i < string_count; ++i) free(strings[i]);
    free(strings);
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

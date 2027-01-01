#include "excel_paste.h"
#include "onenote.h"
void TableStepOutside(HWND editor); /* tables.c */

#include <ctype.h>
#include <richedit.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define MAX_TABLE_TEXT_CHARS 500000u
#define MAX_TABLE_RTF_BYTES (16u * 1024u * 1024u)

typedef struct {
    WCHAR *text;
    size_t length;
    size_t capacity;
} TableCell;

typedef struct {
    TableCell *cells;
    size_t count;
    size_t capacity;
} TableRow;

typedef struct {
    TableRow *rows;
    size_t count;
    size_t capacity;
    size_t column_count;
} ClipboardTable;

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} RtfBuffer;

typedef struct {
    const char *data;
    size_t length;
    size_t offset;
} RtfStream;

static void FreeRow(TableRow *row)
{
    for (size_t i = 0; i < row->count; ++i) {
        free(row->cells[i].text);
    }
    free(row->cells);
    memset(row, 0, sizeof(*row));
}

static void FreeTable(ClipboardTable *table)
{
    for (size_t i = 0; i < table->count; ++i) {
        FreeRow(&table->rows[i]);
    }
    free(table->rows);
    memset(table, 0, sizeof(*table));
}

static BOOL AddCell(TableRow *row)
{
    if (row->count == row->capacity) {
        size_t capacity = row->capacity ? row->capacity * 2 : 4;
        if (capacity > SIZE_MAX / sizeof(*row->cells)) return FALSE;
        TableCell *cells =
            (TableCell *)realloc(row->cells, capacity * sizeof(*cells));
        if (!cells) return FALSE;
        row->cells = cells;
        row->capacity = capacity;
    }
    memset(&row->cells[row->count], 0, sizeof(row->cells[row->count]));
    ++row->count;
    return TRUE;
}

static BOOL AppendCellCharacter(TableCell *cell, WCHAR character)
{
    if (cell->length == cell->capacity) {
        size_t capacity = cell->capacity ? cell->capacity * 2 : 32;
        if (capacity > SIZE_MAX / sizeof(*cell->text)) return FALSE;
        WCHAR *text =
            (WCHAR *)realloc(cell->text, capacity * sizeof(*text));
        if (!text) return FALSE;
        cell->text = text;
        cell->capacity = capacity;
    }
    cell->text[cell->length++] = character;
    return TRUE;
}

static BOOL AddRow(ClipboardTable *table, TableRow *row)
{
    if (row->count > table->column_count) {
        table->column_count = row->count;
    }
    if (table->count == table->capacity) {
        size_t capacity = table->capacity ? table->capacity * 2 : 8;
        if (capacity > SIZE_MAX / sizeof(*table->rows)) return FALSE;
        TableRow *rows =
            (TableRow *)realloc(table->rows, capacity * sizeof(*rows));
        if (!rows) return FALSE;
        table->rows = rows;
        table->capacity = capacity;
    }
    table->rows[table->count++] = *row;
    memset(row, 0, sizeof(*row));
    return TRUE;
}

static BOOL ParseClipboardTable(const WCHAR *text, size_t length,
                                ClipboardTable *table, BOOL *has_tab)
{
    TableRow row = { 0 };
    if (!AddCell(&row)) return FALSE;

    BOOL quoted = FALSE;
    BOOL at_cell_start = TRUE;
    BOOL row_has_data = FALSE;
    *has_tab = FALSE;

    for (size_t i = 0; i < length; ++i) {
        WCHAR character = text[i];
        TableCell *cell = &row.cells[row.count - 1];
        if (quoted) {
            if (character == L'"') {
                if (i + 1 < length && text[i + 1] == L'"') {
                    if (!AppendCellCharacter(cell, L'"')) goto failed;
                    ++i;
                } else {
                    quoted = FALSE;
                }
            } else if (character == L'\r' || character == L'\n') {
                if (!AppendCellCharacter(cell, L'\n')) goto failed;
                if (character == L'\r' && i + 1 < length &&
                    text[i + 1] == L'\n') {
                    ++i;
                }
            } else if (!AppendCellCharacter(cell, character)) {
                goto failed;
            }
            continue;
        }

        if (character == L'"' && at_cell_start) {
            quoted = TRUE;
            row_has_data = TRUE;
        } else if (character == L'\t') {
            *has_tab = TRUE;
            row_has_data = TRUE;
            at_cell_start = TRUE;
            if (!AddCell(&row)) goto failed;
        } else if (character == L'\r' || character == L'\n') {
            if (!AddRow(table, &row) || !AddCell(&row)) goto failed;
            row_has_data = FALSE;
            at_cell_start = TRUE;
            if (character == L'\r' && i + 1 < length &&
                text[i + 1] == L'\n') {
                ++i;
            }
        } else {
            if (!AppendCellCharacter(cell, character)) goto failed;
            row_has_data = TRUE;
            at_cell_start = FALSE;
        }
    }

    if (row_has_data || row.count > 1 || table->count == 0) {
        if (!AddRow(table, &row)) goto failed;
    }
    FreeRow(&row);
    return TRUE;

failed:
    FreeRow(&row);
    return FALSE;
}

static BOOL AppendRtfBytes(RtfBuffer *buffer, const char *bytes, size_t length)
{
    if (buffer->length >= MAX_TABLE_RTF_BYTES ||
        length > MAX_TABLE_RTF_BYTES - buffer->length - 1) return FALSE;
    size_t needed = buffer->length + length + 1;
    if (needed > buffer->capacity) {
        size_t capacity = buffer->capacity ? buffer->capacity : 1024;
        while (capacity < needed) {
            if (capacity > MAX_TABLE_RTF_BYTES / 2) {
                capacity = MAX_TABLE_RTF_BYTES + 1;
                break;
            }
            capacity *= 2;
        }
        if (capacity > MAX_TABLE_RTF_BYTES + 1) return FALSE;
        char *data = (char *)realloc(buffer->data, capacity);
        if (!data) return FALSE;
        buffer->data = data;
        buffer->capacity = capacity;
    }
    memcpy(buffer->data + buffer->length, bytes, length);
    buffer->length += length;
    buffer->data[buffer->length] = '\0';
    return TRUE;
}

static BOOL AppendRtfLiteral(RtfBuffer *buffer, const char *text)
{
    return AppendRtfBytes(buffer, text, strlen(text));
}

static BOOL AppendRtfNumber(RtfBuffer *buffer, const char *format, int value)
{
    char number[48];
    int length = snprintf(number, sizeof(number), format, value);
    return length > 0 && (size_t)length < sizeof(number) &&
           AppendRtfBytes(buffer, number, (size_t)length);
}

static BOOL AppendRtfCellText(RtfBuffer *buffer, const TableCell *cell)
{
    for (size_t i = 0; i < cell->length; ++i) {
        WCHAR character = cell->text[i];
        if (character == L'\\' || character == L'{' || character == L'}') {
            char escaped[2] = { '\\', (char)character };
            if (!AppendRtfBytes(buffer, escaped, sizeof(escaped))) return FALSE;
        } else if (character == L'\n') {
            if (!AppendRtfLiteral(buffer, "\\line ")) return FALSE;
        } else if (character == L'\t') {
            if (!AppendRtfLiteral(buffer, "\\tab ")) return FALSE;
        } else if (character >= 0x20 && character <= 0x7e) {
            char ascii = (char)character;
            if (!AppendRtfBytes(buffer, &ascii, 1)) return FALSE;
        } else if (character >= 0x20) {
            short unicode_character = (short)(int16_t)character;
            if (!AppendRtfLiteral(buffer, "\\u") ||
                !AppendRtfNumber(buffer, "%d", unicode_character) ||
                !AppendRtfLiteral(buffer, "?")) {
                return FALSE;
            }
        }
    }
    return TRUE;
}

static BOOL BuildRtfTable(HWND editor, const ClipboardTable *table,
                          RtfBuffer *buffer)
{
    RECT text_rect;
    SendMessageW(editor, EM_GETRECT, 0, (LPARAM)&text_rect);
    int width_pixels = text_rect.right - text_rect.left;
    HDC dc = GetDC(editor);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 0;
    if (dc) ReleaseDC(editor, dc);
    if (dpi <= 0) dpi = 96;
    int total_width = MulDiv(width_pixels, 1440, dpi);
    if (total_width < (int)table->column_count * 360) {
        total_width = (int)table->column_count * 360;
    }

    if (!AppendRtfLiteral(buffer,
                          "{\\rtf1\\ansi\\ansicpg1252\\deff0\\uc1"
                          "{\\fonttbl{\\f0\\fnil Segoe UI;}}\\viewkind4")) {
        return FALSE;
    }
    for (size_t row_index = 0; row_index < table->count; ++row_index) {
        const TableRow *row = &table->rows[row_index];
        if (!AppendRtfLiteral(buffer, "\\trowd\\trgaph80\\trleft0")) {
            return FALSE;
        }
        for (size_t column = 0; column < table->column_count; ++column) {
            int boundary = (int)(((long long)total_width * (column + 1)) /
                                 table->column_count);
            if (!AppendRtfLiteral(
                    buffer,
                    "\\clvertalt\\clbrdrt\\brdrs\\brdrw10"
                    "\\clbrdrl\\brdrs\\brdrw10"
                    "\\clbrdrb\\brdrs\\brdrw10"
                    "\\clbrdrr\\brdrs\\brdrw10\\cellx") ||
                !AppendRtfNumber(buffer, "%d", boundary)) {
                return FALSE;
            }
        }
        for (size_t column = 0; column < table->column_count; ++column) {
            if (!AppendRtfLiteral(buffer, "\\intbl ")) return FALSE;
            if (column < row->count &&
                !AppendRtfCellText(buffer, &row->cells[column])) {
                return FALSE;
            }
            if (!AppendRtfLiteral(buffer, "\\cell ")) return FALSE;
        }
        if (!AppendRtfLiteral(buffer, "\\row ")) return FALSE;
    }
    return AppendRtfLiteral(buffer, "\\pard}");
}

static DWORD CALLBACK ReadRtfStream(DWORD_PTR cookie, LPBYTE buffer,
                                    LONG requested, LONG *read)
{
    RtfStream *stream = (RtfStream *)cookie;
    size_t remaining = stream->length - stream->offset;
    size_t amount = remaining < (size_t)requested
                        ? remaining : (size_t)requested;
    if (amount > 0) {
        memcpy(buffer, stream->data + stream->offset, amount);
        stream->offset += amount;
    }
    *read = (LONG)amount;
    return 0;
}

/* TRUE when the copied web content contains this text (call with the clipboard open). */
static BOOL HtmlContains(UINT format, const char *needle)
{
    HANDLE data = format ? GetClipboardData(format) : NULL;
    const char *text = data ? (const char *)GlobalLock(data) : NULL;
    if (!text) return FALSE;
    SIZE_T size = GlobalSize(data);
    size_t needle_length = strlen(needle);
    BOOL found = FALSE;
    for (SIZE_T i = 0; !found && i + needle_length <= size && text[i]; ++i) {
        found = _strnicmp(text + i, needle, needle_length) == 0;
    }
    GlobalUnlock(data);
    return found;
}

/* The copied web content really holds a table. Tabs alone do not make one: indented text copied from a
 * code editor has them too. */
static BOOL HtmlHasTable(UINT format)
{
    return HtmlContains(format, "<table");
}

/* Excel marks the HTML it puts on the clipboard. */
static BOOL HtmlFromExcel(UINT format)
{
    return HtmlContains(format, "Excel.Sheet") || HtmlContains(format, "urn:schemas-microsoft-com:office:excel");
}

/* A column that is empty in every line is a leading tab the source added (or an empty column of the sheet
 * the person did not mean to copy): it would show as an extra blank column on the left. */
static void DropEmptyLeadingColumn(ClipboardTable *table)
{
    if (table->count == 0 || table->column_count < 2) return;
    for (size_t r = 0; r < table->count; ++r) {
        const TableRow *row = &table->rows[r];
        if (row->count == 0 || row->cells[0].length != 0) return;
    }
    size_t widest = 0;
    for (size_t r = 0; r < table->count; ++r) {
        TableRow *row = &table->rows[r];
        free(row->cells[0].text);
        memmove(row->cells, row->cells + 1, (row->count - 1) * sizeof(*row->cells));
        --row->count;
        if (row->count > widest) widest = row->count;
    }
    table->column_count = widest;
}

/* ---- Excel's HTML: merged cells, fills, bold, alignment ---------------------------------------------------
 * The text on the clipboard cannot say which cells are merged; Excel's HTML can (colspan / rowspan) and also
 * carries the fills and fonts in its style block. The table is rebuilt from it with real merged cells. */
#define H_MAX_COLS 63
#define H_MAX_ROWS 400
#define H_MAX_CLASSES 96

typedef struct {
    int bold, italic, underline; /* -1 = not said */
    int align;                   /* 0 = not said, 1 left, 2 centre, 3 right */
    int vmiddle;                 /* -1 = not said */
    long fill, color;            /* -1 = not said, else a COLORREF */
} CssStyle;

typedef struct {
    char name[24];
    CssStyle style;
} CssRule;

typedef struct {
    WCHAR *text;
    int colspan, rowspan;
    int orow, ocol; /* the cell this position belongs to (itself when it starts a merge) */
    BOOL used;
    int width_px; /* the width the source gave the cell, 0 = none */
    CssStyle style;
} HCell;

typedef struct {
    HCell *cells; /* H_MAX_ROWS x H_MAX_COLS */
    int rows, cols;
    int col_width[H_MAX_COLS]; /* pixels, 0 = unknown */
    int col_widths_seen;
} HGrid;

static void CssClear(CssStyle *s)
{
    s->bold = s->italic = s->underline = s->vmiddle = -1;
    s->align = 0;
    s->fill = s->color = -1;
}

static void CssOver(CssStyle *base, const CssStyle *over)
{
    if (over->bold >= 0) base->bold = over->bold;
    if (over->italic >= 0) base->italic = over->italic;
    if (over->underline >= 0) base->underline = over->underline;
    if (over->vmiddle >= 0) base->vmiddle = over->vmiddle;
    if (over->align) base->align = over->align;
    if (over->fill >= 0) base->fill = over->fill;
    if (over->color >= 0) base->color = over->color;
}

static int HexDigit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* "#RRGGBB", "#RGB", "rgb(r,g,b)" or a basic colour name; FALSE for anything else (auto, windowtext...). */
static BOOL CssColor(const char *text, long *out)
{
    while (*text == ' ') ++text;
    if (*text == '#') {
        int d[6], n = 0;
        for (++text; n < 6 && HexDigit(text[n]) >= 0; ++n) d[n] = HexDigit(text[n]);
        if (n == 6) { *out = RGB(d[0] * 16 + d[1], d[2] * 16 + d[3], d[4] * 16 + d[5]); return TRUE; }
        if (n == 3) { *out = RGB(d[0] * 17, d[1] * 17, d[2] * 17); return TRUE; }
        return FALSE;
    }
    if (_strnicmp(text, "rgb(", 4) == 0) {
        int v[3] = { 0 };
        const char *p = text + 4;
        for (int i = 0; i < 3; ++i) {
            while (*p == ' ') ++p;
            v[i] = atoi(p);
            while (*p && *p != ',' && *p != ')') ++p;
            if (*p == ',') ++p;
        }
        *out = RGB(v[0] & 255, v[1] & 255, v[2] & 255);
        return TRUE;
    }
    static const struct { const char *name; COLORREF color; } names[] = {
        { "black", RGB(0, 0, 0) }, { "white", RGB(255, 255, 255) }, { "gray", RGB(128, 128, 128) },
        { "grey", RGB(128, 128, 128) }, { "silver", RGB(192, 192, 192) }, { "red", RGB(255, 0, 0) },
        { "green", RGB(0, 128, 0) }, { "blue", RGB(0, 0, 255) }, { "yellow", RGB(255, 255, 0) },
        { "orange", RGB(255, 165, 0) }, { "purple", RGB(128, 0, 128) }, { "navy", RGB(0, 0, 128) },
        { "teal", RGB(0, 128, 128) }, { "maroon", RGB(128, 0, 0) }, { "lime", RGB(0, 255, 0) },
        { "aqua", RGB(0, 255, 255) }, { "fuchsia", RGB(255, 0, 255) }, { "olive", RGB(128, 128, 0) },
    };
    for (size_t i = 0; i < _countof(names); ++i) {
        size_t n = strlen(names[i].name);
        if (_strnicmp(text, names[i].name, n) == 0 && !isalnum((unsigned char)text[n])) {
            *out = names[i].color;
            return TRUE;
        }
    }
    return FALSE;
}

/* One "property:value;property:value" list. */
static void CssParseBody(const char *text, size_t length, CssStyle *style)
{
    size_t i = 0;
    while (i < length) {
        size_t start = i;
        while (i < length && text[i] != ';') ++i;
        const char *colon = memchr(text + start, ':', i - start);
        if (colon) {
            char name[40], value[80];
            size_t nl = (size_t)(colon - (text + start));
            size_t vl = i - (size_t)(colon + 1 - text);
            if (nl >= sizeof(name)) nl = sizeof(name) - 1;
            if (vl >= sizeof(value)) vl = sizeof(value) - 1;
            memcpy(name, text + start, nl); name[nl] = 0;
            memcpy(value, colon + 1, vl); value[vl] = 0;
            char *n = name;
            while (*n == ' ' || *n == '\n' || *n == '\r' || *n == '\t') ++n;
            for (char *e = n + strlen(n); e > n && (e[-1] == ' ' || e[-1] == '\n' || e[-1] == '\r' || e[-1] == '\t'); ) *--e = 0;
            char *v = value;
            while (*v == ' ' || *v == '\n' || *v == '\r' || *v == '\t') ++v;
            long color;
            if (_stricmp(n, "font-weight") == 0) style->bold = (_stricmp(v, "bold") == 0 || atoi(v) >= 600);
            else if (_stricmp(n, "font-style") == 0) style->italic = _strnicmp(v, "italic", 6) == 0;
            else if (_stricmp(n, "text-decoration") == 0) style->underline = strstr(v, "underline") != NULL;
            else if (_stricmp(n, "text-align") == 0) {
                style->align = _strnicmp(v, "center", 6) == 0 ? 2 : _strnicmp(v, "right", 5) == 0 ? 3
                             : _strnicmp(v, "left", 4) == 0 ? 1 : 0;
            } else if (_stricmp(n, "vertical-align") == 0) style->vmiddle = _strnicmp(v, "middle", 6) == 0;
            else if ((_stricmp(n, "background") == 0 || _stricmp(n, "background-color") == 0) && CssColor(v, &color)) style->fill = color;
            else if (_stricmp(n, "color") == 0 && CssColor(v, &color)) style->color = color;
        }
        ++i;
    }
}

/* The <style> block: ".xl65 { ... }" and "td { ... }". */
static size_t CssParseSheet(const char *html, size_t length, CssRule *rules, CssStyle *td_style)
{
    size_t count = 0;
    const char *open = NULL;
    for (size_t i = 0; i + 6 < length && !open; ++i) if (_strnicmp(html + i, "<style", 6) == 0) open = html + i;
    if (!open) return 0;
    const char *end = html + length;
    for (const char *p = open; p + 8 < end; ++p) if (_strnicmp(p, "</style>", 8) == 0) { end = p; break; }
    const char *p = strchr(open, '>');
    if (!p || p >= end) return 0;
    ++p;
    while (p < end) {
        const char *brace = memchr(p, '{', (size_t)(end - p));
        if (!brace) break;
        const char *close = memchr(brace, '}', (size_t)(end - brace));
        if (!close) break;
        /* the selector is what comes after the last '>' or '}' before the brace */
        const char *sel = p;
        for (const char *q = p; q < brace; ++q) if (*q == '>' ) sel = q + 1;
        while (sel < brace && (*sel == ' ' || *sel == '\n' || *sel == '\r' || *sel == '\t')) ++sel;
        const char *sel_end = brace;
        while (sel_end > sel && (sel_end[-1] == ' ' || sel_end[-1] == '\n' || sel_end[-1] == '\r' || sel_end[-1] == '\t')) --sel_end;
        CssStyle style;
        CssClear(&style);
        CssParseBody(brace + 1, (size_t)(close - brace - 1), &style);
        if (sel_end - sel == 2 && _strnicmp(sel, "td", 2) == 0) {
            *td_style = style;
        } else if (*sel == '.' && sel_end - sel > 1 && sel_end - sel < 24 && count < H_MAX_CLASSES) {
            memcpy(rules[count].name, sel + 1, (size_t)(sel_end - sel - 1));
            rules[count].name[sel_end - sel - 1] = 0;
            rules[count].style = style;
            ++count;
        }
        p = close + 1;
    }
    return count;
}

/* the value of name=... inside a tag's text (quoted or not) */
static BOOL TagAttr(const char *tag, size_t length, const char *name, char *out, size_t capacity)
{
    size_t nl = strlen(name);
    for (size_t i = 0; i + nl < length; ++i) {
        if ((i == 0 || tag[i - 1] == ' ' || tag[i - 1] == '\n' || tag[i - 1] == '\r' || tag[i - 1] == '\t') &&
            _strnicmp(tag + i, name, nl) == 0 && tag[i + nl] == '=') {
            size_t j = i + nl + 1;
            char quote = (j < length && (tag[j] == '"' || tag[j] == '\'')) ? tag[j++] : 0;
            size_t k = 0;
            while (j < length && k + 1 < capacity &&
                   (quote ? tag[j] != quote : (tag[j] != ' ' && tag[j] != '\n' && tag[j] != '\r' && tag[j] != '\t'))) {
                out[k++] = tag[j++];
            }
            out[k] = 0;
            return TRUE;
        }
    }
    return FALSE;
}

/* "120px", "90pt", "1.5in", "3cm" or a plain number (pixels) -> pixels; 0 for anything else (%, auto) */
static int CssLength(const char *text)
{
    while (*text == ' ') ++text;
    if (!isdigit((unsigned char)*text) && *text != '.') return 0;
    char *end = NULL;
    double value = strtod(text, &end);
    if (!end || value <= 0) return 0;
    if (_strnicmp(end, "pt", 2) == 0) value *= 96.0 / 72.0;
    else if (_strnicmp(end, "in", 2) == 0) value *= 96.0;
    else if (_strnicmp(end, "cm", 2) == 0) value *= 96.0 / 2.54;
    else if (_strnicmp(end, "mm", 2) == 0) value *= 96.0 / 25.4;
    else if (*end == '%') return 0;
    return value > 4000 ? 4000 : (int)(value + 0.5);
}

/* the width in a style="..." list */
static int StyleWidth(const char *style)
{
    for (const char *p = style; *p; ++p) {
        if ((p == style || p[-1] == ';' || p[-1] == ' ' || p[-1] == '\n' || p[-1] == '\r') && _strnicmp(p, "width", 5) == 0) {
            const char *q = p + 5;
            while (*q == ' ') ++q;
            if (*q == ':') return CssLength(q + 1);
        }
    }
    return 0;
}

/* append a code point as UTF-8 */
static void Utf8Put(char *out, size_t *n, size_t capacity, unsigned code)
{
    char tmp[4];
    size_t len = code < 0x80 ? 1 : code < 0x800 ? 2 : code < 0x10000 ? 3 : 4;
    if (*n + len >= capacity) return;
    if (len == 1) tmp[0] = (char)code;
    else if (len == 2) { tmp[0] = (char)(0xC0 | (code >> 6)); tmp[1] = (char)(0x80 | (code & 63)); }
    else if (len == 3) { tmp[0] = (char)(0xE0 | (code >> 12)); tmp[1] = (char)(0x80 | ((code >> 6) & 63)); tmp[2] = (char)(0x80 | (code & 63)); }
    else { tmp[0] = (char)(0xF0 | (code >> 18)); tmp[1] = (char)(0x80 | ((code >> 12) & 63)); tmp[2] = (char)(0x80 | ((code >> 6) & 63)); tmp[3] = (char)(0x80 | (code & 63)); }
    memcpy(out + *n, tmp, len);
    *n += len;
}

/* the text collected for a cell -> wide text: entities decoded, white space collapsed, ends trimmed */
static WCHAR *CellText(const char *raw, size_t length)
{
    char *clean = (char *)malloc(length * 4 + 4);
    if (!clean) return NULL;
    size_t n = 0;
    BOOL space = TRUE;
    for (size_t i = 0; i < length; ++i) {
        unsigned char c = (unsigned char)raw[i];
        if (c == '&') {
            const char *semi = memchr(raw + i, ';', length - i < 10 ? length - i : 10);
            if (semi) {
                size_t el = (size_t)(semi - (raw + i)) - 1;
                const char *e = raw + i + 1;
                unsigned code = 0;
                BOOL known = TRUE;
                if (el == 4 && strncmp(e, "nbsp", 4) == 0) code = ' ';
                else if (el == 3 && strncmp(e, "amp", 3) == 0) code = '&';
                else if (el == 2 && strncmp(e, "lt", 2) == 0) code = '<';
                else if (el == 2 && strncmp(e, "gt", 2) == 0) code = '>';
                else if (el == 4 && strncmp(e, "quot", 4) == 0) code = '"';
                else if (el == 4 && strncmp(e, "apos", 4) == 0) code = '\'';
                else if (el >= 2 && e[0] == '#') code = (e[1] == 'x' || e[1] == 'X') ? (unsigned)strtoul(e + 2, NULL, 16) : (unsigned)strtoul(e + 1, NULL, 10);
                else known = FALSE;
                if (known && code) {
                    if (code == ' ' || code == 0xA0) { if (!space) clean[n++] = ' '; space = TRUE; }
                    else { Utf8Put(clean, &n, length * 4, code); space = FALSE; }
                    i += el + 1;
                    continue;
                }
            }
        }
        if (c == ' ' || c == '\n' || c == '\r' || c == '\t') {
            if (!space) clean[n++] = ' ';
            space = TRUE;
        } else if (c == 1) { /* <br> */
            while (n > 0 && clean[n - 1] == ' ') --n;
            clean[n++] = '\n';
            space = TRUE;
        } else {
            clean[n++] = (char)c;
            space = FALSE;
        }
    }
    while (n > 0 && (clean[n - 1] == ' ' || clean[n - 1] == '\n')) --n;
    int wide_len = n ? MultiByteToWideChar(CP_UTF8, 0, clean, (int)n, NULL, 0) : 0;
    WCHAR *wide = (WCHAR *)calloc((size_t)wide_len + 1, sizeof(WCHAR));
    if (wide && wide_len) MultiByteToWideChar(CP_UTF8, 0, clean, (int)n, wide, wide_len);
    free(clean);
    return wide;
}

static void HGridFree(HGrid *grid)
{
    if (grid->cells) {
        for (int i = 0; i < H_MAX_ROWS * H_MAX_COLS; ++i) free(grid->cells[i].text);
        free(grid->cells);
    }
    memset(grid, 0, sizeof(*grid));
}

#define HC(grid, r, c) ((grid)->cells[(size_t)(r) * H_MAX_COLS + (c)])

typedef struct {
    HGrid *grid;
    char *raw;
    size_t raw_len;
    BOOL in_cell;
    int row, col, trs;
    int cell_row, cell_col, cell_cs, cell_rs, cell_width;
    CssStyle cell_style;
    BOOL any;
} HParse;

static void HFinishCell(HParse *p)
{
    HGrid *grid = p->grid;
    if (!p->in_cell) return;
    HCell *origin = &HC(grid, p->cell_row, p->cell_col);
    origin->text = CellText(p->raw, p->raw_len);
    origin->colspan = p->cell_cs;
    origin->rowspan = p->cell_rs;
    origin->style = p->cell_style;
    origin->width_px = p->cell_width;
    for (int r = p->cell_row; r < p->cell_row + p->cell_rs; ++r) {
        for (int c = p->cell_col; c < p->cell_col + p->cell_cs; ++c) {
            HC(grid, r, c).used = TRUE;
            HC(grid, r, c).orow = p->cell_row;
            HC(grid, r, c).ocol = p->cell_col;
        }
    }
    if (p->cell_row + p->cell_rs > grid->rows) grid->rows = p->cell_row + p->cell_rs;
    if (p->cell_col + p->cell_cs > grid->cols) grid->cols = p->cell_col + p->cell_cs;
    p->col = p->cell_col + p->cell_cs;
    p->in_cell = FALSE;
    p->raw_len = 0;
    p->any = TRUE;
}

static void HStartCell(HParse *p, const char *tag, size_t tag_len, const CssRule *rules, size_t rule_count,
                       const CssStyle *td_style)
{
    HGrid *grid = p->grid;
    if (p->row < 0) { p->row = 0; p->trs = 1; }
    while (p->col < H_MAX_COLS && HC(grid, p->row, p->col).used) ++p->col;
    if (p->col >= H_MAX_COLS) return;
    char value[160];
    p->cell_row = p->row;
    p->cell_col = p->col;
    p->cell_cs = TagAttr(tag, tag_len, "colspan", value, sizeof(value)) ? atoi(value) : 1;
    p->cell_rs = TagAttr(tag, tag_len, "rowspan", value, sizeof(value)) ? atoi(value) : 1;
    if (p->cell_cs < 1) p->cell_cs = 1;
    if (p->cell_rs < 1) p->cell_rs = 1;
    if (p->cell_cs > H_MAX_COLS - p->cell_col) p->cell_cs = H_MAX_COLS - p->cell_col;
    if (p->cell_rs > H_MAX_ROWS - p->cell_row) p->cell_rs = H_MAX_ROWS - p->cell_row;
    p->cell_style = *td_style;
    if (TagAttr(tag, tag_len, "class", value, sizeof(value))) {
        for (size_t k = 0; k < rule_count; ++k) {
            if (strcmp(rules[k].name, value) == 0) CssOver(&p->cell_style, &rules[k].style);
        }
    }
    if (TagAttr(tag, tag_len, "style", value, sizeof(value))) {
        CssStyle inline_style;
        CssClear(&inline_style);
        CssParseBody(value, strlen(value), &inline_style);
        CssOver(&p->cell_style, &inline_style);
    }
    p->cell_width = TagAttr(tag, tag_len, "width", value, sizeof(value)) ? CssLength(value) : 0;
    if (TagAttr(tag, tag_len, "style", value, sizeof(value)) && StyleWidth(value)) p->cell_width = StyleWidth(value);
    p->in_cell = TRUE;
    p->raw_len = 0;
}

/* Excel's HTML -> cells with their spans. FALSE when there is no usable table. */
static BOOL ParseHtmlTable(const char *html, size_t length, HGrid *grid)
{
    memset(grid, 0, sizeof(*grid));
    CssRule *rules = (CssRule *)calloc(H_MAX_CLASSES, sizeof(CssRule));
    grid->cells = (HCell *)calloc((size_t)H_MAX_ROWS * H_MAX_COLS, sizeof(HCell));
    HParse p = { 0 };
    p.grid = grid;
    p.row = -1;
    p.raw = (char *)malloc(length + 1);
    if (!rules || !grid->cells || !p.raw) { free(rules); free(p.raw); HGridFree(grid); return FALSE; }
    CssStyle td_style;
    CssClear(&td_style);
    size_t rule_count = CssParseSheet(html, length, rules, &td_style);

    size_t i = 0;
    while (i + 6 < length && !(html[i] == '<' && _strnicmp(html + i + 1, "table", 5) == 0)) ++i;
    int depth = 0;
    for (; i < length; ++i) {
        if (html[i] != '<') {
            if (p.in_cell && depth <= 1) p.raw[p.raw_len++] = html[i];
            continue;
        }
        if (i + 3 < length && html[i + 1] == '!' && html[i + 2] == '-' && html[i + 3] == '-') {
            const char *end = strstr(html + i, "-->");
            if (!end) break;
            i = (size_t)(end - html) + 2;
            continue;
        }
        size_t j = i + 1;
        char quote = 0;
        while (j < length && (quote || html[j] != '>')) {
            if (html[j] == '"' || html[j] == '\'') quote = !quote ? html[j] : (quote == html[j] ? 0 : quote);
            ++j;
        }
        if (j >= length) break;
        const char *tag = html + i + 1;
        size_t tag_len = j - i - 1;
        BOOL closing = tag_len && tag[0] == '/';
        const char *name = closing ? tag + 1 : tag;
        size_t name_len = 0;
        while (name_len < tag_len && isalnum((unsigned char)name[name_len])) ++name_len;
#define TAG_IS(n) (name_len == sizeof(n) - 1 && _strnicmp(name, n, name_len) == 0)
        if (TAG_IS("table")) {
            if (closing) { if (--depth <= 0) break; }
            else ++depth;
        } else if (depth == 1) {
            if (TAG_IS("col") && !closing) {
                char value[24];
                if (grid->col_widths_seen < H_MAX_COLS) {
                    int width = TagAttr(tag, tag_len, "width", value, sizeof(value)) ? CssLength(value) : 0;
                    char style[200];
                    if (TagAttr(tag, tag_len, "style", style, sizeof(style)) && StyleWidth(style)) width = StyleWidth(style);
                    grid->col_width[grid->col_widths_seen++] = width;
                }
            } else if (TAG_IS("tr") && !closing) {
                HFinishCell(&p);
                ++p.row; ++p.trs; p.col = 0;
                if (p.row >= H_MAX_ROWS) break;
            } else if ((TAG_IS("td") || TAG_IS("th")) && !closing) {
                HFinishCell(&p);
                HStartCell(&p, tag, tag_len, rules, rule_count, &td_style);
            } else if ((TAG_IS("td") || TAG_IS("th")) && closing) {
                HFinishCell(&p);
            } else if (TAG_IS("br") && p.in_cell) {
                p.raw[p.raw_len++] = 1;
            } else if (p.in_cell && (TAG_IS("p") || TAG_IS("div") || TAG_IS("li"))) {
                /* a paragraph in a cell (OneNote, web pages): its own line */
                if (p.raw_len > 0 && p.raw[p.raw_len - 1] != 1) p.raw[p.raw_len++] = 1;
            }
            if (p.in_cell && !closing) {
                /* looks given to part of the text: shown on the whole cell */
                if (TAG_IS("b") || TAG_IS("strong")) p.cell_style.bold = 1;
                else if (TAG_IS("i") || TAG_IS("em")) p.cell_style.italic = 1;
                else if (TAG_IS("u")) p.cell_style.underline = 1;
                char value[200];
                if ((TAG_IS("span") || TAG_IS("font") || TAG_IS("p") || TAG_IS("div")) &&
                    TagAttr(tag, tag_len, "style", value, sizeof(value))) {
                    CssStyle part;
                    CssClear(&part);
                    CssParseBody(value, strlen(value), &part);
                    if (part.bold == 1) p.cell_style.bold = 1;
                    if (part.italic == 1) p.cell_style.italic = 1;
                    if (part.underline == 1) p.cell_style.underline = 1;
                    if (part.color >= 0) p.cell_style.color = part.color;
                }
                if (TAG_IS("font") && TagAttr(tag, tag_len, "color", value, sizeof(value))) {
                    long color;
                    if (CssColor(value, &color)) p.cell_style.color = color;
                }
            }
        }
#undef TAG_IS
        i = j;
    }
    HFinishCell(&p);
    free(p.raw);
    free(rules);
    if (p.any && p.trs > 0 && grid->rows > p.trs) grid->rows = p.trs; /* a span can not go past the last row */
    if (!p.any || grid->rows < 1 || grid->cols < 1) { HGridFree(grid); return FALSE; }
    return TRUE;
}

typedef struct { COLORREF list[48]; int count; } ColorTable;

static int ColorIndex(ColorTable *table, COLORREF color)
{
    for (int i = 0; i < table->count; ++i) if (table->list[i] == color) return i + 1;
    if (table->count >= 48) return 0;
    table->list[table->count] = color;
    return ++table->count;
}

/* the rows of the grid as RTF table rows, with real merged cells */
static BOOL BuildMergedRtf(HWND editor, const HGrid *grid, RtfBuffer *out)
{
    RECT text_rect;
    SendMessageW(editor, EM_GETRECT, 0, (LPARAM)&text_rect);
    HDC dc = GetDC(editor);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 0;
    if (dc) ReleaseDC(editor, dc);
    if (dpi <= 0) dpi = 96;
    int available = MulDiv(text_rect.right - text_rect.left, 1440, dpi);
    if (available < grid->cols * 360) available = grid->cols * 360;

    /* column widths: the source's <col> tags, else the widest width a cell of the column gave, else equal */
    int widths[H_MAX_COLS];
    int known = 0;
    long known_sum = 0;
    for (int c = 0; c < grid->cols; ++c) {
        widths[c] = (grid->col_widths_seen == grid->cols) ? grid->col_width[c] : 0;
        for (int r = 0; !widths[c] && r < grid->rows; ++r) {
            const HCell *cell = &HC(grid, r, c);
            if (cell->used && cell->orow == r && cell->ocol == c && cell->colspan == 1 && cell->width_px > widths[c]) widths[c] = cell->width_px;
        }
        if (widths[c] > 0) { ++known; known_sum += widths[c]; }
    }
    int fallback = known ? (int)(known_sum / known) : 100;
    long natural = 0;
    for (int c = 0; c < grid->cols; ++c) {
        if (widths[c] <= 0) widths[c] = fallback;
        natural += widths[c];
    }
    /* never narrower than most of the page (a narrow table wraps its text into tall rows), never wider than it */
    long total = natural * 15; /* pixels -> twips */
    if (total < (long)available * 7 / 10) total = (long)available * 9 / 10;
    if (total > available) total = available;
    if (total < grid->cols * 720) total = grid->cols * 720;

    ColorTable colors = { { 0 }, 0 };
    RtfBuffer body = { 0 };
    BOOL ok = TRUE;
    for (int r = 0; ok && r < grid->rows; ++r) {
        ok = AppendRtfLiteral(&body, "\\trowd\\trgaph80\\trleft0");
        long run = 0;
        for (int c = 0; ok && c < grid->cols; ++c) {
            const HCell *here = &HC(grid, r, c);
            const HCell *origin = here->used ? &HC(grid, here->orow, here->ocol) : here;
            int cs = here->used ? origin->colspan : 1;
            int rs = here->used ? origin->rowspan : 1;
            if (here->used && here->orow + rs > grid->rows) rs = grid->rows - here->orow;
            if (here->used && here->ocol + cs > grid->cols) cs = grid->cols - here->ocol;
            run += (long)widths[c] * total / natural;
            long boundary = c == grid->cols - 1 ? total : run;
            if (cs > 1) ok = ok && AppendRtfLiteral(&body, c == here->ocol ? "\\clmgf" : "\\clmrg");
            if (rs > 1) ok = ok && AppendRtfLiteral(&body, r == here->orow ? "\\clvmgf" : "\\clvmrg");
            ok = ok && AppendRtfLiteral(&body, here->used && origin->style.vmiddle == 1 ? "\\clvertalc" : "\\clvertalt");
            ok = ok && AppendRtfLiteral(&body, "\\clbrdrt\\brdrs\\brdrw10\\clbrdrl\\brdrs\\brdrw10"
                                               "\\clbrdrb\\brdrs\\brdrw10\\clbrdrr\\brdrs\\brdrw10");
            if (here->used && origin->style.fill >= 0) {
                int index = ColorIndex(&colors, (COLORREF)origin->style.fill);
                if (index) ok = ok && AppendRtfLiteral(&body, "\\clcbpat") && AppendRtfNumber(&body, "%d", index);
            }
            ok = ok && AppendRtfLiteral(&body, "\\cellx") && AppendRtfNumber(&body, "%d", (int)boundary);
        }
        for (int c = 0; ok && c < grid->cols; ++c) {
            const HCell *here = &HC(grid, r, c);
            const BOOL starts = here->used && here->orow == r && here->ocol == c;
            ok = AppendRtfLiteral(&body, "\\pard\\intbl");
            if (here->used) {
                const HCell *origin = &HC(grid, here->orow, here->ocol);
                ok = ok && AppendRtfLiteral(&body, origin->style.align == 2 ? "\\qc" : origin->style.align == 3 ? "\\qr" : "\\ql");
                if (starts && origin->text && origin->text[0]) {
                    ok = ok && AppendRtfLiteral(&body, "{");
                    if (origin->style.bold == 1) ok = ok && AppendRtfLiteral(&body, "\\b");
                    if (origin->style.italic == 1) ok = ok && AppendRtfLiteral(&body, "\\i");
                    if (origin->style.underline == 1) ok = ok && AppendRtfLiteral(&body, "\\ul");
                    if (origin->style.color >= 0) {
                        int index = ColorIndex(&colors, (COLORREF)origin->style.color);
                        if (index) ok = ok && AppendRtfLiteral(&body, "\\cf") && AppendRtfNumber(&body, "%d", index);
                    }
                    ok = ok && AppendRtfLiteral(&body, " ");
                    TableCell cell = { origin->text, wcslen(origin->text), 0 };
                    ok = ok && AppendRtfCellText(&body, &cell) && AppendRtfLiteral(&body, "}");
                }
            }
            ok = ok && AppendRtfLiteral(&body, "\\cell ");
        }
        ok = ok && AppendRtfLiteral(&body, "\\row ");
    }
    if (ok) {
        ok = AppendRtfLiteral(out, "{\\rtf1\\ansi\\ansicpg1252\\deff0\\uc1{\\fonttbl{\\f0\\fnil Segoe UI;}}{\\colortbl ;");
        for (int i = 0; ok && i < colors.count; ++i) {
            ok = AppendRtfLiteral(out, "\\red") && AppendRtfNumber(out, "%d", GetRValue(colors.list[i])) &&
                 AppendRtfLiteral(out, "\\green") && AppendRtfNumber(out, "%d", GetGValue(colors.list[i])) &&
                 AppendRtfLiteral(out, "\\blue") && AppendRtfNumber(out, "%d", GetBValue(colors.list[i])) &&
                 AppendRtfLiteral(out, ";");
        }
        ok = ok && AppendRtfLiteral(out, "}\\viewkind4") && AppendRtfBytes(out, body.data ? body.data : "", body.length) &&
             AppendRtfLiteral(out, "\\pard}");
    }
    free(body.data);
    return ok;
}

ExcelPasteResult ExcelPasteInsertHtml(HWND editor, const char *html, size_t length)
{
    ExcelPasteResult result = EXCEL_PASTE_NOT_TABLE;
    HGrid grid;
    RtfBuffer rtf = { 0 };
    if (!ParseHtmlTable(html, length, &grid)) {
        return EXCEL_PASTE_NOT_TABLE;
    }
    if (grid.rows * grid.cols < 2) goto cleanup; /* a single cell is not a table */
    result = EXCEL_PASTE_FAILED;
    if (!BuildMergedRtf(editor, &grid, &rtf)) goto cleanup;
    TableStepOutside(editor);
    RtfStream input = { rtf.data, rtf.length, 0 };
    EDITSTREAM stream = { 0 };
    stream.dwCookie = (DWORD_PTR)&input;
    stream.pfnCallback = ReadRtfStream;
    SendMessageW(editor, EM_STREAMIN, SF_RTF | SFF_SELECTION, (LPARAM)&stream);
    if (stream.dwError == 0 && input.offset == input.length) result = EXCEL_PASTE_INSERTED;
cleanup:
    free(rtf.data);
    HGridFree(&grid);
    return result;
}

/* Tabs and at least two cells on every line: the copy is a table and nothing else. */
static BOOL TextIsTable(const WCHAR *text, size_t length)
{
    ClipboardTable table = { 0 };
    BOOL has_tab = FALSE;
    BOOL every_row = FALSE;
    if (ParseClipboardTable(text, length, &table, &has_tab)) {
        every_row = table.count > 0;
        for (size_t i = 0; i < table.count; ++i) if (table.rows[i].count < 2) every_row = FALSE;
    }
    FreeTable(&table);
    return has_tab && every_row;
}

/* Copied HTML with no rich text beside it (OneNote, web pages): pasted with its looks and every table in it.
 * A web page's table on its own is left to the table paste below. */
static BOOL PasteFormattedHtml(HWND editor)
{
    UINT html_format = RegisterClipboardFormatW(L"HTML Format");
    UINT rtf_format = RegisterClipboardFormatW(L"Rich Text Format");
    if (!html_format || !IsClipboardFormatAvailable(html_format) ||
        (rtf_format && IsClipboardFormatAvailable(rtf_format)) || !OpenClipboard(editor)) {
        return FALSE;
    }
    char *html = NULL;
    size_t length = 0;
    HANDLE data = HtmlFromExcel(html_format) ? NULL : GetClipboardData(html_format);
    const char *locked = data ? (const char *)GlobalLock(data) : NULL;
    if (locked) {
        SIZE_T size = GlobalSize(data);
        const char *stop = (const char *)memchr(locked, '\0', size);
        length = stop ? (size_t)(stop - locked) : (size_t)size;
        if (length && length <= 16u * 1024u * 1024u && (html = (char *)malloc(length)) != NULL) {
            memcpy(html, locked, length);
        }
        GlobalUnlock(data);
    }
    CloseClipboard();
    if (!html) return FALSE;
    RECT text_rect;
    SendMessageW(editor, EM_GETRECT, 0, (LPARAM)&text_rect);
    HDC dc = GetDC(editor);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 0;
    if (dc) ReleaseDC(editor, dc);
    if (dpi <= 0) dpi = 96;
    HtmlPasteInfo info;
    char *rtf = HtmlToNoteRtf(html, length, MulDiv(text_rect.right - text_rect.left, 1440, dpi), &info);
    free(html);
    BOOL done = FALSE;
    if (rtf && (info.from_onenote || !info.has_table || info.text_outside_table)) {
        if (info.has_table) TableStepOutside(editor);
        RtfStream input = { rtf, strlen(rtf), 0 };
        EDITSTREAM stream = { 0 };
        stream.dwCookie = (DWORD_PTR)&input;
        stream.pfnCallback = ReadRtfStream;
        SendMessageW(editor, EM_STREAMIN, SF_RTF | SFF_SELECTION, (LPARAM)&stream);
        done = stream.dwError == 0;
    }
    free(rtf);
    return done;
}

ExcelPasteResult TryPasteExcelTable(HWND editor)
{
    ExcelPasteResult result = EXCEL_PASTE_FAILED;
    WCHAR *text_copy = NULL;
    size_t text_length = 0;
    BOOL has_table = FALSE;
    BOOL has_unicode_text = FALSE;
    BOOL from_excel = FALSE;
    char *html_copy = NULL;
    size_t html_length = 0;

    if (PasteFormattedHtml(editor)) return EXCEL_PASTE_INSERTED;
    if (!OpenClipboard(editor)) {
        return EXCEL_PASTE_NOT_TABLE;
    }
    UINT html_format = RegisterClipboardFormatW(L"HTML Format");
    has_table = html_format && IsClipboardFormatAvailable(html_format) && HtmlHasTable(html_format);
    from_excel = has_table && HtmlFromExcel(html_format);
    /* Rich text on the clipboard means the control's own paste keeps the formatting, except for cells from
     * Excel: it always adds rich text, and the control fumbles its merged and irregular cells. */
    UINT rtf_format = RegisterClipboardFormatW(L"Rich Text Format");
    if (rtf_format && IsClipboardFormatAvailable(rtf_format) && !from_excel) {
        CloseClipboard();
        return EXCEL_PASTE_NOT_TABLE;
    }

    if (has_table) {
        HANDLE html_data = GetClipboardData(html_format);
        const char *html_text = html_data ? (const char *)GlobalLock(html_data) : NULL;
        if (html_text) {
            SIZE_T size = GlobalSize(html_data);
            const char *stop = (const char *)memchr(html_text, '\0', size);
            html_length = stop ? (size_t)(stop - html_text) : (size_t)size;
            if (html_length <= MAX_TABLE_RTF_BYTES) {
                html_copy = (char *)malloc(html_length + 1);
                if (html_copy) { memcpy(html_copy, html_text, html_length); html_copy[html_length] = 0; }
            }
            GlobalUnlock(html_data);
        }
    }
    has_unicode_text = IsClipboardFormatAvailable(CF_UNICODETEXT);
    HANDLE clipboard_data = GetClipboardData(CF_UNICODETEXT);
    if (clipboard_data) {
        SIZE_T bytes = GlobalSize(clipboard_data);
        const WCHAR *clipboard_text =
            (const WCHAR *)GlobalLock(clipboard_data);
        if (clipboard_text) {
            size_t capacity = bytes / sizeof(WCHAR);
            const WCHAR *end = wmemchr(clipboard_text, L'\0', capacity);
            if (end) {
                text_length = (size_t)(end - clipboard_text);
                if (text_length <= MAX_TABLE_TEXT_CHARS) {
                    text_copy = (WCHAR *)calloc(text_length + 1,
                                                sizeof(*text_copy));
                    if (text_copy) {
                        memcpy(text_copy, clipboard_text,
                               text_length * sizeof(*text_copy));
                    }
                }
            }
            GlobalUnlock(clipboard_data);
        }
    }
    CloseClipboard();

    /* The HTML tells the merged cells and the looks (Excel, OneNote, web pages): the text below is the fallback.
     * Outside Excel it is used only when the copy is really a table, not paragraphs with a table among them. */
    BOOL use_html = html_copy && (from_excel || (text_copy && TextIsTable(text_copy, text_length)));
    if (use_html) {
        result = ExcelPasteInsertHtml(editor, html_copy, html_length);
        if (result == EXCEL_PASTE_INSERTED) {
            free(html_copy);
            free(text_copy);
            return result;
        }
        result = EXCEL_PASTE_FAILED;
    }
    free(html_copy);
    if (!text_copy) {
        return has_unicode_text ? EXCEL_PASTE_FAILED
                                : EXCEL_PASTE_NOT_TABLE;
    }

    result = has_table ? ExcelPasteInsertText(editor, text_copy, text_length, from_excel) : EXCEL_PASTE_NOT_TABLE;
    free(text_copy);
    return result;
}

ExcelPasteResult ExcelPasteInsertText(HWND editor, const WCHAR *text, size_t length, BOOL excel_source)
{
    ExcelPasteResult result = EXCEL_PASTE_FAILED;
    ClipboardTable table = { 0 };
    RtfBuffer rtf = { 0 };
    BOOL has_tab = FALSE;
    if (!ParseClipboardTable(text, length, &table, &has_tab)) goto cleanup;
    if (excel_source) DropEmptyLeadingColumn(&table);
    /* Pasted from a web page, a selection with ordinary paragraphs around a table is pasted as it is: every
     * line must have at least two cells. Excel gives only cells, and a title over several columns (or a
     * single cell in a line) is one of them. */
    BOOL every_row = table.count > 0;
    BOOL wide_row = FALSE;
    for (size_t i = 0; i < table.count; ++i) {
        if (table.rows[i].count < 2) every_row = FALSE;
        else wide_row = TRUE;
    }
    if (!has_tab || !(excel_source ? wide_row : every_row) || table.column_count == 0 || table.count == 0) {
        result = EXCEL_PASTE_NOT_TABLE;
        goto cleanup;
    }
    if (!BuildRtfTable(editor, &table, &rtf)) goto cleanup;
    TableStepOutside(editor);

    RtfStream input = { rtf.data, rtf.length, 0 };
    EDITSTREAM stream = { 0 };
    stream.dwCookie = (DWORD_PTR)&input;
    stream.pfnCallback = ReadRtfStream;
    SendMessageW(editor, EM_STREAMIN, SF_RTF | SFF_SELECTION,
                 (LPARAM)&stream);
    if (stream.dwError == 0 && input.offset == input.length) {
        result = EXCEL_PASTE_INSERTED;
    }

cleanup:
    free(rtf.data);
    FreeTable(&table);
    return result;
}

#include "excel_paste.h"

#include <richedit.h>
#include <limits.h>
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

/* TRUE when the copied web content really holds a table (call with the clipboard open). Tabs alone do
 * not make one: indented text copied from a code editor has them too. */
static BOOL HtmlHasTable(UINT format)
{
    HANDLE data = format ? GetClipboardData(format) : NULL;
    const char *text = data ? (const char *)GlobalLock(data) : NULL;
    if (!text) return FALSE;
    SIZE_T size = GlobalSize(data);
    BOOL found = FALSE;
    for (SIZE_T i = 0; !found && i + 6 < size && text[i]; ++i) {
        found = text[i] == '<' && _strnicmp(text + i + 1, "table", 5) == 0;
    }
    GlobalUnlock(data);
    return found;
}

ExcelPasteResult TryPasteExcelTable(HWND editor)
{
    ExcelPasteResult result = EXCEL_PASTE_FAILED;
    WCHAR *text_copy = NULL;
    size_t text_length = 0;
    BOOL has_table = FALSE;
    BOOL has_unicode_text = FALSE;
    ClipboardTable table = { 0 };
    RtfBuffer rtf = { 0 };

    if (!OpenClipboard(editor)) return EXCEL_PASTE_NOT_TABLE;
    UINT html_format = RegisterClipboardFormatW(L"HTML Format");
    has_table = html_format && IsClipboardFormatAvailable(html_format) && HtmlHasTable(html_format);
    UINT rtf_format = RegisterClipboardFormatW(L"Rich Text Format");
    if (rtf_format && IsClipboardFormatAvailable(rtf_format)) {
        CloseClipboard();
        return EXCEL_PASTE_NOT_TABLE;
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

    if (!text_copy) {
        return has_unicode_text ? EXCEL_PASTE_FAILED
                                : EXCEL_PASTE_NOT_TABLE;
    }

    BOOL has_tab = FALSE;
    if (!ParseClipboardTable(text_copy, text_length, &table, &has_tab)) {
        goto cleanup;
    }
    /* every line must have at least two cells: a selection with ordinary paragraphs around a table is
     * pasted as it is */
    BOOL every_row = table.count > 0;
    for (size_t i = 0; i < table.count; ++i) {
        if (table.rows[i].count < 2) every_row = FALSE;
    }
    if (!has_table || !has_tab || !every_row) {
        result = EXCEL_PASTE_NOT_TABLE;
        goto cleanup;
    }
    if (table.column_count == 0 || table.count == 0) {
        result = EXCEL_PASTE_NOT_TABLE;
        goto cleanup;
    }
    if (!BuildRtfTable(editor, &table, &rtf)) goto cleanup;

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
    free(text_copy);
    return result;
}

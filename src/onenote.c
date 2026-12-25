/* Bringing notebooks in from OneNote: see onenote.h.
 *
 * OneNote's XML (schema 2013): a page holds a <one:Title>, <one:Outline>s (boxes of text) and loose pictures.
 * An outline holds <one:OE> paragraphs; an OE has text (<one:T>, a little HTML in CDATA), maybe a list mark
 * (<one:List>), to-do tags, a <one:Table> or an <one:Image>, and indented paragraphs in <one:OEChildren>. */
#include "onenote.h"

#include <objbase.h>
#include <oleauto.h>
#include <shlwapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "i18n.h"

#ifdef _MSC_VER
#include "gdiplus_c_shim.h"
GpStatus WINAPI GdipSaveImageToStream(GpImage *image, IStream *stream, const CLSID *encoder, const void *params);
#else
#include <gdiplus/gdiplus.h>
#endif

/* ---- A small XML reader ----------------------------------------------------------------------------------- */
typedef struct XNode {
    WCHAR *name;               /* without the "one:" prefix */
    WCHAR **attributes;        /* name, value, name, value... */
    int attribute_count;
    WCHAR *text;               /* the text and CDATA directly inside it */
    size_t text_length;
    struct XNode *first, *last, *next;
} XNode;

static void FreeNode(XNode *node)
{
    while (node) {
        XNode *next = node->next;
        FreeNode(node->first);
        free(node->name);
        for (int i = 0; i < node->attribute_count * 2; ++i) free(node->attributes[i]);
        free(node->attributes);
        free(node->text);
        free(node);
        node = next;
    }
}

/* Text with &amp; &lt; &#233; ... turned into characters. */
static WCHAR *Unescape(const WCHAR *from, const WCHAR *to)
{
    WCHAR *out = (WCHAR *)malloc(((size_t)(to - from) + 1) * sizeof(WCHAR));
    if (!out) return NULL;
    size_t n = 0;
    for (const WCHAR *p = from; p < to;) {
        if (*p == L'&') {
            const WCHAR *semi = wmemchr(p, L';', (size_t)(to - p));
            if (semi && semi - p < 12) {
                unsigned long code = 0;
                if (p[1] == L'#') code = p[2] == L'x' || p[2] == L'X' ? wcstoul(p + 3, NULL, 16) : wcstoul(p + 2, NULL, 10);
                else if (wcsncmp(p, L"&amp;", 5) == 0) code = L'&';
                else if (wcsncmp(p, L"&lt;", 4) == 0) code = L'<';
                else if (wcsncmp(p, L"&gt;", 4) == 0) code = L'>';
                else if (wcsncmp(p, L"&quot;", 6) == 0) code = L'"';
                else if (wcsncmp(p, L"&apos;", 6) == 0) code = L'\'';
                else if (wcsncmp(p, L"&nbsp;", 6) == 0) code = 0xA0;
                if (code && code <= 0xFFFF) {
                    out[n++] = (WCHAR)code;
                    p = semi + 1;
                    continue;
                }
            }
        }
        out[n++] = *p++;
    }
    out[n] = L'\0';
    return out;
}

static void AddText(XNode *node, const WCHAR *from, size_t length, BOOL raw)
{
    if (!length) return;
    WCHAR *piece = raw ? NULL : Unescape(from, from + length);
    const WCHAR *text = raw ? from : piece;
    size_t n = raw ? length : (piece ? wcslen(piece) : 0);
    WCHAR *grown = (WCHAR *)realloc(node->text, (node->text_length + n + 1) * sizeof(WCHAR));
    if (grown && text) {
        memcpy(grown + node->text_length, text, n * sizeof(WCHAR));
        node->text_length += n;
        grown[node->text_length] = L'\0';
        node->text = grown;
    } else if (grown) {
        node->text = grown;
    }
    free(piece);
}

static BOOL IsSpace(WCHAR c) { return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n'; }

static XNode *ParseXml(const WCHAR *xml)
{
    XNode *root = (XNode *)calloc(1, sizeof(XNode));
    if (!root) return NULL;
    XNode *stack[256];
    int depth = 0;
    stack[0] = root;
    const WCHAR *p = xml;
    while (*p) {
        if (*p != L'<') {
            const WCHAR *start = p;
            while (*p && *p != L'<') ++p;
            AddText(stack[depth], start, (size_t)(p - start), FALSE);
            continue;
        }
        if (wcsncmp(p, L"<!--", 4) == 0) {
            const WCHAR *end = wcsstr(p + 4, L"-->");
            p = end ? end + 3 : p + wcslen(p);
            continue;
        }
        if (wcsncmp(p, L"<![CDATA[", 9) == 0) {
            const WCHAR *end = wcsstr(p + 9, L"]]>");
            if (!end) end = p + wcslen(p);
            AddText(stack[depth], p + 9, (size_t)(end - (p + 9)), TRUE);
            p = *end ? end + 3 : end;
            continue;
        }
        if (p[1] == L'?' || p[1] == L'!') {
            const WCHAR *end = wcschr(p, L'>');
            p = end ? end + 1 : p + wcslen(p);
            continue;
        }
        if (p[1] == L'/') {
            const WCHAR *end = wcschr(p, L'>');
            p = end ? end + 1 : p + wcslen(p);
            if (depth > 0) --depth;
            continue;
        }
        /* an element */
        ++p;
        const WCHAR *name = p;
        while (*p && !IsSpace(*p) && *p != L'>' && *p != L'/') ++p;
        XNode *node = (XNode *)calloc(1, sizeof(XNode));
        if (!node) break;
        const WCHAR *colon = wmemchr(name, L':', (size_t)(p - name));
        const WCHAR *local = colon ? colon + 1 : name;
        node->name = (WCHAR *)malloc(((size_t)(p - local) + 1) * sizeof(WCHAR));
        if (node->name) {
            memcpy(node->name, local, (size_t)(p - local) * sizeof(WCHAR));
            node->name[p - local] = L'\0';
        }
        XNode *parent = stack[depth];
        if (parent->last) parent->last->next = node;
        else parent->first = node;
        parent->last = node;
        /* attributes */
        int capacity = 0;
        for (;;) {
            while (IsSpace(*p)) ++p;
            if (!*p || *p == L'>' || *p == L'/') break;
            const WCHAR *attribute = p;
            while (*p && *p != L'=' && !IsSpace(*p) && *p != L'>') ++p;
            const WCHAR *attribute_end = p;
            while (IsSpace(*p)) ++p;
            if (*p != L'=') continue;
            ++p;
            while (IsSpace(*p)) ++p;
            WCHAR quote = *p;
            if (quote != L'"' && quote != L'\'') break;
            const WCHAR *value = ++p;
            while (*p && *p != quote) ++p;
            if (node->attribute_count == capacity) {
                capacity = capacity ? capacity * 2 : 8;
                WCHAR **grown = (WCHAR **)realloc(node->attributes, (size_t)capacity * 2 * sizeof(WCHAR *));
                if (!grown) break;
                node->attributes = grown;
            }
            const WCHAR *attribute_colon = wmemchr(attribute, L':', (size_t)(attribute_end - attribute));
            const WCHAR *attribute_local = attribute_colon ? attribute_colon + 1 : attribute;
            WCHAR *key = (WCHAR *)malloc(((size_t)(attribute_end - attribute_local) + 1) * sizeof(WCHAR));
            if (key) {
                memcpy(key, attribute_local, (size_t)(attribute_end - attribute_local) * sizeof(WCHAR));
                key[attribute_end - attribute_local] = L'\0';
            }
            node->attributes[node->attribute_count * 2] = key;
            node->attributes[node->attribute_count * 2 + 1] = Unescape(value, p);
            ++node->attribute_count;
            if (*p) ++p;
        }
        BOOL empty = *p == L'/';
        const WCHAR *end = wcschr(p, L'>');
        p = end ? end + 1 : p + wcslen(p);
        if (!empty && depth < 255) stack[++depth] = node;
    }
    return root;
}

static const WCHAR *Attr(const XNode *node, const WCHAR *name)
{
    for (int i = 0; node && i < node->attribute_count; ++i) {
        if (node->attributes[i * 2] && _wcsicmp(node->attributes[i * 2], name) == 0) return node->attributes[i * 2 + 1];
    }
    return NULL;
}

static BOOL Is(const XNode *node, const WCHAR *name) { return node && node->name && wcscmp(node->name, name) == 0; }

static XNode *Child(const XNode *node, const WCHAR *name)
{
    for (XNode *c = node ? node->first : NULL; c; c = c->next) {
        if (Is(c, name)) return c;
    }
    return NULL;
}

static BOOL AttrTrue(const XNode *node, const WCHAR *name)
{
    const WCHAR *value = Attr(node, name);
    return value && (_wcsicmp(value, L"true") == 0 || wcscmp(value, L"1") == 0);
}

/* "2024-03-05T10:20:30.000Z" as a FILETIME (UTC). */
static void ParseTime(const WCHAR *text, FILETIME *time)
{
    memset(time, 0, sizeof(*time));
    if (!text) return;
    SYSTEMTIME when = { 0 };
    unsigned year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
    if (swscanf_s(text, L"%u-%u-%uT%u:%u:%u", &year, &month, &day, &hour, &minute, &second) >= 3) {
        when.wYear = (WORD)year;
        when.wMonth = (WORD)month;
        when.wDay = (WORD)day;
        when.wHour = (WORD)hour;
        when.wMinute = (WORD)minute;
        when.wSecond = (WORD)second;
        if (!SystemTimeToFileTime(&when, time)) memset(time, 0, sizeof(*time));
    }
}

/* ---- The hierarchy: notebooks, section groups, sections, pages -------------------------------------------- */
static BOOL AddPage(OneNoteList *list, int *capacity, const WCHAR *notebook, const WCHAR *section, const XNode *page)
{
    if (AttrTrue(page, L"isInRecycleBin")) return TRUE;
    if (list->count == *capacity) {
        int grown_capacity = *capacity ? *capacity * 2 : 64;
        OneNotePageInfo *grown = (OneNotePageInfo *)realloc(list->pages, (size_t)grown_capacity * sizeof(OneNotePageInfo));
        if (!grown) return FALSE;
        list->pages = grown;
        *capacity = grown_capacity;
    }
    OneNotePageInfo *info = &list->pages[list->count];
    memset(info, 0, sizeof(*info));
    const WCHAR *id = Attr(page, L"ID");
    const WCHAR *name = Attr(page, L"name");
    const WCHAR *level = Attr(page, L"pageLevel");
    if (!id || wcslen(id) >= _countof(info->id)) return TRUE;
    wcscpy_s(info->id, _countof(info->id), id);
    wcsncpy_s(info->notebook, _countof(info->notebook), notebook, _TRUNCATE);
    wcsncpy_s(info->section, _countof(info->section), section, _TRUNCATE);
    wcsncpy_s(info->name, _countof(info->name), name ? name : L"", _TRUNCATE);
    info->level = level ? _wtoi(level) - 1 : 0;
    if (info->level < 0) info->level = 0;
    if (info->level > 2) info->level = 2;
    ParseTime(Attr(page, L"dateTime"), &info->created);
    ParseTime(Attr(page, L"lastModifiedTime"), &info->modified);
    ++list->count;
    return TRUE;
}

static BOOL WalkSections(OneNoteList *list, int *capacity, const WCHAR *notebook, const WCHAR *prefix,
                         const XNode *parent)
{
    for (XNode *c = parent->first; c; c = c->next) {
        if (Is(c, L"SectionGroup")) {
            if (AttrTrue(c, L"isRecycleBin")) continue;
            const WCHAR *name = Attr(c, L"name");
            WCHAR inner[256];
            swprintf_s(inner, _countof(inner), prefix[0] ? L"%s - %s" : L"%s%s", prefix, name ? name : L"Group");
            if (!WalkSections(list, capacity, notebook, inner, c)) return FALSE;
        } else if (Is(c, L"Section")) {
            if (AttrTrue(c, L"isInRecycleBin")) continue;
            if (AttrTrue(c, L"locked") || AttrTrue(c, L"encrypted")) {
                ++list->locked_sections;
                continue;
            }
            const WCHAR *name = Attr(c, L"name");
            WCHAR section[256];
            swprintf_s(section, _countof(section), prefix[0] ? L"%s - %s" : L"%s%s", prefix, name ? name : L"Section");
            for (XNode *page = c->first; page; page = page->next) {
                if (Is(page, L"Page") && !AddPage(list, capacity, notebook, section, page)) return FALSE;
            }
        }
    }
    return TRUE;
}

BOOL OneNoteParseHierarchy(const WCHAR *xml, OneNoteList *list)
{
    memset(list, 0, sizeof(*list));
    XNode *root = xml ? ParseXml(xml) : NULL;
    if (!root) return FALSE;
    XNode *notebooks = Child(root, L"Notebooks");
    int capacity = 0;
    BOOL ok = notebooks != NULL;
    for (XNode *book = notebooks ? notebooks->first : NULL; ok && book; book = book->next) {
        if (!Is(book, L"Notebook")) continue;
        const WCHAR *name = Attr(book, L"nickname");
        if (!name || !name[0]) name = Attr(book, L"name");
        if (!name) name = L"Notebook";
        if (list->notebook_count < (int)_countof(list->notebooks)) {
            wcsncpy_s(list->notebooks[list->notebook_count++], _countof(list->notebooks[0]), name, _TRUNCATE);
        }
        ok = WalkSections(list, &capacity, name, L"", book);
    }
    /* Quick Notes (pages not filed in any notebook) sit next to the notebooks */
    XNode *unfiled = ok && notebooks ? Child(notebooks, L"UnfiledNotes") : NULL;
    if (unfiled && unfiled->first) {
        int before = list->count;
        ok = WalkSections(list, &capacity, L"Quick Notes", L"", unfiled);
        if (ok && list->count > before && list->notebook_count < (int)_countof(list->notebooks)) {
            wcscpy_s(list->notebooks[list->notebook_count++], _countof(list->notebooks[0]), L"Quick Notes");
        }
    }
    FreeNode(root);
    if (!ok) OneNoteFreeList(list);
    return ok;
}

void OneNoteFreeList(OneNoteList *list)
{
    free(list->pages);
    memset(list, 0, sizeof(*list));
}

/* ---- A page as RTF --------------------------------------------------------------------------------------- */
typedef struct {
    char *data;
    size_t length, capacity;
    BOOL failed;
} Out;

static void Put(Out *o, const char *data, size_t length)
{
    if (o->failed || !length) return;
    if (o->length + length + 1 > o->capacity) {
        size_t capacity = o->capacity ? o->capacity : 8192;
        while (capacity < o->length + length + 1) capacity *= 2;
        char *grown = (char *)realloc(o->data, capacity);
        if (!grown) {
            o->failed = TRUE;
            return;
        }
        o->data = grown;
        o->capacity = capacity;
    }
    memcpy(o->data + o->length, data, length);
    o->length += length;
    o->data[o->length] = '\0';
}

static void PutS(Out *o, const char *text) { Put(o, text, strlen(text)); }

static void PutN(Out *o, const char *format, long long value)
{
    char text[64];
    int n = snprintf(text, sizeof(text), format, value);
    if (n > 0) Put(o, text, (size_t)n);
}

typedef struct {
    Out body;
    COLORREF colors[64];
    int color_count;
    WCHAR quick_styles[32][16]; /* QuickStyleDef names by index: "h1", "p", "code"... */
    WCHAR tag_kinds[64][32];    /* TagDef names by index ("To Do") */
    int ink, files;
    BOOL in_cell;
} Page;

/* The colour table index of a colour (1 based). */
static int ColorIndex(Page *page, COLORREF color)
{
    for (int i = 0; i < page->color_count; ++i) {
        if (page->colors[i] == color) return i + 1;
    }
    if (page->color_count == (int)_countof(page->colors)) return 0;
    page->colors[page->color_count++] = color;
    return page->color_count;
}

static void PutText(Out *o, const WCHAR *text, size_t length)
{
    for (size_t i = 0; i < length; ++i) {
        WCHAR c = text[i];
        if (c == L'\\' || c == L'{' || c == L'}') {
            char escaped[2] = { '\\', (char)c };
            Put(o, escaped, 2);
        } else if (c == L'\n') {
            PutS(o, "\\line ");
        } else if (c == L'\t') {
            PutS(o, "\\tab ");
        } else if (c == L'\r') {
            continue;
        } else if (c >= 0x20 && c < 0x7F) {
            char ascii = (char)c;
            Put(o, &ascii, 1);
        } else if (c >= 0x20 || c == 0xA0) {
            PutN(o, "\\u%lld?", (long long)(short)c);
        }
    }
}

/* "#FF0000", "rgb(1,2,3)" or a few colour names. */
static BOOL ParseColor(const WCHAR *text, size_t length, COLORREF *color)
{
    while (length && *text == L' ') {
        ++text;
        --length;
    }
    WCHAR value[32];
    if (length >= _countof(value)) return FALSE;
    wmemcpy(value, text, length);
    value[length] = L'\0';
    while (length && value[length - 1] == L' ') value[--length] = L'\0';
    unsigned r, g, b;
    if (value[0] == L'#' && length == 7 && swscanf_s(value + 1, L"%2x%2x%2x", &r, &g, &b) == 3) {
        *color = RGB(r, g, b);
        return TRUE;
    }
    if (swscanf_s(value, L"rgb(%u,%u,%u)", &r, &g, &b) == 3) {
        *color = RGB(r, g, b);
        return TRUE;
    }
    static const struct { const WCHAR *name; COLORREF color; } names[] = {
        { L"yellow", RGB(255, 255, 0) }, { L"red", RGB(255, 0, 0) }, { L"blue", RGB(0, 0, 255) },
        { L"green", RGB(0, 128, 0) }, { L"lime", RGB(0, 255, 0) }, { L"aqua", RGB(0, 255, 255) },
        { L"fuchsia", RGB(255, 0, 255) }, { L"gray", RGB(128, 128, 128) }, { L"black", RGB(0, 0, 0) },
        { L"white", RGB(255, 255, 255) }, { L"orange", RGB(255, 165, 0) }, { L"purple", RGB(128, 0, 128) },
    };
    for (size_t i = 0; i < _countof(names); ++i) {
        if (_wcsicmp(value, names[i].name) == 0) {
            *color = names[i].color;
            return TRUE;
        }
    }
    return FALSE;
}

typedef struct {
    BOOL bold, italic, underline, strike, mono, sup, sub;
    int color, back;      /* colour table indexes, 0 none */
    int size;             /* half points, 0 = the paragraph's */
} Run;

/* The parts of a CSS style="..." that a note can show. */
static void ApplyCss(Page *page, Run *run, const WCHAR *css)
{
    for (const WCHAR *p = css; p && *p;) {
        const WCHAR *end = wcschr(p, L';');
        size_t length = end ? (size_t)(end - p) : wcslen(p);
        const WCHAR *colon = wmemchr(p, L':', length);
        if (colon) {
            const WCHAR *value = colon + 1;
            size_t value_length = length - (size_t)(value - p);
            while (*p == L' ') ++p;
            size_t key_length = (size_t)(colon - p);
            WCHAR key[32] = L"";
            if (key_length < _countof(key)) {
                wmemcpy(key, p, key_length);
                key[key_length] = L'\0';
            }
            WCHAR v[64] = L"";
            if (value_length < _countof(v)) {
                wmemcpy(v, value, value_length);
                v[value_length] = L'\0';
            }
            COLORREF color;
            if (_wcsicmp(key, L"font-weight") == 0) run->bold = wcsstr(v, L"bold") || _wtoi(v) >= 600;
            else if (_wcsicmp(key, L"font-style") == 0) run->italic = wcsstr(v, L"italic") != NULL;
            else if (_wcsicmp(key, L"text-decoration") == 0) {
                if (wcsstr(v, L"underline")) run->underline = TRUE;
                if (wcsstr(v, L"line-through")) run->strike = TRUE;
            } else if (_wcsicmp(key, L"color") == 0 && ParseColor(value, value_length, &color)) {
                run->color = color == RGB(0, 0, 0) ? 0 : ColorIndex(page, color);
            } else if ((_wcsicmp(key, L"background") == 0 || _wcsicmp(key, L"background-color") == 0) &&
                       ParseColor(value, value_length, &color)) {
                run->back = color == RGB(255, 255, 255) ? 0 : ColorIndex(page, color);
            } else if (_wcsicmp(key, L"font-size") == 0) {
                double points = _wtof(v);
                if (points >= 5.0 && points <= 96.0) run->size = (int)(points * 2.0 + 0.5);
            } else if (_wcsicmp(key, L"font-family") == 0) {
                run->mono = wcsstr(v, L"Consolas") || wcsstr(v, L"Courier") || wcsstr(v, L"Mono");
            } else if (_wcsicmp(key, L"vertical-align") == 0) {
                run->sup = wcsstr(v, L"super") != NULL;
                run->sub = wcsstr(v, L"sub") != NULL;
            }
        }
        if (!end) break;
        p = end + 1;
    }
}

static void PutRun(Out *o, const Run *run, const WCHAR *text, size_t length)
{
    if (!length) return;
    PutS(o, "{");
    if (run->bold) PutS(o, "\\b");
    if (run->italic) PutS(o, "\\i");
    if (run->underline) PutS(o, "\\ul");
    if (run->strike) PutS(o, "\\strike");
    if (run->mono) PutS(o, "\\f1");
    if (run->sup) PutS(o, "\\super");
    if (run->sub) PutS(o, "\\sub");
    if (run->color) PutN(o, "\\cf%lld", run->color);
    if (run->back) PutN(o, "\\highlight%lld", run->back);
    if (run->size) PutN(o, "\\fs%lld", run->size);
    if (o->length && o->data[o->length - 1] != '{') PutS(o, " "); /* ends the last control word */
    PutText(o, text, length);
    PutS(o, "}");
}

/* The HTML inside one <one:T>: spans with styles, links, line breaks. */
static void PutHtml(Page *page, const WCHAR *html, const Run *base)
{
    Out *o = &page->body;
    Run stack[16];
    int depth = 0;
    stack[0] = *base;
    BOOL in_link = FALSE;
    for (const WCHAR *p = html; p && *p;) {
        if (*p == L'<') {
            const WCHAR *end = wcschr(p, L'>');
            if (!end) break;
            if (_wcsnicmp(p, L"<br", 3) == 0) {
                PutS(o, "\\line ");
            } else if (_wcsnicmp(p, L"<span", 5) == 0) {
                if (depth < 15) {
                    stack[depth + 1] = stack[depth];
                    ++depth;
                }
                const WCHAR *style = wcsstr(p, L"style=");
                if (style && style < end) {
                    WCHAR quote = style[6];
                    const WCHAR *close = wcschr(style + 7, quote);
                    if (close && close < end) {
                        WCHAR css[400];
                        size_t n = (size_t)(close - (style + 7));
                        if (n >= _countof(css)) n = _countof(css) - 1;
                        wmemcpy(css, style + 7, n);
                        css[n] = L'\0';
                        ApplyCss(page, &stack[depth], css);
                    }
                }
            } else if (_wcsnicmp(p, L"</span", 6) == 0) {
                if (depth > 0) --depth;
            } else if (_wcsnicmp(p, L"<a ", 3) == 0 && !in_link) {
                const WCHAR *href = wcsstr(p, L"href=");
                if (href && href < end) {
                    WCHAR quote = href[5];
                    const WCHAR *close = wcschr(href + 6, quote);
                    if (close && close < end) {
                        WCHAR *url = Unescape(href + 6, close);
                        PutS(o, "{\\field{\\*\\fldinst{HYPERLINK \"");
                        if (url) {
                            for (WCHAR *u = url; *u; ++u) {
                                if (*u == L'"') *u = L'\'';
                            }
                            PutText(o, url, wcslen(url));
                        }
                        PutS(o, "\"}}{\\fldrslt{");
                        free(url);
                        in_link = TRUE;
                    }
                }
            } else if (_wcsnicmp(p, L"</a", 3) == 0 && in_link) {
                PutS(o, "}}}");
                in_link = FALSE;
            }
            p = end + 1;
            continue;
        }
        const WCHAR *start = p;
        while (*p && *p != L'<') ++p;
        WCHAR *text = Unescape(start, p);
        if (text) {
            PutRun(o, &stack[depth], text, wcslen(text));
            free(text);
        }
    }
    if (in_link) PutS(o, "}}}");
}

/* ---- Pictures ------------------------------------------------------------------------------------------- */
static BYTE *Base64(const WCHAR *text, size_t *size)
{
    size_t length = text ? wcslen(text) : 0;
    BYTE *out = (BYTE *)malloc(length / 4 * 3 + 3);
    if (!out) return NULL;
    unsigned value = 0;
    int bits = 0;
    size_t n = 0;
    for (size_t i = 0; i < length; ++i) {
        WCHAR c = text[i];
        int d = c >= L'A' && c <= L'Z' ? c - L'A' : c >= L'a' && c <= L'z' ? c - L'a' + 26
                : c >= L'0' && c <= L'9' ? c - L'0' + 52 : c == L'+' ? 62 : c == L'/' ? 63 : -1;
        if (d < 0) continue;
        value = (value << 6) | (unsigned)d;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out[n++] = (BYTE)(value >> bits);
        }
    }
    *size = n;
    return out;
}

/* Other formats (GIF, BMP, TIFF...) become PNG, which every note can show. */
static BYTE *ToPng(const BYTE *data, size_t size, size_t *png_size)
{
    *png_size = 0;
    IStream *in = SHCreateMemStream(data, (UINT)size);
    if (!in) return NULL;
    GpImage *image = NULL;
    BYTE *result = NULL;
    if (GdipLoadImageFromStream(in, &image) == Ok && image) {
        static const CLSID png = { 0x557CF406, 0x1A04, 0x11D3, { 0x9A, 0x73, 0x00, 0x00, 0xF8, 0x1E, 0xF3, 0x2E } };
        IStream *out = SHCreateMemStream(NULL, 0);
        if (out && GdipSaveImageToStream(image, out, &png, NULL) == Ok) {
            STATSTG stat;
            LARGE_INTEGER zero = { 0 };
            if (out->lpVtbl->Stat(out, &stat, STATFLAG_NONAME) == S_OK && stat.cbSize.QuadPart > 0 &&
                stat.cbSize.QuadPart < 256LL * 1024 * 1024) {
                result = (BYTE *)malloc((size_t)stat.cbSize.QuadPart);
                ULONG got = 0;
                out->lpVtbl->Seek(out, zero, STREAM_SEEK_SET, NULL);
                if (result && out->lpVtbl->Read(out, result, (ULONG)stat.cbSize.QuadPart, &got) == S_OK) {
                    *png_size = got;
                } else {
                    free(result);
                    result = NULL;
                }
            }
        }
        if (out) out->lpVtbl->Release(out);
        GdipDisposeImage(image);
    }
    in->lpVtbl->Release(in);
    return result;
}

/* The size in pixels written in a PNG or JPEG file. */
static BOOL PixelSize(const BYTE *data, size_t size, BOOL jpeg, long *width, long *height)
{
    if (!jpeg) {
        if (size < 24 || memcmp(data + 12, "IHDR", 4) != 0) return FALSE;
        *width = (long)data[16] << 24 | (long)data[17] << 16 | (long)data[18] << 8 | data[19];
        *height = (long)data[20] << 24 | (long)data[21] << 16 | (long)data[22] << 8 | data[23];
        return *width > 0 && *height > 0;
    }
    for (size_t i = 2; i + 9 < size;) {
        if (data[i] != 0xFF) return FALSE;
        BYTE marker = data[i + 1];
        size_t length = (size_t)data[i + 2] << 8 | data[i + 3];
        if (marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC) {
            *height = (long)data[i + 5] << 8 | data[i + 6];
            *width = (long)data[i + 7] << 8 | data[i + 8];
            return *width > 0 && *height > 0;
        }
        i += 2 + length;
    }
    return FALSE;
}

/* Where a picture could not be brought over. */
static void PutPictureMark(Out *o)
{
    Run run = { 0 };
    run.italic = TRUE;
    const WCHAR *text = Tr(L"[picture]");
    PutRun(o, &run, text, wcslen(text));
}

static void PutImage(Page *page, const XNode *image)
{
    Out *o = &page->body;
    const XNode *data = Child(image, L"Data");
    if (!data || !data->text) {
        PutPictureMark(o);
        return;
    }
    size_t size = 0;
    BYTE *bytes = Base64(data->text, &size);
    if (!bytes) return;
    const WCHAR *format = Attr(image, L"format");
    BOOL jpeg = format && (_wcsicmp(format, L"jpg") == 0 || _wcsicmp(format, L"jpeg") == 0);
    BOOL png = format && _wcsicmp(format, L"png") == 0;
    BOOL emf = format && _wcsicmp(format, L"emf") == 0;
    if (!jpeg && !png && !emf) {
        size_t png_size = 0;
        BYTE *converted = ToPng(bytes, size, &png_size);
        if (!converted) {
            free(bytes);
            PutPictureMark(o);
            return;
        }
        free(bytes);
        bytes = converted;
        size = png_size;
        png = TRUE;
    }
    /* the size it is shown at, in points */
    const XNode *shown = Child(image, L"Size");
    double width_pt = shown && Attr(shown, L"width") ? _wtof(Attr(shown, L"width")) : 0.0;
    double height_pt = shown && Attr(shown, L"height") ? _wtof(Attr(shown, L"height")) : 0.0;
    long width_px = 0, height_px = 0;
    if (emf || !PixelSize(bytes, size, jpeg, &width_px, &height_px)) {
        width_px = width_pt > 0 ? (long)(width_pt * 96.0 / 72.0) : 200;
        height_px = height_pt > 0 ? (long)(height_pt * 96.0 / 72.0) : 150;
    }
    if (width_pt <= 0 || height_pt <= 0) {
        width_pt = width_px * 72.0 / 96.0;
        height_pt = height_px * 72.0 / 96.0;
    }
    if (width_pt > 480.0) { /* as wide as a note at most */
        height_pt *= 480.0 / width_pt;
        width_pt = 480.0;
    }
    PutS(o, emf ? "{\\pict\\emfblip" : jpeg ? "{\\pict\\jpegblip" : "{\\pict\\pngblip");
    PutN(o, "\\picw%lld", width_px);
    PutN(o, "\\pich%lld", height_px);
    PutN(o, "\\picwgoal%lld", (long long)(width_pt * 20.0));
    PutN(o, "\\pichgoal%lld\r\n", (long long)(height_pt * 20.0));
    static const char hex[] = "0123456789abcdef";
    char line[130];
    size_t used = 0;
    for (size_t i = 0; i < size; ++i) {
        line[used++] = hex[bytes[i] >> 4];
        line[used++] = hex[bytes[i] & 15];
        if (used == 128) {
            line[used++] = '\n';
            Put(o, line, used);
            used = 0;
        }
    }
    Put(o, line, used);
    PutS(o, "}");
    free(bytes);
}

/* ---- Paragraphs ------------------------------------------------------------------------------------------ */
static void PutParagraphs(Page *page, const XNode *children, int level);

/* The look of a paragraph from its quick style: headings, quotes, code. */
static void StyleOf(const Page *page, const XNode *oe, Run *run, int *space_before, BOOL *heading)
{
    memset(run, 0, sizeof(*run));
    *space_before = 0;
    *heading = FALSE;
    const WCHAR *index_text = Attr(oe, L"quickStyleIndex");
    int index = index_text ? _wtoi(index_text) : -1;
    const WCHAR *name = index >= 0 && index < 32 ? page->quick_styles[index] : L"";
    if (wcscmp(name, L"h1") == 0) {
        run->bold = TRUE;
        run->size = 40;
        *space_before = 240;
        *heading = TRUE;
    } else if (wcscmp(name, L"h2") == 0) {
        run->bold = TRUE;
        run->size = 32;
        *space_before = 180;
        *heading = TRUE;
    } else if (wcscmp(name, L"h3") == 0) {
        run->bold = TRUE;
        run->size = 26;
        *space_before = 120;
        *heading = TRUE;
    } else if (name[0] == L'h' && name[1] >= L'4' && name[1] <= L'6') {
        run->bold = TRUE;
        run->italic = name[1] != L'4';
        *heading = TRUE;
    } else if (wcscmp(name, L"code") == 0) {
        run->mono = TRUE;
    } else if (wcscmp(name, L"cite") == 0 || wcscmp(name, L"blockquote") == 0) {
        run->italic = TRUE;
    }
    const WCHAR *css = Attr(oe, L"style");
    if (css) ApplyCss((Page *)page, run, css);
}

static void PutTable(Page *page, const XNode *table, int level)
{
    Out *o = &page->body;
    const XNode *columns = Child(table, L"Columns");
    long widths[64];
    int column_count = 0;
    for (const XNode *c = columns ? columns->first : NULL; c && column_count < 63; c = c->next) {
        if (!Is(c, L"Column")) continue;
        const WCHAR *width = Attr(c, L"width");
        long twips = width ? (long)(_wtof(width) * 20.0) : 1800;
        widths[column_count++] = twips < 400 ? 400 : twips;
    }
    BOOL borders = !Attr(table, L"bordersVisible") || AttrTrue(table, L"bordersVisible");
    int border_color = ColorIndex(page, RGB(150, 150, 150));
    BOOL was_in_cell = page->in_cell;
    for (const XNode *row = table->first; row; row = row->next) {
        if (!Is(row, L"Row")) continue;
        int cells = 0;
        for (const XNode *cell = row->first; cell; cell = cell->next) cells += Is(cell, L"Cell");
        if (!cells) continue;
        if (cells > 63) cells = 63;
        PutS(o, "\\trowd\\trgaph80\\trpaddl80\\trpaddr80\\trpaddfl3\\trpaddfr3");
        PutN(o, "\\trleft%lld\r\n", (long long)level * 720);
        long x = level * 720;
        for (int i = 0; i < cells; ++i) {
            if (borders) {
                PutS(o, "\\clbrdrl\\brdrw15\\brdrs");
                PutN(o, "\\brdrcf%lld", border_color);
                PutS(o, "\\clbrdrt\\brdrw15\\brdrs");
                PutN(o, "\\brdrcf%lld", border_color);
                PutS(o, "\\clbrdrr\\brdrw15\\brdrs");
                PutN(o, "\\brdrcf%lld", border_color);
                PutS(o, "\\clbrdrb\\brdrw15\\brdrs");
                PutN(o, "\\brdrcf%lld ", border_color);
            }
            x += i < column_count ? widths[i] : 1800;
            PutN(o, "\\cellx%lld", x);
        }
        PutS(o, "\r\n");
        int index = 0;
        for (const XNode *cell = row->first; cell && index < cells; cell = cell->next) {
            if (!Is(cell, L"Cell")) continue;
            const WCHAR *shading = Attr(cell, L"shadingColor");
            (void)shading;
            page->in_cell = TRUE;
            const XNode *children = Child(cell, L"OEChildren");
            size_t before = o->length;
            PutS(o, "\\pard\\intbl ");
            if (children) PutParagraphs(page, children, 0);
            /* the last paragraph of a cell ends with \cell, not \par */
            if (o->length >= before + 5 && o->length >= 5 && strcmp(o->data + o->length - 5, "\\par ") == 0) {
                o->length -= 5;
                o->data[o->length] = '\0';
            }
            PutS(o, "\\cell ");
            ++index;
        }
        PutS(o, "\\row\r\n");
    }
    page->in_cell = was_in_cell;
}

static void PutParagraph(Page *page, const XNode *oe, int level)
{
    Out *o = &page->body;
    Run base;
    int space_before = 0;
    BOOL heading = FALSE;
    StyleOf(page, oe, &base, &space_before, &heading);
    const XNode *list = Child(oe, L"List");
    const XNode *table = Child(oe, L"Table");
    const XNode *text = Child(oe, L"T");
    const XNode *children = Child(oe, L"OEChildren");
    BOOL has_content = text || Child(oe, L"Image") || Child(oe, L"InsertedFile") || Child(oe, L"InkWord") ||
                       Child(oe, L"MediaFile");
    if (table) {
        if (!page->in_cell) {
            PutTable(page, table, level);
            PutS(o, "\\pard ");
        } else {
            /* a table inside a table: its cells as lines of text */
            for (const XNode *row = table->first; row; row = row->next) {
                if (!Is(row, L"Row")) continue;
                for (const XNode *cell = row->first; cell; cell = cell->next) {
                    const XNode *cc = Is(cell, L"Cell") ? Child(cell, L"OEChildren") : NULL;
                    if (cc) PutParagraphs(page, cc, 0);
                }
            }
        }
    }
    if (has_content) {
        PutS(o, page->in_cell ? "\\pard\\intbl" : "\\pard");
        const WCHAR *align = Attr(oe, L"alignment");
        if (align && _wcsicmp(align, L"center") == 0) PutS(o, "\\qc");
        else if (align && _wcsicmp(align, L"right") == 0) PutS(o, "\\qr");
        if (space_before) PutN(o, "\\sb%lld\\sa60", space_before);
        long indent = (long)level * 720;
        if (list && Child(list, L"Bullet")) {
            PutS(o, "{\\pntext\\f2\\'B7\\tab}{\\*\\pn\\pnlvlblt\\pnf2\\pnindent0{\\pntxtb\\'B7}}");
            PutN(o, "\\fi-360\\li%lld", indent + 360);
        } else if (list && Child(list, L"Number")) {
            const XNode *number = Child(list, L"Number");
            const WCHAR *format = Attr(number, L"numberFormat");
            const WCHAR *sequence = Attr(number, L"numberSequence");
            int kind = sequence ? _wtoi(sequence) : 0; /* 0 1,2,3; 4 a,b,c; 2 i,ii,iii (as OneNote numbers them) */
            const char *style = kind == 4 ? "\\pnlcltr" : kind == 3 ? "\\pnucltr" : kind == 2 ? "\\pnlcrm"
                                : kind == 1 ? "\\pnucrm" : "\\pndec";
            const char *after = format && wcschr(format, L')') ? ")" : ".";
            PutS(o, "{\\*\\pn\\pnlvlbody\\pnf0\\pnindent0\\pnstart1");
            PutS(o, style);
            PutS(o, "{\\pntxta");
            PutS(o, after);
            PutS(o, "}}");
            PutN(o, "\\fi-360\\li%lld", indent + 360);
        } else if (indent) {
            PutN(o, "\\li%lld", indent);
        }
        PutS(o, base.size ? "" : "\\fs20");
        PutS(o, " ");
        /* to-do tags as Noted's check boxes */
        for (const XNode *tag = oe->first; tag; tag = tag->next) {
            if (!Is(tag, L"Tag")) continue;
            const WCHAR *index_text = Attr(tag, L"index");
            int index = index_text ? _wtoi(index_text) : -1;
            const WCHAR *kind = index >= 0 && index < 64 ? page->tag_kinds[index] : L"";
            if (_wcsnicmp(kind, L"To Do", 5) == 0 || _wcsicmp(kind, L"To-do") == 0 || wcsstr(kind, L"To Do")) {
                Run plain = base;
                PutRun(o, &plain, AttrTrue(tag, L"completed") ? L"\x2611 " : L"\x2610 ", 2);
                break;
            } else if (kind[0]) {
                Run marked = base;
                marked.color = ColorIndex(page, RGB(200, 100, 0));
                WCHAR label[48];
                swprintf_s(label, _countof(label), L"[%s] ", kind);
                PutRun(o, &marked, label, wcslen(label));
            }
        }
        for (const XNode *part = oe->first; part; part = part->next) {
            if (Is(part, L"T")) {
                PutHtml(page, part->text ? part->text : L"", &base);
            } else if (Is(part, L"Image")) {
                PutImage(page, part);
            } else if (Is(part, L"InkWord") || Is(part, L"InkDrawing")) {
                ++page->ink;
                Run note = base;
                note.italic = TRUE;
                note.color = ColorIndex(page, RGB(128, 128, 128));
                PutRun(o, &note, Tr(L"[handwriting]"), wcslen(Tr(L"[handwriting]")));
            } else if (Is(part, L"InsertedFile") || Is(part, L"MediaFile")) {
                ++page->files;
                const WCHAR *name = Attr(part, L"preferredName");
                WCHAR label[300];
                swprintf_s(label, _countof(label), L"\U0001F4CE %s (an attached file: still in OneNote)",
                           name ? name : Tr(L"file"));
                Run note = base;
                note.italic = TRUE;
                PutRun(o, &note, label, wcslen(label));
            }
        }
        PutS(o, heading ? "\\par\\pard\\fs20 " : "\\par ");
    }
    if (children) PutParagraphs(page, children, level + 1);
}

static void PutParagraphs(Page *page, const XNode *children, int level)
{
    if (level > 8) level = 8;
    for (const XNode *oe = children->first; oe; oe = oe->next) {
        if (Is(oe, L"OE")) PutParagraph(page, oe, level);
    }
}

/* Outlines and loose pictures go from the top of the page down, then left to right. */
typedef struct {
    const XNode *node;
    double x, y;
} Placed;

static int ComparePlaced(const void *a, const void *b)
{
    const Placed *p = (const Placed *)a, *q = (const Placed *)b;
    if (p->y < q->y - 5.0) return -1;
    if (p->y > q->y + 5.0) return 1;
    return p->x < q->x ? -1 : p->x > q->x;
}

/* Text without its HTML tags (for the title). */
static void PlainText(const WCHAR *html, WCHAR *out, size_t capacity)
{
    size_t n = 0;
    for (const WCHAR *p = html; p && *p && n + 1 < capacity;) {
        if (*p == L'<') {
            const WCHAR *end = wcschr(p, L'>');
            if (!end) break;
            p = end + 1;
            continue;
        }
        const WCHAR *start = p;
        while (*p && *p != L'<') ++p;
        WCHAR *text = Unescape(start, p);
        for (WCHAR *t = text; t && *t && n + 1 < capacity; ++t) out[n++] = *t == L'\n' || *t == 0xA0 ? L' ' : *t;
        free(text);
    }
    out[n] = L'\0';
    while (n && out[n - 1] == L' ') out[--n] = L'\0';
}

char *OneNotePageToRtf(const WCHAR *xml, WCHAR *title, size_t title_capacity, int *ink, int *files)
{
    if (title && title_capacity) title[0] = L'\0';
    if (ink) *ink = 0;
    if (files) *files = 0;
    XNode *root = xml ? ParseXml(xml) : NULL;
    if (!root) return NULL;
    XNode *page_node = Child(root, L"Page");
    if (!page_node) {
        FreeNode(root);
        return NULL;
    }
    Page *page = (Page *)calloc(1, sizeof(Page));
    if (!page) {
        FreeNode(root);
        return NULL;
    }
    Placed placed[256];
    int count = 0;
    for (const XNode *c = page_node->first; c; c = c->next) {
        if (Is(c, L"QuickStyleDef") || Is(c, L"TagDef")) {
            const WCHAR *index_text = Attr(c, L"index");
            const WCHAR *name = Attr(c, L"name");
            int index = index_text ? _wtoi(index_text) : -1;
            if (Is(c, L"QuickStyleDef") && index >= 0 && index < 32 && name) {
                wcsncpy_s(page->quick_styles[index], _countof(page->quick_styles[0]), name, _TRUNCATE);
            } else if (Is(c, L"TagDef") && index >= 0 && index < 64 && name) {
                wcsncpy_s(page->tag_kinds[index], _countof(page->tag_kinds[0]), name, _TRUNCATE);
            }
        } else if (Is(c, L"Title")) {
            const XNode *oe = Child(c, L"OE");
            const XNode *t = Child(oe, L"T");
            if (t && title) PlainText(t->text, title, title_capacity);
        } else if ((Is(c, L"Outline") || Is(c, L"Image") || Is(c, L"InkDrawing") || Is(c, L"InsertedFile")) &&
                   count < (int)_countof(placed)) {
            const XNode *position = Child(c, L"Position");
            placed[count].node = c;
            placed[count].x = position && Attr(position, L"x") ? _wtof(Attr(position, L"x")) : 0.0;
            placed[count].y = position && Attr(position, L"y") ? _wtof(Attr(position, L"y")) : 1e9 + count;
            ++count;
        }
    }
    qsort(placed, (size_t)count, sizeof(Placed), ComparePlaced);
    for (int i = 0; i < count; ++i) {
        const XNode *c = placed[i].node;
        if (Is(c, L"Outline")) {
            const XNode *children = Child(c, L"OEChildren");
            if (children) PutParagraphs(page, children, 0);
            if (i + 1 < count) PutS(&page->body, "\\pard\\fs20\\par ");
        } else if (Is(c, L"Image")) {
            PutS(&page->body, "\\pard ");
            PutImage(page, c);
            PutS(&page->body, "\\par ");
        } else if (Is(c, L"InkDrawing")) {
            ++page->ink;
        } else if (Is(c, L"InsertedFile")) {
            ++page->files;
            const WCHAR *name = Attr(c, L"preferredName");
            WCHAR label[300];
            swprintf_s(label, _countof(label), L"\U0001F4CE %s (an attached file: still in OneNote)",
                       name ? name : Tr(L"file"));
            Run note = { 0 };
            note.italic = TRUE;
            PutS(&page->body, "\\pard\\fs20 ");
            PutRun(&page->body, &note, label, wcslen(label));
            PutS(&page->body, "\\par ");
        }
    }
    if (page->ink) {
        Run note = { 0 };
        note.italic = TRUE;
        note.color = ColorIndex(page, RGB(128, 128, 128));
        PutS(&page->body, "\\pard\\fs20 ");
        const WCHAR *text = Tr(L"(This page had handwriting or drawings from OneNote: they stay in OneNote.)");
        PutRun(&page->body, &note, text, wcslen(text));
        PutS(&page->body, "\\par ");
    }
    Out rtf = { 0 };
    PutS(&rtf, "{\\rtf1\\ansi\\ansicpg1252\\deff0\\uc1{\\fonttbl{\\f0\\fnil Segoe UI;}{\\f1\\fmodern Consolas;}"
               "{\\f2\\fnil\\fcharset2 Symbol;}}{\\colortbl ;");
    for (int i = 0; i < page->color_count; ++i) {
        PutN(&rtf, "\\red%lld", GetRValue(page->colors[i]));
        PutN(&rtf, "\\green%lld", GetGValue(page->colors[i]));
        PutN(&rtf, "\\blue%lld;", GetBValue(page->colors[i]));
    }
    PutS(&rtf, "}\\viewkind4\\pard\\f0\\fs20\r\n");
    if (page->body.data) Put(&rtf, page->body.data, page->body.length);
    PutS(&rtf, "}");
    if (ink) *ink = page->ink;
    if (files) *files = page->files;
    BOOL failed = rtf.failed || page->body.failed;
    free(page->body.data);
    free(page);
    FreeNode(root);
    if (failed) {
        free(rtf.data);
        return NULL;
    }
    return rtf.data;
}

/* ---- Talking to OneNote (its automation interface) ------------------------------------------------------
 * OneNote's methods are reached three ways, the first that works wins: by name through IDispatch, by their
 * fixed DISPIDs, or straight through its IApplication interface (vtable slots 7 and 14). The names need
 * OneNote's type library to be registered correctly, which some Click-to-Run installs get wrong (the interface
 * names version 1.0 of the library while only 1.1 is there). */
struct OneNoteApp {
    IDispatch *app;
    BOOL com_started;
};

static const IID kIApplication = { 0x452AC71A, 0xB655, 0x4967, { 0xA2, 0x08, 0xA4, 0xCC, 0x39, 0xDD, 0x79, 0x49 } };
typedef HRESULT(STDMETHODCALLTYPE *GetHierarchyFn)(void *self, BSTR start, int scope, BSTR *xml, int schema);
typedef HRESULT(STDMETHODCALLTYPE *GetPageContentFn)(void *self, BSTR page, BSTR *xml, int info, int schema);
enum { kGetHierarchySlot = 7, kGetPageContentSlot = 14 };
static const DISPID kGetHierarchyId = 0x60020000, kGetPageContentId = 0x60020007;

OneNoteApp *OneNoteOpen(void)
{
    OneNoteApp *one = (OneNoteApp *)calloc(1, sizeof(OneNoteApp));
    if (!one) return NULL;
    HRESULT started = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    one->com_started = started == S_OK || started == S_FALSE;
    CLSID clsid;
    if (FAILED(CLSIDFromProgID(L"OneNote.Application", &clsid)) ||
        FAILED(CoCreateInstance(&clsid, NULL, CLSCTX_LOCAL_SERVER, &IID_IDispatch, (void **)&one->app))) {
        OneNoteClose(one);
        return NULL;
    }
    return one;
}

void OneNoteClose(OneNoteApp *one)
{
    if (!one) return;
    if (one->app) one->app->lpVtbl->Release(one->app);
    if (one->com_started) CoUninitialize();
    free(one);
}

/* method(text, out xml, a, b) when out_second, else method(text, a, out xml, b) */
static WCHAR *CallForXml(OneNoteApp *one, const WCHAR *method, DISPID fixed_id, int slot, BOOL out_second,
                         const WCHAR *text, long a, long b)
{
    if (!one || !one->app) return NULL;
    BSTR out = NULL;
    BSTR in = SysAllocString(text);
    HRESULT result = E_FAIL;
    DISPID id;
    LPOLESTR name = (LPOLESTR)method;
    BOOL named = SUCCEEDED(one->app->lpVtbl->GetIDsOfNames(one->app, &IID_NULL, &name, 1, LOCALE_USER_DEFAULT, &id));
    for (int attempt = named ? 0 : 1; attempt < 2 && FAILED(result); ++attempt) {
        VARIANTARG args[4]; /* in reverse order */
        for (int i = 0; i < 4; ++i) VariantInit(&args[i]);
        args[3].vt = VT_BSTR;
        args[3].bstrVal = in;
        VARIANTARG *out_arg = out_second ? &args[2] : &args[1];
        VARIANTARG *a_arg = out_second ? &args[1] : &args[2];
        out_arg->vt = VT_BYREF | VT_BSTR;
        out_arg->pbstrVal = &out;
        a_arg->vt = VT_I4;
        a_arg->lVal = a;
        args[0].vt = VT_I4;
        args[0].lVal = b;
        DISPPARAMS parameters = { args, NULL, 4, 0 };
        EXCEPINFO exception = { 0 };
        UINT bad = 0;
        result = one->app->lpVtbl->Invoke(one->app, attempt == 0 ? id : fixed_id, &IID_NULL, LOCALE_USER_DEFAULT,
                                          DISPATCH_METHOD, &parameters, NULL, &exception, &bad);
        SysFreeString(exception.bstrSource);
        SysFreeString(exception.bstrDescription);
        SysFreeString(exception.bstrHelpFile);
        if (FAILED(result)) {
            SysFreeString(out);
            out = NULL;
        }
    }
    if (FAILED(result)) {
        void **iface = NULL;
        if (SUCCEEDED(one->app->lpVtbl->QueryInterface(one->app, &kIApplication, (void **)&iface)) && iface) {
            void **vtable = *(void ***)iface;
            result = out_second ? ((GetPageContentFn)vtable[slot])(iface, in, &out, (int)a, (int)b)
                                : ((GetHierarchyFn)vtable[slot])(iface, in, (int)a, &out, (int)b);
            ((IUnknown *)iface)->lpVtbl->Release((IUnknown *)iface);
        }
    }
    SysFreeString(in);
    WCHAR *xml = NULL;
    if (SUCCEEDED(result) && out) xml = _wcsdup(out);
    SysFreeString(out);
    return xml;
}

WCHAR *OneNoteGetHierarchy(OneNoteApp *one)
{
    /* GetHierarchy("", hsPages = 4, out xml, xs2013 = 2) */
    return CallForXml(one, L"GetHierarchy", kGetHierarchyId, kGetHierarchySlot, FALSE, L"", 4, 2);
}

WCHAR *OneNoteGetPage(OneNoteApp *one, const WCHAR *page_id)
{
    /* GetPageContent(id, out xml, piBinaryData = 1, xs2013 = 2) */
    if (!page_id) return NULL;
    return CallForXml(one, L"GetPageContent", kGetPageContentId, kGetPageContentSlot, TRUE, page_id, 1, 2);
}

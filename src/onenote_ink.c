/* OneNote's arrows, boxes and handwriting as Noted shapes: see onenote_ink.h.
 *
 * The page's XML does not say where its pictures and lines of text ended up, so the drawings are
 * read from OneNote's own XPS printout of the page, where drawings, pictures and words share one
 * coordinate system. Each drawing is tied to the picture it lies over, or else to the nearest line
 * of text, and its points are kept relative to that. */
#define COBJMACROS
#include <windows.h>
#include <objbase.h>
#include <msopc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "onenote_ink.h"

static const GUID kOpcFactoryClass = { 0x6B2D6BA0, 0x9F3E, 0x4F27, { 0x92, 0x0B, 0x31, 0x3C, 0xC4, 0x26, 0xA3, 0x9E } };
static const GUID kOpcFactory = { 0x6D0B4446, 0xCD73, 0x4AB3, { 0x94, 0xF4, 0x8C, 0xCD, 0xF6, 0x11, 0x61, 0x54 } };

#define MAX_SHEETS 200
#define MAX_POINTS 400
#define MAX_INK_SHAPES 400

typedef struct { int sheet; double x, y, w, h; int match; } Picture;
typedef struct { int sheet; double x, y, size; WCHAR text[80]; } Line;
typedef struct { double x, y; } Point;
typedef struct { int sheet, count; unsigned color; double thick; Point *points; } Ink;

typedef struct {
    Picture *pictures;
    int picture_count, picture_room;
    Line *lines;
    int line_count, line_room;
    Ink ink[MAX_INK_SHAPES];
    int ink_count;
    int dropped; /* strokes over the limit */
} Layout;

static void *Grow(void *items, int count, int *room, size_t size)
{
    if (count < *room) return items;
    int next = *room ? *room * 2 : 64;
    void *grown = realloc(items, (size_t)next * size);
    if (grown) *room = next;
    return grown;
}

/* name="value" inside one element's text (from start up to end) */
static const WCHAR *Value(const WCHAR *start, const WCHAR *end, const WCHAR *name)
{
    size_t n = wcslen(name);
    for (const WCHAR *p = start; p + n + 2 < end; ++p) {
        if (wcsncmp(p, name, n) == 0 && p[n] == L'=' && p[n + 1] == L'"' && (p == start || p[-1] <= L' ')) return p + n + 2;
    }
    return NULL;
}

static void AddInk(Layout *layout, int sheet, unsigned color, double thick, const Point *points, int count)
{
    if (count < 2) return;
    if (layout->ink_count >= MAX_INK_SHAPES) {
        ++layout->dropped;
        return;
    }
    Ink *ink = &layout->ink[layout->ink_count];
    int keep = count > MAX_POINTS ? MAX_POINTS : count;
    ink->points = (Point *)malloc((size_t)keep * sizeof(Point));
    if (!ink->points) return;
    for (int i = 0; i < keep; ++i) ink->points[i] = points[(long long)i * (count - 1) / (keep - 1)];
    ink->count = keep;
    ink->sheet = sheet;
    ink->color = color;
    ink->thick = thick;
    ++layout->ink_count;
}

/* "F 1 M 1,2 L 3,4 C 5,6 7,8 9,10 Z": each figure becomes a stroke, curves are cut into pieces */
static void AddPath(Layout *layout, int sheet, unsigned color, double thick, const WCHAR *p)
{
    Point *points = NULL;
    int count = 0, room = 0;
    WCHAR command = 0;
    while (*p && *p != L'"') {
        if (*p == L'M' || *p == L'L' || *p == L'C' || *p == L'Z' || *p == L'F') {
            command = *p++;
            if (command == L'M') {
                AddInk(layout, sheet, color, thick, points, count);
                count = 0;
            } else if (command == L'Z' && count > 1) {
                Point *grown = (Point *)Grow(points, count, &room, sizeof(Point));
                if (!grown) break;
                points = grown;
                if (fabs(points[count - 1].x - points[0].x) > 0.01 || fabs(points[count - 1].y - points[0].y) > 0.01) {
                    points[count] = points[0];
                    ++count;
                }
            } else if (command == L'F') { /* the fill rule: one number to skip */
                while (*p == L' ') ++p;
                if (*p) ++p;
            }
            continue;
        }
        if (!(iswdigit(*p) || *p == L'-')) {
            ++p;
            continue;
        }
        double v[6] = { 0 };
        int need = command == L'C' ? 6 : 2, got = 0;
        while (got < need && *p && *p != L'"') {
            WCHAR *after = NULL;
            v[got] = wcstod(p, &after);
            if (after == p) break;
            p = after;
            ++got;
            while (*p == L',' || *p == L' ' || *p == L'\r' || *p == L'\n') ++p;
        }
        if (got < need) continue;
        int pieces = command == L'C' && count ? 6 : 1;
        Point from = { 0, 0 };
        if (count) from = points[count - 1];
        for (int i = 1; i <= pieces; ++i) {
            Point *grown = (Point *)Grow(points, count, &room, sizeof(Point));
            if (!grown) break;
            points = grown;
            Point at = { v[need - 2], v[need - 1] };
            if (pieces > 1) {
                double t = (double)i / pieces, u = 1 - t;
                at.x = u * u * u * from.x + 3 * u * u * t * v[0] + 3 * u * t * t * v[2] + t * t * t * v[4];
                at.y = u * u * u * from.y + 3 * u * u * t * v[1] + 3 * u * t * t * v[3] + t * t * t * v[5];
            }
            if (count && fabs(at.x - points[count - 1].x) < 0.3 && fabs(at.y - points[count - 1].y) < 0.3) continue;
            points[count++] = at;
        }
    }
    AddInk(layout, sheet, color, thick, points, count);
    free(points);
}

static unsigned Colour(const WCHAR *hex) /* "#FFRRGGBB" or "#RRGGBB" */
{
    if (!hex || *hex != L'#') return RGB(225, 38, 38);
    unsigned long v = wcstoul(hex + 1, NULL, 16);
    return RGB((v >> 16) & 255, (v >> 8) & 255, v & 255);
}

static void ReadSheet(Layout *layout, int sheet, const WCHAR *xml)
{
    for (const WCHAR *p = wcschr(xml, L'<'); p; p = wcschr(p + 1, L'<')) {
        BOOL glyphs = wcsncmp(p, L"<Glyphs", 7) == 0;
        BOOL path = wcsncmp(p, L"<Path", 5) == 0 && p[5] <= L' ';
        if (!glyphs && !path) continue;
        const WCHAR *open = wcschr(p, L'>');
        if (!open) break;
        if (glyphs) {
            const WCHAR *x = Value(p, open, L"OriginX"), *y = Value(p, open, L"OriginY"),
                        *size = Value(p, open, L"FontRenderingEmSize"), *text = Value(p, open, L"UnicodeString");
            if (!x || !y || !size || !text) continue;
            Line *lines = (Line *)Grow(layout->lines, layout->line_count, &layout->line_room, sizeof(Line));
            if (!lines) continue;
            layout->lines = lines;
            Line *line = &lines[layout->line_count];
            line->sheet = sheet;
            line->x = wcstod(x, NULL);
            line->y = wcstod(y, NULL);
            line->size = wcstod(size, NULL);
            int n = 0;
            while (*text && *text != L'"' && n < (int)_countof(line->text) - 1) {
                WCHAR c = *text++;
                if (c == L'&') {
                    if (wcsncmp(text, L"amp;", 4) == 0) { c = L'&'; text += 4; }
                    else if (wcsncmp(text, L"lt;", 3) == 0) { c = L'<'; text += 3; }
                    else if (wcsncmp(text, L"gt;", 3) == 0) { c = L'>'; text += 3; }
                    else if (wcsncmp(text, L"quot;", 5) == 0) { c = L'"'; text += 5; }
                    else if (wcsncmp(text, L"apos;", 5) == 0) { c = L'\''; text += 5; }
                }
                line->text[n++] = c == 0x00A0 ? L' ' : c;
            }
            while (n && line->text[n - 1] == L' ') --n;
            line->text[n] = L'\0';
            if (n) ++layout->line_count;
            continue;
        }
        /* a path ends at /> or at </Path>: its brush is written inside it */
        const WCHAR *end = open[-1] == L'/' ? open : wcsstr(open, L"</Path>");
        if (!end) break;
        const WCHAR *brush = wcsstr(open, L"<ImageBrush");
        if (brush && brush < end) {
            const WCHAR *matrix = Value(brush, end, L"Transform");
            const WCHAR *inner = wcsstr(brush, L"Matrix=\"");
            if (!matrix && inner && inner < end) matrix = inner + 8;
            double a = 0, b = 0, c = 0, d = 0, x = 0, y = 0;
            if (matrix && swscanf_s(matrix, L"%lf,%lf,%lf,%lf,%lf,%lf", &a, &b, &c, &d, &x, &y) == 6 && a > 4 && d > 4) {
                Picture *pictures = (Picture *)Grow(layout->pictures, layout->picture_count, &layout->picture_room, sizeof(Picture));
                if (pictures) {
                    layout->pictures = pictures;
                    Picture *picture = &pictures[layout->picture_count++];
                    picture->sheet = sheet;
                    picture->x = x;
                    picture->y = y;
                    picture->w = a;
                    picture->h = d;
                    picture->match = -1;
                }
            }
        } else {
            const WCHAR *data = Value(p, open + 1, L"Data");
            const WCHAR *join = Value(p, open + 1, L"StrokeLineJoin");
            if (data && join && wcsncmp(join, L"Round", 5) == 0) { /* drawn with a pen: table borders are not */
                const WCHAR *thick = Value(p, open + 1, L"StrokeThickness");
                AddPath(layout, sheet, Colour(Value(p, open + 1, L"Stroke")), thick ? wcstod(thick, NULL) : 1.5, data);
            } else if (data && wcsncmp(data, L"F 1", 3) == 0) { /* handwriting: a filled outline */
                const WCHAR *fill = Value(p, open + 1, L"Fill");
                const WCHAR *solid = wcsstr(open, L"<SolidColorBrush");
                if (!fill && solid && solid < end) fill = Value(solid, end, L"Color");
                AddPath(layout, sheet, Colour(fill), 1.5, data);
            }
        }
        p = end;
    }
}

/* a part's bytes (UTF-16 with a mark, or UTF-8) as text */
static WCHAR *ReadText(IStream *stream)
{
    BYTE *bytes = NULL;
    size_t size = 0, room = 0;
    for (;;) {
        if (room - size < 65536) {
            room = room ? room * 2 : 262144;
            BYTE *grown = room < 64u * 1024 * 1024 ? (BYTE *)realloc(bytes, room + 2) : NULL;
            if (!grown) {
                free(bytes);
                return NULL;
            }
            bytes = grown;
        }
        ULONG got = 0;
        if (FAILED(IStream_Read(stream, bytes + size, 65536, &got)) || !got) break;
        size += got;
    }
    if (!bytes) return NULL;
    bytes[size] = bytes[size + 1] = 0;
    if (size >= 2 && bytes[0] == 0xFF && bytes[1] == 0xFE) {
        WCHAR *text = _wcsdup((const WCHAR *)(bytes + 2));
        free(bytes);
        return text;
    }
    int n = MultiByteToWideChar(CP_UTF8, 0, (const char *)bytes, (int)size, NULL, 0);
    WCHAR *text = (WCHAR *)calloc((size_t)n + 1, sizeof(WCHAR));
    if (text) MultiByteToWideChar(CP_UTF8, 0, (const char *)bytes, (int)size, text, n);
    free(bytes);
    return text;
}

static BOOL ReadLayout(const WCHAR *path, Layout *layout)
{
    IOpcFactory *factory = NULL;
    IStream *file = NULL;
    IOpcPackage *package = NULL;
    IOpcPartSet *parts = NULL;
    IOpcPartEnumerator *each = NULL;
    IStream *sheets[MAX_SHEETS] = { 0 };
    if (SUCCEEDED(CoCreateInstance(&kOpcFactoryClass, NULL, CLSCTX_INPROC_SERVER, &kOpcFactory, (void **)&factory)) &&
        SUCCEEDED(IOpcFactory_CreateStreamOnFile(factory, path, OPC_STREAM_IO_READ, NULL, 0, &file)) &&
        SUCCEEDED(IOpcFactory_ReadPackageFromStream(factory, file, OPC_READ_DEFAULT, &package)) &&
        SUCCEEDED(IOpcPackage_GetPartSet(package, &parts)) && SUCCEEDED(IOpcPartSet_GetEnumerator(parts, &each))) {
        BOOL more = FALSE;
        while (SUCCEEDED(IOpcPartEnumerator_MoveNext(each, &more)) && more) {
            IOpcPart *part = NULL;
            IOpcPartUri *uri = NULL;
            BSTR name = NULL;
            if (FAILED(IOpcPartEnumerator_GetCurrent(each, &part))) break;
            if (SUCCEEDED(IOpcPart_GetName(part, &uri)) && SUCCEEDED(IOpcPartUri_GetPath(uri, &name)) && name) {
                const WCHAR *dot = wcsrchr(name, L'.'), *slash = wcsrchr(name, L'/');
                int number = slash ? _wtoi(slash + 1) : 0;
                if (dot && _wcsicmp(dot, L".fpage") == 0 && number >= 1 && number <= MAX_SHEETS && !sheets[number - 1]) {
                    IOpcPart_GetContentStream(part, &sheets[number - 1]);
                }
            }
            SysFreeString(name);
            if (uri) IOpcPartUri_Release(uri);
            IOpcPart_Release(part);
        }
    }
    int read = 0;
    for (int i = 0; i < MAX_SHEETS; ++i) {
        if (!sheets[i]) continue;
        WCHAR *xml = ReadText(sheets[i]);
        if (xml) {
            ReadSheet(layout, i, xml);
            ++read;
        }
        free(xml);
        IStream_Release(sheets[i]);
    }
    if (each) IOpcPartEnumerator_Release(each);
    if (parts) IOpcPartSet_Release(parts);
    if (package) IOpcPackage_Release(package);
    if (file) IStream_Release(file);
    if (factory) IOpcFactory_Release(factory);
    return read > 0;
}

/* how far a point is outside a box, 0 = inside */
static double Outside(double x, double y, double left, double top, double right, double bottom)
{
    double dx = x < left ? left - x : x > right ? x - right : 0;
    double dy = y < top ? top - y : y > bottom ? y - bottom : 0;
    return sqrt(dx * dx + dy * dy);
}

/* the same stroke, give or take the rounding of where it was printed (one printed unit) */
static BOOL SameShape(const char *a, const char *b)
{
    /* kind|colour|width|0|count first, then the points, then the character it hangs on */
    const char *points = a;
    for (int bars = 0; bars < 5 && *points; ++points) bars += *points == '|';
    size_t head = (size_t)(points - a);
    if (strncmp(a, b, head) != 0) return FALSE;
    a += head;
    b += head;
    while (*a && *b) {
        if (*a == 'n' && *b == 'n') return strcmp(a, b) == 0;
        if ((*a >= '0' && *a <= '9') || *a == '-') {
            char *after_a = NULL, *after_b = NULL;
            long x = strtol(a, &after_a, 10), y = strtol(b, &after_b, 10);
            if (after_a == a || after_b == b || labs(x - y) > 15) return FALSE;
            a = after_a;
            b = after_b;
        } else if (*a++ != *b++) {
            return FALSE;
        }
    }
    return !*a && !*b;
}

char *OneNoteInkShapes(const WCHAR *xps_path, const OneNoteInkPicture *pictures, int picture_count,
                       OneNoteFindText find, void *context, int *shapes, int *missed)
{
    if (shapes) *shapes = 0;
    if (missed) *missed = 0;
    Layout *layout = (Layout *)calloc(1, sizeof(Layout));
    if (!layout) return NULL;
    char *out = NULL;
    size_t length = 0, room = 0;
    if (!ReadLayout(xps_path, layout)) goto done;
    if (missed) *missed = layout->dropped;

    /* which of the note's pictures each printed picture is: the same shape, nearest in order */
    double scales[64];
    int scale_count = 0;
    for (int i = 0; i < layout->picture_count; ++i) {
        Picture *p = &layout->pictures[i];
        double best = 1e9;
        for (int k = 0; k < picture_count; ++k) {
            if (pictures[k].width <= 0 || pictures[k].height <= 0 || pictures[k].cp < 0) continue;
            double difference = fabs((p->w / p->h) / ((double)pictures[k].width / pictures[k].height) - 1.0);
            if (difference > 0.04) continue;
            double score = difference * 100 + abs(k - i) * 0.05;
            if (score < best) {
                best = score;
                p->match = k;
            }
        }
        if (p->match >= 0 && scale_count < (int)_countof(scales)) scales[scale_count++] = pictures[p->match].width / p->w;
    }
    double usual = 20.0; /* twips for one printed unit */
    if (scale_count) {
        for (int i = 1; i < scale_count; ++i) {
            double v = scales[i];
            int k = i;
            for (; k > 0 && scales[k - 1] > v; --k) scales[k] = scales[k - 1];
            scales[k] = v;
        }
        usual = scales[scale_count / 2];
    }

    char **kept = (char **)calloc(MAX_INK_SHAPES, sizeof(char *));
    int kept_count = 0;
    int *sheet = (int *)calloc(MAX_INK_SHAPES, sizeof(int));
    for (int i = 0; kept && sheet && i < layout->ink_count; ++i) {
        const Ink *ink = &layout->ink[i];
        double left = ink->points[0].x, right = left, top = ink->points[0].y, bottom = top;
        for (int k = 1; k < ink->count; ++k) {
            if (ink->points[k].x < left) left = ink->points[k].x;
            if (ink->points[k].x > right) right = ink->points[k].x;
            if (ink->points[k].y < top) top = ink->points[k].y;
            if (ink->points[k].y > bottom) bottom = ink->points[k].y;
        }
        /* the picture it lies over: the one holding the most of its points */
        const Picture *over = NULL;
        int most = 0;
        for (int k = 0; k < layout->picture_count; ++k) {
            const Picture *p = &layout->pictures[k];
            if (p->sheet != ink->sheet || p->match < 0) continue;
            int inside = 0;
            for (int n = 0; n < ink->count; ++n) {
                if (Outside(ink->points[n].x, ink->points[n].y, p->x, p->y, p->x + p->w, p->y + p->h) < 4) ++inside;
            }
            if (inside > most) {
                most = inside;
                over = p;
            }
        }
        double origin_x = 0, origin_y = 0, scale = usual;
        long cp = -1;
        if (over) {
            origin_x = over->x;
            origin_y = over->y;
            cp = pictures[over->match].cp;
            scale = pictures[over->match].width / over->w;
        } else { /* the nearest line of text that can be found in the note, or picture */
            double best = 1e9;
            const Line *line = NULL;
            double cx = (left + right) / 2, cy = (top + bottom) / 2;
            for (int k = 0; k < layout->line_count; ++k) {
                const Line *candidate = &layout->lines[k];
                if (candidate->sheet != ink->sheet || wcslen(candidate->text) < 4) continue;
                double d = fabs(cy - (candidate->y - candidate->size * 0.35)) + fabs(cx - candidate->x) * 0.1;
                if (d >= best) continue;
                int before = 0;
                for (int n = 0; n < k; ++n) before += wcscmp(layout->lines[n].text, candidate->text) == 0;
                long found = find(context, candidate->text, before);
                if (found < 0) continue;
                best = d;
                line = candidate;
                cp = found;
            }
            for (int k = 0; k < layout->picture_count; ++k) {
                const Picture *p = &layout->pictures[k];
                if (p->sheet != ink->sheet || p->match < 0) continue;
                double d = Outside(cx, cy, p->x, p->y, p->x + p->w, p->y + p->h);
                if (d < best) {
                    best = d;
                    over = p;
                    line = NULL;
                    cp = pictures[p->match].cp;
                }
            }
            if (line) {
                origin_x = line->x;
                origin_y = line->y - line->size * 0.95;
            } else if (over) {
                origin_x = over->x;
                origin_y = over->y;
                scale = pictures[over->match].width / over->w;
            }
        }
        if (cp < 0) {
            if (missed) ++*missed;
            continue;
        }

        char *text = (char *)malloc(64 + (size_t)ink->count * 24);
        if (!text) break;
        int width = over && ink->thick > 1.5 ? (int)(ink->thick * scale / 15.0 + 0.5) : 2;
        if (width < 2) width = 2;
        if (width > 12) width = 12;
        /* kind (0 = line, 5 = freehand) | colour | width | over the text | points */
        int n = sprintf(text, "%d|%u|%d|0|%d", ink->count == 2 ? 0 : 5, ink->color, width, ink->count);
        for (int k = 0; k < ink->count; ++k) {
            n += sprintf(text + n, "|%d,%d", (int)floor((ink->points[k].x - origin_x) * scale + 0.5),
                         (int)floor((ink->points[k].y - origin_y) * scale + 0.5));
        }
        sprintf(text + n, "|n:%ld,0|u", cp);
        /* a drawing across a page break is printed on both sheets */
        BOOL twice = FALSE;
        for (int k = 0; k < kept_count && !twice; ++k) twice = sheet[k] != ink->sheet && SameShape(kept[k], text);
        if (twice) {
            free(text);
        } else {
            sheet[kept_count] = ink->sheet;
            kept[kept_count++] = text;
        }
    }
    free(sheet);
    for (int i = 0; kept && i < kept_count; ++i) {
        size_t n = strlen(kept[i]);
        if (length + n + 2 > room) {
            room = (length + n + 2) * 2;
            char *grown = (char *)realloc(out, room);
            if (!grown) break;
            out = grown;
        }
        memcpy(out + length, kept[i], n);
        length += n;
        out[length++] = '\n';
        out[length] = '\0';
        if (shapes) ++*shapes;
    }
    for (int i = 0; kept && i < kept_count; ++i) free(kept[i]);
    free(kept);
done:
    for (int i = 0; i < layout->ink_count; ++i) free(layout->ink[i].points);
    free(layout->pictures);
    free(layout->lines);
    free(layout);
    return out;
}

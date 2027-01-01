/* Shapes drawn on a note: see shapes.h.
 *
 * Positions are kept in "page" coordinates: x as in the editor, y from the top of the
 * text (the scroll position is added when the mouse is read and taken off when painting). */
#include "shapes.h"
#include "tables.h"
#include "picture_editor.h"
#include "sketch.h"

#include <richedit.h>
#include <math.h>
#include <stdio.h>
#include <io.h>
#include <stdlib.h>
#include <string.h>

#ifdef _MSC_VER
#include "gdiplus_c_shim.h"
#else
#include <gdiplus/gdiplus.h>
#endif

#define MAX_FREE_POINTS 400
#define HIT_SLOP 7
#define HANDLE_SIZE 8

enum { K_LINE, K_ARROW, K_RECT, K_TRIANGLE, K_ELLIPSE, K_FREE, K_PICTURE, K_STEP /* a numbered circle */, K_MARKER /* a see-through stroke */ };

typedef struct Shape {
    int kind;
    COLORREF color;
    int width;
    BOOL behind; /* painted behind the text */
    int count;
    POINT *points;
    LONG anchor_cp;  /* the character at the line the shape is tied to, -1 = not tied yet */
    int anchor_off;  /* how far below that line's top the shape starts */
    BOOL unplaced;   /* imported: the points are twips from the anchor_cp character, not yet placed */
    BOOL follows;    /* imported: stays with that character however the text above it is wrapped */
    int wrap;        /* 0 = over the text, 2 = square (text around), 3 = top and bottom; behind is a flag */
    int ap_left, ap_right, ap_space; /* the paragraph formatting this shape's wrapping applied (twips) */
    BOOL fill;       /* box, triangle, circle: filled with a see-through tint of the colour */
    int dash;        /* 0 solid, 1 dashed, 2 dotted */
    int rot;         /* K_PICTURE: quarter turns clockwise already applied to the image */
    double preview_angle; /* K_PICTURE: degrees it is being turned by right now (the rotation handle), 0 = none */
    BOOL extra;      /* part of a multiple selection (the other shapes picked with Shift) */
    int tv[24];      /* tight wrapping: the indents it applied (twips; positive = left indent, negative = right) */
    int tv_n;
    unsigned short *mask; /* K_PICTURE: per row, where the picture is not see-through (0..1000 across), from its alpha */
    int mask_h;
    int number;      /* K_STEP: the number shown in it */
    WCHAR name[40];  /* K_PICTURE: the file in the pictures folder */
    GpImage *image;  /* K_PICTURE: loaded on first use */
    WCHAR over[40];  /* K_PICTURE: a see-through drawing shown on top of the picture (for a GIF), or "" */
    GpImage *over_image;
    WCHAR proj[40];  /* K_PICTURE: a GIF edited frame by frame: the original GIF and the drawings, to edit again */
    GpImage *cache;  /* K_PICTURE: the picture already scaled to the size it is shown at, so a repaint is a plain copy */
    int cache_w, cache_h;
    /* K_PICTURE: an animated GIF. frames is 0 until it has been looked at, 1 for a still picture */
    int frames, frame;
    DWORD *frame_end; /* when each frame stops being shown, in ms from the start of a round */
    struct Shape *next;
} Shape;

#define UNDO_DEPTH 40

struct ShapeSet {
    Shape *first;
    Shape *selected;
    BOOL all; /* select all: every shape is selected together with the text */
    char *undo[UNDO_DEPTH];
    int undo_count;
    char *redo[UNDO_DEPTH];
    int redo_count;
    BOOL last_was_shape; /* the last change made to the note was a shape change */
    BOOL tracked;        /* the text length below is valid */
    BOOL fresh;          /* the shapes were tied just before the edit that is happening now */
    int tracked_width;   /* the editor width the shapes were tied at (a different width wraps the text differently) */
    LONG text_len;       /* length of the text when the shapes were last tied to it */
};

static int g_tool = SHAPE_TOOL_NONE;
static COLORREF g_color = RGB(225, 38, 38);
static int g_width = 3;
static COLORREF g_marker_color = RGB(255, 226, 40);
static int g_marker_width = 18;
void ShapesSetMarker(COLORREF color, int width)
{
    g_marker_color = color;
    g_marker_width = width < 4 ? 4 : width > 60 ? 60 : width;
}
COLORREF ShapesMarkerColor(void) { return g_marker_color; }
int ShapesMarkerWidth(void) { return g_marker_width; }

/* what the mouse is doing right now */
enum { DRAG_NONE, DRAG_CREATE, DRAG_MOVE, DRAG_HANDLE, DRAG_PEN, DRAG_MARQUEE, DRAG_ROTATE };
static int g_drag = DRAG_NONE;
static POINT g_start;                  /* page coordinates */
static POINT g_last;
static Shape *g_work;                  /* the shape being drawn, not in the set yet */
static POINT g_trail[2000];            /* the raw freehand stroke */
static int g_trail_count;
static int g_handle;                   /* which handle is being dragged */
static POINT g_saved[MAX_FREE_POINTS]; /* the selected shape's points when a drag began */
static RECT g_saved_box;

void ShapesSetTool(int tool) { g_tool = tool; }
int ShapesTool(void) { return g_tool; }
void ShapesSetColor(COLORREF color) { g_color = color; }
COLORREF ShapesColor(void) { return g_color; }
void ShapesSetWidth(int width) { g_width = width < 1 ? 1 : width > 12 ? 12 : width; }
int ShapesWidth(void) { return g_width; }

/* ---- the shapes ---- */
static Shape *NewShape(int kind, int count)
{
    Shape *s = (Shape *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->points = (POINT *)calloc((size_t)count, sizeof(POINT));
    if (!s->points) {
        free(s);
        return NULL;
    }
    s->kind = kind;
    s->anchor_cp = -1;
    s->count = count;
    s->color = g_color;
    s->width = g_width;
    return s;
}

static WCHAR g_picture_dir[MAX_PATH];

void ShapesSetPictureDir(const WCHAR *directory)
{
    wcsncpy_s(g_picture_dir, _countof(g_picture_dir), directory ? directory : L"", _TRUNCATE);
}

static void DropPictureCache(Shape *s)
{
    if (s->cache) GdipDisposeImage(s->cache);
    s->cache = NULL;
    s->cache_w = s->cache_h = 0;
}

static void FreeShape(Shape *s)
{
    if (!s) return;
    DropPictureCache(s);
    if (s->image) GdipDisposeImage(s->image);
    if (s->over_image) GdipDisposeImage(s->over_image);
    free(s->mask);
    free(s->frame_end);
    free(s->points);
    free(s);
}

static void AddShape(ShapeSet *set, Shape *s)
{
    Shape **link = &set->first;
    while (*link) link = &(*link)->next; /* newest last */
    *link = s;
}

/* A scratch file Windows keeps in memory when it can; wiped before it goes, as it may hold a locked
 * note's drawings. */
static FILE *ScratchFile(void)
{
    WCHAR folder[MAX_PATH], path[MAX_PATH];
    if (!GetTempPathW(MAX_PATH, folder) || !GetTempFileNameW(folder, L"ntd", 0, path)) return NULL;
    HANDLE handle = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                                FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL);
    if (handle == INVALID_HANDLE_VALUE) return NULL;
    int descriptor = _open_osfhandle((intptr_t)handle, 0);
    FILE *file = descriptor >= 0 ? _fdopen(descriptor, "w+b") : NULL;
    if (!file) {
        if (descriptor >= 0) _close(descriptor);
        else CloseHandle(handle);
    }
    return file;
}

static void CloseScratch(FILE *file)
{
    long length = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : 0;
    static const char zeros[4096];
    rewind(file);
    for (long left = length; left > 0; left -= (long)sizeof(zeros)) {
        fwrite(zeros, 1, left > (long)sizeof(zeros) ? sizeof(zeros) : (size_t)left, file);
    }
    fclose(file);
}

/* ---- undo: whole-set snapshots kept as text ---- */

/* Everything written to file, or NULL. A full disk must not pass for a short list of drawings: a note
 * is locked with this text, and its readable drawings are erased afterwards. */
char *ShapesTextFrom(FILE *file)
{
    if (fflush(file) != 0 || ferror(file)) return NULL;
    long length = ftell(file);
    if (length < 0) return NULL;
    char *text = (char *)malloc((size_t)length + 1);
    if (!text) return NULL;
    rewind(file);
    if (length > 0 && fread(text, 1, (size_t)length, file) != (size_t)length) {
        free(text);
        return NULL;
    }
    text[length] = '\0';
    return text;
}

static char *Snapshot(ShapeSet *set)
{
    FILE *file = ScratchFile();
    if (!file) return NULL;
    ShapesWrite(set, file, "0000000000000000");
    char *text = ShapesTextFrom(file);
    CloseScratch(file);
    return text;
}

static void FreeAllShapes(ShapeSet *set)
{
    while (set->first) {
        Shape *next = set->first->next;
        FreeShape(set->first);
        set->first = next;
    }
    set->selected = NULL;
    set->all = FALSE;
}

static void RestoreSnapshot(ShapeSet **setp, const char *text)
{
    ShapeSet *set = *setp;
    FreeAllShapes(set);
    char *copy = _strdup(text);
    if (!copy) return;
    for (char *line = strtok(copy, "\r\n"); line; line = strtok(NULL, "\r\n")) {
        if (line[0] == 'S' && line[1] == '|' && strlen(line) > 19 && line[18] == '|') {
            ShapesParse(setp, line + 19);
        }
    }
    free(copy);
}

static void ClearList(char **list, int *count)
{
    for (int i = 0; i < *count; ++i) free(list[i]);
    *count = 0;
}

/* Call before a shape change: keeps the state so Ctrl+Z can bring it back. */
static void Remember(ShapeSet *set)
{
    if (!set) return;
    char *state = Snapshot(set);
    if (!state) return;
    if (set->undo_count == UNDO_DEPTH) {
        free(set->undo[0]);
        memmove(set->undo, set->undo + 1, sizeof(char *) * (UNDO_DEPTH - 1));
        --set->undo_count;
    }
    set->undo[set->undo_count++] = state;
    ClearList(set->redo, &set->redo_count);
    set->last_was_shape = TRUE;
}

static void ForgetLast(ShapeSet *set)
{
    if (set && set->undo_count > 0) free(set->undo[--set->undo_count]);
}

static RECT BoxOf(const Shape *s)
{
    RECT r = { s->points[0].x, s->points[0].y, s->points[0].x, s->points[0].y };
    for (int i = 1; i < s->count; ++i) {
        if (s->points[i].x < r.left) r.left = s->points[i].x;
        if (s->points[i].x > r.right) r.right = s->points[i].x;
        if (s->points[i].y < r.top) r.top = s->points[i].y;
        if (s->points[i].y > r.bottom) r.bottom = s->points[i].y;
    }
    return r;
}

static BOOL HasExtras(const ShapeSet *set)
{
    for (const Shape *s = set ? set->first : NULL; s; s = s->next) {
        if (s->extra) return TRUE;
    }
    return FALSE;
}

static void ClearExtras(ShapeSet *set)
{
    for (Shape *s = set ? set->first : NULL; s; s = s->next) s->extra = FALSE;
}

/* picked: the shape that was clicked, or one added with Shift (not "select all") */
static BOOL IsPicked(const ShapeSet *set, const Shape *s)
{
    return set && (s == set->selected || s->extra);
}

/* what Fill, Rotate, Delete, style... act on: the picked shapes, or every shape after Select all */
static BOOL IsActed(const ShapeSet *set, const Shape *s)
{
    return set && (set->all || s == set->selected || s->extra);
}

/* ---- following the text ---- */
static LONG TextLength(HWND editor)
{
    GETTEXTLENGTHEX query = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    return (LONG)SendMessageW(editor, EM_GETTEXTLENGTHEX, (WPARAM)&query, 0);
}

static int PageYOf(HWND editor, LONG cp, int scroll_y)
{
    POINTL at = { 0, 0 };
    SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&at, cp);
    return (int)at.y + scroll_y;
}

/* how far below its character's line a following shape is now (it may have been dragged) */
static void Measure(HWND editor, Shape *s)
{
    POINT scroll = { 0, 0 };
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    s->anchor_off = BoxOf(s).top - PageYOf(editor, s->anchor_cp, scroll.y);
}

/* put a following shape back beside its character */
static void Follow(HWND editor, Shape *s)
{
    POINT scroll = { 0, 0 };
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    int dy = PageYOf(editor, s->anchor_cp, scroll.y) + s->anchor_off - BoxOf(s).top;
    for (int i = 0; i < s->count; ++i) s->points[i].y += dy;
}

static void AttachShape(HWND editor, Shape *s)
{
    if (s->unplaced) return;
    if (s->follows && s->anchor_cp >= 0 && s->anchor_cp <= TextLength(editor)) {
        Measure(editor, s);
        return;
    }
    POINT scroll = { 0, 0 };
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    RECT box = BoxOf(s);
    /* the last line that starts at or above the shape's top (the shape may be far below what is on
     * screen, so the lines are searched instead of asking what is under a point) */
    int low = 0, high = (int)SendMessageW(editor, EM_GETLINECOUNT, 0, 0) - 1;
    while (low < high) {
        int middle = (low + high + 1) / 2;
        LONG start = (LONG)SendMessageW(editor, EM_LINEINDEX, (WPARAM)middle, 0);
        if (start >= 0 && PageYOf(editor, start, scroll.y) <= box.top) low = middle;
        else high = middle - 1;
    }
    LRESULT cp = SendMessageW(editor, EM_LINEINDEX, (WPARAM)low, 0);
    if (cp < 0) {
        s->anchor_cp = -1;
        return;
    }
    s->anchor_cp = (LONG)cp;
    s->anchor_off = box.top - PageYOf(editor, (LONG)cp, scroll.y);
}

/* The editor can be tied to only while it is on screen: a hidden or narrow editor wraps the text
 * differently, and tying shapes then would make them jump. */
static BOOL EditorReady(HWND editor, int *width)
{
    if (!IsWindowVisible(editor)) return FALSE;
    RECT client;
    GetClientRect(editor, &client);
    if (client.right < 120 || client.bottom < 20) return FALSE;
    *width = client.right;
    return TRUE;
}

/* an imported drawing: put it where its character is on this screen */
static void PlaceShape(HWND editor, Shape *s)
{
    POINT scroll = { 0, 0 };
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    POINTL at = { 0, 0 };
    SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&at, s->anchor_cp);
    HDC dc = GetDC(editor);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSY) : 96;
    if (dc) ReleaseDC(editor, dc);
    for (int i = 0; i < s->count; ++i) {
        s->points[i].x = at.x + scroll.x + MulDiv(s->points[i].x, dpi, 1440);
        s->points[i].y = at.y + scroll.y + MulDiv(s->points[i].y, dpi, 1440);
    }
    s->unplaced = FALSE;
    s->follows = TRUE;
    s->anchor_off = BoxOf(s).top - (at.y + scroll.y);
}

static void TrackText(HWND editor, ShapeSet *set)
{
    int width = 0;
    if (!set || !EditorReady(editor, &width)) return;
    set->text_len = TextLength(editor);
    set->tracked = TRUE;
    set->tracked_width = width;
    for (Shape *s = set->first; s; s = s->next) {
        if (s->unplaced) PlaceShape(editor, s);
        else if (s->follows && s->anchor_cp >= 0) Follow(editor, s);
        if (s->anchor_cp < 0) AttachShape(editor, s);
    }
}

/* Right before the text may change: tie every shape to the line it is on now. Ties made earlier
 * cannot be trusted - Noted adds empty lines under the text so that shapes can be scrolled to, and
 * wrapping moves lines - and with an old tie, deleting a line above a picture pushed the picture down. */
static void RetieBeforeEdit(HWND editor, ShapeSet *set)
{
    int width = 0;
    if (!set || !set->first || g_drag != DRAG_NONE || !EditorReady(editor, &width)) return;
    for (Shape *s = set->first; s; s = s->next) AttachShape(editor, s);
    set->text_len = TextLength(editor);
    set->tracked = TRUE;
    set->tracked_width = width;
    set->fresh = TRUE;
}

BOOL ShapesTextChanged(HWND editor, ShapeSet *set)
{
    if (!set || !set->first) return FALSE;
    int width = 0;
    if (!EditorReady(editor, &width)) return FALSE;
    /* (an edit can itself show or hide the scrollbar and so change the width: ties made just before it still hold) */
    BOOL fresh = set->fresh;
    set->fresh = FALSE;
    if (set->tracked && !fresh && width != set->tracked_width) {
        /* the editor changed width: the text wraps differently now. Tie the shapes again where they are. */
        set->tracked = FALSE;
        for (Shape *w = set->first; w; w = w->next) {
            if (!w->unplaced && !w->follows) w->anchor_cp = -1;
        }
    }
    if (!set->tracked) {
        TrackText(editor, set);
        return FALSE;
    }
    set->tracked_width = width;
    LONG length = TextLength(editor);
    LONG delta = length - set->text_len;
    set->text_len = length;
    if (delta == 0) return FALSE; /* only formatting changed */
    CHARRANGE caret;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&caret);
    POINT scroll = { 0, 0 };
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    BOOL moved = FALSE;
    for (Shape *s = set->first; s; s = s->next) {
        if (s->anchor_cp < 0 || s->unplaced) continue;
        if (delta > 0) {
            if (caret.cpMax - delta <= s->anchor_cp) s->anchor_cp += delta;
        } else if (caret.cpMax < s->anchor_cp) {
            LONG shifted = s->anchor_cp + delta;
            s->anchor_cp = shifted > caret.cpMax ? shifted : caret.cpMax;
        }
        if (s->anchor_cp > length) s->anchor_cp = length;
        if (s->anchor_cp < 0) s->anchor_cp = 0;
        int want = PageYOf(editor, s->anchor_cp, scroll.y) + s->anchor_off;
        RECT box = BoxOf(s);
        int dy = want - box.top;
        if (dy != 0) {
            for (int i = 0; i < s->count; ++i) s->points[i].y += dy;
            moved = TRUE;
        }
    }
    if (moved) InvalidateRect(editor, NULL, FALSE);
    return moved;
}

static void SetFromDrag(Shape *s, POINT a, POINT b)
{
    if (s->kind == K_TRIANGLE) {
        int left = a.x < b.x ? a.x : b.x, right = a.x < b.x ? b.x : a.x;
        int top = a.y < b.y ? a.y : b.y, bottom = a.y < b.y ? b.y : a.y;
        s->points[0].x = (left + right) / 2;
        s->points[0].y = top;
        s->points[1].x = left;
        s->points[1].y = bottom;
        s->points[2].x = right;
        s->points[2].y = bottom;
    } else {
        s->points[0] = a;
        s->points[1] = b;
    }
}

/* ---- geometry ---- */
static double SegmentDistance(POINT p, POINT a, POINT b)
{
    double dx = b.x - a.x, dy = b.y - a.y;
    double length2 = dx * dx + dy * dy;
    double t = length2 > 0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / length2 : 0;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    double cx = a.x + t * dx - p.x, cy = a.y + t * dy - p.y;
    return sqrt(cx * cx + cy * cy);
}

static BOOL HitShape(const Shape *s, POINT p)
{
    switch (s->kind) {
    case K_LINE:
    case K_ARROW:
        return SegmentDistance(p, s->points[0], s->points[1]) <= HIT_SLOP;
    case K_RECT: {
        RECT r = BoxOf(s);
        if (s->fill && p.x >= r.left && p.x <= r.right && p.y >= r.top && p.y <= r.bottom) return TRUE;
        POINT c[4] = { { r.left, r.top }, { r.right, r.top }, { r.right, r.bottom }, { r.left, r.bottom } };
        for (int i = 0; i < 4; ++i) {
            if (SegmentDistance(p, c[i], c[(i + 1) % 4]) <= HIT_SLOP) return TRUE;
        }
        return FALSE;
    }
    case K_PICTURE: {
        RECT r = BoxOf(s);
        return p.x >= r.left - 3 && p.x <= r.right + 3 && p.y >= r.top - 3 && p.y <= r.bottom + 3;
    }
    case K_STEP: {
        RECT r = BoxOf(s);
        double rx = (r.right - r.left) / 2.0 + 3, ry = (r.bottom - r.top) / 2.0 + 3;
        double dx = (p.x - (r.left + r.right) / 2.0) / rx, dy = (p.y - (r.top + r.bottom) / 2.0) / ry;
        return dx * dx + dy * dy <= 1.0;
    }
    case K_ELLIPSE: {
        RECT r = BoxOf(s);
        double rx = (r.right - r.left) / 2.0, ry = (r.bottom - r.top) / 2.0;
        if (rx < 1) rx = 1;
        if (ry < 1) ry = 1;
        double dx = (p.x - (r.left + rx)) / rx, dy = (p.y - (r.top + ry)) / ry;
        if (s->fill && dx * dx + dy * dy <= 1.0) return TRUE;
        double distance = fabs(sqrt(dx * dx + dy * dy) - 1.0) * (rx < ry ? rx : ry);
        return distance <= HIT_SLOP;
    }
    case K_TRIANGLE:
        for (int i = 0; i < 3; ++i) {
            if (SegmentDistance(p, s->points[i], s->points[(i + 1) % 3]) <= HIT_SLOP) return TRUE;
        }
        if (s->fill) {
            double d1 = (p.x - s->points[1].x) * (double)(s->points[0].y - s->points[1].y) -
                        (s->points[0].x - s->points[1].x) * (double)(p.y - s->points[1].y);
            double d2 = (p.x - s->points[2].x) * (double)(s->points[1].y - s->points[2].y) -
                        (s->points[1].x - s->points[2].x) * (double)(p.y - s->points[2].y);
            double d3 = (p.x - s->points[0].x) * (double)(s->points[2].y - s->points[0].y) -
                        (s->points[2].x - s->points[0].x) * (double)(p.y - s->points[0].y);
            BOOL neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
            return !(neg && pos);
        }
        return FALSE;
    default:
        for (int i = 0; i + 1 < s->count; ++i) {
            double reach = s->kind == K_MARKER && s->width / 2 > HIT_SLOP ? s->width / 2 : HIT_SLOP;
            if (SegmentDistance(p, s->points[i], s->points[i + 1]) <= reach) return TRUE;
        }
        return s->count == 1 && SegmentDistance(p, s->points[0], s->points[0]) <= HIT_SLOP;
    }
}

/* The handles of a shape: its two end points (lines, arrows), or 8 around its box: the four corners
 * (0 top-left, 2 top-right, 4 bottom-right, 6 bottom-left, which keep the proportions) and the four
 * sides (1 top, 3 right, 5 bottom, 7 left, which move only that side). */
static int HandlePoints(const Shape *s, POINT out[8])
{
    if (s->kind == K_LINE || s->kind == K_ARROW) {
        out[0] = s->points[0];
        out[1] = s->points[1];
        return 2;
    }
    RECT r = BoxOf(s);
    int mid_x = (r.left + r.right) / 2, mid_y = (r.top + r.bottom) / 2;
    out[0].x = r.left;  out[0].y = r.top;
    out[1].x = mid_x;   out[1].y = r.top;
    out[2].x = r.right; out[2].y = r.top;
    out[3].x = r.right; out[3].y = mid_y;
    out[4].x = r.right; out[4].y = r.bottom;
    out[5].x = mid_x;   out[5].y = r.bottom;
    out[6].x = r.left;  out[6].y = r.bottom;
    out[7].x = r.left;  out[7].y = mid_y;
    return 8;
}

/* A picture also has a round handle above its top edge: drag it round and the picture turns, like the corners
 * resize it. */
#define ROTATE_STEM 30
static BOOL RotateHandle(const Shape *s, POINT *out, BOOL *below)
{
    if (s->kind != K_PICTURE) return FALSE;
    RECT r = BoxOf(s);
    out->x = (r.left + r.right) / 2;
    out->y = r.top - ROTATE_STEM;
    *below = FALSE;
    if (out->y < 8) out->y = r.top + 18; /* no room above (the picture is at the top of the note): the handle sits inside it */
    return TRUE;
}

static BOOL HitRotateHandle(const Shape *s, POINT p)
{
    POINT h;
    BOOL below;
    return RotateHandle(s, &h, &below) && abs(p.x - h.x) <= 10 && abs(p.y - h.y) <= 10;
}

/* The cursor for a handle: arrows along the direction it resizes in (the same ones other programs use). A line or
 * arrow has only end points, which move freely. */
static HCURSOR HandleCursor(const Shape *s, int handle)
{
    if (s->kind == K_LINE || s->kind == K_ARROW) return LoadCursorW(NULL, IDC_CROSS);
    switch (handle) {
    case 0:
    case 4: return LoadCursorW(NULL, IDC_SIZENWSE); /* top-left, bottom-right */
    case 2:
    case 6: return LoadCursorW(NULL, IDC_SIZENESW); /* top-right, bottom-left */
    case 1:
    case 5: return LoadCursorW(NULL, IDC_SIZENS);   /* top, bottom */
    default: return LoadCursorW(NULL, IDC_SIZEWE);  /* left, right */
    }
}

/* Windows has no turning cursor, so this one is drawn here: a circular arrow with a light outline, so it shows on
 * any colour. */
static HCURSOR RotateCursor(void)
{
    static HCURSOR cursor;
    if (cursor) return cursor;
    const int size = 32;
    BITMAPINFO info = { 0 };
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = size;
    info.bmiHeader.biHeight = -size;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    DWORD *bits = NULL;
    HDC screen = GetDC(NULL);
    HDC memory = CreateCompatibleDC(screen);
    HBITMAP color = CreateDIBSection(screen, &info, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    if (!memory || !color || !bits) {
        if (color) DeleteObject(color);
        if (memory) DeleteDC(memory);
        if (screen) ReleaseDC(NULL, screen);
        return LoadCursorW(NULL, IDC_HAND);
    }
    HGDIOBJ old = SelectObject(memory, color);
    const COLORREF key = RGB(255, 0, 255);
    HBRUSH back = CreateSolidBrush(key);
    RECT all = { 0, 0, size, size };
    FillRect(memory, &all, back);
    DeleteObject(back);
    /* an arc of about three quarters of a circle, drawn light and thick, then dark and thin on top */
    for (int pass = 0; pass < 2; ++pass) {
        HPEN pen = CreatePen(PS_SOLID, pass == 0 ? 5 : 2, pass == 0 ? RGB(255, 255, 255) : RGB(20, 20, 20));
        HGDIOBJ old_pen = SelectObject(memory, pen);
        Arc(memory, 7, 7, 25, 25, 25, 12, 12, 7);
        SelectObject(memory, old_pen);
        DeleteObject(pen);
    }
    /* the arrow head at the end of the arc */
    POINT head[3] = { { 8, 3 }, { 15, 8 }, { 8, 12 } };
    HPEN edge = CreatePen(PS_SOLID, 1, RGB(255, 255, 255));
    HBRUSH ink = CreateSolidBrush(RGB(20, 20, 20));
    HGDIOBJ old_edge = SelectObject(memory, edge);
    HGDIOBJ old_ink = SelectObject(memory, ink);
    Polygon(memory, head, 3);
    SelectObject(memory, old_edge);
    SelectObject(memory, old_ink);
    DeleteObject(edge);
    DeleteObject(ink);
    GdiFlush();
    for (int i = 0; i < size * size; ++i) {
        DWORD colour = bits[i] & 0x00FFFFFFu;
        bits[i] = colour == (DWORD)(GetBValue(key) | (GetGValue(key) << 8) | (GetRValue(key) << 16)) ? 0u : (colour | 0xFF000000u);
    }
    HBITMAP mask = CreateBitmap(size, size, 1, 1, NULL);
    ICONINFO icon = { 0 };
    icon.fIcon = FALSE;
    icon.xHotspot = size / 2;
    icon.yHotspot = size / 2;
    icon.hbmColor = color;
    icon.hbmMask = mask;
    cursor = CreateIconIndirect(&icon);
    SelectObject(memory, old);
    DeleteObject(color);
    if (mask) DeleteObject(mask);
    DeleteDC(memory);
    ReleaseDC(NULL, screen);
    return cursor ? cursor : LoadCursorW(NULL, IDC_HAND);
}

/* The turning cursor, for the other places that have a round rotate handle (the Drawing board). */
HCURSOR ShapesRotateCursor(void)
{
    return RotateCursor();
}

static int HitHandle(const Shape *s, POINT p)
{
    POINT h[8];
    int n = HandlePoints(s, h);
    for (int i = 0; i < n; ++i) {
        if (abs(p.x - h[i].x) <= HANDLE_SIZE && abs(p.y - h[i].y) <= HANDLE_SIZE) return i;
    }
    return -1;
}

static void ClearApplied(HWND editor, Shape *s);
static BOOL ApplyWrap(HWND editor, Shape *s);
static BOOL g_skip_back_pictures; /* in normal typing, a click on text over a picture behind it is a text click */

static Shape *ShapeAt(ShapeSet *set, POINT p)
{
    Shape *found = NULL;
    for (Shape *s = set->first; s; s = s->next) {
        if (g_skip_back_pictures && s->kind == K_PICTURE && s->behind) continue;
        if (HitShape(s, p)) found = s; /* the last one is on top */
    }
    return found;
}

/* Whether the page point is on a line of words (from its first letter to its last). */
static BOOL TextAt(HWND editor, POINT page)
{
    POINT scroll = { 0, 0 };
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    POINT client = { page.x, page.y - scroll.y };
    LONG cp = (LONG)SendMessageW(editor, EM_CHARFROMPOS, 0, (LPARAM)&client);
    if (cp < 0) return FALSE;
    LONG line = (LONG)SendMessageW(editor, EM_EXLINEFROMCHAR, 0, cp);
    LONG start = (LONG)SendMessageW(editor, EM_LINEINDEX, (WPARAM)line, 0);
    if (start < 0) return FALSE;
    LONG next = (LONG)SendMessageW(editor, EM_LINEINDEX, (WPARAM)line + 1, 0);
    LONG length = (LONG)SendMessageW(editor, EM_LINELENGTH, (WPARAM)start, 0);
    if (length <= 0) return FALSE;
    if (length > 1023) length = 1023;
    WCHAR text[1024];
    LONG got = TableTextRange(editor, start, start + length, text);
    LONG first = 0, last = got - 1;
    while (first < got && text[first] <= L' ') ++first;
    while (last >= first && text[last] <= L' ') --last;
    if (first > last) return FALSE; /* an empty line */
    POINT left = { 0, 0 }, right = { 0, 0 }, below = { 0, 0 };
    SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&left, start + first);
    SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&right, start + last);
    HDC dc = GetDC(editor);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSY) : 96;
    if (dc) ReleaseDC(editor, dc);
    int height = MulDiv(20, dpi, 96);
    if (next > start) {
        SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&below, next);
        int tall = below.y - left.y;
        if (tall > 0 && tall < MulDiv(60, dpi, 96)) height = tall;
    }
    return client.x >= left.x - 3 && client.x <= right.x + MulDiv(14, dpi, 96) &&
           client.y >= left.y && client.y <= left.y + height;
}

static Shape *ShapeAtText(HWND editor, ShapeSet *set, POINT p)
{
    g_skip_back_pictures = TRUE;
    Shape *found = ShapeAt(set, p);
    g_skip_back_pictures = FALSE;
    if (found) return found;
    /* a picture behind the text: words over it still take the click, the rest of it selects the picture */
    found = ShapeAt(set, p);
    return found && !TextAt(editor, p) ? found : NULL;
}

/* ---- recognising a freehand stroke ---- */
static double Dist(POINT a, POINT b)
{
    double dx = a.x - b.x, dy = a.y - b.y;
    return sqrt(dx * dx + dy * dy);
}

/* Ramer-Douglas-Peucker: marks the points that matter. */
static void Simplify(const POINT *p, int first, int last, double epsilon, BOOL *keep)
{
    if (last <= first + 1) return;
    double worst = 0;
    int where = first;
    for (int i = first + 1; i < last; ++i) {
        double d = SegmentDistance(p[i], p[first], p[last]);
        if (d > worst) {
            worst = d;
            where = i;
        }
    }
    if (worst > epsilon) {
        keep[where] = TRUE;
        Simplify(p, first, where, epsilon, keep);
        Simplify(p, where, last, epsilon, keep);
    }
}

static int SimplifyPoints(const POINT *p, int n, double epsilon, POINT *out, int capacity)
{
    static BOOL keep[2000];
    if (n > 2000) n = 2000;
    memset(keep, 0, sizeof(BOOL) * (size_t)n);
    keep[0] = keep[n - 1] = TRUE;
    Simplify(p, 0, n - 1, epsilon, keep);
    int count = 0;
    for (int i = 0; i < n && count < capacity; ++i) {
        if (keep[i]) out[count++] = p[i];
    }
    return count;
}

/* Turns a freehand stroke into the shape it looks like. Never fails: if it looks like
 * nothing in particular it stays a (smoothed) free stroke. */
static Shape *Recognise(const POINT *p, int n)
{
    RECT box = { p[0].x, p[0].y, p[0].x, p[0].y };
    double length = 0;
    for (int i = 1; i < n; ++i) {
        length += Dist(p[i - 1], p[i]);
        if (p[i].x < box.left) box.left = p[i].x;
        if (p[i].x > box.right) box.right = p[i].x;
        if (p[i].y < box.top) box.top = p[i].y;
        if (p[i].y > box.bottom) box.bottom = p[i].y;
    }
    int w = box.right - box.left, h = box.bottom - box.top;
    double size = w > h ? w : h;
    double chord = Dist(p[0], p[n - 1]);

    /* closed shapes */
    if (size >= 24 && chord < size * 0.3 && length > size * 1.8) {
        POINT simple[64];
        int count = SimplifyPoints(p, n, size * 0.09, simple, 64);
        /* the end meets the start: do not count it twice */
        if (count > 1 && Dist(simple[0], simple[count - 1]) < size * 0.3) --count;
        /* how round is it? */
        double cx = (box.left + box.right) / 2.0, cy = (box.top + box.bottom) / 2.0;
        double rx = (w > 0 ? w : 1) / 2.0, ry = (h > 0 ? h : 1) / 2.0;
        double mean = 0, spread = 0;
        for (int i = 0; i < n; ++i) {
            double dx = (p[i].x - cx) / rx, dy = (p[i].y - cy) / ry;
            mean += sqrt(dx * dx + dy * dy);
        }
        mean /= n;
        for (int i = 0; i < n; ++i) {
            double dx = (p[i].x - cx) / rx, dy = (p[i].y - cy) / ry;
            double r = sqrt(dx * dx + dy * dy);
            spread += (r - mean) * (r - mean);
        }
        spread = sqrt(spread / n) / (mean > 0 ? mean : 1);
        if (count == 3) {
            Shape *s = NewShape(K_TRIANGLE, 3);
            if (s) {
                for (int i = 0; i < 3; ++i) s->points[i] = simple[i];
                return s;
            }
        }
        if ((count == 4 || count == 5) && spread > 0.07) {
            Shape *s = NewShape(K_RECT, 2);
            if (s) {
                s->points[0].x = box.left;  s->points[0].y = box.top;
                s->points[1].x = box.right; s->points[1].y = box.bottom;
                return s;
            }
        }
        if (count >= 5 && spread < 0.2) {
            Shape *s = NewShape(K_ELLIPSE, 2);
            if (s) {
                s->points[0].x = box.left;  s->points[0].y = box.top;
                s->points[1].x = box.right; s->points[1].y = box.bottom;
                return s;
            }
        }
    }

    /* straight line, or a line with an arrow head */
    if (size >= 14) {
        double worst = 0;
        for (int i = 1; i < n - 1; ++i) {
            double d = SegmentDistance(p[i], p[0], p[n - 1]);
            if (d > worst) worst = d;
        }
        if (worst < chord * 0.1 && chord > length * 0.8) {
            Shape *s = NewShape(K_LINE, 2);
            if (s) {
                s->points[0] = p[0];
                s->points[1] = p[n - 1];
                /* snap to horizontal or vertical when nearly so */
                if (abs(s->points[1].y - s->points[0].y) < chord * 0.07) s->points[1].y = s->points[0].y;
                if (abs(s->points[1].x - s->points[0].x) < chord * 0.07) s->points[1].x = s->points[0].x;
                return s;
            }
        }
        /* an arrow: a straight stroke to the tip, then the two strokes of the head */
        int tip = 0;
        double farthest = 0;
        for (int i = 0; i < n; ++i) {
            double d = Dist(p[0], p[i]);
            if (d > farthest) {
                farthest = d;
                tip = i;
            }
        }
        double after = 0;
        for (int i = tip + 1; i < n; ++i) after += Dist(p[i - 1], p[i]);
        double before = 0, bend = 0;
        for (int i = 1; i <= tip; ++i) before += Dist(p[i - 1], p[i]);
        for (int i = 1; i < tip; ++i) {
            double d = SegmentDistance(p[i], p[0], p[tip]);
            if (d > bend) bend = d;
        }
        if (tip > 2 && tip < n - 3 && farthest > 30 && bend < farthest * 0.12 && before < farthest * 1.25 &&
            after > farthest * 0.12 && after < farthest * 0.9) {
            Shape *s = NewShape(K_ARROW, 2);
            if (s) {
                s->points[0] = p[0];
                s->points[1] = p[tip];
                return s;
            }
        }
    }

    /* anything else stays as a smoothed free stroke */
    POINT simple[MAX_FREE_POINTS];
    int count = SimplifyPoints(p, n, 1.5, simple, MAX_FREE_POINTS);
    Shape *s = NewShape(K_FREE, count);
    if (s) memcpy(s->points, simple, sizeof(POINT) * (size_t)count);
    return s;
}

/* ---- painting ---- */
static DWORD Argb(COLORREF c)
{
    return 0xFF000000u | ((DWORD)GetRValue(c) << 16) | ((DWORD)GetGValue(c) << 8) | GetBValue(c);
}

/* ---- animated GIFs: a floating picture with several frames plays by itself ---- */
#define ANIM_TIMER 0x5A58
#ifdef _MSC_VER
typedef struct { ULONG id; ULONG length; WORD type; void *value; } GifProperty;
GpStatus WINAPI GdipImageGetFrameCount(GpImage *image, const GUID *dimension, UINT *count);
GpStatus WINAPI GdipImageSelectActiveFrame(GpImage *image, const GUID *dimension, UINT index);
GpStatus WINAPI GdipGetPropertyItemSize(GpImage *image, ULONG id, UINT *size);
GpStatus WINAPI GdipGetPropertyItem(GpImage *image, ULONG id, UINT size, void *buffer);
#else
typedef PropertyItem GifProperty;
#endif
static const GUID g_frame_time = { 0x6aedbd6d, 0x3fb5, 0x418a, { 0x83, 0xa6, 0x7f, 0x45, 0x22, 0x9d, 0xc8, 0x72 } };

static void ReadFrames(Shape *s)
{
    s->frames = 1;
    s->frame = 0;
    const WCHAR *dot = wcsrchr(s->name, L'.');
    if (!s->image || !dot || _wcsicmp(dot, L".gif") != 0 || (s->rot & 3)) return;
    UINT count = 0;
    if (GdipImageGetFrameCount(s->image, &g_frame_time, &count) != Ok || count < 2 || count > 5000) return;
    DWORD *ends = (DWORD *)calloc(count, sizeof(DWORD));
    if (!ends) return;
    UINT size = 0;
    GifProperty *delays = NULL;
    if (GdipGetPropertyItemSize(s->image, 0x5100, &size) == Ok && size >= sizeof(GifProperty)) {
        delays = (GifProperty *)malloc(size);
        if (delays && GdipGetPropertyItem(s->image, 0x5100, size, (void *)delays) != Ok) {
            free(delays);
            delays = NULL;
        }
    }
    DWORD at = 0;
    for (UINT i = 0; i < count; ++i) {
        DWORD ms = delays && delays->value && i < delays->length / 4 ? ((DWORD *)delays->value)[i] * 10 : 100;
        if (ms < 20) ms = 100; /* what browsers do with "as fast as possible" */
        at += ms;
        ends[i] = at;
    }
    free(delays);
    free(s->frame_end);
    s->frame_end = ends;
    s->frames = (int)count;
}

/* TRUE when the picture should now be showing another frame (which is then selected). */
static BOOL StepFrame(Shape *s)
{
    if (s->frames < 2 || !s->image || !s->frame_end) return FALSE;
    DWORD t = (DWORD)(GetTickCount64() % s->frame_end[s->frames - 1]);
    int f = 0;
    while (f < s->frames - 1 && t >= s->frame_end[f]) ++f;
    if (f == s->frame) return FALSE;
    if (GdipImageSelectActiveFrame(s->image, &g_frame_time, (UINT)f) != Ok) return FALSE;
    s->frame = f;
    DropPictureCache(s);
    return TRUE;
}

static void LoadOverlay(Shape *s)
{
    if (s->over_image || !s->over[0] || !g_picture_dir[0]) return;
    WCHAR path[MAX_PATH * 2];
    swprintf(path, _countof(path), L"%s\\%s", g_picture_dir, s->over);
    GdipLoadImageFromFile(path, &s->over_image);
    for (int i = 0; s->over_image && i < (s->rot & 3); ++i) GdipImageRotateFlip(s->over_image, 1);
}

/* the picture and, over it, what was drawn on it */
static void DrawPictureImages(GpGraphics *g, Shape *s, int x, int y, int w, int h)
{
    GdipDrawImageRectI(g, s->image, x, y, w, h);
    if (s->over_image) GdipDrawImageRectI(g, s->over_image, x, y, w, h);
}

static void DrawPicture(GpGraphics *g, Shape *s, int dy)
{
    LoadOverlay(s);
    if (!s->image && s->name[0] && g_picture_dir[0]) {
        WCHAR path[MAX_PATH * 2];
        swprintf(path, _countof(path), L"%s\\%s", g_picture_dir, s->name);
        GdipLoadImageFromFile(path, &s->image);
        for (int i = 0; s->image && i < (s->rot & 3); ++i) GdipImageRotateFlip(s->image, 1);
    }
    if (s->image && !s->frames) ReadFrames(s);
    RECT r = BoxOf(s);
    if (s->image && s->preview_angle != 0.0) {
        /* being turned with the rotation handle: shown turned about its middle */
        GdipSetInterpolationMode(g, 7);
        GdipTranslateWorldTransform(g, (REAL)(r.left + r.right) / 2.0f, (REAL)(r.top + r.bottom) / 2.0f - (REAL)dy, 0);
        GdipRotateWorldTransform(g, (REAL)s->preview_angle, 0);
        DrawPictureImages(g, s, -(r.right - r.left) / 2, -(r.bottom - r.top) / 2, r.right - r.left, r.bottom - r.top);
        GdipResetWorldTransform(g);
    } else if (s->image) {
        int w = r.right - r.left, h = r.bottom - r.top;
        /* Scaling a big picture takes tens of milliseconds, and the note is painted again at every scroll step
         * and every move. So it is scaled once, to the size it is shown at, and painting is a plain copy of that.
         * (While it is being resized the size changes at every step, so it is drawn directly then.) */
        if (w > 0 && h > 0 && w <= 4000 && h <= 4000 && g_drag != DRAG_HANDLE) {
            if (!s->cache || s->cache_w != w || s->cache_h != h) {
                DropPictureCache(s);
                GpBitmap *scaled = NULL;
                if (GdipCreateBitmapFromScan0(w, h, 0, PixelFormat32bppPARGB, NULL, &scaled) == Ok && scaled) {
                    GpGraphics *inner = NULL;
                    if (GdipGetImageGraphicsContext((GpImage *)scaled, &inner) == Ok && inner) {
                        GdipSetInterpolationMode(inner, 7);
                        DrawPictureImages(inner, s, 0, 0, w, h);
                        GdipDeleteGraphics(inner);
                        s->cache = (GpImage *)scaled;
                        s->cache_w = w;
                        s->cache_h = h;
                    } else {
                        GdipDisposeImage((GpImage *)scaled);
                    }
                }
            }
            if (s->cache) {
                GdipSetInterpolationMode(g, 5); /* nearest: the copy is at exactly its own size */
                GdipDrawImageRectI(g, s->cache, r.left, r.top - dy, w, h);
                return;
            }
        }
        GdipSetInterpolationMode(g, 7);
        DrawPictureImages(g, s, r.left, r.top - dy, r.right - r.left, r.bottom - r.top);
    } else {
        GpPen *pen = NULL;
        if (GdipCreatePen1(0xFF999999u, 1.0f, UnitPixel, &pen) == Ok) {
            GdipDrawRectangleI(g, pen, r.left, r.top - dy, r.right - r.left, r.bottom - r.top);
            GdipDeletePen(pen);
        }
    }
}

/* A numbered step: a filled circle in the shape's colour with its number in white (black on a light colour). */
static void DrawStep(GpGraphics *g, const Shape *s, int dy)
{
    RECT r = BoxOf(s);
    int size = r.right - r.left;
    if (size < 4 || r.bottom - r.top < 4) return;
    GpSolidFill *fill = NULL;
    if (GdipCreateSolidFill(Argb(s->color), &fill) == Ok) {
        GdipFillEllipseI(g, (GpBrush *)fill, r.left, r.top - dy, size, r.bottom - r.top);
        GdipDeleteBrush((GpBrush *)fill);
    }
    COLORREF c = s->color;
    BOOL light = (GetRValue(c) * 299 + GetGValue(c) * 587 + GetBValue(c) * 114) / 1000 > 170;
    WCHAR text[12];
    swprintf(text, _countof(text), L"%d", s->number > 0 ? s->number : 1);
    int digits = (int)wcslen(text);
    REAL em = (REAL)(r.bottom - r.top) * (digits >= 3 ? 0.42f : digits == 2 ? 0.52f : 0.62f);
    GpFontFamily *family = NULL;
    GpPath *path = NULL;
    if (GdipCreateFontFamilyFromName(L"Segoe UI", NULL, &family) == Ok && GdipCreatePath(FillModeAlternate, &path) == Ok) {
        GpRectF layout = { 0.0f, 0.0f, 1000.0f, 1000.0f };
        if (GdipAddPathString(path, text, digits, family, 1 /* bold */, em, &layout, NULL) == Ok) {
            /* centred on the ink of the digits, not on the font's line box */
            GpRect ink = { 0, 0, 0, 0 };
            GdipGetPathWorldBoundsI(path, &ink, NULL, NULL);
            REAL cx = (r.left + r.right) / 2.0f, cy = (r.top + r.bottom) / 2.0f - dy;
            GpRectF placed = { cx - (ink.X + ink.Width / 2.0f), cy - (ink.Y + ink.Height / 2.0f), 1000.0f, 1000.0f };
            GdipDeletePath(path);
            path = NULL;
            if (GdipCreatePath(FillModeAlternate, &path) != Ok ||
                GdipAddPathString(path, text, digits, family, 1, em, &placed, NULL) != Ok) {
                if (path) GdipDeletePath(path);
                GdipDeleteFontFamily(family);
                return;
            }
            GpSolidFill *ink_brush = NULL;
            if (GdipCreateSolidFill(light ? 0xFF1E1E1Eu : 0xFFFFFFFFu, &ink_brush) == Ok) {
                GdipFillPath(g, (GpBrush *)ink_brush, path);
                GdipDeleteBrush((GpBrush *)ink_brush);
            }
        }
    }
    if (path) GdipDeletePath(path);
    if (family) GdipDeleteFontFamily(family);
}

#ifdef _MSC_VER
GpStatus WINAPI GdipSetPenLineJoin(GpPen *pen, int join);
#endif
static void DrawOne(GpGraphics *g, const Shape *s, int dy)
{
    if (s->unplaced) return; /* not placed yet: its points mean nothing on screen */
    if (s->kind == K_PICTURE) {
        DrawPicture(g, (Shape *)s, dy);
        return;
    }
    if (s->kind == K_STEP) {
        if (s->count >= 2) DrawStep(g, s, dy);
        return;
    }
    GpPen *pen = NULL;
    DWORD ink = s->kind == K_MARKER ? (Argb(s->color) & 0x00FFFFFFu) | 0x66000000u : Argb(s->color);
    if (GdipCreatePen1(ink, (float)s->width, UnitPixel, &pen) != Ok) return;
    if (s->kind == K_MARKER) GdipSetPenLineJoin(pen, 2);
    GdipSetPenStartCap(pen, 2);
    GdipSetPenEndCap(pen, 2);
    GdipSetPenLineJoin(pen, 2);
    if (s->dash == 1) GdipSetPenDashStyle(pen, 1);
    else if (s->dash == 2) GdipSetPenDashStyle(pen, 2);
    GpSolidFill *tint = NULL;
    if (s->fill && (s->kind == K_RECT || s->kind == K_ELLIPSE || s->kind == K_TRIANGLE)) {
        GdipCreateSolidFill((Argb(s->color) & 0x00FFFFFFu) | 0x58000000u, &tint);
    }
    GpPoint pts[MAX_FREE_POINTS] = { { 0, 0 } };
    int count = s->count > MAX_FREE_POINTS ? MAX_FREE_POINTS : s->count;
    int needed = s->kind == K_TRIANGLE ? 3 : s->kind == K_FREE || s->kind == K_MARKER ? 1 : 2;
    if (count < needed) { /* a damaged shape (from a damaged file): nothing to draw */
        if (tint) GdipDeleteBrush((GpBrush *)tint);
        GdipDeletePen(pen);
        return;
    }
    for (int i = 0; i < count; ++i) {
        pts[i].X = s->points[i].x;
        pts[i].Y = s->points[i].y - dy;
    }
    switch (s->kind) {
    case K_LINE:
        GdipDrawLineI(g, pen, pts[0].X, pts[0].Y, pts[1].X, pts[1].Y);
        break;
    case K_ARROW: {
        GdipDrawLineI(g, pen, pts[0].X, pts[0].Y, pts[1].X, pts[1].Y);
        double angle = atan2((double)(pts[1].Y - pts[0].Y), (double)(pts[1].X - pts[0].X));
        double head = 10.0 + s->width * 3.0;
        GpPoint wing[3];
        wing[0].X = (INT)(pts[1].X - head * cos(angle - 0.5));
        wing[0].Y = (INT)(pts[1].Y - head * sin(angle - 0.5));
        wing[1] = pts[1];
        wing[2].X = (INT)(pts[1].X - head * cos(angle + 0.5));
        wing[2].Y = (INT)(pts[1].Y - head * sin(angle + 0.5));
        GdipDrawLinesI(g, pen, wing, 3);
        break;
    }
    case K_RECT: {
        int x = pts[0].X < pts[1].X ? pts[0].X : pts[1].X, y = pts[0].Y < pts[1].Y ? pts[0].Y : pts[1].Y;
        if (tint) GdipFillRectangleI(g, (GpBrush *)tint, x, y, abs(pts[1].X - pts[0].X), abs(pts[1].Y - pts[0].Y));
        GdipDrawRectangleI(g, pen, x, y, abs(pts[1].X - pts[0].X), abs(pts[1].Y - pts[0].Y));
        break;
    }
    case K_ELLIPSE: {
        int x = pts[0].X < pts[1].X ? pts[0].X : pts[1].X, y = pts[0].Y < pts[1].Y ? pts[0].Y : pts[1].Y;
        if (tint) GdipFillEllipseI(g, (GpBrush *)tint, x, y, abs(pts[1].X - pts[0].X), abs(pts[1].Y - pts[0].Y));
        GdipDrawEllipseI(g, pen, x, y, abs(pts[1].X - pts[0].X), abs(pts[1].Y - pts[0].Y));
        break;
    }
    case K_TRIANGLE:
        if (tint) GdipFillPolygonI(g, (GpBrush *)tint, pts, 3, 0);
        GdipDrawPolygonI(g, pen, pts, 3);
        break;
    default:
        if (count > 1) GdipDrawLinesI(g, pen, pts, count);
        else GdipDrawLineI(g, pen, pts[0].X, pts[0].Y, pts[0].X + 1, pts[0].Y);
        break;
    }
    if (tint) GdipDeleteBrush((GpBrush *)tint);
    GdipDeletePen(pen);
}

static void DrawHandles(GpGraphics *g, const Shape *s, int dy, BOOL outline_only)
{
    POINT h[8];
    int n = outline_only ? 0 : HandlePoints(s, h);
    GpPen *outline = NULL;
    GpSolidFill *fill = NULL;
    GdipCreatePen1(0xFF2D7DF0u, 1.6f, UnitPixel, &outline);
    GdipCreateSolidFill(0xFFFFFFFFu, &fill);
    if (s->kind != K_LINE && s->kind != K_ARROW || outline_only) {
        RECT r = BoxOf(s);
        GpPen *dashed = NULL;
        if (GdipCreatePen1(0x802D7DF0u, 1.0f, UnitPixel, &dashed) == Ok) {
            GdipDrawRectangleI(g, dashed, r.left, r.top - dy, r.right - r.left, r.bottom - r.top);
            GdipDeletePen(dashed);
        }
    }
    for (int i = 0; i < n && fill && outline; ++i) {
        GdipFillRectangleI(g, (GpBrush *)fill, h[i].x - 4, h[i].y - dy - 4, 8, 8);
        GdipDrawRectangleI(g, outline, h[i].x - 4, h[i].y - dy - 4, 8, 8);
    }
    POINT turn;
    BOOL below = FALSE;
    if (!outline_only && fill && outline && RotateHandle(s, &turn, &below)) {
        RECT r = BoxOf(s);
        GdipDrawLineI(g, outline, (r.left + r.right) / 2, (below ? r.bottom : r.top) - dy, turn.x, turn.y - dy + (below ? -5 : 5));
        GdipFillEllipseI(g, (GpBrush *)fill, turn.x - 6, turn.y - dy - 6, 12, 12);
        GdipDrawEllipseI(g, outline, turn.x - 6, turn.y - dy - 6, 12, 12);
    }
    if (fill) GdipDeleteBrush((GpBrush *)fill);
    if (outline) GdipDeletePen(outline);
}

static HBITMAP MakeDib(HDC dc, int w, int h, DWORD **bits)
{
    BITMAPINFO info = { 0 };
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void *memory = NULL;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &memory, NULL, 0);
    *bits = (DWORD *)memory;
    return bitmap;
}

BOOL ShapesDragging(void) { return g_drag != DRAG_NONE; }

/* One tick of the animation timer: each GIF on screen that is due for its next frame is painted again,
 * by itself and in one copy, so the text is not repainted and nothing flickers. */
static void AnimateShapes(HWND editor, ShapeSet *set)
{
    RECT client;
    GetClientRect(editor, &client);
    POINT scroll = { 0, 0 };
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    BOOL any = FALSE;
    for (Shape *s = set ? set->first : NULL; s; s = s->next) {
        if (s->kind != K_PICTURE || s->behind || s->frames < 2) continue;
        RECT box = BoxOf(s), seen;
        OffsetRect(&box, 0, -scroll.y);
        if (!IntersectRect(&seen, &box, &client) || !IsWindowVisible(editor) || IsIconic(GetAncestor(editor, GA_ROOT)))
            continue;
        any = TRUE;
        if (g_drag != DRAG_NONE || s->preview_angle != 0.0 || !StepFrame(s)) continue;
        int w = seen.right - seen.left, h = seen.bottom - seen.top;
        HDC dc = GetDC(editor);
        if (!dc) continue;
        HDC memory = CreateCompatibleDC(dc);
        HBITMAP bitmap = CreateCompatibleBitmap(dc, w, h);
        if (memory && bitmap) {
            HGDIOBJ old = SelectObject(memory, bitmap);
            RECT all = { 0, 0, w, h };
            COLORREF paper = GetPixel(dc, client.right - 2, client.bottom - 2);
            HBRUSH brush = CreateSolidBrush(paper == CLR_INVALID ? RGB(255, 255, 255) : paper);
            FillRect(memory, &all, brush);
            DeleteObject(brush);
            SetViewportOrgEx(memory, -seen.left, -seen.top, NULL);
            GpGraphics *g = NULL;
            if (GdipCreateFromHDC(memory, &g) == Ok && g) {
                GdipSetSmoothingMode(g, SmoothingModeAntiAlias);
                for (Shape *over = s; over; over = over->next) { /* with whatever lies on top of it */
                    if (!over->behind) DrawOne(g, over, scroll.y);
                }
                if (set->all || IsPicked(set, s)) DrawHandles(g, s, scroll.y, !set->all && HasExtras(set));
                GdipDeleteGraphics(g);
            }
            SetViewportOrgEx(memory, 0, 0, NULL);
            HideCaret(editor);
            BitBlt(dc, seen.left, seen.top, w, h, memory, 0, 0, SRCCOPY);
            ShowCaret(editor);
            SelectObject(memory, old);
        }
        if (bitmap) DeleteObject(bitmap);
        if (memory) DeleteDC(memory);
        ReleaseDC(editor, dc);
    }
    if (!any) KillTimer(editor, ANIM_TIMER); /* painting starts it again */
}

static void PaintOn(HWND editor, ShapeSet *set, HDC dc, BOOL release);

void ShapesPaint(HWND editor, ShapeSet *set)
{
    BOOL drawing = g_work || (g_drag == DRAG_PEN && g_trail_count > 1);
    if ((!set || !set->first) && !drawing) return;
    HDC dc = GetDC(editor);
    if (dc) PaintOn(editor, set, dc, TRUE);
}

void ShapesPaintDC(HWND editor, ShapeSet *set, HDC dc)
{
    PaintOn(editor, set, dc, FALSE);
}

static void PaintOn(HWND editor, ShapeSet *set, HDC dc, BOOL release)
{
    BOOL drawing = g_work || (g_drag == DRAG_PEN && g_trail_count > 1);
    if ((!set || !set->first) && !drawing) return;
    if (set && set->first) {
        int width = 0;
        if (set->tracked && EditorReady(editor, &width) && width != set->tracked_width) {
            set->tracked = FALSE;
            for (Shape *w = set->first; w; w = w->next) {
                if (!w->unplaced && !w->follows) w->anchor_cp = -1;
            }
        }
        if (!set->tracked) {
            TrackText(editor, set);
        } else if (EditorReady(editor, &width)) {
            for (Shape *w = set->first; w; w = w->next) {
                if (w->follows && w->anchor_cp >= 0) Measure(editor, w);
            }
        }
    }
    RECT client;
    GetClientRect(editor, &client);
    int w = client.right, h = client.bottom;
    if (w < 8 || h < 8) return;
    POINT scroll = { 0, 0 };
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    int dy = scroll.y;

    /* Shapes behind the text: draw them on a copy of what the editor painted, then keep each
     * pixel of the copy only where the editor showed plain background (so the text and any
     * highlighted text stay on top of the line). */
    BOOL any_behind = FALSE;
    for (Shape *s = set ? set->first : NULL; s; s = s->next) {
        if (s->behind) any_behind = TRUE;
    }
    if (any_behind) {
        DWORD *original = NULL, *layer = NULL;
        HDC memory_a = CreateCompatibleDC(dc), memory_b = CreateCompatibleDC(dc);
        HBITMAP bitmap_a = MakeDib(dc, w, h, &original), bitmap_b = MakeDib(dc, w, h, &layer);
        if (memory_a && memory_b && bitmap_a && bitmap_b && original && layer) {
            HGDIOBJ old_a = SelectObject(memory_a, bitmap_a), old_b = SelectObject(memory_b, bitmap_b);
            BitBlt(memory_a, 0, 0, w, h, dc, 0, 0, SRCCOPY);
            BitBlt(memory_b, 0, 0, w, h, dc, 0, 0, SRCCOPY);
            GpGraphics *g = NULL;
            if (GdipCreateFromHDC(memory_b, &g) == Ok && g) {
                GdipSetSmoothingMode(g, SmoothingModeAntiAlias);
                for (Shape *s = set->first; s; s = s->next) {
                    if (s->behind) DrawOne(g, s, dy);
                }
                GdipDeleteGraphics(g);
            }
            for (int y = 0; y < h; ++y) {
                DWORD background = original[y * w + (w - 1)] & 0x00FFFFFFu;
                for (int x = 0; x < w; ++x) {
                    DWORD o = original[y * w + x] & 0x00FFFFFFu;
                    if (o != background) layer[y * w + x] = original[y * w + x];
                }
            }
            BitBlt(dc, 0, 0, w, h, memory_b, 0, 0, SRCCOPY);
            SelectObject(memory_a, old_a);
            SelectObject(memory_b, old_b);
        }
        if (bitmap_a) DeleteObject(bitmap_a);
        if (bitmap_b) DeleteObject(bitmap_b);
        if (memory_a) DeleteDC(memory_a);
        if (memory_b) DeleteDC(memory_b);
    }

    GpGraphics *g = NULL;
    if (GdipCreateFromHDC(dc, &g) == Ok && g) {
        GdipSetSmoothingMode(g, SmoothingModeAntiAlias);
        for (Shape *s = set ? set->first : NULL; s; s = s->next) {
            if (!s->behind) DrawOne(g, s, dy);
        }
        if (set && set->all) {
            for (Shape *s = set->first; s; s = s->next) DrawHandles(g, s, dy, FALSE);
        } else if (set && set->selected) {
            BOOL many = HasExtras(set);
            DrawHandles(g, set->selected, dy, many);
            for (Shape *s = set->first; many && s; s = s->next) {
                if (s->extra) DrawHandles(g, s, dy, TRUE);
            }
        }
        if (g_drag == DRAG_MARQUEE) {
            int x = g_start.x < g_last.x ? g_start.x : g_last.x, y = g_start.y < g_last.y ? g_start.y : g_last.y;
            int fw = abs(g_last.x - g_start.x), fh = abs(g_last.y - g_start.y);
            GpPen *frame_pen = NULL;
            GpSolidFill *frame_fill = NULL;
            if (GdipCreateSolidFill(0x202D7DF0u, &frame_fill) == Ok) {
                GdipFillRectangleI(g, (GpBrush *)frame_fill, x, y - dy, fw, fh);
                GdipDeleteBrush((GpBrush *)frame_fill);
            }
            if (GdipCreatePen1(0xFF2D7DF0u, 1.0f, UnitPixel, &frame_pen) == Ok) {
                GdipDrawRectangleI(g, frame_pen, x, y - dy, fw, fh);
                GdipDeletePen(frame_pen);
            }
        }
        if (g_work) DrawOne(g, g_work, dy);
        if (g_drag == DRAG_PEN && g_trail_count > 1) {
            Shape trail;
            memset(&trail, 0, sizeof(trail));
            trail.kind = g_tool == SHAPE_TOOL_MARKER ? K_MARKER : K_FREE;
            trail.color = g_tool == SHAPE_TOOL_MARKER ? g_marker_color : g_color;
            trail.width = g_tool == SHAPE_TOOL_MARKER ? g_marker_width : g_width;
            POINT points[MAX_FREE_POINTS];
            trail.count = SimplifyPoints(g_trail, g_trail_count, 1.0, points, MAX_FREE_POINTS);
            trail.points = points;
            DrawOne(g, &trail, dy);
        }
        GdipDeleteGraphics(g);
    }
    for (Shape *s = set ? set->first : NULL; s; s = s->next) {
        if (s->kind == K_PICTURE && !s->behind && s->frames > 1) {
            SetTimer(editor, ANIM_TIMER, 30, NULL);
            break;
        }
    }
    if (release) ReleaseDC(editor, dc);
}

/* ---- text wrapping ----
 * Square and Top and bottom move the text itself: the paragraphs beside or under the shape get an
 * indent or some space before them. What was applied is remembered (and saved) so it can be taken
 * away exactly again, without touching indents the writer set. */
#define WRAP_TIMER 0x5A57

static int TwipsFromPixels(HWND editor, int px)
{
    HDC dc = GetDC(editor);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc) ReleaseDC(editor, dc);
    return MulDiv(px, 1440, dpi > 0 ? dpi : 96);
}

typedef struct {
    LONG cp;     /* first character of the paragraph */
    LONG top;    /* page y of its first line */
} WrapPara;

/* The first line of every paragraph, with its place on the page. */
static int ListParagraphs(HWND editor, WrapPara *out, int capacity, int scroll_y)
{
    int lines = (int)SendMessageW(editor, EM_GETLINECOUNT, 0, 0);
    int count = 0;
    for (int line = 0; line < lines && count < capacity; ++line) {
        LONG cp = (LONG)SendMessageW(editor, EM_LINEINDEX, (WPARAM)line, 0);
        if (cp < 0) break;
        BOOL starts = cp == 0;
        if (!starts) {
            WCHAR before[2] = { 0 };
            TEXTRANGEW range = { { cp - 1, cp }, before };
            SendMessageW(editor, EM_GETTEXTRANGE, 0, (LPARAM)&range);
            starts = before[0] == L'\r' || before[0] == L'\n';
        }
        if (!starts) continue;
        POINTL at = { 0, 0 };
        SendMessageW(editor, EM_POSFROMCHAR, (WPARAM)&at, cp);
        out[count].cp = cp;
        out[count].top = at.y + scroll_y;
        ++count;
    }
    return count;
}

static void GetParagraph(HWND editor, LONG cp, PARAFORMAT2 *pf)
{
    CHARRANGE at = { cp, cp };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&at);
    memset(pf, 0, sizeof(*pf));
    pf->cbSize = sizeof(*pf);
    SendMessageW(editor, EM_GETPARAFORMAT, 0, (LPARAM)pf);
}

/* ---- tight wrapping: where a shape really is, row by row ---- */
static void BuildMask(Shape *s)
{
    if (s->mask || s->kind != K_PICTURE) return;
    if (!s->image && s->name[0] && g_picture_dir[0]) {
        WCHAR path[MAX_PATH * 2];
        swprintf(path, _countof(path), L"%s\\%s", g_picture_dir, s->name);
        GdipLoadImageFromFile(path, &s->image);
        for (int i = 0; s->image && i < (s->rot & 3); ++i) GdipImageRotateFlip(s->image, 1);
    }
    if (!s->image) return;
    const int size = 96;
    HDC screen = GetDC(NULL);
    HDC memory = screen ? CreateCompatibleDC(screen) : NULL;
    DWORD *bits = NULL;
    HBITMAP bitmap = memory ? MakeDib(screen, size, size, &bits) : NULL;
    if (memory && bitmap && bits) {
        HGDIOBJ old = SelectObject(memory, bitmap);
        GpGraphics *g = NULL;
        if (GdipCreateFromHDC(memory, &g) == Ok && g) {
            GdipSetInterpolationMode(g, 7);
            LoadOverlay(s);
            DrawPictureImages(g, s, 0, 0, size, size);
            GdipDeleteGraphics(g);
            unsigned short *mask = (unsigned short *)calloc((size_t)size * 2, sizeof(unsigned short));
            if (mask) {
                for (int row = 0; row < size; ++row) {
                    int first = -1, last = -1;
                    for (int x = 0; x < size; ++x) {
                        if ((bits[row * size + x] >> 24) > 24) {
                            if (first < 0) first = x;
                            last = x;
                        }
                    }
                    if (first < 0) {
                        mask[row * 2] = 1;
                        mask[row * 2 + 1] = 0; /* nothing on this row */
                    } else {
                        mask[row * 2] = (unsigned short)(first * 1000 / size);
                        mask[row * 2 + 1] = (unsigned short)((last + 1) * 1000 / size);
                    }
                }
                s->mask = mask;
                s->mask_h = size;
            }
        }
        SelectObject(memory, old);
    }
    if (bitmap) DeleteObject(bitmap);
    if (memory) DeleteDC(memory);
    if (screen) ReleaseDC(NULL, screen);
}

static void SegmentAt(POINT a, POINT b, double y, double pad, double *l, double *r, BOOL *found)
{
    double lo = a.y < b.y ? a.y : b.y, hi = a.y < b.y ? b.y : a.y;
    if (y < lo - pad || y > hi + pad) return;
    double x0, x1;
    if (b.y == a.y) {
        x0 = a.x < b.x ? a.x : b.x;
        x1 = a.x < b.x ? b.x : a.x;
    } else {
        double yy = y < lo ? lo : y > hi ? hi : y;
        x0 = x1 = a.x + (b.x - a.x) * (yy - a.y) / (double)(b.y - a.y);
    }
    x0 -= pad;
    x1 += pad;
    if (!*found || x0 < *l) *l = x0;
    if (!*found || x1 > *r) *r = x1;
    *found = TRUE;
}

/* The part of row y (page coordinates) the shape covers. */
static BOOL RowSpan(Shape *s, double y, double *l, double *r)
{
    RECT b = BoxOf(s);
    double pad = s->width * 0.5 + 1.0;
    BOOL found = FALSE;
    switch (s->kind) {
    case K_RECT:
        if (y < b.top - pad || y > b.bottom + pad) return FALSE;
        *l = b.left - pad;
        *r = b.right + pad;
        return TRUE;
    case K_PICTURE: {
        if (y < b.top || y > b.bottom) return FALSE;
        BuildMask(s);
        if (s->mask && s->mask_h > 0) {
            double height = b.bottom - b.top;
            int row = height > 0 ? (int)((y - b.top) * s->mask_h / height) : 0;
            if (row < 0) row = 0;
            if (row >= s->mask_h) row = s->mask_h - 1;
            unsigned short ml = s->mask[row * 2], mr = s->mask[row * 2 + 1];
            if (ml > mr) return FALSE;
            *l = b.left + (b.right - b.left) * ml / 1000.0;
            *r = b.left + (b.right - b.left) * mr / 1000.0;
            return TRUE;
        }
        *l = b.left;
        *r = b.right;
        return TRUE;
    }
    case K_STEP:
    case K_ELLIPSE: {
        double rx = (b.right - b.left) / 2.0, ry = (b.bottom - b.top) / 2.0;
        double cx = b.left + rx, cy = b.top + ry;
        if (ry < 1) ry = 1;
        double dy = (y - cy) / ry;
        if (dy < -1.0 - pad / ry || dy > 1.0 + pad / ry) return FALSE;
        if (dy > 1.0) dy = 1.0;
        if (dy < -1.0) dy = -1.0;
        double half = rx * sqrt(1.0 - dy * dy) + pad;
        *l = cx - half;
        *r = cx + half;
        return TRUE;
    }
    case K_TRIANGLE:
        for (int i = 0; i < 3; ++i) SegmentAt(s->points[i], s->points[(i + 1) % 3], y, pad, l, r, &found);
        if (found) { /* the inside of the triangle is covered too, not only its edges */ }
        return found;
    default: {
        int n = s->count > MAX_FREE_POINTS ? MAX_FREE_POINTS : s->count;
        for (int i = 0; i + 1 < n; ++i) SegmentAt(s->points[i], s->points[i + 1], y, pad, l, r, &found);
        return found;
    }
    }
}

/* The part of the rows y0..y1 the shape covers. */
static BOOL BandSpan(Shape *s, double y0, double y1, double *l, double *r)
{
    if (y1 < y0) y1 = y0;
    double step = (y1 - y0) / 40.0;
    if (step < 2.0) step = 2.0;
    BOOL any = FALSE;
    for (double y = y0; y <= y1 + 0.001; y += step) {
        double rl, rr;
        if (RowSpan(s, y, &rl, &rr)) {
            if (!any || rl < *l) *l = rl;
            if (!any || rr > *r) *r = rr;
            any = TRUE;
        }
    }
    return any;
}

static void ClearApplied(HWND editor, Shape *s)
{
    if (!s->ap_left && !s->ap_right && !s->ap_space && s->tv_n == 0) return;
    DWORD mask = (DWORD)SendMessageW(editor, EM_SETEVENTMASK, 0, 0);
    CHARRANGE saved;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&saved);
    POINT scroll = { 0, 0 };
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    SendMessageW(editor, WM_SETREDRAW, FALSE, 0);
    static WrapPara paragraphs[512];
    int count = ListParagraphs(editor, paragraphs, 512, scroll.y);
    for (int i = 0; i < count; ++i) {
        PARAFORMAT2 pf;
        GetParagraph(editor, paragraphs[i].cp, &pf);
        PARAFORMAT2 change = { 0 };
        change.cbSize = sizeof(change);
        if (s->ap_left && pf.dxStartIndent == s->ap_left) {
            change.dwMask |= PFM_STARTINDENT;
            change.dxStartIndent = 0;
        }
        if (s->ap_right && pf.dxRightIndent == s->ap_right) {
            change.dwMask |= PFM_RIGHTINDENT;
            change.dxRightIndent = 0;
        }
        if (s->ap_space && pf.dySpaceBefore == s->ap_space) {
            change.dwMask |= PFM_SPACEBEFORE;
            change.dySpaceBefore = 0;
        }
        for (int k = 0; k < s->tv_n; ++k) {
            if (s->tv[k] > 0 && pf.dxStartIndent == s->tv[k]) {
                change.dwMask |= PFM_STARTINDENT;
                change.dxStartIndent = 0;
            } else if (s->tv[k] < 0 && pf.dxRightIndent == -s->tv[k]) {
                change.dwMask |= PFM_RIGHTINDENT;
                change.dxRightIndent = 0;
            }
        }
        if (change.dwMask) SendMessageW(editor, EM_SETPARAFORMAT, 0, (LPARAM)&change);
    }
    s->ap_left = s->ap_right = s->ap_space = 0;
    s->tv_n = 0;
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&saved);
    SendMessageW(editor, EM_SETSCROLLPOS, 0, (LPARAM)&scroll);
    SendMessageW(editor, WM_SETREDRAW, TRUE, 0);
    SendMessageW(editor, EM_SETEVENTMASK, 0, (LPARAM)mask);
    InvalidateRect(editor, NULL, FALSE);
}

static BOOL ApplyWrap(HWND editor, Shape *s)
{
    ClearApplied(editor, s);
    if (s->wrap < 2 || s->wrap > 4) return FALSE;
    RECT box = BoxOf(s);
    const int gap = 10;
    int top = box.top - 2, bottom = box.bottom + 2;
    RECT text_area;
    GetClientRect(editor, &text_area);
    SendMessageW(editor, EM_GETRECT, 0, (LPARAM)&text_area);
    int text_left = text_area.left, text_right = text_area.right;
    int mode = s->wrap;
    int right_room = text_right - box.right, left_room = box.left - text_left;
    BOOL text_on_right = right_room >= left_room;
    if ((mode == 2 || mode == 4) && (text_on_right ? right_room : left_room) < 110) mode = 3; /* no room beside it */

    DWORD mask = (DWORD)SendMessageW(editor, EM_SETEVENTMASK, 0, 0);
    CHARRANGE saved;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&saved);
    POINT scroll = { 0, 0 };
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    SendMessageW(editor, WM_SETREDRAW, FALSE, 0);
    static WrapPara paragraphs[512];
    int count = ListParagraphs(editor, paragraphs, 512, scroll.y);
    BOOL applied = FALSE;
    for (int i = 0; i < count; ++i) {
        LONG y = paragraphs[i].top;
        LONG next_y = i + 1 < count ? paragraphs[i + 1].top : y + 400;
        BOOL overlaps = y < bottom && next_y > top; /* the paragraph reaches into the shape's rows */
        if (!overlaps) continue;
        PARAFORMAT2 pf;
        GetParagraph(editor, paragraphs[i].cp, &pf);
        PARAFORMAT2 change = { 0 };
        change.cbSize = sizeof(change);
        if (mode == 4) {
            /* tight: each paragraph keeps clear of the outline in its own rows (a whole paragraph is as close
             * as the widest part of the outline beside it) */
            double l = 0, r = 0;
            double band_top = y > box.top ? (double)y : (double)box.top;
            double band_bottom = next_y < box.bottom ? (double)next_y : (double)box.bottom;
            if (BandSpan(s, band_top, band_bottom, &l, &r)) {
                int twips = TwipsFromPixels(editor, text_on_right ? (int)(r + gap) - text_left : text_right - (int)(l - gap));
                twips = (twips + 239) / 240 * 240; /* a few steps only, so they can be taken away again exactly */
                BOOL known = FALSE;
                int signed_value = text_on_right ? twips : -twips;
                for (int k = 0; k < s->tv_n; ++k) {
                    if (s->tv[k] == signed_value) known = TRUE;
                }
                if (!known && s->tv_n < 24) s->tv[s->tv_n++] = signed_value, known = TRUE;
                if (twips > 0 && known) {
                    if (text_on_right && pf.dxStartIndent == 0) {
                        change.dwMask = PFM_STARTINDENT;
                        change.dxStartIndent = twips;
                    } else if (!text_on_right && pf.dxRightIndent == 0) {
                        change.dwMask = PFM_RIGHTINDENT;
                        change.dxRightIndent = twips;
                    }
                }
            }
        } else if (mode == 2) {
            if (text_on_right && pf.dxStartIndent == 0) {
                int twips = TwipsFromPixels(editor, box.right + gap - text_left);
                if (twips < 1) twips = 1;
                change.dwMask = PFM_STARTINDENT;
                change.dxStartIndent = twips;
                s->ap_left = twips;
            } else if (!text_on_right && pf.dxRightIndent == 0) {
                int twips = TwipsFromPixels(editor, text_right - box.left + gap);
                if (twips < 1) twips = 1;
                change.dwMask = PFM_RIGHTINDENT;
                change.dxRightIndent = twips;
                s->ap_right = twips;
            }
        } else if (y >= top - 4 && y < bottom && pf.dySpaceBefore == 0 && !s->ap_space) {
            /* the first paragraph that starts beside the shape is pushed down below it */
            int twips = TwipsFromPixels(editor, (int)(bottom + gap - y));
            if (twips > 0) {
                change.dwMask = PFM_SPACEBEFORE;
                change.dySpaceBefore = (SHORT)twips;
                s->ap_space = twips;
            }
        }
        if (change.dwMask) {
            SendMessageW(editor, EM_SETPARAFORMAT, 0, (LPARAM)&change);
            applied = TRUE;
        }
    }
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&saved);
    SendMessageW(editor, EM_SETSCROLLPOS, 0, (LPARAM)&scroll);
    SendMessageW(editor, WM_SETREDRAW, TRUE, 0);
    SendMessageW(editor, EM_SETEVENTMASK, 0, (LPARAM)mask);
    InvalidateRect(editor, NULL, FALSE);
    return applied;
}

BOOL ShapesWrapApply(HWND editor, ShapeSet *set)
{
    if (!set) return FALSE;
    BOOL any = FALSE;
    for (Shape *s = set->first; s; s = s->next) {
        if (s->wrap || s->ap_left || s->ap_right || s->ap_space || s->tv_n) {
            if (ApplyWrap(editor, s)) any = TRUE;
        }
    }
    return any;
}

/* ---- the mouse ---- */
static POINT PagePoint(HWND editor, LPARAM lparam)
{
    POINT scroll = { 0, 0 };
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    POINT p = { (short)LOWORD(lparam), (short)HIWORD(lparam) + scroll.y };
    return p;
}

static void SaveGeometry(const Shape *s)
{
    int n = s->count > MAX_FREE_POINTS ? MAX_FREE_POINTS : s->count;
    memcpy(g_saved, s->points, sizeof(POINT) * (size_t)n);
    g_saved_box = BoxOf(s);
}

static void ScaleTo(Shape *s, RECT now)
{
    double ow = g_saved_box.right - g_saved_box.left, oh = g_saved_box.bottom - g_saved_box.top;
    double nw = now.right - now.left, nh = now.bottom - now.top;
    for (int i = 0; i < s->count && i < MAX_FREE_POINTS; ++i) {
        s->points[i].x = now.left + (int)(ow > 0 ? (g_saved[i].x - g_saved_box.left) * nw / ow : 0);
        s->points[i].y = now.top + (int)(oh > 0 ? (g_saved[i].y - g_saved_box.top) * nh / oh : 0);
    }
}

static void RemoveShape(ShapeSet *set, Shape *target)
{
    for (Shape **link = &set->first; *link; link = &(*link)->next) {
        if (*link == target) {
            *link = target->next;
            if (set->selected == target) set->selected = NULL;
            FreeShape(target);
            return;
        }
    }
}

/* Shift+click: add a shape to the picked ones, or take it out again. */
static void ToggleSelection(ShapeSet *set, Shape *hit)
{
    if (hit == set->selected) {
        set->selected = NULL;
        for (Shape *s = set->first; s; s = s->next) {
            if (s->extra) {
                set->selected = s;
                s->extra = FALSE;
                break;
            }
        }
    } else if (hit->extra) {
        hit->extra = FALSE;
    } else if (!set->selected) {
        set->selected = hit;
    } else {
        hit->extra = TRUE;
    }
    set->all = FALSE;
}

BOOL ShapesMessage(HWND editor, ShapeSet **setp, UINT message, WPARAM wparam, LPARAM lparam,
                   LRESULT *result, BOOL *changed)
{
    if (message == WM_TIMER && wparam == ANIM_TIMER) {
        AnimateShapes(editor, *setp);
        *result = 0;
        *changed = FALSE;
        return TRUE;
    }
    if (!setp) return FALSE;
    *result = 0;
    if (g_tool == SHAPE_TOOL_NONE) {
        /* Normal typing. A shape can still be picked: pointing at one shows the move cursor, and a
         * click on it selects it (and the Select tool takes over so it can be moved or resized). */
        ShapeSet *existing = *setp;
        if (!existing || !existing->first) return FALSE;
        if (message == WM_SETCURSOR && LOWORD(lparam) == HTCLIENT) {
            POINT cursor;
            GetCursorPos(&cursor);
            ScreenToClient(editor, &cursor);
            POINT scroll = { 0, 0 };
            SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
            POINT page = { cursor.x, cursor.y + scroll.y };
            Shape *under = ShapeAtText(editor, existing, page);
            if (under && under->kind != K_MARKER) {
                SetCursor(LoadCursorW(NULL, IDC_SIZEALL));
                *result = TRUE;
                return TRUE;
            }
            return FALSE;
        }
        if (message == WM_LBUTTONDOWN) {
            POINT page = PagePoint(editor, lparam);
            Shape *hit = ShapeAtText(editor, existing, page);
            if (hit && hit->kind == K_MARKER) hit = NULL; /* marked words are still words: Select picks a stroke */
            if (!hit) {
                if (existing->selected || existing->all || HasExtras(existing)) {
                    ClearExtras(existing);
                    existing->selected = NULL;
                    existing->all = FALSE;
                    InvalidateRect(editor, NULL, FALSE);
                }
                return FALSE;
            }
            g_tool = SHAPE_TOOL_SELECT;
            if ((GetKeyState(VK_SHIFT) & 0x8000) && existing->selected) {
                ToggleSelection(existing, hit);
                InvalidateRect(editor, NULL, FALSE);
                return TRUE;
            }
            if (!IsPicked(existing, hit)) {
                ClearExtras(existing);
                existing->selected = hit;
            } else if (!existing->selected) {
                hit->extra = FALSE; /* the selected one is gone: this one takes its place */
                existing->selected = hit;
            }
            existing->all = FALSE;
            g_start = g_last = page;
            Remember(existing);
            g_drag = DRAG_MOVE;
            SaveGeometry(existing->selected);
            SetFocus(editor);
            SetCapture(editor);
            InvalidateRect(editor, NULL, FALSE);
            return TRUE;
        }
        return FALSE;
    }
    switch (message) {
    case WM_SETCURSOR:
        if (LOWORD(lparam) == HTCLIENT) {
            /* while a shape is being resized, turned or moved, the cursor stays the one for that */
            if (g_drag == DRAG_HANDLE && *setp && (*setp)->selected) {
                SetCursor(HandleCursor((*setp)->selected, g_handle));
                *result = TRUE;
                return TRUE;
            }
            if (g_drag == DRAG_ROTATE) {
                SetCursor(RotateCursor());
                *result = TRUE;
                return TRUE;
            }
            if (g_drag == DRAG_MOVE) {
                SetCursor(LoadCursorW(NULL, IDC_SIZEALL));
                *result = TRUE;
                return TRUE;
            }
            if (g_tool == SHAPE_TOOL_SELECT) {
                /* the move cursor only over a shape or a handle; elsewhere the normal text cursor */
                POINT cursor;
                GetCursorPos(&cursor);
                ScreenToClient(editor, &cursor);
                POINT scroll = { 0, 0 };
                SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
                POINT page = { cursor.x, cursor.y + scroll.y };
                ShapeSet *current = *setp;
                if (current && current->selected && HitRotateHandle(current->selected, page)) {
                    SetCursor(RotateCursor());
                    *result = TRUE;
                    return TRUE;
                }
                int over = current && current->selected ? HitHandle(current->selected, page) : -1;
                if (over >= 0) {
                    SetCursor(HandleCursor(current->selected, over)); /* the arrows show which way it resizes */
                    *result = TRUE;
                    return TRUE;
                }
                if (current && ShapeAt(current, page)) {
                    SetCursor(LoadCursorW(NULL, IDC_SIZEALL));
                    *result = TRUE;
                    return TRUE;
                }
                return FALSE;
            }
            SetCursor(LoadCursorW(NULL, IDC_CROSS));
            *result = TRUE;
            return TRUE;
        }
        return FALSE;
    case WM_LBUTTONDOWN: {
        SetFocus(editor);
        if (!*setp) *setp = (ShapeSet *)calloc(1, sizeof(ShapeSet));
        ShapeSet *set = *setp;
        if (!set) return TRUE;
        POINT p = PagePoint(editor, lparam);
        g_start = g_last = p;
        if (g_tool == SHAPE_TOOL_SELECT) {
            if (set->selected && !HasExtras(set) && HitRotateHandle(set->selected, p)) {
                Remember(set);
                g_drag = DRAG_ROTATE;
                set->selected->preview_angle = 0.0;
                SetCapture(editor);
                return TRUE;
            }
            if (set->selected && !HasExtras(set) && !(GetKeyState(VK_SHIFT) & 0x8000)) {
                int handle = HitHandle(set->selected, p);
                if (handle >= 0) {
                    Remember(set);
                    g_drag = DRAG_HANDLE;
                    g_handle = handle;
                    SaveGeometry(set->selected);
                    SetCapture(editor);
                    return TRUE;
                }
            }
            Shape *hit = ShapeAt(set, p);
            if (hit && (GetKeyState(VK_SHIFT) & 0x8000)) {
                ToggleSelection(set, hit);
                InvalidateRect(editor, NULL, FALSE);
                return TRUE;
            }
            if (!hit || !IsPicked(set, hit)) {
                ClearExtras(set);
                set->selected = hit;
            }
            if (hit) {
                Remember(set);
                g_drag = DRAG_MOVE;
                SaveGeometry(set->selected);
                SetCapture(editor);
                InvalidateRect(editor, NULL, FALSE);
                return TRUE;
            }
            /* empty space: drag a frame round shapes to pick them; a plain click is a click in the text */
            g_drag = DRAG_MARQUEE;
            SetCapture(editor);
            InvalidateRect(editor, NULL, FALSE);
            return TRUE;
        }
        if (g_tool == SHAPE_TOOL_STEP) {
            /* on a step: move it; elsewhere: a new step with the next number, which can be dragged straight away */
            Shape *hit = ShapeAt(set, p);
            Remember(set);
            ClearExtras(set);
            if (hit && hit->kind == K_STEP) {
                set->selected = hit;
            } else {
                int next = 0;
                for (Shape *s = set->first; s; s = s->next) {
                    if (s->kind == K_STEP && s->number > next) next = s->number;
                }
                Shape *step = NewShape(K_STEP, 2);
                if (!step) {
                    ForgetLast(set);
                    return TRUE;
                }
                int size = 20 + g_width * 3;
                step->number = next + 1;
                step->points[0].x = p.x - size / 2;
                step->points[0].y = p.y - size / 2;
                if (step->points[0].x < 2) step->points[0].x = 2;
                if (step->points[0].y < 0) step->points[0].y = 0;
                step->points[1].x = step->points[0].x + size;
                step->points[1].y = step->points[0].y + size;
                AddShape(set, step);
                AttachShape(editor, step);
                set->selected = step;
                *changed = TRUE;
            }
            set->all = FALSE;
            g_drag = DRAG_MOVE;
            SaveGeometry(set->selected);
            SetCapture(editor);
            InvalidateRect(editor, NULL, FALSE);
            return TRUE;
        }
        set->selected = NULL;
        ClearExtras(set);
        if (g_tool == SHAPE_TOOL_PEN || g_tool == SHAPE_TOOL_MARKER) {
            g_drag = DRAG_PEN;
            g_trail_count = 1;
            g_trail[0] = p;
        } else {
            int kind = g_tool == SHAPE_TOOL_LINE ? K_LINE : g_tool == SHAPE_TOOL_ARROW ? K_ARROW
                       : g_tool == SHAPE_TOOL_RECT ? K_RECT : g_tool == SHAPE_TOOL_TRIANGLE ? K_TRIANGLE
                       : K_ELLIPSE;
            g_work = NewShape(kind, kind == K_TRIANGLE ? 3 : 2);
            if (g_work) SetFromDrag(g_work, p, p);
            g_drag = DRAG_CREATE;
        }
        SetCapture(editor);
        return TRUE;
    }
    case WM_MOUSEMOVE: {
        if (g_drag == DRAG_NONE) return FALSE;
        ShapeSet *set = *setp;
        POINT p = PagePoint(editor, lparam);
        RECT room;
        GetClientRect(editor, &room);
        SendMessageW(editor, EM_GETRECT, 0, (LPARAM)&room);
        LONG limit = room.right > 40 ? room.right : 40;
        if (p.x < 0) p.x = 0;
        if (p.x > limit) p.x = limit;
        if (g_drag == DRAG_CREATE && g_work) {
            SetFromDrag(g_work, g_start, p);
        } else if (g_drag == DRAG_PEN) {
            if (g_trail_count < 2000 && Dist(g_trail[g_trail_count - 1], p) >= 2.0) g_trail[g_trail_count++] = p;
        } else if (g_drag == DRAG_MOVE && set && set->selected && HasExtras(set)) {
            /* several shapes together: each step moves them all by the same amount */
            RECT total = { 0, 0, 0, 0 };
            BOOL first = TRUE;
            for (Shape *s = set->first; s; s = s->next) {
                if (!IsPicked(set, s)) continue;
                RECT b = BoxOf(s);
                if (first) total = b;
                else {
                    if (b.left < total.left) total.left = b.left;
                    if (b.top < total.top) total.top = b.top;
                    if (b.right > total.right) total.right = b.right;
                    if (b.bottom > total.bottom) total.bottom = b.bottom;
                }
                first = FALSE;
            }
            LONG dx = p.x - g_last.x, dy = p.y - g_last.y;
            if (total.right + dx > limit) dx = limit - total.right;
            if (total.left + dx < 0) dx = -total.left;
            for (Shape *s = set->first; s; s = s->next) {
                if (!IsPicked(set, s)) continue;
                for (int i = 0; i < s->count && i < MAX_FREE_POINTS; ++i) {
                    s->points[i].x += dx;
                    s->points[i].y += dy;
                }
            }
            p.x = g_last.x + dx;
        } else if (g_drag == DRAG_MOVE && set && set->selected) {
            int n = set->selected->count > MAX_FREE_POINTS ? MAX_FREE_POINTS : set->selected->count;
            LONG dx = p.x - g_start.x;
            if (g_saved_box.right + dx > limit) dx = limit - g_saved_box.right; /* stay inside the note's width */
            if (g_saved_box.left + dx < 0) dx = -g_saved_box.left;
            for (int i = 0; i < n; ++i) {
                set->selected->points[i].x = g_saved[i].x + dx;
                set->selected->points[i].y = g_saved[i].y + (p.y - g_start.y);
            }
        } else if (g_drag == DRAG_ROTATE && set && set->selected) {
            Shape *s = set->selected;
            RECT box = BoxOf(s);
            double cx = (box.left + box.right) / 2.0, cy = (box.top + box.bottom) / 2.0;
            POINT unused;
            BOOL below = FALSE;
            RotateHandle(s, &unused, &below);
            double angle = atan2((double)p.x - cx, -((double)p.y - cy)) * 180.0 / 3.14159265358979323846;
            if (below) angle += angle > 0.0 ? -180.0 : 180.0; /* the handle started under the picture */
            if (GetKeyState(VK_SHIFT) & 0x8000) angle = floor(angle / 15.0 + 0.5) * 15.0; /* Shift: whole steps of 15 degrees */
            s->preview_angle = angle == 0.0 ? 0.0001 : angle;
        } else if (g_drag == DRAG_HANDLE && set && set->selected) {
            Shape *s = set->selected;
            if (s->kind == K_LINE || s->kind == K_ARROW) {
                s->points[g_handle] = p;
            } else {
                RECT old = g_saved_box, now = old;
                double ow = old.right - old.left, oh = old.bottom - old.top;
                if (ow < 1) ow = 1;
                if (oh < 1) oh = 1;
                if ((g_handle & 1) == 0) {
                    /* a corner: the opposite corner stays, and the proportions are kept */
                    LONG fx = (g_handle == 0 || g_handle == 6) ? old.right : old.left;
                    LONG fy = (g_handle == 0 || g_handle == 2) ? old.bottom : old.top;
                    double w = fabs((double)(p.x - fx)), h = fabs((double)(p.y - fy));
                    double scale = w / ow > h / oh ? w / ow : h / oh;
                    if (scale < 0.05) scale = 0.05;
                    LONG nw = (LONG)(ow * scale), nh = (LONG)(oh * scale);
                    BOOL grow_left = g_handle == 0 || g_handle == 6; /* the moving corner is on the left */
                    BOOL grow_up = g_handle == 0 || g_handle == 2;
                    now.left = grow_left ? fx - nw : fx;
                    now.right = grow_left ? fx : fx + nw;
                    now.top = grow_up ? fy - nh : fy;
                    now.bottom = grow_up ? fy : fy + nh;
                } else {
                    /* a side: only that side moves */
                    if (g_handle == 1) now.top = p.y;
                    else if (g_handle == 5) now.bottom = p.y;
                    else if (g_handle == 7) now.left = p.x;
                    else now.right = p.x;
                    if (now.left > now.right) { LONG t = now.left; now.left = now.right; now.right = t; }
                    if (now.top > now.bottom) { LONG t = now.top; now.top = now.bottom; now.bottom = t; }
                }
                if (s->kind == K_STEP) {
                    /* a step stays round, between 14 and 160 pixels across, around its middle for a side handle */
                    LONG side = now.right - now.left > now.bottom - now.top ? now.right - now.left : now.bottom - now.top;
                    if ((g_handle & 1) == 1) side = (g_handle == 1 || g_handle == 5) ? now.bottom - now.top : now.right - now.left;
                    if (side < 14) side = 14;
                    if (side > 160) side = 160;
                    LONG cx = (old.left + old.right) / 2, cy = (old.top + old.bottom) / 2;
                    if ((g_handle & 1) == 1) {
                        if (g_handle == 1 || g_handle == 5) { now.left = cx - side / 2; now.right = now.left + side; }
                        else { now.top = cy - side / 2; now.bottom = now.top + side; }
                        if (g_handle == 1) now.top = now.bottom - side;
                        if (g_handle == 5) now.bottom = now.top + side;
                        if (g_handle == 7) now.left = now.right - side;
                        if (g_handle == 3) now.right = now.left + side;
                    }
                }
                ScaleTo(s, now);
            }
        }
        g_last = p;
        InvalidateRect(editor, NULL, FALSE);
        return TRUE;
    }
    case WM_LBUTTONUP: {
        if (g_drag == DRAG_NONE) return FALSE;
        ShapeSet *set = *setp;
        int drag = g_drag;
        g_drag = DRAG_NONE; /* first: ReleaseCapture sends WM_CAPTURECHANGED, which must not cancel this */
        ReleaseCapture();
        if (drag == DRAG_CREATE && g_work) {
            Shape *s = g_work;
            g_work = NULL;
            RECT box = BoxOf(s);
            if (set && (box.right - box.left > 6 || box.bottom - box.top > 6)) {
                Remember(set);
                AddShape(set, s);
                AttachShape(editor, s);
                set->selected = s;
                g_tool = SHAPE_TOOL_SELECT; /* drawn: it can now be moved, and typing works again */
                *changed = TRUE;
            } else {
                FreeShape(s);
            }
        } else if (drag == DRAG_PEN && g_tool == SHAPE_TOOL_MARKER) {
            /* kept as drawn, and the marker stays in the hand for the next stroke */
            if (set && g_trail_count >= 2) {
                POINT points[MAX_FREE_POINTS];
                int n = 0;
                for (double loose = 1.0; loose < 200.0; loose *= 2.0) {
                    n = SimplifyPoints(g_trail, g_trail_count, loose, points, MAX_FREE_POINTS);
                    if (n < MAX_FREE_POINTS) break;
                }
                Shape *s = n >= 2 ? NewShape(K_MARKER, n) : NULL;
                if (s) {
                    memcpy(s->points, points, sizeof(POINT) * (size_t)n);
                    s->color = g_marker_color;
                    s->width = g_marker_width;
                    Remember(set);
                    AddShape(set, s);
                    AttachShape(editor, s);
                    *changed = TRUE;
                }
            }
            g_trail_count = 0;
        } else if (drag == DRAG_PEN) {
            if (set && g_trail_count >= 3) {
                Shape *s = Recognise(g_trail, g_trail_count);
                if (s) {
                    Remember(set);
                    AddShape(set, s);
                    AttachShape(editor, s);
                    set->selected = s;
                    g_tool = SHAPE_TOOL_SELECT;
                    *changed = TRUE;
                }
            }
            g_trail_count = 0;
        } else if (drag == DRAG_MARQUEE) {
            RECT frame = { g_start.x < g_last.x ? g_start.x : g_last.x, g_start.y < g_last.y ? g_start.y : g_last.y,
                           g_start.x < g_last.x ? g_last.x : g_start.x, g_start.y < g_last.y ? g_last.y : g_start.y };
            ClearExtras(set);
            if (set) set->selected = NULL;
            if (frame.right - frame.left < 4 && frame.bottom - frame.top < 4) {
                /* just a click: back to writing, with the caret where it was clicked */
                g_tool = SHAPE_TOOL_NONE;
                POINT at = { g_start.x, g_start.y };
                POINT scroll = { 0, 0 };
                SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
                at.y -= scroll.y;
                LRESULT cp = SendMessageW(editor, EM_CHARFROMPOS, 0, (LPARAM)&at);
                SendMessageW(editor, EM_SETSEL, (WPARAM)LOWORD(cp) | ((WPARAM)HIWORD(cp) << 16), (LPARAM)(LOWORD(cp) | ((LPARAM)HIWORD(cp) << 16)));
                SetFocus(editor);
            } else if (set) {
                for (Shape *s = set->first; s; s = s->next) {
                    RECT b = BoxOf(s), hit;
                    if (!IntersectRect(&hit, &b, &frame) &&
                        !(b.left <= frame.right && b.right >= frame.left && b.top <= frame.bottom && b.bottom >= frame.top)) {
                        continue;
                    }
                    if (!set->selected) set->selected = s;
                    else s->extra = TRUE;
                }
                if (!set->selected) g_tool = SHAPE_TOOL_NONE;
            }
        } else if (drag == DRAG_ROTATE) {
            Shape *s = set ? set->selected : NULL;
            if (s && s->kind == K_PICTURE) {
                double angle = s->preview_angle;
                s->preview_angle = 0.0;
                if (fabs(angle) >= 0.5 && g_picture_dir[0]) {
                    static unsigned turn_counter;
                    WCHAR name[40], source[MAX_PATH * 2], target[MAX_PATH * 2];
                    swprintf(name, _countof(name), L"pic%08lX%ur.png", (unsigned long)GetTickCount(), ++turn_counter);
                    swprintf(source, _countof(source), L"%s/%s", g_picture_dir, s->name);
                    swprintf(target, _countof(target), L"%s/%s", g_picture_dir, name);
                    int ow = 0, oh = 0, nw = 0, nh = 0;
                    if (PictureRotateFile(source, s->rot, angle, target, &ow, &oh, &nw, &nh) && ow > 0 && oh > 0) {
                        if (s->over[0]) {
                            WCHAR turned[40];
                            int a = 0, b = 0, c = 0, d = 0;
                            swprintf(turned, _countof(turned), L"pic%08lX%uv.png", (unsigned long)GetTickCount(), turn_counter);
                            swprintf(source, _countof(source), L"%s/%s", g_picture_dir, s->over);
                            WCHAR over_target[MAX_PATH * 2];
                            swprintf(over_target, _countof(over_target), L"%s/%s", g_picture_dir, turned);
                            BOOL ok = PictureRotateFile(source, s->rot, angle, over_target, &a, &b, &c, &d);
                            wcscpy_s(s->over, _countof(s->over), ok ? turned : L"");
                            if (s->over_image) GdipDisposeImage(s->over_image);
                            s->over_image = NULL;
                        }
                        RECT box = BoxOf(s);
                        double scale = (double)(box.right - box.left) / (double)ow;
                        if (scale <= 0.0) scale = 1.0;
                        LONG cx = (box.left + box.right) / 2, cy = (box.top + box.bottom) / 2;
                        LONG w = (LONG)(nw * scale), h = (LONG)(nh * scale);
                        s->points[0].x = cx - w / 2;
                        s->points[0].y = cy - h / 2;
                        s->points[1].x = s->points[0].x + w;
                        s->points[1].y = s->points[0].y + h;
                        if (s->points[0].x < 4) {
                            s->points[1].x += 4 - s->points[0].x;
                            s->points[0].x = 4;
                        }
                        if (s->points[0].y < 0) {
                            s->points[1].y -= s->points[0].y;
                            s->points[0].y = 0;
                        }
                        DropPictureCache(s);
                        if (s->image) GdipDisposeImage(s->image);
                        s->image = NULL;
                        free(s->mask);
                        s->mask = NULL;
                        s->mask_h = 0;
                        s->rot = 0;
                        s->proj[0] = L'\0';
                        wcscpy_s(s->name, _countof(s->name), name);
                        AttachShape(editor, s);
                        ApplyWrap(editor, s);
                        *changed = TRUE;
                    }
                }
            }
        } else if ((drag == DRAG_MOVE || drag == DRAG_HANDLE) && g_last.x == g_start.x && g_last.y == g_start.y) {
            /* a click that only selects: nothing moved, so nothing to wrap again, save or undo */
            if (set) ForgetLast(set);
        } else if (drag == DRAG_MOVE || drag == DRAG_HANDLE) {
            for (Shape *s = set ? set->first : NULL; s; s = s->next) {
                if (IsPicked(set, s)) AttachShape(editor, s);
            }
            *changed = TRUE;
        }
        InvalidateRect(editor, NULL, FALSE);
        return TRUE;
    }
    case WM_CAPTURECHANGED:
        if (g_drag != DRAG_NONE && (HWND)lparam != editor) {
            g_drag = DRAG_NONE;
            FreeShape(g_work);
            g_work = NULL;
            g_trail_count = 0;
        }
        return FALSE;
    case WM_LBUTTONDBLCLK:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
    case WM_CONTEXTMENU:
        if (g_tool == SHAPE_TOOL_SELECT && message != WM_LBUTTONDBLCLK) return FALSE; /* the right-click menu of the shape */
        return TRUE; /* nothing here while a drawing tool is on */
    case WM_CHAR:
        if (wparam >= 32) g_tool = SHAPE_TOOL_NONE; /* typing: back to writing, and the letter goes in */
        return FALSE;
    case WM_KEYDOWN:
        if (wparam == VK_DELETE && *setp && (*setp)->selected) {
            ShapesAction(*setp, SHAPE_ACTION_DELETE, editor);
            *changed = TRUE;
            InvalidateRect(editor, NULL, FALSE);
            return TRUE;
        }
        if (wparam == VK_ESCAPE) {
            if (*setp && (*setp)->selected) {
                (*setp)->selected = NULL;
                ClearExtras(*setp);
            } else {
                g_tool = SHAPE_TOOL_NONE;
            }
            InvalidateRect(editor, NULL, FALSE);
            return TRUE;
        }
        return FALSE;
    }
    return FALSE;
}

/* a quarter turn clockwise around the middle of the shape */
static void RotateShape(Shape *s)
{
    RECT box = BoxOf(s);
    LONG cx = (box.left + box.right) / 2, cy = (box.top + box.bottom) / 2;
    for (int i = 0; i < s->count && i < MAX_FREE_POINTS; ++i) {
        LONG dx = s->points[i].x - cx, dy = s->points[i].y - cy;
        s->points[i].x = cx - dy;
        s->points[i].y = cy + dx;
    }
    RECT now = BoxOf(s);
    if (now.left < 0) {
        for (int i = 0; i < s->count && i < MAX_FREE_POINTS; ++i) s->points[i].x -= now.left;
    }
    if (s->kind == K_PICTURE) {
        s->rot = (s->rot + 1) & 3;
        if (s->image) GdipImageRotateFlip(s->image, 1);
        if (s->over_image) GdipImageRotateFlip(s->over_image, 1);
        DropPictureCache(s);
        free(s->mask);
        s->mask = NULL;
        s->mask_h = 0;
    }
}

/* a picture or shape wider than the note: bring it inside, smaller if it has to be */
static void FitShape(Shape *s, LONG limit)
{
    RECT box = BoxOf(s);
    LONG width = box.right - box.left, room = limit - 8;
    if (room < 40) room = 40;
    if (width > room && width > 0 && s->kind != K_LINE && s->kind != K_ARROW) {
        double scale = (double)room / (double)width;
        for (int i = 0; i < s->count && i < MAX_FREE_POINTS; ++i) {
            s->points[i].x = box.left + (LONG)((s->points[i].x - box.left) * scale);
            s->points[i].y = box.top + (LONG)((s->points[i].y - box.top) * scale);
        }
        box = BoxOf(s);
    }
    LONG shift = 0;
    if (box.right > limit - 4) shift = (limit - 4) - box.right;
    if (box.left + shift < 4) shift = 4 - box.left;
    for (int i = 0; i < s->count && i < MAX_FREE_POINTS; ++i) s->points[i].x += shift;
}

/* The steps numbered 1, 2, 3... again in the order of their numbers (after one was deleted). */
void ShapesRenumberSteps(ShapeSet *set)
{
    if (!set) return;
    int assigned = 0;
    for (;;) { /* the lowest step not done yet gets the next number (kept above the range until the end) */
        Shape *lowest = NULL;
        for (Shape *s = set->first; s; s = s->next) {
            if (s->kind == K_STEP && s->number < 2000000 && (!lowest || s->number < lowest->number)) lowest = s;
        }
        if (!lowest) break;
        lowest->number = 2000000 + (++assigned);
    }
    for (Shape *s = set->first; s; s = s->next) {
        if (s->kind == K_STEP && s->number > 2000000) s->number -= 2000000;
    }
}

BOOL ShapesAction(ShapeSet *set, int action, HWND editor)
{
    if (!set || !(set->selected || (set->all && set->first))) return FALSE;
    Remember(set);
    if (action == SHAPE_ACTION_DELETE) {
        BOOL steps = FALSE;
        for (Shape *s = set->first; s;) {
            Shape *next = s->next;
            if (IsActed(set, s)) {
                if (s->kind == K_STEP) steps = TRUE;
                if (editor) ClearApplied(editor, s);
                RemoveShape(set, s);
            }
            s = next;
        }
        set->selected = NULL;
        set->all = FALSE;
        if (steps) ShapesRenumberSteps(set);
        return TRUE;
    }
    LONG limit = 4000;
    if (editor) {
        RECT room;
        GetClientRect(editor, &room);
        SendMessageW(editor, EM_GETRECT, 0, (LPARAM)&room);
        if (room.right > 40) limit = room.right;
    }
    Shape *lead = set->selected ? set->selected : set->first;
    BOOL new_fill = !lead->fill;
    int new_dash = (lead->dash + 1) % 3;
    for (Shape *s = set->first; s; s = s->next) {
        if (!IsActed(set, s)) continue;
        if (action == SHAPE_ACTION_BEHIND) { s->behind = TRUE; s->wrap = 0; }
        else if (action == SHAPE_ACTION_FRONT) { s->behind = FALSE; s->wrap = 0; }
        else if (action == SHAPE_ACTION_SQUARE) { s->behind = FALSE; s->wrap = 2; }
        else if (action == SHAPE_ACTION_TOPBOTTOM) { s->behind = FALSE; s->wrap = 3; }
        else if (action == SHAPE_ACTION_TIGHT) { s->behind = FALSE; s->wrap = 4; }
        else if (action == SHAPE_ACTION_FILL) s->fill = new_fill;
        else if (action == SHAPE_ACTION_DASH) s->dash = new_dash;
        else if (action == SHAPE_ACTION_ROTATE) RotateShape(s);
        else if (action == SHAPE_ACTION_FIT) FitShape(s, limit);
        if (editor && (action == SHAPE_ACTION_ROTATE || action == SHAPE_ACTION_FIT)) AttachShape(editor, s);
        if (editor) ApplyWrap(editor, s); /* takes the old wrapping away and applies the new one */
    }
    return TRUE;
}

BOOL ShapesSelectedPictureFile(ShapeSet *set, WCHAR *path, size_t capacity)
{
    Shape *s = set ? set->selected : NULL;
    if (!s || s->kind != K_PICTURE || !s->name[0] || !g_picture_dir[0]) return FALSE;
    return _snwprintf_s(path, capacity, _TRUNCATE, L"%s\\%s", g_picture_dir, s->name) > 0;
}

BOOL ShapesSelectedIsAnimated(ShapeSet *set)
{
    Shape *s = set ? set->selected : NULL;
    if (!s || s->kind != K_PICTURE || !s->name[0] || !g_picture_dir[0]) return FALSE;
    if (s->proj[0]) return TRUE;
    const WCHAR *dot = wcsrchr(s->name, L'.');
    if (!dot || _wcsicmp(dot, L".gif") != 0) return FALSE;
    WCHAR path[MAX_PATH * 2];
    swprintf(path, _countof(path), L"%s\\%s", g_picture_dir, s->name);
    return ShapesFileIsAnimated(path);
}

/* While a board is open the note may be locked (its shapes freed) or reloaded: the picture is found again
 * by its file name, or not at all. */
static Shape *PictureByName(ShapeSet *set, const WCHAR *name)
{
    for (Shape *s = set ? set->first : NULL; s; s = s->next) {
        if (s->kind == K_PICTURE && _wcsicmp(s->name, name) == 0) return s;
    }
    return NULL;
}

BOOL ShapesEditFrames(ShapeSet **setp, HWND editor)
{
    ShapeSet *set = setp ? *setp : NULL;
    Shape *s = set ? set->selected : NULL;
    if (!s || !ShapesSelectedIsAnimated(set)) return FALSE;
    static unsigned counter;
    WCHAR gif[40], project[40], source[MAX_PATH * 2], gif_path[MAX_PATH * 2], project_path[MAX_PATH * 2];
    unsigned long tick = (unsigned long)GetTickCount();
    swprintf(gif, _countof(gif), L"pic%08lX%uf.gif", tick, ++counter);
    swprintf(project, _countof(project), L"pic%08lX%uf.nfr", tick, counter);
    swprintf(source, _countof(source), L"%s\\%s", g_picture_dir, s->proj[0] ? s->proj : s->name);
    swprintf(gif_path, _countof(gif_path), L"%s\\%s", g_picture_dir, gif);
    swprintf(project_path, _countof(project_path), L"%s\\%s", g_picture_dir, project);
    HWND owner = editor ? GetAncestor(editor, GA_ROOT) : NULL;
    BOOL plain = FALSE;
    WCHAR was[40];
    wcscpy_s(was, _countof(was), s->name);
    if (!SketchEditFrames(owner, source, s->rot, gif_path, project_path, &plain)) return FALSE;
    set = editor && !IsWindow(editor) ? NULL : *setp;
    s = PictureByName(set, was);
    if (!s) {
        DeleteFileW(gif_path); /* drawn over a picture that is not there any more */
        DeleteFileW(project_path);
        return FALSE;
    }
    Remember(set);
    DropPictureCache(s);
    if (s->image) GdipDisposeImage(s->image);
    s->image = NULL;
    free(s->frame_end);
    s->frame_end = NULL;
    s->frames = s->frame = 0;
    free(s->mask);
    s->mask = NULL;
    s->mask_h = 0;
    wcscpy_s(s->name, _countof(s->name), gif);
    wcscpy_s(s->proj, _countof(s->proj), plain ? L"" : project);
    if (editor) {
        ApplyWrap(editor, s);
        InvalidateRect(editor, NULL, FALSE);
    }
    return TRUE;
}

BOOL ShapesEditPicture(ShapeSet **setp, HWND editor)
{
    ShapeSet *set = setp ? *setp : NULL;
    Shape *s = set ? set->selected : NULL;
    if (!s || s->kind != K_PICTURE || !s->name[0] || !g_picture_dir[0]) return FALSE;
    static unsigned counter;
    WCHAR name[40], source[MAX_PATH * 2], target[MAX_PATH * 2];
    swprintf(name, _countof(name), L"pic%08lX%ue.png", (unsigned long)GetTickCount(), ++counter);
    swprintf(source, _countof(source), L"%s\\%s", g_picture_dir, s->name);
    swprintf(target, _countof(target), L"%s\\%s", g_picture_dir, name);
    int old_w = 0, old_h = 0, new_w = 0, new_h = 0;
    HWND owner = editor ? GetAncestor(editor, GA_ROOT) : NULL;
    WCHAR was[40];
    wcscpy_s(was, _countof(was), s->name);
    const WCHAR *dot = wcsrchr(s->name, L'.');
    if (s->over[0] || (dot && _wcsicmp(dot, L".gif") == 0)) {
        /* a GIF keeps moving: what is drawn goes into a file of its own and is shown on top */
        WCHAR last[MAX_PATH * 2];
        swprintf(last, _countof(last), L"%s\\%s", g_picture_dir, s->over);
        BOOL empty = FALSE;
        if (!SketchEditOverlay(owner, source, s->rot, s->over[0] ? last : NULL, target, &empty)) return FALSE;
        set = editor && !IsWindow(editor) ? NULL : *setp;
        s = PictureByName(set, was);
        if (!s) {
            DeleteFileW(target);
            return FALSE;
        }
        Remember(set);
        if (s->over_image) GdipDisposeImage(s->over_image);
        s->over_image = NULL;
        wcscpy_s(s->over, _countof(s->over), empty ? L"" : name);
        DropPictureCache(s);
        free(s->mask);
        s->mask = NULL;
        s->mask_h = 0;
        if (editor) {
            ApplyWrap(editor, s);
            InvalidateRect(editor, NULL, FALSE);
        }
        return TRUE;
    }
    if (!SketchEditFile(owner, source, s->rot, target, &old_w, &old_h, &new_w, &new_h) || old_w <= 0 || old_h <= 0 ||
        new_w <= 0 || new_h <= 0) {
        return FALSE;
    }
    set = editor && !IsWindow(editor) ? NULL : *setp;
    s = PictureByName(set, was);
    if (!s) {
        DeleteFileW(target);
        return FALSE;
    }
    Remember(set);
    RECT box = BoxOf(s);
    double scale = (double)(box.right - box.left) / (double)old_w; /* keep the size the picture is shown at */
    if (scale <= 0.0) scale = 1.0;
    s->points[1].x = s->points[0].x + (LONG)(new_w * scale);
    s->points[1].y = s->points[0].y + (LONG)(new_h * scale);
    DropPictureCache(s);
    if (s->image) GdipDisposeImage(s->image);
    s->image = NULL;
    free(s->mask);
    s->mask = NULL;
    s->mask_h = 0;
    s->rot = 0; /* the quarter turns are inside the new file */
    wcscpy_s(s->name, _countof(s->name), name);
    if (editor) {
        AttachShape(editor, s);
        ApplyWrap(editor, s);
    }
    return TRUE;
}

void ShapesPlace(HWND editor, ShapeSet *set)
{
    for (Shape *s = set ? set->first : NULL; s; s = s->next) {
        if (s->unplaced) {
            TrackText(editor, set);
            return;
        }
    }
}

/* How far down the lowest shape reaches (page coordinates), 0 when there are none. */
int ShapesLowestBottom(ShapeSet *set)
{
    int lowest = 0;
    for (Shape *s = set ? set->first : NULL; s; s = s->next) {
        if (s->unplaced) continue; /* still in OneNote's own measure, not in pixels */
        RECT box = BoxOf(s);
        if (box.bottom > lowest) lowest = (int)box.bottom;
    }
    return lowest;
}

BOOL ShapesHasSelection(ShapeSet *set) { return set && (set->selected || (set->all && set->first)); }

BOOL ShapesStyleSelected(ShapeSet *set, COLORREF color, int width)
{
    if (!ShapesHasSelection(set)) return FALSE;
    Remember(set);
    for (Shape *s = set->first; s; s = s->next) {
        if (!IsActed(set, s)) continue;
        s->color = color;
        if (width > 0) s->width = width;
    }
    return TRUE;
}
BOOL ShapesAny(ShapeSet *set) { return set && set->first; }
BOOL ShapesPicked(ShapeSet *set) { return set && set->first && (set->all || set->selected); }

/* ---- select all, copy and paste ---- */
static UINT ClipFormat(void)
{
    static UINT format;
    if (!format) format = RegisterClipboardFormatW(L"Noted.Shapes");
    return format;
}

static void PutShapesOnClipboard(HWND editor, ShapeSet *set)
{
    if (!set || !set->first) return;
    if (!set->all && !set->selected) return;
    FILE *file = ScratchFile();
    if (!file) return;
    for (Shape *s = set->first; s; s = s->next) {
        if (!set->all && !IsPicked(set, s)) continue;
        ShapeSet one = { s, NULL, FALSE };
        Shape *saved_next = s->next;
        s->next = NULL;
        ShapesWrite(&one, file, "0000000000000000");
        s->next = saved_next;
    }
    long length = ftell(file);
    if (length > 0 && length < 4000000) {
        rewind(file);
        HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, (SIZE_T)length + 1);
        char *data = memory ? (char *)GlobalLock(memory) : NULL;
        if (data) {
            size_t got = fread(data, 1, (size_t)length, file);
            data[got] = '\0';
            GlobalUnlock(memory);
            if (OpenClipboard(editor)) {
                if (!SetClipboardData(ClipFormat(), memory)) GlobalFree(memory);
                CloseClipboard();
            } else {
                GlobalFree(memory);
            }
        } else if (memory) {
            GlobalFree(memory);
        }
    }
    CloseScratch(file);
}

static BOOL TakeShapesFromClipboard(HWND editor, ShapeSet **setp)
{
    if (!IsClipboardFormatAvailable(ClipFormat()) || !OpenClipboard(editor)) return FALSE;
    BOOL any = FALSE;
    HANDLE memory = GetClipboardData(ClipFormat());
    const char *data = memory ? (const char *)GlobalLock(memory) : NULL;
    if (data) {
        SIZE_T size = GlobalSize(memory);
        char *text = (char *)malloc(size + 1);
        if (text) {
            memcpy(text, data, size);
            text[size] = '\0';
            int had = 0;
            for (Shape *s = *setp ? (*setp)->first : NULL; s; s = s->next) ++had;
            for (char *line = strtok(text, "\r\n"); line; line = strtok(NULL, "\r\n")) {
                if (line[0] == 'S' && line[1] == '|' && strlen(line) > 19 && line[18] == '|') {
                    ShapesParse(setp, line + 19);
                    any = TRUE;
                }
            }
            /* The pasted ones (newest last) are not tied to the characters of the note they came from. */
            for (Shape *s = *setp ? (*setp)->first : NULL; s; s = s->next) {
                if (had > 0) {
                    --had;
                } else if (!s->unplaced) {
                    s->follows = FALSE;
                    s->anchor_cp = -1;
                }
            }
            free(text);
        }
        GlobalUnlock(memory);
    }
    CloseClipboard();
    return any;
}

void ShapesClipboardHook(HWND editor, ShapeSet **setp, UINT message, WPARAM wparam, LPARAM lparam,
                         BOOL after, BOOL *changed)
{
    if (!setp) return;
    ShapeSet *set = *setp;
    if (!after && (message == WM_KEYDOWN || message == WM_CHAR || message == WM_IME_CHAR ||
                   message == WM_PASTE || message == WM_CUT || message == WM_CLEAR ||
                   message == WM_UNDO || message == EM_UNDO || message == EM_REDO ||
                   message == EM_REPLACESEL)) {
        RetieBeforeEdit(editor, set);
    }
    if (message == WM_TIMER && wparam == WRAP_TIMER) {
        KillTimer(editor, WRAP_TIMER);
        if (set && ShapesWrapApply(editor, set)) *changed = TRUE;
        return;
    }
    if (set && set->first && (after ? (message == WM_PASTE || message == WM_CUT)
                                    : (message == WM_CHAR || (message == WM_KEYDOWN &&
                                                              (wparam == VK_DELETE || wparam == VK_BACK ||
                                                               wparam == VK_RETURN))))) {
        for (Shape *w = set->first; w; w = w->next) {
            if (w->wrap || w->ap_left || w->ap_right || w->ap_space || w->tv_n) {
                SetTimer(editor, WRAP_TIMER, 450, NULL); /* the text changed: wrap it again in a moment */
                break;
            }
        }
    }
    if (!after && set && (message == WM_CHAR || (message == WM_KEYDOWN && (wparam == VK_DELETE || wparam == VK_BACK ||
                                                                           wparam == VK_RETURN)))) {
        set->last_was_shape = FALSE;
    }
    if (!after) {
        if (message == EM_SETSEL && wparam == 0 && (int)lparam == -1) {
            if (set && set->first) {
                set->all = TRUE;
                InvalidateRect(editor, NULL, FALSE);
            }
        } else if (message == WM_KEYDOWN && wparam == 'A' && (GetKeyState(VK_CONTROL) & 0x8000)) {
            if (set && set->first) {
                set->all = TRUE;
                InvalidateRect(editor, NULL, FALSE);
            }
        } else if (set && set->all && (message == WM_LBUTTONDOWN || message == WM_CHAR)) {
            set->all = FALSE;
            InvalidateRect(editor, NULL, FALSE);
        }
        return;
    }
    if (message == WM_COPY || message == WM_CUT) {
        PutShapesOnClipboard(editor, set);
        if (message == WM_CUT && set && set->all) {
            Remember(set);
            while (set->first) {
                Shape *next = set->first->next;
                FreeShape(set->first);
                set->first = next;
            }
            set->selected = NULL;
            set->all = FALSE;
            *changed = TRUE;
            InvalidateRect(editor, NULL, FALSE);
        }
    } else if (message == WM_PASTE) {
        if (!*setp) *setp = (ShapeSet *)calloc(1, sizeof(ShapeSet));
        if (*setp) {
            Remember(*setp);
            if (TakeShapesFromClipboard(editor, setp)) {
                TrackText(editor, *setp);
                *changed = TRUE;
                InvalidateRect(editor, NULL, FALSE);
            } else {
                ForgetLast(*setp);
                (*setp)->last_was_shape = FALSE; /* a plain text paste */
            }
        }
    }
}

BOOL ShapesUndo(ShapeSet *set, BOOL redo, HWND editor)
{
    if (!set) return FALSE;
    if (!redo && !(set->last_was_shape && set->undo_count > 0)) return FALSE;
    if (redo && !(set->last_was_shape && set->redo_count > 0)) return FALSE;
    char *now = Snapshot(set);
    if (!now) return TRUE; /* nothing can be kept (disk full): do nothing, rather than undo the text instead */
    char **from = redo ? set->redo : set->undo;
    int *from_count = redo ? &set->redo_count : &set->undo_count;
    char **to = redo ? set->undo : set->redo;
    int *to_count = redo ? &set->undo_count : &set->redo_count;
    char *target = from[--(*from_count)];
    if (*to_count == UNDO_DEPTH) {
        free(to[0]);
        memmove(to, to + 1, sizeof(char *) * (UNDO_DEPTH - 1));
        --(*to_count);
    }
    to[(*to_count)++] = now;
    if (editor) {
        for (Shape *w = set->first; w; w = w->next) ClearApplied(editor, w);
    }
    ShapeSet *holder = set;
    RestoreSnapshot(&holder, target);
    free(target);
    if (editor) {
        for (Shape *w = set->first; w; w = w->next) {
            if (w->wrap) ApplyWrap(editor, w);
        }
        InvalidateRect(editor, NULL, FALSE);
    }
    return TRUE;
}

/* ---- saving ---- */
void ShapesWrite(ShapeSet *set, FILE *file, const char *tag)
{
    if (!set) return;
    for (Shape *s = set->first; s; s = s->next) {
        int n = s->count > MAX_FREE_POINTS ? MAX_FREE_POINTS : s->count;
        fprintf(file, "S|%s|%d|%u|%d|%d|%d", tag, s->kind, (unsigned)s->color, s->width,
                s->behind ? 1 : (s->wrap ? s->wrap : 0), n);
        for (int i = 0; i < n; ++i) fprintf(file, "|%d,%d", (int)s->points[i].x, (int)s->points[i].y);
        if (s->fill || s->dash || s->rot) fprintf(file, "|f:%d,%d,%d", s->fill ? 1 : 0, s->dash, s->rot);
        if (s->ap_left || s->ap_right || s->ap_space) {
            fprintf(file, "|w:%d,%d,%d", s->ap_left, s->ap_right, s->ap_space);
        }
        if (s->tv_n > 0) {
            fprintf(file, "|t:%d", s->tv_n);
            for (int i = 0; i < s->tv_n && i < 24; ++i) fprintf(file, ",%d", s->tv[i]);
        }
        if (s->anchor_cp >= 0) fprintf(file, "|n:%ld,%d", (long)s->anchor_cp, s->anchor_off);
        if (s->unplaced) fputs("|u", file);
        if (s->follows) fputs("|a", file);
        if (s->kind == K_STEP) fprintf(file, "|s:%d", s->number);
        if (s->kind == K_PICTURE) {
            char name[48];
            WideCharToMultiByte(CP_UTF8, 0, s->name, -1, name, (int)sizeof(name), NULL, NULL);
            fprintf(file, "|%s", name);
            if (s->over[0]) {
                WideCharToMultiByte(CP_UTF8, 0, s->over, -1, name, (int)sizeof(name), NULL, NULL);
                fprintf(file, "|%s", name);
            }
            if (s->proj[0]) {
                WideCharToMultiByte(CP_UTF8, 0, s->proj, -1, name, (int)sizeof(name), NULL, NULL);
                fprintf(file, "|%s", name);
            }
        }
        fputc('\n', file);
    }
}

void ShapesParse(ShapeSet **setp, const char *rest)
{
    int kind = 0, width = 0, behind = 0, n = 0;
    unsigned color = 0;
    int used = 0;
    if (sscanf(rest, "%d|%u|%d|%d|%d%n", &kind, &color, &width, &behind, &n, &used) < 5) return;
    if (kind < 0 || kind > K_MARKER || n < 1 || n > MAX_FREE_POINTS) return;
    if ((kind == K_TRIANGLE && n != 3) || ((kind == K_LINE || kind == K_ARROW || kind == K_RECT ||
                                            kind == K_ELLIPSE || kind == K_PICTURE || kind == K_STEP) && n != 2)) {
        return;
    }
    Shape *s = NewShape(kind, n);
    if (!s) return;
    s->color = (COLORREF)color;
    s->width = width < 1 ? 1 : width > (kind == K_MARKER ? 60 : 12) ? (kind == K_MARKER ? 60 : 12) : width;
    s->behind = behind == 1;
    s->wrap = behind >= 2 && behind <= 4 ? behind : 0;
    const char *p = rest + used;
    for (int i = 0; i < n; ++i) {
        int x = 0, y = 0, step = 0;
        if (*p != '|' || sscanf(p + 1, "%d,%d%n", &x, &y, &step) < 2) {
            FreeShape(s);
            return;
        }
        s->points[i].x = x;
        s->points[i].y = y;
        p += 1 + step;
    }
    if (p[0] == '|' && p[1] == 'f' && p[2] == ':') {
        int fill = 0, dash = 0, rot = 0, step = 0;
        if (sscanf(p + 3, "%d,%d,%d%n", &fill, &dash, &rot, &step) >= 3) {
            s->fill = fill != 0;
            s->dash = dash >= 0 && dash <= 2 ? dash : 0;
            s->rot = rot & 3;
            p += 3 + step;
        }
    }
    if (p[0] == '|' && p[1] == 'w' && p[2] == ':') {
        int l = 0, r = 0, sp = 0, step = 0;
        if (sscanf(p + 3, "%d,%d,%d%n", &l, &r, &sp, &step) >= 3) {
            s->ap_left = l;
            s->ap_right = r;
            s->ap_space = sp;
            p += 3 + step;
        }
    }
    if (p[0] == '|' && p[1] == 't' && p[2] == ':') {
        int count = 0, step = 0;
        if (sscanf(p + 3, "%d%n", &count, &step) >= 1 && count > 0 && count <= 24) {
            const char *q = p + 3 + step;
            int got = 0;
            for (; got < count && *q == ','; ++got) {
                int value = 0, used_chars = 0;
                if (sscanf(q + 1, "%d%n", &value, &used_chars) < 1) break;
                s->tv[got] = value;
                q += 1 + used_chars;
            }
            s->tv_n = got;
            p = q;
        }
    }
    if (p[0] == '|' && p[1] == 'n' && p[2] == ':') {
        long cp = 0;
        int off = 0, step = 0;
        if (sscanf(p + 3, "%ld,%d%n", &cp, &off, &step) >= 2 && cp >= 0) {
            s->anchor_cp = cp;
            s->anchor_off = off;
            p += 3 + step;
        }
    }
    if (p[0] == '|' && p[1] == 'u' && s->anchor_cp >= 0) {
        s->unplaced = TRUE;
        p += 2;
    }
    if (p[0] == '|' && p[1] == 'a' && s->anchor_cp >= 0) {
        s->follows = TRUE;
        p += 2;
    }
    if (kind == K_STEP) {
        int number = 1;
        if (p[0] == '|' && p[1] == 's' && p[2] == ':' && sscanf(p + 3, "%d", &number) == 1 && number > 0 && number < 100000) {
            s->number = number;
        } else {
            s->number = 1;
        }
    }
    if (kind == K_PICTURE) {
        if (*p == '|') {
            WCHAR name[40] = L"";
            MultiByteToWideChar(CP_UTF8, 0, p + 1, -1, name, (int)_countof(name));
            name[_countof(name) - 1] = L'\0';
            /* only a plain file name: no folders, nothing that could point elsewhere */
            for (WCHAR *c = name; *c; ++c) {
                if (!((*c >= L'0' && *c <= L'9') || (*c >= L'a' && *c <= L'z') || (*c >= L'A' && *c <= L'Z') ||
                      *c == L'.' || *c == L'_' || *c == L'-')) {
                    *c = L'\0';
                    break;
                }
            }
            wcscpy_s(s->name, _countof(s->name), name);
            for (const char *more = strchr(p + 1, '|'); more; more = strchr(more + 1, '|')) {
                WCHAR extra[40] = L"";
                for (int i = 0; i < 39; ++i) {
                    char c = more[1 + i];
                    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' ||
                          c == '_' || c == '-')) {
                        break;
                    }
                    extra[i] = (WCHAR)c;
                }
                const WCHAR *kind_of = wcsrchr(extra, L'.');
                if (kind_of && wcscmp(kind_of, L".png") == 0) wcscpy_s(s->over, _countof(s->over), extra);
                if (kind_of && wcscmp(kind_of, L".nfr") == 0) wcscpy_s(s->proj, _countof(s->proj), extra);
            }
        }
        if (!s->name[0]) {
            FreeShape(s);
            return;
        }
    }
    if (!*setp) *setp = (ShapeSet *)calloc(1, sizeof(ShapeSet));
    if (*setp) AddShape(*setp, s);
    else FreeShape(s);
}

/* ---- floating pictures ---- */
BOOL ShapesFileIsAnimated(const WCHAR *file)
{
    const WCHAR *dot = wcsrchr(file, L'.');
    if (!dot || _wcsicmp(dot, L".gif") != 0) return FALSE;
    GpImage *image = NULL;
    UINT count = 0;
    if (GdipLoadImageFromFile(file, &image) != Ok || !image) return FALSE;
    if (GdipImageGetFrameCount(image, &g_frame_time, &count) != Ok) count = 0;
    GdipDisposeImage(image);
    return count > 1;
}

BOOL ShapesAddPicture(HWND editor, ShapeSet **setp, const WCHAR *file)
{
    return ShapesAddPictureAt(editor, setp, file, -1, -1, 0, 0, 0);
}

BOOL ShapesAddPictureAt(HWND editor, ShapeSet **setp, const WCHAR *file, int at_x, int at_y, int at_width,
                        int at_height, int wrap)
{
    if (!setp || !file || !g_picture_dir[0]) return FALSE;
    CreateDirectoryW(g_picture_dir, NULL);
    const WCHAR *dot = wcsrchr(file, L'.');
    WCHAR extension[8] = L".png";
    if (dot && wcslen(dot) < 7) {
        wcscpy_s(extension, _countof(extension), dot);
        for (WCHAR *c = extension; *c; ++c) {
            if (!((*c >= L'0' && *c <= L'9') || (*c >= L'a' && *c <= L'z') || (*c >= L'A' && *c <= L'Z') || *c == L'.')) {
                wcscpy_s(extension, _countof(extension), L".png");
                break;
            }
        }
    }
    static unsigned counter;
    WCHAR name[40], target[MAX_PATH * 2];
    swprintf(name, _countof(name), L"pic%08lX%u%s", (unsigned long)GetTickCount(), ++counter, extension);
    swprintf(target, _countof(target), L"%s\\%s", g_picture_dir, name);
    if (!CopyFileW(file, target, FALSE)) return FALSE;
    GpImage *image = NULL;
    UINT w = 0, h = 0;
    if (GdipLoadImageFromFile(target, &image) != Ok || !image ||
        GdipGetImageWidth(image, &w) != Ok || GdipGetImageHeight(image, &h) != Ok || !w || !h) {
        if (image) GdipDisposeImage(image);
        DeleteFileW(target);
        return FALSE;
    }
    if (!*setp) *setp = (ShapeSet *)calloc(1, sizeof(ShapeSet));
    if (!*setp) {
        GdipDisposeImage(image);
        return FALSE;
    }
    Shape *s = NewShape(K_PICTURE, 2);
    if (!s) {
        GdipDisposeImage(image);
        return FALSE;
    }
    s->image = image;
    wcscpy_s(s->name, _countof(s->name), name);
    double width = w, height = h;
    RECT client;
    GetClientRect(editor, &client);
    double limit = client.right > 200 ? client.right * 0.6 : 300.0;
    if (width > limit) {
        height = height * limit / width;
        width = limit;
    }
    POINT scroll = { 0, 0 };
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    if (at_width > 8 && at_height > 8) {
        width = at_width;
        height = at_height;
    }
    int left = at_x >= 0 ? at_x : 24, top = at_y >= 0 ? at_y : scroll.y + 24;
    s->points[0].x = left;
    s->points[0].y = top;
    s->points[1].x = left + (LONG)width;
    s->points[1].y = top + (LONG)height;
    s->behind = FALSE;
    s->wrap = wrap >= 2 && wrap <= 4 ? wrap : 0;
    Remember(*setp);
    AddShape(*setp, s);
    AttachShape(editor, s);
    (*setp)->selected = s;
    (*setp)->all = FALSE;
    g_tool = SHAPE_TOOL_SELECT;
    if (s->wrap) ApplyWrap(editor, s);
    InvalidateRect(editor, NULL, FALSE);
    return TRUE;
}

/* ---- the shapes as text (kept with a version of the note) ---- */
char *ShapesSerialize(ShapeSet *set)
{
    if (!set || !set->first) return _strdup("");
    return Snapshot(set);
}

void ShapesLoadText(ShapeSet **setp, const char *text)
{
    if (!setp) return;
    if (!*setp) *setp = (ShapeSet *)calloc(1, sizeof(ShapeSet));
    if (!*setp) return;
    FreeAllShapes(*setp);
    (*setp)->tracked = FALSE; /* the shapes are tied to the text again */
    if (text && text[0]) RestoreSnapshot(setp, text);
}

void ShapesFree(ShapeSet **setp)
{
    if (!setp || !*setp) return;
    FreeAllShapes(*setp);
    free(*setp);
    *setp = NULL;
}

int ShapesSelectAt(HWND editor, ShapeSet **setp, POINT screen)
{
    ShapeSet *set = setp ? *setp : NULL;
    if (!set || !set->first) return 0;
    POINT client = screen;
    ScreenToClient(editor, &client);
    POINT scroll = { 0, 0 };
    SendMessageW(editor, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    POINT page = { client.x, client.y + scroll.y };
    Shape *hit = ShapeAtText(editor, set, page);
    if (!hit) return 0;
    if (!IsPicked(set, hit)) {
        ClearExtras(set);
        set->selected = hit;
    }
    set->all = FALSE;
    g_tool = SHAPE_TOOL_SELECT;
    InvalidateRect(editor, NULL, FALSE);
    return hit->kind == K_PICTURE ? 1 : 2;
}

int ShapesPictureNames(ShapeSet *set, WCHAR names[][40], int capacity)
{
    int count = 0;
    for (Shape *s = set ? set->first : NULL; s && count < capacity; s = s->next) {
        if (s->kind != K_PICTURE || !s->name[0]) continue;
        BOOL seen = FALSE;
        for (int i = 0; i < count; ++i) {
            if (_wcsicmp(names[i], s->name) == 0) seen = TRUE;
        }
        if (!seen) wcscpy_s(names[count++], 40, s->name);
        const WCHAR *extra[] = { s->over, s->proj };
        for (int e = 0; e < 2 && count < capacity; ++e) {
            if (!extra[e][0]) continue;
            seen = FALSE;
            for (int i = 0; i < count; ++i) {
                if (_wcsicmp(names[i], extra[e]) == 0) seen = TRUE;
            }
            if (!seen) wcscpy_s(names[count++], 40, extra[e]);
        }
    }
    return count;
}

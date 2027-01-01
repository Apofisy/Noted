/* The drawing board behind the ribbon's Draw tab, built like a paint program:
 *
 *  - the picture is a stack of layers, each a canvas-sized block of pixels (ARGB, not premultiplied), shared
 *    between the layer and the Undo history and copied only when one of them changes it (copy on write);
 *  - what is being drawn (a pen stroke, or a shape or text that can still be changed) is drawn into a
 *    separate "stroke" block and blended into the layer, so it shows exactly where it will end up and stays
 *    inside the picked area, if there is one;
 *  - a picked area (selection) is a mask; dragging it lifts its pixels into a floating piece with handles
 *    that moves, resizes and turns, and is put down again when you click outside it;
 *  - the screen shows a composite of the visible layers that is rebuilt only where something changed.
 *
 * The ribbon and panels are drawn with the Direct2D helpers of ribbon_draw (text, rounded boxes) and GDI+ (the
 * line icons, the canvas). */
#include "sketch.h"
#include "ribbon_draw.h"
#include "pixel_ops.h"
#include "shapes.h"

#include <windows.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <commdlg.h>
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <commctrl.h>
#include <wincodec.h>
#pragma comment(lib, "windowscodecs.lib")

#include <math.h>
#include <stdint.h>
#include <memory>
#include <string>
#include <vector>
#include "i18n.h"

using namespace Gdiplus;

namespace {

/* ---- Constants ---------------------------------------------------------------------------------------------- */
const wchar_t SKETCH_CLASS[] = L"NotedSketchWindow";
const wchar_t UI_FONT[] = L"Segoe UI";
const int TOOLBAR_H = 96;   /* the ribbon: groups of buttons in two rows, each group named underneath, like Paint */
const int ROW_A = 8, ROW_B = 42, BTN_H = 30;
const int FOOTER_H = 40;    /* the status bar */
const int PANEL_W = 214;    /* the layers panel on the right */
const int LAYER_ROW_H = 40;
const int UNDO_LIMIT = 50;
const int PADDING = 16;
const int BLANK_W = 800;
const int BLANK_H = 500;
const int MAX_SIDE = 6000;  /* the largest canvas side */
const int MAX_IMAGE_SIDE = 4000; /* a picture opened or pasted larger than this is shrunk */
const float ZOOM_MIN = 0.05f, ZOOM_MAX = 16.0f;
const float BRUSH_MIN = 1.0f, BRUSH_MAX = 100.0f;
const int HANDLE = 5;       /* half the size of a resize handle, screen pixels */
const UINT_PTR ANTS_TIMER = 1;

const COLORREF C_GROUND = RGB(238, 236, 242), C_BAR = RGB(250, 249, 252), C_BORDER = RGB(222, 217, 230);
const COLORREF C_TEXT = RGB(36, 36, 40), C_MUTED = RGB(112, 108, 120), C_HOVER = RGB(240, 231, 248);
const COLORREF C_SELECTED = RGB(234, 221, 246), C_SELECTED_EDGE = RGB(170, 120, 210), C_ACCENT = RGB(16, 92, 176);
const COLORREF C_DISABLED = RGB(170, 168, 176);

/* The palette (three rows of fourteen); the last entry is the colour made with "Edit colours". */
COLORREF kColors[43] = {
    RGB(0, 0, 0), RGB(127, 127, 127), RGB(136, 0, 21), RGB(237, 28, 36), RGB(255, 127, 39),
    RGB(255, 242, 0), RGB(34, 177, 76), RGB(0, 162, 232), RGB(63, 72, 204), RGB(163, 73, 164),
    RGB(236, 64, 150), RGB(64, 64, 64), RGB(0, 32, 96), RGB(34, 120, 60), RGB(255, 255, 255),
    RGB(195, 195, 195), RGB(185, 122, 87), RGB(255, 174, 201), RGB(255, 201, 14), RGB(239, 228, 176),
    RGB(181, 230, 29), RGB(153, 217, 234), RGB(112, 146, 190), RGB(200, 191, 231), RGB(255, 204, 170),
    RGB(222, 222, 222), RGB(120, 190, 255), RGB(170, 240, 200), RGB(110, 0, 0), RGB(190, 85, 0),
    RGB(128, 128, 0), RGB(0, 90, 40), RGB(0, 128, 128), RGB(16, 52, 140), RGB(110, 60, 200),
    RGB(112, 0, 100), RGB(90, 50, 20), RGB(45, 47, 53), RGB(255, 110, 100), RGB(214, 190, 140),
    RGB(0, 120, 215), RGB(255, 0, 200), RGB(90, 90, 200),
};
const wchar_t *const kColorNames[43] = {
    L"Black", L"Grey", L"Dark red", L"Red", L"Orange",
    L"Yellow", L"Green", L"Turquoise", L"Indigo", L"Purple",
    L"Pink", L"Dark grey", L"Navy", L"Forest green", L"White",
    L"Light grey", L"Brown", L"Rose", L"Gold", L"Light yellow",
    L"Lime", L"Light turquoise", L"Blue-grey", L"Lavender", L"Peach",
    L"Silver", L"Sky blue", L"Mint", L"Maroon", L"Burnt orange",
    L"Olive", L"Dark green", L"Teal", L"Dark blue", L"Violet",
    L"Plum", L"Dark brown", L"Charcoal", L"Coral", L"Sand",
    L"Azure", L"Magenta", L"Your colour",
};
const int PALETTE_COUNT = 42;

const wchar_t *const kPlaceShort[7] = { L"", L"In line", L"In line, centred", L"In front of text", L"Behind text",
                                        L"Text around it", L"Above and below" };
const wchar_t *const kPlaceLong[7] = { L"", L"In line with the text", L"In line, in the centre",
                                       L"Floating - in front of the text", L"Floating - behind the text",
                                       L"Floating - text around it", L"Floating - text above and below" };
/* Set while SketchEditPicture or SketchEditOverlay runs the board on a picture of the note. */
Bitmap *g_edit_source;
Bitmap *g_edit_layer;   /* the drawing made over the animated picture last time */
bool g_edit_overlay;    /* drawing over an animated picture */
bool g_edit_empty;
int g_last_placement = 1; /* remembered for the next drawing */
const int RECENT_COUNT = 5;
wchar_t g_colour_file[MAX_PATH];
COLORREF g_recent_colours[RECENT_COUNT];
int g_recent_used = 0;

/* The pictures on the buttons (drawn as line art, see DrawIcon). */
enum Icon {
    I_NONE, I_PASTE, I_CUT, I_COPY, I_SELECT, I_LASSO, I_WAND, I_CROP, I_RESIZE, I_ROTATE, I_FLIP,
    I_PEN, I_MARKER, I_ERASER, I_FILL, I_PICKER, I_TEXT, I_LINE, I_ARROW, I_BOX, I_RRECT, I_CIRCLE,
    I_TRIANGLE, I_DIAMOND, I_STAR, I_CALLOUT, I_STEP, I_UNDO, I_REDO, I_EYE, I_MORE,
};

enum ButtonKind {
    B_TOOL, B_CMD, B_COLOR, B_COLOR1, B_COLOR2, B_COLOR_EDIT, B_RECENT, B_SIZE, B_LAYER, B_LAYER_EYE, B_LAYER_CMD,
    B_ZOOM_OUT, B_ZOOM_IN, B_ZOOM_LABEL, B_PLACE, B_CANCEL, B_INSERT, B_PLAY, B_FILM, B_FRAME,
};

/* Commands of the ribbon (B_CMD). */
enum {
    C_PASTE, C_CUT, C_COPY, C_SELECT_ALL, C_INVERT, C_SELECT_NONE, C_SELECT_MORE, C_CROP, C_RESIZE, C_ROTATE,
    C_FLIP, C_OUTLINE, C_FILL, C_UNDO, C_REDO, C_FONT, C_BOLD, C_ITALIC, C_UNDERLINE, C_TEXT_BG, C_TOL_DOWN,
    C_TOL_VALUE, C_TOL_UP, C_WAND_MORE, C_COUNT
};

/* Buttons under the layers list. */
enum { LC_NEW, LC_COPY, LC_UP, LC_DOWN, LC_MERGE, LC_DELETE, LC_COUNT };
const wchar_t *const kLayerCmdText[LC_COUNT] = { L"New", L"Copy", L"Up", L"Down", L"Merge", L"Delete" };
const wchar_t *const kLayerCmdTip[LC_COUNT] = {
    L"New see-through layer above this one", L"Copy this layer", L"Move this layer up (in front)",
    L"Move this layer down (behind)", L"Merge this layer into the one below it", L"Delete this layer",
};

struct Button {
    ButtonKind kind;
    int index;
    RECT rect;
};

struct Group {
    int x0, x1;
    const wchar_t *text;
};

/* ---- The picture -------------------------------------------------------------------------------------------- */
typedef std::vector<uint32_t> Pixels;
typedef std::shared_ptr<Pixels> PixelsRef;

struct Layer {
    std::wstring name;
    bool visible = true;
    int opacity = 255;        /* 0..255 */
    bool background = false;  /* the paper: the eraser paints it white instead of see-through */
    PixelsRef px;             /* canvas-sized; shared with the Undo history until it changes */
};

/* Everything Undo and Redo bring back. */
struct DocState {
    std::vector<Layer> layers;
    int active = 0;
    int w = 0, h = 0;
    int step_next = 1;
};

/* A shape or text that is still being placed: it can be moved, resized and changed until it is finished. */
struct Pending {
    bool on = false;
    int tool = 0;
    PointF a, b;              /* the two corners (or the two ends of a line) */
    COLORREF line = 0, fill = 0;
    bool outline = true, filled = false;
    float width = 4;
};

/* A picked area lifted off its layer: it can be moved, resized and turned until it is put down. */
struct Floating {
    bool on = false;
    int layer = 0;
    int iw = 0, ih = 0;
    Pixels img;               /* the lifted pixels (the edge of the picked area already in their see-through-ness) */
    float x = 0, y = 0, w = 0, h = 0; /* where it goes (canvas coordinates), before turning */
    double angle = 0;         /* degrees clockwise about its middle */
};

enum Drag {
    D_NONE, D_STROKE, D_SHAPE_NEW, D_SHAPE_MOVE, D_SHAPE_HANDLE, D_RECT_SELECT, D_LASSO, D_WAND, D_FLOAT_MOVE,
    D_FLOAT_SCALE, D_FLOAT_ROTATE, D_CANVAS_SIZE, D_PAN, D_SIZE_SLIDER, D_TEXT_BOX,
};


/* ---- an animated GIF on the board --------------------------------------------------------------------------- */
/* The frames of a GIF held in memory, decoded one at a time. */
struct Anim {
    std::vector<BYTE> bytes;
    IStream *stream = nullptr;
    Bitmap *bmp = nullptr;
    int count = 1;
    int quarters = 0;
    std::vector<int> delay;

    Anim() = default;
    Anim(const Anim &) = delete;
    Anim &operator=(const Anim &) = delete;
    ~Anim()
    {
        delete bmp;
        if (stream) stream->Release();
    }
    bool Open(std::vector<BYTE> data, int turns)
    {
        bytes.swap(data);
        quarters = turns & 3;
        if (bytes.size() < 8) return false;
        stream = SHCreateMemStream(bytes.data(), (UINT)bytes.size());
        if (!stream) return false;
        bmp = Bitmap::FromStream(stream);
        if (!bmp || bmp->GetLastStatus() != Ok) return false;
        UINT n = bmp->GetFrameCount(&FrameDimensionTime);
        count = n < 1 ? 1 : (int)min(n, 5000u);
        delay.assign((size_t)count, 100);
        UINT size = bmp->GetPropertyItemSize(PropertyTagFrameDelay);
        if (size >= sizeof(PropertyItem)) {
            std::vector<BYTE> buffer(size);
            PropertyItem *item = reinterpret_cast<PropertyItem *>(buffer.data());
            if (bmp->GetPropertyItem(PropertyTagFrameDelay, size, item) == Ok)
                for (int i = 0; i < count && (ULONG)i < item->length / 4; ++i) {
                    int ms = (int)((const DWORD *)item->value)[i] * 10;
                    if (ms >= 20) delay[(size_t)i] = ms;
                }
        }
        return true;
    }
    /* frame `i` as pixels: as the file has it, or (`turned`) the way up the picture is shown in the note */
    bool Frame(int i, Pixels &px, int *w, int *h, bool turned);
};

/* Frame-by-frame editing: what each frame has drawn on it, and the strip of frames. */
struct Film {
    std::vector<std::vector<BYTE>> drawing; /* a PNG per frame, the way up it is shown; empty = nothing drawn */
    std::vector<Pixels> thumb;
    int cur = 0, first = 0, last = 0; /* the frame on the canvas, and the frames that can be edited */
    int scroll = 0;
    bool picking = false;  /* a long GIF: first choose which part to edit */
    bool selecting = false;
    int anchor = 0;
    int onion = 35;        /* how strongly the previous frame shows through, 0..90 % */
    bool sliding = false;
    int show = 0;          /* the frame on screen while playing */
    Pixels show_px;        /* its drawing */
    Pixels onion_px;       /* the previous frame's drawing */
    bool had_drawings = false;
};
const int STRIP_H = 150, THUMB_W = 96, THUMB_H = 64, THUMB_STEP = 104;
const int LONG_GIF = 150;
enum { FB_PLAY, FB_ONION, FB_NEXT, FB_ALL, FB_PART };

Anim *g_edit_anim;
Film *g_edit_film;

struct Sketch {
    Anim *anim = nullptr;     /* drawing over an animated GIF */
    Film *film = nullptr;     /* ... frame by frame */
    bool playing = false;
    int play_frame = 0;
    ULONGLONG next_frame_at = 0;
    HWND window = nullptr;
    HWND tooltip = nullptr;
    size_t tip_count = 0;
    /* document */
    int canvas_w = BLANK_W, canvas_h = BLANK_H;
    Pixels backdrop;          /* an animated picture being drawn over: shown under the layers, never part of them */
    std::vector<Layer> layers; /* bottom first */
    int active = 0;
    int layer_counter = 0;
    int step_next = 1;
    std::vector<DocState> undo, redo;
    bool changed = false;     /* anything done since the board opened (to ask before throwing it away) */
    bool markup = false;      /* opened on a picture from the clipboard */
    bool crop_export = true;  /* a blank board is cropped to what was drawn when it goes into the note */
    bool editing = false;     /* opened on a picture of the note, to change it in place */
    /* the screen picture of the layers */
    Pixels comp;
    bool comp_ok = false;
    /* tools */
    int tool = SKETCH_PEN;
    int prev_tool = SKETCH_PEN; /* the colour picker goes back to it */
    COLORREF c1 = RGB(0, 0, 0), c2 = RGB(255, 255, 255);
    int c1_index = 0, c2_index = 10;
    float size = 4.0f;
    bool shape_outline = true, shape_filled = false;
    int fill_tolerance = 12;
    LOGFONTW font = {};
    bool text_opaque = false;
    /* smart select */
    int tolerance = 20;
    bool connected = true, ignore_shading = false, respect_edges = false, soft_edges = true, sample_avg = true;
    int wand_x = -1, wand_y = -1, wand_mode = 0; /* the last click of smart select: changing the tolerance redoes it */
    std::vector<unsigned char> wand_before;
    bool wand_live = false;
    int slot = 0;             /* which colour the palette sets: 0 colour 1, 1 colour 2 */
    HBRUSH edit_brush = nullptr;
    DWORD layer_click_tick = 0;
    int layer_click_index = -1;
    /* the picked area: canvas-sized 0..255, empty when nothing is picked */
    std::vector<unsigned char> mask;
    RECT mask_box = { 0, 0, 0, 0 };
    std::vector<POINT> ants;  /* the outline of the picked area, as pairs of points (canvas pixel corners) */
    int ants_phase = 0;
    /* drawing in progress */
    Drag drag = D_NONE;
    bool right_button = false;
    Pixels stroke;            /* what is being drawn, canvas-sized, see-through around it */
    RECT stroke_box = { 0, 0, 0, 0 };
    PixelsRef stroke_base;    /* the active layer as it was before */
    bool stroke_erase = false;
    BYTE stroke_alpha = 255;  /* the marker is see-through */
    std::vector<PointF> pts;
    Pending pending;
    int pending_handle = -1;
    PointF drag_from_canvas;
    POINT drag_from = { 0, 0 };
    Pending pending_before;
    Floating flo;
    Floating flo_before;
    int flo_handle = -1;
    std::vector<POINT> lasso;
    POINT sel_a = { 0, 0 }, sel_b = { 0, 0 };
    int canvas_handle = 0;    /* 1 right edge, 2 bottom edge, 3 corner */
    int new_w = 0, new_h = 0;
    /* text */
    HWND edit = nullptr;
    HFONT edit_font = nullptr;
    RECT text_rect = { 0, 0, 0, 0 }; /* canvas coordinates */
    /* the view */
    float zoom = 1.0f;
    int pan_x = 0, pan_y = 0;
    bool centered = true;
    RECT canvas = { 0, 0, 0, 0 }; /* on screen */
    POINT mouse = { -1, -1 };
    bool mouse_in = false;
    /* the layers list */
    int layer_first = 0;
    int layer_seen_active = -1;
    HWND rename_edit = nullptr;
    int rename_index = -1;
    /* the window */
    std::vector<Button> buttons;
    std::vector<Group> groups;
    int hot = -1;
    bool tracking = false;
    bool space = false;
    int placement = 1;
    bool done = false;
    bool accepted = false;
    std::wstring hint;
    HDC back_dc = nullptr;
    HBITMAP back_bmp = nullptr;
    HGDIOBJ back_old = nullptr;
    int back_w = 0, back_h = 0;
    bool back_ok = false;

    Sketch() = default;
    Sketch(const Sketch &) = delete;
    Sketch &operator=(const Sketch &) = delete;
    ~Sketch()
    {
        if (back_dc) {
            SelectObject(back_dc, back_old);
            DeleteDC(back_dc);
        }
        if (back_bmp) DeleteObject(back_bmp);
        if (edit_font) DeleteObject(edit_font);
        if (edit_brush) DeleteObject(edit_brush);
    }
};

/* ---- Small helpers ------------------------------------------------------------------------------------------- */
inline Color ToColor(COLORREF c, BYTE a = 255) { return Color(a, GetRValue(c), GetGValue(c), GetBValue(c)); }
inline uint32_t ToArgb(COLORREF c, unsigned a = 255)
{
    return ((uint32_t)a << 24) | ((uint32_t)GetRValue(c) << 16) | ((uint32_t)GetGValue(c) << 8) | GetBValue(c);
}
inline COLORREF FromArgb(uint32_t p) { return RGB((p >> 16) & 255, (p >> 8) & 255, p & 255); }

inline RECT Union(const RECT &a, const RECT &b)
{
    if (IsRectEmpty(&a)) return b;
    if (IsRectEmpty(&b)) return a;
    RECT r;
    UnionRect(&r, &a, &b);
    return r;
}

inline RECT ClipToCanvas(const Sketch &k, RECT r)
{
    r.left = max(0L, r.left);
    r.top = max(0L, r.top);
    r.right = min((LONG)k.canvas_w, r.right);
    r.bottom = min((LONG)k.canvas_h, r.bottom);
    if (r.right <= r.left || r.bottom <= r.top) return RECT{ 0, 0, 0, 0 };
    return r;
}

/* A straight-alpha pixel `s` (colour) at coverage `a` (0..255) over `d`. */
inline uint32_t Blend(uint32_t d, uint32_t s, unsigned a)
{
    if (a == 0) return d;
    unsigned da = d >> 24;
    if (a >= 255 || da == 0) return (a << 24) | (s & 0xFFFFFFu);
    unsigned rest = da * (255 - a) / 255; /* how much of d still shows */
    unsigned oa = a + rest;
    unsigned r = (((s >> 16) & 255) * a + ((d >> 16) & 255) * rest) / oa;
    unsigned g = (((s >> 8) & 255) * a + ((d >> 8) & 255) * rest) / oa;
    unsigned b = ((s & 255) * a + (d & 255) * rest) / oa;
    return (oa << 24) | (r << 16) | (g << 8) | b;
}

/* GDI+ bitmaps that read and write straight into a block of pixels. */
struct Wrap {
    Bitmap bmp;
    Wrap(Pixels &px, int w, int h) : bmp(w, h, w * 4, PixelFormat32bppARGB, (BYTE *)px.data()) {}
    Wrap(const Pixels &px, int w, int h) : bmp(w, h, w * 4, PixelFormat32bppARGB, (BYTE *)const_cast<uint32_t *>(px.data())) {}
};

void Quality(Graphics &g)
{
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
}

/* Copy the pixels of a GDI+ bitmap into a block. */
bool ReadBitmap(Bitmap &b, Pixels &out, int *w, int *h)
{
    int bw = (int)b.GetWidth(), bh = (int)b.GetHeight();
    if (bw < 1 || bh < 1) return false;
    BitmapData data;
    Rect all(0, 0, bw, bh);
    if (b.LockBits(&all, ImageLockModeRead, PixelFormat32bppARGB, &data) != Ok) return false;
    out.assign((size_t)bw * bh, 0);
    for (int y = 0; y < bh; ++y) memcpy(&out[(size_t)y * bw], (char *)data.Scan0 + (ptrdiff_t)y * data.Stride, (size_t)bw * 4);
    b.UnlockBits(&data);
    *w = bw;
    *h = bh;
    return true;
}

/* A picture scaled to w x h (high quality). */
Pixels Scaled(const Pixels &src, int sw, int sh, int w, int h)
{
    Pixels out((size_t)w * h, 0);
    if (sw == w && sh == h) return src;
    Wrap s(src, sw, sh), d(out, w, h);
    Graphics g(&d.bmp);
    g.SetCompositingMode(CompositingModeSourceCopy);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    ImageAttributes edge;
    edge.SetWrapMode(WrapModeTileFlipXY); /* no faded border */
    g.DrawImage(&s.bmp, Rect(0, 0, w, h), 0, 0, sw, sh, UnitPixel, &edge);
    return out;
}

/* Quarter turns (n clockwise) and mirrors of a block of pixels, exact. */
Pixels Turned(const Pixels &src, int w, int h, int n, int *nw, int *nh)
{
    n = ((n % 4) + 4) % 4;
    *nw = n % 2 ? h : w;
    *nh = n % 2 ? w : h;
    if (n == 0) return src;
    Pixels out((size_t)w * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            int tx = n == 1 ? h - 1 - y : n == 2 ? w - 1 - x : y;
            int ty = n == 1 ? x : n == 2 ? h - 1 - y : w - 1 - x;
            out[(size_t)ty * *nw + tx] = src[(size_t)y * w + x];
        }
    return out;
}

Pixels Mirrored(const Pixels &src, int w, int h, bool left_right)
{
    Pixels out((size_t)w * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            out[(size_t)y * w + x] = left_right ? src[(size_t)y * w + (w - 1 - x)] : src[(size_t)(h - 1 - y) * w + x];
    return out;
}

bool PngEncoder(CLSID *clsid)
{
    UINT count = 0, size = 0;
    if (GetImageEncodersSize(&count, &size) != Ok || size == 0) return false;
    std::vector<BYTE> buffer(size);
    ImageCodecInfo *codecs = reinterpret_cast<ImageCodecInfo *>(buffer.data());
    if (GetImageEncoders(count, size, codecs) != Ok) return false;
    for (UINT i = 0; i < count; ++i) {
        if (wcscmp(codecs[i].MimeType, L"image/png") == 0) {
            *clsid = codecs[i].Clsid;
            return true;
        }
    }
    return false;
}

IStream *PngStream(Bitmap &b)
{
    CLSID png;
    IStream *stream = nullptr;
    if (!PngEncoder(&png) || CreateStreamOnHGlobal(nullptr, TRUE, &stream) != S_OK) return nullptr;
    if (b.Save(stream, &png, nullptr) != Ok) {
        stream->Release();
        return nullptr;
    }
    LARGE_INTEGER zero = {};
    stream->Seek(zero, STREAM_SEEK_SET, nullptr);
    return stream;
}

/* ---- Layers, the screen picture and Undo ----------------------------------------------------------------------- */
void Layout(Sketch &k);
void InvalidateCanvasRect(Sketch &k, RECT r);
void SetHint(Sketch &k, const wchar_t *text);
void CommitText(Sketch &k, bool keep);
void CommitAll(Sketch &k);
void StopPlaying(Sketch &k);
void StoreFrame(Sketch &k);
void LayoutAnim(Sketch &k, const RECT &client);
void PaintAnimButton(Sketch &k, const Button &b, bool hot);
void PaintAnimPicture(Sketch &k, Graphics &g, const Button &b);

Layer MakeLayer(const Sketch &k, const std::wstring &name, uint32_t fill)
{
    Layer l;
    l.name = name;
    l.px = std::make_shared<Pixels>((size_t)k.canvas_w * k.canvas_h, fill);
    return l;
}

/* The pixels of a layer, ready to be changed (copied first if Undo still shares them). */
Pixels &Mutable(Layer &l)
{
    if (l.px.use_count() > 1) l.px = std::make_shared<Pixels>(*l.px);
    return *l.px;
}

Layer &Active(Sketch &k)
{
    k.active = max(0, min(k.active, (int)k.layers.size() - 1));
    return k.layers[(size_t)k.active];
}

/* Rebuild the picture of all visible layers inside r (canvas coordinates). */
void Recomposite(Sketch &k, RECT r)
{
    size_t n = (size_t)k.canvas_w * k.canvas_h;
    if (k.comp.size() != n || !k.comp_ok) {
        k.comp.assign(n, 0);
        r = RECT{ 0, 0, k.canvas_w, k.canvas_h };
        k.comp_ok = true;
    }
    r = ClipToCanvas(k, r);
    for (int y = r.top; y < r.bottom; ++y) {
        uint32_t *out = &k.comp[(size_t)y * k.canvas_w];
        for (int x = r.left; x < r.right; ++x) out[x] = 0;
        for (const Layer &l : k.layers) {
            if (!l.visible || l.opacity <= 0 || !l.px) continue;
            const uint32_t *in = &(*l.px)[(size_t)y * k.canvas_w];
            for (int x = r.left; x < r.right; ++x) {
                uint32_t p = in[x];
                unsigned a = p >> 24;
                if (!a) continue;
                if (l.opacity < 255) a = a * (unsigned)l.opacity / 255;
                out[x] = Blend(out[x], p, a);
            }
        }
    }
}

/* Something changed inside r: the screen picture there is rebuilt and repainted. */
void Changed(Sketch &k, RECT r)
{
    r = ClipToCanvas(k, r);
    if (IsRectEmpty(&r)) return;
    Recomposite(k, r);
    InvalidateCanvasRect(k, r);
}

void ChangedAll(Sketch &k)
{
    k.comp_ok = false;
    Recomposite(k, RECT{ 0, 0, k.canvas_w, k.canvas_h });
    InvalidateRect(k.window, nullptr, FALSE);
}

DocState Snapshot(const Sketch &k)
{
    DocState s;
    s.layers = k.layers;
    s.active = k.active;
    s.w = k.canvas_w;
    s.h = k.canvas_h;
    s.step_next = k.step_next;
    return s;
}

void PushUndo(Sketch &k)
{
    k.undo.push_back(Snapshot(k));
    if (k.undo.size() > (size_t)UNDO_LIMIT) k.undo.erase(k.undo.begin());
    k.redo.clear();
    k.changed = true;
}

void DropLastUndo(Sketch &k)
{
    if (!k.undo.empty()) k.undo.pop_back();
}

void ClearMask(Sketch &k);
void SetMask(Sketch &k, std::vector<unsigned char> m);

void Restore(Sketch &k, const DocState &s)
{
    bool resized = s.w != k.canvas_w || s.h != k.canvas_h;
    k.layers = s.layers;
    k.active = s.active;
    k.canvas_w = s.w;
    k.canvas_h = s.h;
    k.step_next = s.step_next;
    if (resized) ClearMask(k);
    Layout(k);
    ChangedAll(k);
}

/* ---- The picked area ---------------------------------------------------------------------------------------- */
bool HasMask(const Sketch &k)
{
    return !k.mask.empty() && k.mask.size() == (size_t)k.canvas_w * k.canvas_h && !IsRectEmpty(&k.mask_box);
}

inline unsigned MaskAt(const Sketch &k, int x, int y)
{
    if (k.mask.empty()) return 255;
    if (x < 0 || y < 0 || x >= k.canvas_w || y >= k.canvas_h) return 0;
    return k.mask[(size_t)y * k.canvas_w + x];
}

/* The outline of the picked area for the "marching ants": the edges between picked and not picked pixels. */
void BuildAnts(Sketch &k)
{
    k.ants.clear();
    if (!HasMask(k)) return;
    int w = k.canvas_w;
    auto in = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < k.canvas_w && y < k.canvas_h && k.mask[(size_t)y * w + x] >= 128;
    };
    RECT b = k.mask_box;
    for (int y = b.top; y <= b.bottom; ++y) { /* horizontal edges, joined into runs */
        int start = -1;
        for (int x = b.left; x <= b.right; ++x) {
            bool edge = x < b.right && in(x, y) != in(x, y - 1);
            if (edge && start < 0) start = x;
            if (!edge && start >= 0) {
                k.ants.push_back(POINT{ start, y });
                k.ants.push_back(POINT{ x, y });
                start = -1;
            }
        }
    }
    for (int x = b.left; x <= b.right; ++x) { /* vertical edges */
        int start = -1;
        for (int y = b.top; y <= b.bottom; ++y) {
            bool edge = y < b.bottom && in(x, y) != in(x - 1, y);
            if (edge && start < 0) start = y;
            if (!edge && start >= 0) {
                k.ants.push_back(POINT{ x, start });
                k.ants.push_back(POINT{ x, y });
                start = -1;
            }
        }
    }
}

void SetMask(Sketch &k, std::vector<unsigned char> m)
{
    k.mask.swap(m);
    k.mask_box = RECT{ 0, 0, 0, 0 };
    if (k.mask.size() == (size_t)k.canvas_w * k.canvas_h) {
        int x0 = k.canvas_w, y0 = k.canvas_h, x1 = -1, y1 = -1;
        for (int y = 0; y < k.canvas_h; ++y) {
            const unsigned char *row = &k.mask[(size_t)y * k.canvas_w];
            for (int x = 0; x < k.canvas_w; ++x)
                if (row[x]) {
                    if (x < x0) x0 = x;
                    if (x > x1) x1 = x;
                    if (y < y0) y0 = y;
                    y1 = y;
                }
        }
        if (x1 >= 0) k.mask_box = RECT{ x0, y0, x1 + 1, y1 + 1 };
    }
    if (IsRectEmpty(&k.mask_box)) k.mask.clear();
    BuildAnts(k);
    if (k.window) InvalidateRect(k.window, nullptr, FALSE);
}

void ClearMask(Sketch &k)
{
    k.mask.clear();
    k.mask_box = RECT{ 0, 0, 0, 0 };
    k.ants.clear();
    if (k.window) InvalidateRect(k.window, nullptr, FALSE);
}

/* 0 replace, 1 add (Shift), 2 take away (Ctrl), 3 keep only the overlap (both): the keys of GIMP. */
int PickMode()
{
    bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0, ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    return shift && ctrl ? 3 : ctrl ? 2 : shift ? 1 : 0;
}

void CombineMask(Sketch &k, const std::vector<unsigned char> &picked, int mode)
{
    size_t n = (size_t)k.canvas_w * k.canvas_h;
    std::vector<unsigned char> m = k.mask.size() == n ? k.mask : std::vector<unsigned char>(n, 0);
    for (size_t i = 0; i < n; ++i) {
        unsigned char p = picked[i];
        if (mode == 0) m[i] = p;
        else if (mode == 1) m[i] = max(m[i], p);
        else if (mode == 2) m[i] = (unsigned char)(m[i] * (255 - p) / 255);
        else m[i] = (unsigned char)(m[i] * p / 255);
    }
    SetMask(k, std::move(m));
}

/* ---- Drawing into the stroke block ---------------------------------------------------------------------------- */
void EnsureStroke(Sketch &k)
{
    size_t n = (size_t)k.canvas_w * k.canvas_h;
    if (k.stroke.size() != n) k.stroke.assign(n, 0);
}

void ClearStrokeRect(Sketch &k, RECT r)
{
    r = ClipToCanvas(k, r);
    for (int y = r.top; y < r.bottom; ++y) memset(&k.stroke[(size_t)y * k.canvas_w + r.left], 0, (size_t)(r.right - r.left) * 4);
}

/* Start changing the active layer: Undo remembers it as it is, and what is drawn is blended over that. */
void BeginStroke(Sketch &k, bool erase, BYTE alpha)
{
    EnsureStroke(k);
    PushUndo(k);
    Layer &l = Active(k);
    l.visible = true;
    k.stroke_base = l.px;
    Mutable(l);
    k.stroke_erase = erase;
    k.stroke_alpha = alpha;
    k.stroke_box = RECT{ 0, 0, 0, 0 };
}

/* The active layer inside r = what it was, with the stroke blended in (inside the picked area only). */
void ApplyStroke(Sketch &k, RECT r)
{
    r = ClipToCanvas(k, r);
    if (IsRectEmpty(&r) || !k.stroke_base) return;
    Layer &l = Active(k);
    Pixels &out = *l.px;
    const Pixels &base = *k.stroke_base;
    bool masked = HasMask(k);
    for (int y = r.top; y < r.bottom; ++y) {
        size_t row = (size_t)y * k.canvas_w;
        for (int x = r.left; x < r.right; ++x) {
            size_t i = row + x;
            uint32_t s = k.stroke[i];
            unsigned a = (s >> 24) * k.stroke_alpha / 255;
            if (masked) a = a * k.mask[i] / 255;
            uint32_t b = base[i];
            if (!a) {
                out[i] = b;
            } else if (k.stroke_erase) {
                if (l.background) out[i] = Blend(b, 0xFFFFFFFFu, a);
                else out[i] = ((((b >> 24) * (255 - a)) / 255) << 24) | (b & 0xFFFFFFu);
            } else {
                out[i] = Blend(b, s, a);
            }
        }
    }
    Changed(k, r);
}

/* The stroke is finished: it stays in the layer. */
void EndStroke(Sketch &k)
{
    if (IsRectEmpty(&k.stroke_box)) { /* nothing was drawn: no Undo step, no copy */
        Active(k).px = k.stroke_base;
        DropLastUndo(k);
    }
    ClearStrokeRect(k, k.stroke_box);
    k.stroke_box = RECT{ 0, 0, 0, 0 };
    k.stroke_base.reset();
    if (k.window) InvalidateRect(k.window, nullptr, FALSE);
}

/* Throw the stroke away. */
void CancelStroke(Sketch &k)
{
    if (!k.stroke_base) return;
    RECT box = k.stroke_box;
    Active(k).px = k.stroke_base;
    DropLastUndo(k);
    ClearStrokeRect(k, box);
    k.stroke_box = RECT{ 0, 0, 0, 0 };
    k.stroke_base.reset();
    Changed(k, box);
}

RECT BoxOf(float x0, float y0, float x1, float y1, float pad)
{
    return RECT{ (LONG)floorf(min(x0, x1) - pad) - 1, (LONG)floorf(min(y0, y1) - pad) - 1,
                 (LONG)ceilf(max(x0, x1) + pad) + 2, (LONG)ceilf(max(y0, y1) + pad) + 2 };
}

/* ---- Shapes -------------------------------------------------------------------------------------------------- */
bool TwoPoint(int tool) { return tool == SKETCH_LINE || tool == SKETCH_ARROW; }
bool IsShape(int tool)
{
    return tool == SKETCH_LINE || tool == SKETCH_ARROW || tool == SKETCH_BOX || tool == SKETCH_RRECT ||
           tool == SKETCH_CIRCLE || tool == SKETCH_TRIANGLE || tool == SKETCH_DIAMOND || tool == SKETCH_STAR ||
           tool == SKETCH_CALLOUT;
}

void ShapePath(GraphicsPath &path, const Pending &p)
{
    float x0 = min(p.a.X, p.b.X), y0 = min(p.a.Y, p.b.Y), x1 = max(p.a.X, p.b.X), y1 = max(p.a.Y, p.b.Y);
    float w = max(1.0f, x1 - x0), h = max(1.0f, y1 - y0);
    switch (p.tool) {
    case SKETCH_BOX: path.AddRectangle(RectF(x0, y0, w, h)); break;
    case SKETCH_CIRCLE: path.AddEllipse(RectF(x0, y0, w, h)); break;
    case SKETCH_RRECT:
    case SKETCH_CALLOUT: {
        float body_h = p.tool == SKETCH_CALLOUT ? h * 0.78f : h;
        float r = min(min(w, body_h) / 4.0f, 24.0f);
        float d = 2 * r;
        path.StartFigure();
        path.AddArc(x0, y0, d, d, 180, 90);
        path.AddArc(x1 - d, y0, d, d, 270, 90);
        path.AddArc(x1 - d, y0 + body_h - d, d, d, 0, 90);
        if (p.tool == SKETCH_CALLOUT) { /* the tail of the speech bubble, down on the left */
            path.AddLine(x0 + w * 0.42f, y0 + body_h, x0 + w * 0.22f, y1);
            path.AddLine(x0 + w * 0.22f, y1, x0 + w * 0.26f, y0 + body_h);
        }
        path.AddArc(x0, y0 + body_h - d, d, d, 90, 90);
        path.CloseFigure();
        break;
    }
    case SKETCH_TRIANGLE: {
        PointF t[3] = { PointF(x0 + w / 2, y0), PointF(x1, y1), PointF(x0, y1) };
        path.AddPolygon(t, 3);
        break;
    }
    case SKETCH_DIAMOND: {
        PointF t[4] = { PointF(x0 + w / 2, y0), PointF(x1, y0 + h / 2), PointF(x0 + w / 2, y1), PointF(x0, y0 + h / 2) };
        path.AddPolygon(t, 4);
        break;
    }
    case SKETCH_STAR: {
        PointF t[10];
        for (int i = 0; i < 10; ++i) {
            double a = -3.14159265358979 / 2 + i * 3.14159265358979 / 5;
            float r = i % 2 ? 0.40f : 0.5f;
            t[i] = PointF(x0 + w / 2 + (float)cos(a) * w * r, y0 + h * 0.53f + (float)sin(a) * h * r * 1.06f);
        }
        path.AddPolygon(t, 10);
        break;
    }
    default: break;
    }
}

/* A shape into `g` (canvas coordinates). */
void DrawShape(Graphics &g, const Pending &p)
{
    if (TwoPoint(p.tool)) {
        Pen pen(ToColor(p.line), p.width);
        pen.SetStartCap(LineCapRound);
        pen.SetEndCap(LineCapRound);
        PointF a = p.a, b = p.b;
        if (p.tool == SKETCH_ARROW) {
            float dx = b.X - a.X, dy = b.Y - a.Y, len = sqrtf(dx * dx + dy * dy);
            if (len > 0.5f) {
                float head = max(12.0f, p.width * 3.2f), ux = dx / len, uy = dy / len;
                head = min(head, len);
                PointF base(b.X - ux * head, b.Y - uy * head);
                PointF tri[3] = { b, PointF(base.X - uy * head * 0.55f, base.Y + ux * head * 0.55f),
                                  PointF(base.X + uy * head * 0.55f, base.Y - ux * head * 0.55f) };
                SolidBrush brush(ToColor(p.line));
                g.FillPolygon(&brush, tri, 3);
                b = PointF(b.X - ux * head * 0.8f, b.Y - uy * head * 0.8f);
            }
        }
        g.DrawLine(&pen, a, b);
        return;
    }
    GraphicsPath path;
    ShapePath(path, p);
    if (p.filled) {
        SolidBrush brush(ToColor(p.fill));
        g.FillPath(&brush, &path);
    }
    if (p.outline || !p.filled) {
        Pen pen(ToColor(p.line), p.width);
        pen.SetLineJoin(LineJoinRound);
        g.DrawPath(&pen, &path);
    }
}

RECT PendingBox(const Pending &p)
{
    float pad = p.width / 2 + (p.tool == SKETCH_ARROW ? max(12.0f, p.width * 3.2f) : 0.0f) + 2;
    return BoxOf(p.a.X, p.a.Y, p.b.X, p.b.Y, pad);
}

/* Draw the shape being placed again (it moved or changed) and show it in the layer. */
void RedrawPending(Sketch &k, RECT old_box)
{
    ClearStrokeRect(k, old_box);
    RECT box = ClipToCanvas(k, PendingBox(k.pending));
    {
        Wrap w(k.stroke, k.canvas_w, k.canvas_h);
        Graphics g(&w.bmp);
        Quality(g);
        DrawShape(g, k.pending);
    }
    k.stroke_box = box;
    ApplyStroke(k, Union(old_box, box));
}

void StartPending(Sketch &k, int tool, PointF at, bool right)
{
    BeginStroke(k, false, 255);
    k.pending = Pending();
    k.pending.on = true;
    k.pending.tool = tool;
    k.pending.a = k.pending.b = at;
    k.pending.line = right ? k.c2 : k.c1;
    k.pending.fill = right ? k.c1 : k.c2;
    k.pending.outline = k.shape_outline;
    k.pending.filled = k.shape_filled && !TwoPoint(tool);
    k.pending.width = k.size;
}

/* The shape is finished: it stays in the layer as pixels. */
void CommitPending(Sketch &k)
{
    if (!k.pending.on) return;
    k.pending.on = false;
    bool tiny = fabsf(k.pending.a.X - k.pending.b.X) + fabsf(k.pending.a.Y - k.pending.b.Y) < 2.0f;
    if (tiny) CancelStroke(k);
    else EndStroke(k);
}

void CancelPending(Sketch &k)
{
    if (!k.pending.on) return;
    k.pending.on = false;
    CancelStroke(k);
}

/* The 8 handles of a box (0 top-left, clockwise) or the 2 ends of a line, canvas coordinates. */
int PendingHandles(const Pending &p, PointF *out)
{
    if (TwoPoint(p.tool)) {
        out[0] = p.a;
        out[1] = p.b;
        return 2;
    }
    float x0 = min(p.a.X, p.b.X), y0 = min(p.a.Y, p.b.Y), x1 = max(p.a.X, p.b.X), y1 = max(p.a.Y, p.b.Y);
    float mx = (x0 + x1) / 2, my = (y0 + y1) / 2;
    out[0] = PointF(x0, y0); out[1] = PointF(mx, y0); out[2] = PointF(x1, y0); out[3] = PointF(x1, my);
    out[4] = PointF(x1, y1); out[5] = PointF(mx, y1); out[6] = PointF(x0, y1); out[7] = PointF(x0, my);
    return 8;
}

/* Shift: lines at multiples of 45 degrees, boxes and circles even. */
PointF Constrain(int tool, PointF from, PointF to)
{
    float dx = to.X - from.X, dy = to.Y - from.Y;
    if (TwoPoint(tool)) {
        double angle = atan2(dy, dx), len = sqrt(dx * dx + dy * dy);
        double snapped = floor(angle / (3.14159265358979 / 4) + 0.5) * (3.14159265358979 / 4);
        return PointF(from.X + (float)(cos(snapped) * len), from.Y + (float)(sin(snapped) * len));
    }
    float side = max(fabsf(dx), fabsf(dy));
    return PointF(from.X + (dx < 0 ? -side : side), from.Y + (dy < 0 ? -side : side));
}

/* ---- Freehand -------------------------------------------------------------------------------------------------- */
float PenWidth(const Sketch &k)
{
    if (k.tool == SKETCH_MARKER) return k.size * 2.5f + 8.0f;
    if (k.tool == SKETCH_ERASER) return k.size * 2.0f + 6.0f;
    return k.size;
}

/* The newest piece of a freehand stroke: a smooth curve through the middle points (so a quick hand gives a
 * curve, not corners), drawn into the stroke block and shown. */
void StrokeSegment(Sketch &k)
{
    size_t n = k.pts.size();
    if (n == 0) return;
    float width = PenWidth(k);
    Wrap w(k.stroke, k.canvas_w, k.canvas_h);
    Graphics g(&w.bmp);
    Quality(g);
    COLORREF colour = k.stroke_erase ? RGB(0, 0, 0) : (k.right_button ? k.c2 : k.c1);
    RECT box;
    if (n == 1) {
        SolidBrush brush(ToColor(colour));
        PointF p = k.pts[0];
        g.FillEllipse(&brush, p.X - width / 2, p.Y - width / 2, width, width);
        box = BoxOf(p.X, p.Y, p.X, p.Y, width / 2 + 2);
    } else {
        Pen pen(ToColor(colour), width);
        pen.SetStartCap(LineCapRound);
        pen.SetEndCap(LineCapRound);
        pen.SetLineJoin(LineJoinRound);
        PointF p0 = n >= 3 ? k.pts[n - 3] : k.pts[n - 2], p1 = k.pts[n - 2], p2 = k.pts[n - 1];
        PointF m0((p0.X + p1.X) / 2, (p0.Y + p1.Y) / 2), m1((p1.X + p2.X) / 2, (p1.Y + p2.Y) / 2);
        if (n == 2) m0 = p0;
        g.DrawBezier(&pen, m0, PointF((m0.X + 2 * p1.X) / 3, (m0.Y + 2 * p1.Y) / 3),
                     PointF((m1.X + 2 * p1.X) / 3, (m1.Y + 2 * p1.Y) / 3), m1);
        box = BoxOf(min(min(m0.X, m1.X), p1.X), min(min(m0.Y, m1.Y), p1.Y), max(max(m0.X, m1.X), p1.X),
                    max(max(m0.Y, m1.Y), p1.Y), width / 2 + 2);
    }
    box = ClipToCanvas(k, box);
    k.stroke_box = Union(k.stroke_box, box);
    ApplyStroke(k, box);
}

/* The last piece, from the middle of the last two points to the end. */
void StrokeFinish(Sketch &k)
{
    size_t n = k.pts.size();
    if (n < 2) return;
    float width = PenWidth(k);
    PointF p1 = k.pts[n - 2], p2 = k.pts[n - 1], m((p1.X + p2.X) / 2, (p1.Y + p2.Y) / 2);
    Wrap w(k.stroke, k.canvas_w, k.canvas_h);
    Graphics g(&w.bmp);
    Quality(g);
    Pen pen(ToColor(k.stroke_erase ? RGB(0, 0, 0) : (k.right_button ? k.c2 : k.c1)), width);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    g.DrawLine(&pen, n == 2 ? p1 : m, p2);
    RECT box = ClipToCanvas(k, BoxOf(m.X, m.Y, p2.X, p2.Y, width / 2 + 2));
    k.stroke_box = Union(k.stroke_box, box);
    ApplyStroke(k, box);
}

/* ---- Numbered steps ------------------------------------------------------------------------------------------- */
void PlaceStep(Sketch &k, PointF at, bool right)
{
    float d = 18.0f + k.size * 4.0f;
    BeginStroke(k, false, 255);
    COLORREF colour = right ? k.c2 : k.c1;
    {
        Wrap w(k.stroke, k.canvas_w, k.canvas_h);
        Graphics g(&w.bmp);
        Quality(g);
        SolidBrush fill(ToColor(colour));
        g.FillEllipse(&fill, at.X - d / 2, at.Y - d / 2, d, d);
        bool light = GetRValue(colour) * 299 + GetGValue(colour) * 587 + GetBValue(colour) * 114 > 150000;
        SolidBrush ink(light ? Color(255, 20, 20, 24) : Color(255, 255, 255, 255));
        FontFamily family(UI_FONT);
        Font font(&family, d * 0.5f, FontStyleBold, UnitPixel);
        StringFormat f;
        f.SetAlignment(StringAlignmentCenter);
        f.SetLineAlignment(StringAlignmentCenter);
        std::wstring number = std::to_wstring(k.step_next);
        g.DrawString(number.c_str(), -1, &font, RectF(at.X - d / 2, at.Y - d / 2 + 1, d, d), &f, &ink);
    }
    k.stroke_box = ClipToCanvas(k, BoxOf(at.X, at.Y, at.X, at.Y, d / 2 + 2));
    ApplyStroke(k, k.stroke_box);
    EndStroke(k);
    ++k.step_next;
}

/* ---- Fill ------------------------------------------------------------------------------------------------------ */
void FloodFill(Sketch &k, int sx, int sy, COLORREF colour)
{
    if (sx < 0 || sy < 0 || sx >= k.canvas_w || sy >= k.canvas_h) return;
    if (HasMask(k) && !MaskAt(k, sx, sy)) return;
    Layer &l = Active(k);
    const Pixels &src = *l.px;
    int w = k.canvas_w, h = k.canvas_h;
    uint32_t seed = src[(size_t)sy * w + sx];
    int limit = k.fill_tolerance * 255 / 100;
    auto near_seed = [&](uint32_t p) {
        int sa = seed >> 24, pa = p >> 24;
        if (sa == 0 && pa == 0) return true; /* all see-through counts as one colour */
        int d = abs(sa - pa);
        d = max(d, abs((int)((seed >> 16) & 255) - (int)((p >> 16) & 255)));
        d = max(d, abs((int)((seed >> 8) & 255) - (int)((p >> 8) & 255)));
        d = max(d, abs((int)(seed & 255) - (int)(p & 255)));
        return d <= limit;
    };
    std::vector<unsigned char> hit((size_t)w * h, 0);
    std::vector<POINT> todo;
    todo.push_back(POINT{ sx, sy });
    RECT box = { sx, sy, sx + 1, sy + 1 };
    while (!todo.empty()) { /* scanline flood fill */
        POINT p = todo.back();
        todo.pop_back();
        int y = p.y, x = p.x;
        if (hit[(size_t)y * w + x] || !near_seed(src[(size_t)y * w + x])) continue;
        int left = x, right = x;
        while (left > 0 && !hit[(size_t)y * w + left - 1] && near_seed(src[(size_t)y * w + left - 1])) --left;
        while (right < w - 1 && !hit[(size_t)y * w + right + 1] && near_seed(src[(size_t)y * w + right + 1])) ++right;
        for (int i = left; i <= right; ++i) {
            hit[(size_t)y * w + i] = 1;
            if (y > 0 && !hit[(size_t)(y - 1) * w + i]) todo.push_back(POINT{ i, y - 1 });
            if (y < h - 1 && !hit[(size_t)(y + 1) * w + i]) todo.push_back(POINT{ i, y + 1 });
        }
        box.left = min(box.left, (LONG)left);
        box.right = max(box.right, (LONG)right + 1);
        box.top = min(box.top, (LONG)y);
        box.bottom = max(box.bottom, (LONG)y + 1);
    }
    BeginStroke(k, false, 255);
    uint32_t ink = ToArgb(colour);
    for (int y = box.top; y < box.bottom; ++y)
        for (int x = box.left; x < box.right; ++x)
            if (hit[(size_t)y * w + x]) k.stroke[(size_t)y * w + x] = ink;
    /* one pixel more all round, half covered, so the fill meets anti-aliased outlines without a pale seam */
    RECT grown = ClipToCanvas(k, RECT{ box.left - 1, box.top - 1, box.right + 1, box.bottom + 1 });
    for (int y = grown.top; y < grown.bottom; ++y)
        for (int x = grown.left; x < grown.right; ++x) {
            size_t i = (size_t)y * w + x;
            if (hit[i]) continue;
            bool touches = (x > 0 && hit[i - 1]) || (x < w - 1 && hit[i + 1]) || (y > 0 && hit[i - w]) ||
                           (y < h - 1 && hit[i + w]);
            if (touches && (src[i] >> 24) && !near_seed(src[i])) k.stroke[i] = (ink & 0xFFFFFFu) | (96u << 24);
        }
    k.stroke_box = grown;
    ApplyStroke(k, grown);
    EndStroke(k);
}

/* ---- The view ---------------------------------------------------------------------------------------------- */
RECT ViewRect(const Sketch &k)
{
    RECT client;
    GetClientRect(k.window, &client);
    return RECT{ 0, TOOLBAR_H, client.right - PANEL_W, client.bottom - FOOTER_H - (k.film ? STRIP_H : 0) };
}

bool InView(const Sketch &k, POINT p)
{
    RECT view = ViewRect(k);
    return PtInRect(&view, p) != FALSE;
}

PointF ToCanvas(const Sketch &k, POINT p)
{
    return PointF((p.x - k.canvas.left) / k.zoom, (p.y - k.canvas.top) / k.zoom);
}

POINT ToScreen(const Sketch &k, PointF c)
{
    return POINT{ k.canvas.left + (LONG)lroundf(c.X * k.zoom), k.canvas.top + (LONG)lroundf(c.Y * k.zoom) };
}

void InvalidateCanvasRect(Sketch &k, RECT r)
{
    if (!k.window) return;
    RECT s = { k.canvas.left + (LONG)floorf(r.left * k.zoom) - 2, k.canvas.top + (LONG)floorf(r.top * k.zoom) - 2,
               k.canvas.left + (LONG)ceilf(r.right * k.zoom) + 2, k.canvas.top + (LONG)ceilf(r.bottom * k.zoom) + 2 };
    RECT view = ViewRect(k);
    if (IntersectRect(&s, &s, &view)) InvalidateRect(k.window, &s, FALSE);
}

void InvalidateView(Sketch &k)
{
    RECT view = ViewRect(k);
    InvalidateRect(k.window, &view, FALSE);
}

void SetHint(Sketch &k, const wchar_t *text)
{
    k.hint = text ? text : L"";
    if (k.window) InvalidateRect(k.window, nullptr, FALSE);
}

float FitZoom(const Sketch &k)
{
    RECT view = ViewRect(k);
    float fw = (float)(view.right - view.left - 2 * PADDING) / k.canvas_w;
    float fh = (float)(view.bottom - view.top - 2 * PADDING) / k.canvas_h;
    return max(ZOOM_MIN, min(1.0f, min(fw, fh)));
}

/* Zoom, keeping the point of the canvas under `anchor` (client coordinates) where it is. */
void SetZoom(Sketch &k, float zoom, POINT anchor)
{
    zoom = max(ZOOM_MIN, min(ZOOM_MAX, zoom));
    if (fabsf(zoom - k.zoom) < 0.0001f) return;
    CommitText(k, true);
    float cx = (anchor.x - k.canvas.left) / k.zoom, cy = (anchor.y - k.canvas.top) / k.zoom;
    k.zoom = zoom;
    k.centered = false;
    k.pan_x = PADDING - (int)lroundf(anchor.x - cx * zoom);
    k.pan_y = TOOLBAR_H + PADDING - (int)lroundf(anchor.y - cy * zoom);
    Layout(k);
    InvalidateRect(k.window, nullptr, FALSE);
}

/* The zoom steps of Paint. */
float NextZoom(float z, bool in)
{
    static const float steps[] = { 0.05f, 0.0833f, 0.125f, 0.1667f, 0.25f, 0.333f, 0.5f, 0.667f, 0.75f, 1.0f,
                                   1.25f, 1.5f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 8.0f, 10.0f, 12.0f, 16.0f };
    const int n = (int)(sizeof(steps) / sizeof(steps[0]));
    if (in) {
        for (int i = 0; i < n; ++i)
            if (steps[i] > z * 1.001f) return steps[i];
        return steps[n - 1];
    }
    for (int i = n - 1; i >= 0; --i)
        if (steps[i] < z * 0.999f) return steps[i];
    return steps[0];
}

POINT ViewCentre(const Sketch &k)
{
    RECT view = ViewRect(k);
    return POINT{ (view.left + view.right) / 2, (view.top + view.bottom) / 2 };
}

void ZoomTo(Sketch &k, float zoom)
{
    CommitText(k, true);
    k.zoom = max(ZOOM_MIN, min(ZOOM_MAX, zoom));
    k.centered = true;
    k.pan_x = k.pan_y = 0;
    Layout(k);
    InvalidateRect(k.window, nullptr, FALSE);
}

void ScrollBy(Sketch &k, int dx, int dy)
{
    CommitText(k, true);
    k.centered = false;
    k.pan_x += dx;
    k.pan_y += dy;
    Layout(k);
    InvalidateRect(k.window, nullptr, FALSE);
}

/* ---- The floating piece (a picked area being moved, resized or turned; a pasted picture) -------------------- */
PointF Rot(PointF v, double degrees)
{
    double a = degrees * 3.14159265358979 / 180.0, c = cos(a), s = sin(a);
    return PointF((float)(v.X * c - v.Y * s), (float)(v.X * s + v.Y * c));
}

PointF FloatCentre(const Floating &f) { return PointF(f.x + f.w / 2, f.y + f.h / 2); }

/* A point of the piece (0..w, 0..h, before turning) on the canvas. */
PointF FloatToCanvas(const Floating &f, PointF local)
{
    PointF c = FloatCentre(f), v = Rot(PointF(local.X - f.w / 2, local.Y - f.h / 2), f.angle);
    return PointF(c.X + v.X, c.Y + v.Y);
}

PointF CanvasToFloat(const Floating &f, PointF p)
{
    PointF c = FloatCentre(f), v = Rot(PointF(p.X - c.X, p.Y - c.Y), -f.angle);
    return PointF(v.X + f.w / 2, v.Y + f.h / 2);
}

RECT FloatBounds(const Floating &f)
{
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    PointF corners[4] = { PointF(0, 0), PointF(f.w, 0), PointF(f.w, f.h), PointF(0, f.h) };
    for (PointF q : corners) {
        PointF p = FloatToCanvas(f, q);
        x0 = min(x0, p.X); y0 = min(y0, p.Y); x1 = max(x1, p.X); y1 = max(y1, p.Y);
    }
    return RECT{ (LONG)floorf(x0) - 1, (LONG)floorf(y0) - 1, (LONG)ceilf(x1) + 1, (LONG)ceilf(y1) + 1 };
}

bool FloatIsPlain(const Floating &f)
{
    return fmod(fabs(f.angle), 360.0) < 0.001 && fabsf(f.w - f.iw) < 0.001f && fabsf(f.h - f.ih) < 0.001f &&
           fabsf(f.x - roundf(f.x)) < 0.001f && fabsf(f.y - roundf(f.y)) < 0.001f;
}

/* The piece as it would be put down, in a block of pixels the size of `bounds`. */
Pixels FloatPixels(const Floating &f, RECT *bounds)
{
    RECT b = FloatBounds(f);
    if (FloatIsPlain(f)) b = RECT{ (LONG)roundf(f.x), (LONG)roundf(f.y), (LONG)roundf(f.x) + f.iw, (LONG)roundf(f.y) + f.ih };
    int w = max(1L, b.right - b.left), h = max(1L, b.bottom - b.top);
    Pixels out((size_t)w * h, 0);
    if (FloatIsPlain(f)) {
        out = f.img;
    } else {
        Wrap dst(out, w, h), src(f.img, f.iw, f.ih);
        Graphics g(&dst.bmp);
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        PointF c = FloatCentre(f);
        g.TranslateTransform(c.X - b.left, c.Y - b.top);
        g.RotateTransform((REAL)f.angle);
        g.TranslateTransform(-f.w / 2, -f.h / 2);
        ImageAttributes edge;
        edge.SetWrapMode(WrapModeClamp, Color(0, 0, 0, 0));
        g.DrawImage(&src.bmp, RectF(0, 0, f.w, f.h), 0, 0, (REAL)f.iw, (REAL)f.ih, UnitPixel, &edge);
    }
    *bounds = b;
    return out;
}

/* Put the piece down: it becomes part of its layer again. */
void DropFloat(Sketch &k)
{
    if (!k.flo.on) return;
    Floating f = std::move(k.flo);
    k.flo = Floating();
    if (f.layer < 0 || f.layer >= (int)k.layers.size()) return;
    RECT b;
    Pixels px = FloatPixels(f, &b);
    int bw = b.right - b.left;
    Layer &l = k.layers[(size_t)f.layer];
    Pixels &out = Mutable(l);
    RECT clip = ClipToCanvas(k, b);
    for (int y = clip.top; y < clip.bottom; ++y)
        for (int x = clip.left; x < clip.right; ++x) {
            uint32_t s = px[(size_t)(y - b.top) * bw + (x - b.left)];
            if (s >> 24) out[(size_t)y * k.canvas_w + x] = Blend(out[(size_t)y * k.canvas_w + x], s, s >> 24);
        }
    Changed(k, clip);
    InvalidateRect(k.window, nullptr, FALSE);
}

/* Throw the piece away (Delete): the area it came from stays empty. */
void DeleteFloat(Sketch &k)
{
    if (!k.flo.on) return;
    RECT b = FloatBounds(k.flo);
    k.flo = Floating();
    InvalidateCanvasRect(k, b);
    InvalidateRect(k.window, nullptr, FALSE);
}

bool LayerHasPixelsIn(const Sketch &k, int index, const std::vector<unsigned char> &mask, RECT box)
{
    const Layer &l = k.layers[(size_t)index];
    if (!l.visible || !l.px) return false;
    for (int y = box.top; y < box.bottom; ++y)
        for (int x = box.left; x < box.right; ++x) {
            size_t i = (size_t)y * k.canvas_w + x;
            if (mask[i] && ((*l.px)[i] >> 24)) return true;
        }
    return false;
}

/* Lift the picked area off its layer into a floating piece. If the layer in use has nothing there but another one
 * does, that layer becomes the one in use (what you see is what you move). */
bool LiftFloat(Sketch &k)
{
    if (k.flo.on) return true;
    if (!HasMask(k)) return false;
    RECT b = k.mask_box;
    if (!LayerHasPixelsIn(k, k.active, k.mask, b)) {
        for (int i = (int)k.layers.size() - 1; i >= 0; --i)
            if (LayerHasPixelsIn(k, i, k.mask, b)) {
                k.active = i;
                Layout(k);
                break;
            }
    }
    PushUndo(k);
    Layer &l = Active(k);
    Pixels &px = Mutable(l);
    Floating f;
    f.on = true;
    f.layer = k.active;
    f.iw = b.right - b.left;
    f.ih = b.bottom - b.top;
    f.img.assign((size_t)f.iw * f.ih, 0);
    for (int y = b.top; y < b.bottom; ++y)
        for (int x = b.left; x < b.right; ++x) {
            size_t i = (size_t)y * k.canvas_w + x;
            unsigned m = k.mask[i];
            if (!m) continue;
            uint32_t p = px[i];
            f.img[(size_t)(y - b.top) * f.iw + (x - b.left)] = ((((p >> 24) * m) / 255) << 24) | (p & 0xFFFFFFu);
            if (l.background) px[i] = Blend(p, 0xFFFFFFFFu, m); /* the paper shows where it was */
            else px[i] = ((((p >> 24) * (255 - m)) / 255) << 24) | (p & 0xFFFFFFu);
        }
    f.x = (float)b.left;
    f.y = (float)b.top;
    f.w = (float)f.iw;
    f.h = (float)f.ih;
    k.flo = std::move(f);
    ClearMask(k);
    Changed(k, b);
    return true;
}

/* The handles of the piece on the screen: 0..7 the sides and corners (from the top left, clockwise), 8 the turn
 * handle above the top. */
int FloatHandles(const Sketch &k, const Floating &f, POINT *out)
{
    float w = f.w, h = f.h;
    PointF local[8] = { PointF(0, 0), PointF(w / 2, 0), PointF(w, 0), PointF(w, h / 2),
                        PointF(w, h), PointF(w / 2, h), PointF(0, h), PointF(0, h / 2) };
    for (int i = 0; i < 8; ++i) out[i] = ToScreen(k, FloatToCanvas(f, local[i]));
    PointF up = Rot(PointF(0, -1), f.angle);
    out[8] = POINT{ out[1].x + (LONG)lroundf(up.X * 26), out[1].y + (LONG)lroundf(up.Y * 26) };
    return 9;
}

int HitFloatHandle(const Sketch &k, POINT p)
{
    if (!k.flo.on) return -1;
    POINT h[9];
    FloatHandles(k, k.flo, h);
    for (int i = 8; i >= 0; --i)
        if (abs(p.x - h[i].x) <= HANDLE + 3 && abs(p.y - h[i].y) <= HANDLE + 3) return i;
    return -1;
}

bool InsideFloat(const Sketch &k, POINT p)
{
    if (!k.flo.on) return false;
    PointF l = CanvasToFloat(k.flo, ToCanvas(k, p));
    return l.X >= 0 && l.Y >= 0 && l.X <= k.flo.w && l.Y <= k.flo.h;
}

/* Resize from handle `h` (0..7) to the canvas point `c`, from the piece as it was when the drag started. */
void ScaleFloat(Sketch &k, int h, PointF c, bool free_shape)
{
    const Floating &f0 = k.flo_before;
    PointF m = CanvasToFloat(f0, c);
    float l = 0, t = 0, r = f0.w, b = f0.h;
    bool left = h == 0 || h == 6 || h == 7, right = h == 2 || h == 3 || h == 4;
    bool top = h == 0 || h == 1 || h == 2, bottom = h == 4 || h == 5 || h == 6;
    if (left) l = min(m.X, r - 1);
    if (right) r = max(m.X, l + 1);
    if (top) t = min(m.Y, b - 1);
    if (bottom) b = max(m.Y, t + 1);
    bool corner = (left || right) && (top || bottom);
    if (corner && !free_shape) { /* corners keep the proportions, unless Shift is held */
        float sx = (r - l) / f0.w, sy = (b - t) / f0.h, s = max(sx, sy);
        float nw = f0.w * s, nh = f0.h * s;
        if (left) l = r - nw; else r = l + nw;
        if (top) t = b - nh; else b = t + nh;
    }
    float nw = r - l, nh = b - t;
    PointF centre_local((l + r) / 2, (t + b) / 2);
    PointF c0 = FloatCentre(f0), v = Rot(PointF(centre_local.X - f0.w / 2, centre_local.Y - f0.h / 2), f0.angle);
    RECT old = FloatBounds(k.flo);
    k.flo.w = nw;
    k.flo.h = nh;
    k.flo.x = c0.X + v.X - nw / 2;
    k.flo.y = c0.Y + v.Y - nh / 2;
    if (fabs(k.flo.angle) < 0.001) { /* whole pixels, so a piece that is not turned stays sharp */
        k.flo.x = roundf(k.flo.x); k.flo.y = roundf(k.flo.y);
        k.flo.w = max(1.0f, roundf(k.flo.w)); k.flo.h = max(1.0f, roundf(k.flo.h));
    }
    InvalidateCanvasRect(k, Union(old, FloatBounds(k.flo)));
}

/* Quarter turns and mirrors of the piece itself (exact, the pixels are only moved). */
void TurnFloat(Sketch &k, int quarters)
{
    Floating &f = k.flo;
    RECT old = FloatBounds(f);
    PointF c = FloatCentre(f);
    int nw, nh;
    f.img = Turned(f.img, f.iw, f.ih, quarters, &nw, &nh);
    f.iw = nw;
    f.ih = nh;
    if (quarters % 2) std::swap(f.w, f.h);
    f.x = c.X - f.w / 2;
    f.y = c.Y - f.h / 2;
    if (fabs(f.angle) < 0.001) {
        f.x = roundf(f.x);
        f.y = roundf(f.y);
    }
    InvalidateCanvasRect(k, Union(old, FloatBounds(f)));
}

void MirrorFloat(Sketch &k, bool left_right)
{
    k.flo.img = Mirrored(k.flo.img, k.flo.iw, k.flo.ih, left_right);
    InvalidateCanvasRect(k, FloatBounds(k.flo));
}

/* ---- Picking an area ------------------------------------------------------------------------------------ */
/* A mask from a polygon (canvas coordinates), with smooth edges. */
std::vector<unsigned char> PolygonMask(const Sketch &k, const std::vector<PointF> &poly, bool smooth)
{
    size_t n = (size_t)k.canvas_w * k.canvas_h;
    std::vector<unsigned char> m(n, 0);
    if (poly.size() < 3) return m;
    Pixels tmp(n, 0);
    {
        Wrap w(tmp, k.canvas_w, k.canvas_h);
        Graphics g(&w.bmp);
        g.SetSmoothingMode(smooth ? SmoothingModeAntiAlias : SmoothingModeNone);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        SolidBrush white(Color(255, 255, 255, 255));
        g.FillPolygon(&white, poly.data(), (INT)poly.size());
    }
    for (size_t i = 0; i < n; ++i) m[i] = (unsigned char)(tmp[i] >> 24);
    return m;
}

std::vector<unsigned char> RectMask(const Sketch &k, RECT r)
{
    std::vector<unsigned char> m((size_t)k.canvas_w * k.canvas_h, 0);
    r = ClipToCanvas(k, r);
    for (int y = r.top; y < r.bottom; ++y) memset(&m[(size_t)y * k.canvas_w + r.left], 255, (size_t)(r.right - r.left));
    return m;
}

pixops::SmartOptions SmartOptionsOf(const Sketch &k, int tolerance)
{
    pixops::SmartOptions o;
    o.tolerance = tolerance;
    o.connected = k.connected;
    o.ignore_shading = k.ignore_shading;
    o.respect_edges = k.respect_edges;
    o.soft_edges = k.soft_edges;
    o.sample = k.sample_avg ? 1 : 0;
    return o;
}

/* Smart select from the last click, on what you see, with the current tolerance. */
void RunWand(Sketch &k)
{
    if (k.wand_x < 0 || k.wand_y < 0 || k.wand_x >= k.canvas_w || k.wand_y >= k.canvas_h) return;
    pixops::Doc d;
    d.w = k.canvas_w;
    d.h = k.canvas_h;
    d.px = k.comp;
    d.sel.assign(d.px.size(), 0);
    std::vector<unsigned char> picked = pixops::SmartMask(d, k.wand_x, k.wand_y, SmartOptionsOf(k, k.tolerance));
    size_t n = (size_t)k.canvas_w * k.canvas_h;
    std::vector<unsigned char> m = k.wand_before.size() == n ? k.wand_before : std::vector<unsigned char>(n, 0);
    k.mask = m;
    CombineMask(k, picked, k.wand_mode);
}

void SelectAll(Sketch &k)
{
    DropFloat(k);
    SetMask(k, RectMask(k, RECT{ 0, 0, k.canvas_w, k.canvas_h }));
    k.wand_live = false;
}

void SelectNone(Sketch &k)
{
    DropFloat(k);
    ClearMask(k);
    k.wand_live = false;
}

void InvertSelection(Sketch &k)
{
    DropFloat(k);
    size_t n = (size_t)k.canvas_w * k.canvas_h;
    std::vector<unsigned char> m(n, 255);
    if (k.mask.size() == n)
        for (size_t i = 0; i < n; ++i) m[i] = (unsigned char)(255 - k.mask[i]);
    SetMask(k, std::move(m));
    k.wand_live = false;
}

/* Delete what is in the picked area of the layer in use (see-through; white on the background). */
void DeleteSelection(Sketch &k)
{
    if (k.flo.on) {
        DeleteFloat(k);
        return;
    }
    if (!HasMask(k)) {
        MessageBeep(MB_ICONASTERISK);
        SetHint(k, L"Pick an area first (Select, Free-form or Smart select), then Delete");
        return;
    }
    PushUndo(k);
    Layer &l = Active(k);
    Pixels &px = Mutable(l);
    RECT b = k.mask_box;
    for (int y = b.top; y < b.bottom; ++y)
        for (int x = b.left; x < b.right; ++x) {
            size_t i = (size_t)y * k.canvas_w + x;
            unsigned m = k.mask[i];
            if (!m) continue;
            if (l.background) px[i] = Blend(px[i], 0xFFFFFFFFu, m);
            else px[i] = ((((px[i] >> 24) * (255 - m)) / 255) << 24) | (px[i] & 0xFFFFFFu);
        }
    Changed(k, b);
}

void SoftenSelection(Sketch &k, int radius)
{
    if (!HasMask(k)) {
        MessageBeep(MB_ICONASTERISK);
        return;
    }
    pixops::Doc d;
    d.w = k.canvas_w;
    d.h = k.canvas_h;
    d.px.assign((size_t)d.w * d.h, 0);
    d.sel = k.mask;
    pixops::Feather(d, radius);
    SetMask(k, std::move(d.sel));
}

/* ---- Text ------------------------------------------------------------------------------------------------- */
int FontPixels(const Sketch &k) { return max(4, abs((int)k.font.lfHeight)); }

HFONT MakeFont(const Sketch &k, float scale)
{
    LOGFONTW lf = k.font;
    lf.lfHeight = -max(1, (int)lroundf(FontPixels(k) * scale));
    lf.lfQuality = ANTIALIASED_QUALITY; /* grey smoothing: the letters become see-through at their edges */
    return CreateFontIndirectW(&lf);
}

/* Text laid out exactly as the edit box shows it (GDI, word wrap), as see-through pixels in colour `ink`. */
Pixels TextPixels(const Sketch &k, const std::wstring &text, int w, int h, RECT layout, COLORREF ink)
{
    Pixels out((size_t)w * h, 0);
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void *bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bmp = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dc || !bmp || !bits) {
        if (bmp) DeleteObject(bmp);
        if (dc) DeleteDC(dc);
        return out;
    }
    HGDIOBJ old_bmp = SelectObject(dc, bmp);
    HFONT font = MakeFont(k, 1.0f);
    HGDIOBJ old_font = SelectObject(dc, font);
    RECT all = { 0, 0, w, h };
    FillRect(dc, &all, (HBRUSH)GetStockObject(WHITE_BRUSH));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(0, 0, 0));
    DrawTextW(dc, text.c_str(), (int)text.size(), &layout, DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX | DT_EXPANDTABS);
    GdiFlush();
    const uint32_t *p = (const uint32_t *)bits;
    uint32_t colour = ToArgb(ink, 0);
    for (size_t i = 0; i < out.size(); ++i) {
        unsigned r = (p[i] >> 16) & 255, g = (p[i] >> 8) & 255, b = p[i] & 255;
        unsigned a = 255 - (r * 30 + g * 59 + b * 11) / 100;
        if (a) out[i] = colour | (a << 24);
    }
    SelectObject(dc, old_font);
    SelectObject(dc, old_bmp);
    DeleteObject(font);
    DeleteObject(bmp);
    DeleteDC(dc);
    return out;
}

/* Place the edit box over the text area (after zooming or scrolling as well). */
void PlaceTextEdit(Sketch &k)
{
    if (!k.edit) return;
    POINT a = ToScreen(k, PointF((REAL)k.text_rect.left, (REAL)k.text_rect.top));
    POINT b = ToScreen(k, PointF((REAL)k.text_rect.right, (REAL)k.text_rect.bottom));
    MoveWindow(k.edit, a.x, a.y, max(8L, b.x - a.x), max(8L, b.y - a.y), TRUE);
}

/* The text box grows downwards as lines are added. */
void GrowTextBox(Sketch &k)
{
    if (!k.edit) return;
    int length = GetWindowTextLengthW(k.edit);
    std::wstring text((size_t)length + 1, L'\0');
    GetWindowTextW(k.edit, &text[0], length + 1);
    text.resize((size_t)length);
    if (text.empty() || text.back() == L'\n') text += L"X";
    HDC dc = GetDC(k.window);
    HFONT font = MakeFont(k, 1.0f);
    HGDIOBJ old = SelectObject(dc, font);
    RECT format = { 0, 0, 0, 0 };
    SendMessageW(k.edit, EM_GETRECT, 0, (LPARAM)&format);
    int inset = format.right > format.left ? (int)lroundf((format.left + 1) / k.zoom) * 2 : 0;
    RECT r = { 0, 0, max(8L, k.text_rect.right - k.text_rect.left - inset), 0 };
    DrawTextW(dc, text.c_str(), (int)text.size(), &r, DT_CALCRECT | DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX | DT_EXPANDTABS);
    SelectObject(dc, old);
    DeleteObject(font);
    ReleaseDC(k.window, dc);
    LONG need = k.text_rect.top + r.bottom + FontPixels(k) / 3;
    if (need > k.text_rect.bottom) {
        k.text_rect.bottom = need;
        PlaceTextEdit(k);
        InvalidateView(k);
    }
}

LRESULT CALLBACK EditProc(HWND edit, UINT message, WPARAM wparam, LPARAM lparam, UINT_PTR, DWORD_PTR data);

void UpdateEditFont(Sketch &k)
{
    if (!k.edit) return;
    HFONT font = MakeFont(k, k.zoom);
    SendMessageW(k.edit, WM_SETFONT, (WPARAM)font, TRUE);
    if (k.edit_font) DeleteObject(k.edit_font);
    k.edit_font = font;
    GrowTextBox(k);
}

void StartText(Sketch &k, RECT area)
{
    CommitText(k, true);
    if (area.right - area.left < 24) area.right = area.left + max(220, FontPixels(k) * 10);
    int min_h = FontPixels(k) * 4 / 3 + 4;
    if (area.bottom - area.top < min_h) area.bottom = area.top + min_h;
    k.text_rect = area;
    k.edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL,
                             0, 0, 10, 10, k.window, (HMENU)(UINT_PTR)77,
                             (HINSTANCE)GetWindowLongPtrW(k.window, GWLP_HINSTANCE), nullptr);
    if (!k.edit) return;
    SendMessageW(k.edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
    SetWindowSubclass(k.edit, EditProc, 1, reinterpret_cast<DWORD_PTR>(&k));
    PlaceTextEdit(k);
    UpdateEditFont(k);
    SetFocus(k.edit);
    SetHint(k, L"Type the text - Enter for a new line. Click outside the box (or Ctrl+Enter) to finish, Esc to drop it");
}

void CommitText(Sketch &k, bool keep)
{
    if (!k.edit) return;
    HWND edit = k.edit;
    k.edit = nullptr;
    int length = GetWindowTextLengthW(edit);
    if (keep && length > 0) {
        std::wstring text((size_t)length + 1, L'\0');
        GetWindowTextW(edit, &text[0], length + 1);
        text.resize((size_t)length);
        RECT r = k.text_rect;
        int w = r.right - r.left, h = r.bottom - r.top;
        /* where the edit box puts the text inside itself (its own small margins), at 100% */
        RECT format = { 0, 0, 0, 0 };
        SendMessageW(edit, EM_GETRECT, 0, (LPARAM)&format);
        RECT layout = { (LONG)lroundf(format.left / k.zoom), (LONG)lroundf(format.top / k.zoom),
                        (LONG)lroundf(format.right / k.zoom), h };
        if (layout.right <= layout.left) layout.right = w;
        if (w > 0 && h > 0) {
            Pixels letters = TextPixels(k, text, w, h, layout, k.c1);
            BeginStroke(k, false, 255);
            uint32_t back = ToArgb(k.c2);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    int cx = r.left + x, cy = r.top + y;
                    if (cx < 0 || cy < 0 || cx >= k.canvas_w || cy >= k.canvas_h) continue;
                    uint32_t s = letters[(size_t)y * w + x];
                    if (k.text_opaque) s = Blend(back, s, s >> 24);
                    k.stroke[(size_t)cy * k.canvas_w + cx] = s;
                }
            k.stroke_box = ClipToCanvas(k, r);
            ApplyStroke(k, k.stroke_box);
            EndStroke(k);
        }
    }
    DestroyWindow(edit);
    if (k.edit_font) {
        DeleteObject(k.edit_font);
        k.edit_font = nullptr;
    }
    SetFocus(k.window);
    InvalidateRect(k.window, nullptr, FALSE);
}

void CommitRename(Sketch &k, bool keep)
{
    if (!k.rename_edit) return;
    HWND edit = k.rename_edit;
    k.rename_edit = nullptr;
    if (keep && k.rename_index >= 0 && k.rename_index < (int)k.layers.size()) {
        int length = GetWindowTextLengthW(edit);
        std::wstring name((size_t)length + 1, L'\0');
        if (length > 0) GetWindowTextW(edit, &name[0], length + 1);
        name.resize((size_t)length);
        if (!name.empty() && name != k.layers[(size_t)k.rename_index].name) {
            PushUndo(k);
            k.layers[(size_t)k.rename_index].name = name;
        }
    }
    k.rename_index = -1;
    DestroyWindow(edit);
    SetFocus(k.window);
    InvalidateRect(k.window, nullptr, FALSE);
}

LRESULT CALLBACK EditProc(HWND edit, UINT message, WPARAM wparam, LPARAM lparam, UINT_PTR, DWORD_PTR data)
{
    Sketch *k = reinterpret_cast<Sketch *>(data);
    bool rename = k->rename_edit == edit;
    if (message == WM_KEYDOWN) {
        bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        if (wparam == VK_ESCAPE || (wparam == VK_RETURN && (rename || ctrl))) {
            if (rename) CommitRename(*k, wparam == VK_RETURN);
            else CommitText(*k, wparam == VK_RETURN);
            return 0;
        }
    }
    if (message == WM_CHAR && (wparam == VK_ESCAPE || (wparam == VK_RETURN && rename) || wparam == 10)) return 0;
    if (message == WM_GETDLGCODE) return DLGC_WANTALLKEYS;
    if (message == WM_KILLFOCUS && (k->edit == edit || rename)) {
        LRESULT result = DefSubclassProc(edit, message, wparam, lparam);
        PostMessageW(GetParent(edit), WM_APP + 7, 0, 0);
        return result;
    }
    if (message == WM_NCDESTROY) RemoveWindowSubclass(edit, EditProc, 1);
    return DefSubclassProc(edit, message, wparam, lparam);
}

/* ---- Pictures in and out ------------------------------------------------------------------------------------ */
/* A picture as pixels, shrunk if it is very large. */
bool PixelsOfImage(Bitmap *source, Pixels &out, int *w, int *h)
{
    if (!source || source->GetLastStatus() != Ok || source->GetWidth() == 0 || source->GetHeight() == 0) return false;
    UINT sw = source->GetWidth(), sh = source->GetHeight();
    float scale = min(1.0f, (float)MAX_IMAGE_SIDE / (float)max(sw, sh));
    int cw = max(1, (int)(sw * scale)), ch = max(1, (int)(sh * scale));
    out.assign((size_t)cw * ch, 0);
    Wrap dst(out, cw, ch);
    Graphics g(&dst.bmp);
    g.SetCompositingMode(CompositingModeSourceCopy);
    g.SetInterpolationMode(scale < 1.0f ? InterpolationModeHighQualityBicubic : InterpolationModeNearestNeighbor);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    g.DrawImage(source, Rect(0, 0, cw, ch), 0, 0, (INT)sw, (INT)sh, UnitPixel);
    *w = cw;
    *h = ch;
    return true;
}

bool PixelsOfFile(const wchar_t *path, Pixels &out, int *w, int *h)
{
    Bitmap *source = Bitmap::FromFile(path);
    bool ok = PixelsOfImage(source, out, w, h);
    delete source;
    return ok;
}

/* The clipboard picture, with its transparency when the program that copied it offers it: "PNG" first, then a
 * copied picture file, then the device-independent bitmap, then the plain bitmap. */
bool ClipboardPixels(HWND owner, Pixels &out, int *w, int *h)
{
    if (!OpenClipboard(owner)) return false;
    bool ok = false;
    UINT png_format = RegisterClipboardFormatW(L"PNG");
    if (IsClipboardFormatAvailable(png_format)) {
        HGLOBAL mem = (HGLOBAL)GetClipboardData(png_format);
        SIZE_T size = mem ? GlobalSize(mem) : 0;
        void *data = mem ? GlobalLock(mem) : nullptr;
        if (data && size) {
            HGLOBAL own = GlobalAlloc(GMEM_MOVEABLE, size);
            void *dst = own ? GlobalLock(own) : nullptr;
            if (dst) {
                memcpy(dst, data, size);
                GlobalUnlock(own);
                IStream *stream = nullptr;
                if (CreateStreamOnHGlobal(own, TRUE, &stream) == S_OK) {
                    own = nullptr;
                    Bitmap *source = Bitmap::FromStream(stream);
                    ok = PixelsOfImage(source, out, w, h);
                    delete source;
                    stream->Release();
                }
            }
            if (own) GlobalFree(own);
        }
        if (data) GlobalUnlock(mem);
    }
    if (!ok && IsClipboardFormatAvailable(CF_HDROP)) {
        HDROP drop = (HDROP)GetClipboardData(CF_HDROP);
        wchar_t path[MAX_PATH] = {};
        if (drop && DragQueryFileW(drop, 0, path, MAX_PATH)) ok = PixelsOfFile(path, out, w, h);
    }
    if (!ok && IsClipboardFormatAvailable(CF_BITMAP)) {
        HBITMAP handle = (HBITMAP)GetClipboardData(CF_BITMAP);
        if (handle) {
            Bitmap *source = Bitmap::FromHBITMAP(handle, nullptr);
            ok = PixelsOfImage(source, out, w, h);
            if (ok) /* a plain bitmap has no see-through parts, whatever its alpha says */
                for (uint32_t &p : out) p |= 0xFF000000u;
            delete source;
        }
    }
    CloseClipboard();
    return ok;
}

void ResizeCanvas(Sketch &k, int nw, int nh, int dx, int dy);

/* A picture (pasted, dropped or opened) comes in as a floating piece on a new layer, at the top left of what you see.
 * The canvas grows to take it if it is larger. */
void PlacePicture(Sketch &k, Pixels px, int w, int h, const wchar_t *name)
{
    CommitText(k, true);
    CommitPending(k);
    DropFloat(k);
    ClearMask(k);
    PushUndo(k);
    if (w > k.canvas_w || h > k.canvas_h) {
        size_t keep = k.undo.size();
        ResizeCanvas(k, min(MAX_SIDE, max(k.canvas_w, w)), min(MAX_SIDE, max(k.canvas_h, h)), 0, 0);
        while (k.undo.size() > keep) k.undo.pop_back(); /* one Undo step for all of it */
    }
    Layer layer = MakeLayer(k, name, 0);
    k.layers.insert(k.layers.begin() + k.active + 1, layer);
    ++k.active;
    Floating f;
    f.on = true;
    f.layer = k.active;
    f.iw = w;
    f.ih = h;
    f.img = std::move(px);
    f.w = (float)w;
    f.h = (float)h;
    RECT view = ViewRect(k);
    PointF corner = ToCanvas(k, POINT{ max(view.left, k.canvas.left), max(view.top, k.canvas.top) });
    f.x = roundf(max(0.0f, min(corner.X, (float)(k.canvas_w - w))));
    f.y = roundf(max(0.0f, min(corner.Y, (float)(k.canvas_h - h))));
    k.flo = std::move(f);
    k.tool = SKETCH_SELECT;
    Layout(k);
    ChangedAll(k);
    SetHint(k, L"Drag the picture into place, use the handles to resize or turn it - click outside it when it is done");
}

void PasteImage(Sketch &k)
{
    Pixels px;
    int w = 0, h = 0;
    if (!ClipboardPixels(k.window, px, &w, &h)) {
        MessageBeep(MB_ICONASTERISK);
        SetHint(k, L"Nothing to paste: copy a picture first");
        return;
    }
    PlacePicture(k, std::move(px), w, h, L"Pasted picture");
}

/* What is shown inside the picked area (or the floating piece, or the whole picture), cut to its box. */
Pixels CopyPixels(Sketch &k, int *w, int *h, const wchar_t **what)
{
    if (k.flo.on) {
        RECT b;
        Pixels px = FloatPixels(k.flo, &b);
        *w = b.right - b.left;
        *h = b.bottom - b.top;
        *what = L"Copied the picked area";
        return px;
    }
    Recomposite(k, RECT{ 0, 0, k.canvas_w, k.canvas_h });
    RECT b = HasMask(k) ? k.mask_box : RECT{ 0, 0, k.canvas_w, k.canvas_h };
    *w = b.right - b.left;
    *h = b.bottom - b.top;
    Pixels out((size_t)*w * *h);
    for (int y = b.top; y < b.bottom; ++y)
        for (int x = b.left; x < b.right; ++x) {
            size_t i = (size_t)y * k.canvas_w + x;
            uint32_t p = k.comp[i];
            if (HasMask(k)) p = ((((p >> 24) * k.mask[i]) / 255) << 24) | (p & 0xFFFFFFu);
            out[(size_t)(y - b.top) * *w + (x - b.left)] = p;
        }
    *what = HasMask(k) ? L"Copied the picked area" : L"Copied the whole picture";
    return out;
}

/* set by main.c: whether the window the board was opened from shows a locked note, and how to mark a copy */
static BOOL (*g_private_source)(HWND owner);
static void (*g_private_mark)(void);
static BOOL g_private_copy;

extern "C" void SketchSetPrivateSource(BOOL (*source)(HWND owner), void (*mark)(void))
{
    g_private_source = source;
    g_private_mark = mark;
}

bool PutOnClipboard(HWND window, Pixels &px, int w, int h)
{
    Wrap wrap(px, w, h);
    HBITMAP handle = nullptr;
    wrap.bmp.GetHBITMAP(Color(255, 255, 255, 255), &handle); /* for programs without transparency: on white */
    if (!handle) return false;
    if (!OpenClipboard(window)) {
        DeleteObject(handle);
        return false;
    }
    EmptyClipboard();
    if (g_private_copy && g_private_mark) g_private_mark();
    if (!SetClipboardData(CF_BITMAP, handle)) DeleteObject(handle);
    CLSID png;
    IStream *stream = nullptr;
    if (PngEncoder(&png) && CreateStreamOnHGlobal(nullptr, FALSE, &stream) == S_OK) {
        HGLOBAL mem = nullptr;
        if (wrap.bmp.Save(stream, &png, nullptr) == Ok && GetHGlobalFromStream(stream, &mem) == S_OK && mem &&
            SetClipboardData(RegisterClipboardFormatW(L"PNG"), mem))
            mem = nullptr; /* the clipboard owns it now */
        stream->Release();
        if (mem) GlobalFree(mem);
    }
    CloseClipboard();
    return true;
}

void CopyImage(Sketch &k)
{
    CommitText(k, true);
    CommitPending(k);
    int w = 0, h = 0;
    const wchar_t *what = L"";
    Pixels px = CopyPixels(k, &w, &h, &what);
    if (w < 1 || h < 1) return;
    if (PutOnClipboard(k.window, px, w, h)) SetHint(k, what);
}

void CutImage(Sketch &k)
{
    if (!k.flo.on && !HasMask(k)) {
        MessageBeep(MB_ICONASTERISK);
        SetHint(k, L"Pick an area first, then Cut");
        return;
    }
    CopyImage(k);
    DeleteSelection(k);
    SetHint(k, L"Cut - Paste (Ctrl+V) puts it back as a new piece");
}

/* ---- Whole-picture changes ------------------------------------------------------------------------------------ */
/* New canvas size; the old picture goes at (dx, dy). The background grows white, the other layers see-through. */
/* Over an animated picture the canvas has to stay exactly on the picture. */
bool CanvasIsFixed(Sketch &k)
{
    if (k.backdrop.empty()) return false;
    SetHint(k, L"You are drawing over a GIF, so the canvas stays the size of the GIF.");
    MessageBeep(MB_ICONASTERISK);
    return true;
}

void ResizeCanvas(Sketch &k, int nw, int nh, int dx, int dy)
{
    if (CanvasIsFixed(k)) return;
    nw = max(1, min(MAX_SIDE, nw));
    nh = max(1, min(MAX_SIDE, nh));
    if (nw == k.canvas_w && nh == k.canvas_h && dx == 0 && dy == 0) return;
    PushUndo(k);
    for (Layer &l : k.layers) {
        auto px = std::make_shared<Pixels>((size_t)nw * nh, l.background ? 0xFFFFFFFFu : 0u);
        for (int y = 0; y < k.canvas_h; ++y) {
            int ty = y + dy;
            if (ty < 0 || ty >= nh) continue;
            for (int x = 0; x < k.canvas_w; ++x) {
                int tx = x + dx;
                if (tx >= 0 && tx < nw) (*px)[(size_t)ty * nw + tx] = (*l.px)[(size_t)y * k.canvas_w + x];
            }
        }
        l.px = px;
    }
    k.canvas_w = nw;
    k.canvas_h = nh;
    k.stroke.clear();
    ClearMask(k);
    Layout(k);
    ChangedAll(k);
}

void ScaleCanvas(Sketch &k, int nw, int nh)
{
    if (CanvasIsFixed(k)) return;
    nw = max(1, min(MAX_SIDE, nw));
    nh = max(1, min(MAX_SIDE, nh));
    if (nw == k.canvas_w && nh == k.canvas_h) return;
    PushUndo(k);
    for (Layer &l : k.layers) l.px = std::make_shared<Pixels>(Scaled(*l.px, k.canvas_w, k.canvas_h, nw, nh));
    k.canvas_w = nw;
    k.canvas_h = nh;
    k.stroke.clear();
    ClearMask(k);
    Layout(k);
    ChangedAll(k);
}

void TurnWhole(Sketch &k, int quarters)
{
    if (CanvasIsFixed(k)) return;
    PushUndo(k);
    int nw = k.canvas_w, nh = k.canvas_h;
    for (Layer &l : k.layers) l.px = std::make_shared<Pixels>(Turned(*l.px, k.canvas_w, k.canvas_h, quarters, &nw, &nh));
    k.canvas_w = nw;
    k.canvas_h = nh;
    k.stroke.clear();
    ClearMask(k);
    Layout(k);
    ChangedAll(k);
}

void MirrorWhole(Sketch &k, bool left_right)
{
    if (CanvasIsFixed(k)) return;
    PushUndo(k);
    for (Layer &l : k.layers) l.px = std::make_shared<Pixels>(Mirrored(*l.px, k.canvas_w, k.canvas_h, left_right));
    ClearMask(k);
    ChangedAll(k);
}

/* Rotate / Flip: the floating piece, else the picked area (lifted first), else the whole picture. */
void TurnCommand(Sketch &k, int quarters)
{
    CommitText(k, true);
    CommitPending(k);
    if (k.flo.on || (HasMask(k) && LiftFloat(k))) TurnFloat(k, quarters);
    else TurnWhole(k, quarters);
}

void MirrorCommand(Sketch &k, bool left_right)
{
    CommitText(k, true);
    CommitPending(k);
    if (k.flo.on || (HasMask(k) && LiftFloat(k))) MirrorFloat(k, left_right);
    else MirrorWhole(k, left_right);
}

/* Crop: the canvas becomes the picked area (or the floating piece). */
void Crop(Sketch &k)
{
    CommitText(k, true);
    CommitPending(k);
    RECT b;
    bool piece = k.flo.on;
    if (k.flo.on) {
        b = ClipToCanvas(k, FloatBounds(k.flo));
        DropFloat(k);
    } else if (HasMask(k)) {
        b = k.mask_box;
    } else {
        MessageBeep(MB_ICONASTERISK);
        SetHint(k, L"Pick the area to keep first (Select), then Crop");
        return;
    }
    if (IsRectEmpty(&b)) return;
    std::vector<unsigned char> mask = k.mask;
    bool shaped = HasMask(k) && !piece;
    int w = k.canvas_w;
    bool whole = b.left == 0 && b.top == 0 && b.right == k.canvas_w && b.bottom == k.canvas_h;
    /* the canvas stays as it is: over a GIF it must, and a box of the whole canvas changes nothing */
    bool in_place = !k.backdrop.empty() || whole;
    if (in_place) {
        if (whole && !shaped) return;
        PushUndo(k);
    } else {
        ResizeCanvas(k, b.right - b.left, b.bottom - b.top, -b.left, -b.top);
    }
    if (shaped || in_place) { /* outside what was picked, the layers become see-through (the paper white) */
        int ox = in_place ? 0 : b.left, oy = in_place ? 0 : b.top;
        for (Layer &l : k.layers) {
            Pixels &px = Mutable(l);
            for (int y = 0; y < k.canvas_h; ++y)
                for (int x = 0; x < k.canvas_w; ++x) {
                    POINT at = { x, y };
                    unsigned m = shaped ? mask[(size_t)(y + oy) * w + (x + ox)] : PtInRect(&b, at) ? 255u : 0u;
                    if (m == 255) continue;
                    uint32_t &p = px[(size_t)y * k.canvas_w + x];
                    if (l.background) p = Blend(0xFFFFFFFFu, p, m);
                    else p = ((((p >> 24) * m) / 255) << 24) | (p & 0xFFFFFFu);
                }
        }
        ChangedAll(k);
    }
    if (in_place) {
        ClearMask(k);
    } else {
        k.centered = true;
        k.zoom = FitZoom(k);
    }
    Layout(k);
}

/* What has been drawn: the box around the pixels that differ from the empty paper. */
bool ContentBox(const Sketch &k, RECT *box)
{
    int x0 = k.canvas_w, y0 = k.canvas_h, x1 = -1, y1 = -1;
    for (const Layer &l : k.layers) {
        if (!l.visible || !l.px) continue;
        for (int y = 0; y < k.canvas_h; ++y) {
            const uint32_t *row = &(*l.px)[(size_t)y * k.canvas_w];
            for (int x = 0; x < k.canvas_w; ++x) {
                uint32_t p = row[x];
                bool ink = l.background ? (p >> 24) != 0 && (p & 0xFFFFFFu) != 0xFFFFFFu && (p >> 24) > 8 : (p >> 24) > 8;
                if (!ink) continue;
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
        }
    }
    if (x1 < 0) return false;
    *box = RECT{ x0, y0, x1 + 1, y1 + 1 };
    return true;
}

bool AnyDrawing(const Sketch &k)
{
    RECT b;
    return k.flo.on || k.pending.on || ContentBox(k, &b);
}

/* ---- Layers ------------------------------------------------------------------------------------------------ */
void StartRename(Sketch &k, int index);

/* Merge layer `upper` into the one under it. */
void MergeDown(Sketch &k, int upper)
{
    if (upper <= 0 || upper >= (int)k.layers.size()) return;
    Layer &top = k.layers[(size_t)upper];
    Layer &below = k.layers[(size_t)upper - 1];
    Pixels &out = Mutable(below);
    if (top.visible) {
        const Pixels &in = *top.px;
        for (size_t i = 0; i < out.size(); ++i) {
            uint32_t p = in[i];
            unsigned a = (p >> 24) * (unsigned)top.opacity / 255;
            if (a) out[i] = Blend(out[i], p, a);
        }
    }
    k.layers.erase(k.layers.begin() + upper);
}

void LayerCommand(Sketch &k, int cmd)
{
    CommitText(k, true);
    CommitRename(k, true);
    CommitPending(k);
    DropFloat(k);
    int n = (int)k.layers.size();
    k.active = max(0, min(k.active, n - 1));
    switch (cmd) {
    case LC_NEW:
        PushUndo(k);
        k.layers.insert(k.layers.begin() + k.active + 1, MakeLayer(k, std::wstring(Tr(L"Layer ")) + std::to_wstring(++k.layer_counter), 0));
        ++k.active;
        break;
    case LC_COPY: {
        PushUndo(k);
        Layer copy = k.layers[(size_t)k.active];
        copy.name += Tr(L" copy");
        copy.background = false;
        k.layers.insert(k.layers.begin() + k.active + 1, copy);
        ++k.active;
        break;
    }
    case LC_UP:
        if (k.active >= n - 1) return;
        PushUndo(k);
        std::swap(k.layers[(size_t)k.active], k.layers[(size_t)k.active + 1]);
        ++k.active;
        break;
    case LC_DOWN:
        if (k.active <= 0) return;
        PushUndo(k);
        std::swap(k.layers[(size_t)k.active], k.layers[(size_t)k.active - 1]);
        --k.active;
        break;
    case LC_MERGE:
        if (k.active <= 0) return;
        PushUndo(k);
        MergeDown(k, k.active);
        --k.active;
        break;
    case LC_DELETE:
        if (n <= 1) return;
        PushUndo(k);
        k.layers.erase(k.layers.begin() + k.active);
        k.active = max(0, min(k.active, (int)k.layers.size() - 1));
        break;
    }
    Layout(k);
    ChangedAll(k);
}

/* Right-click on a layer: everything that can be done with it. */
void LayerMenu(Sketch &k, int index, POINT at)
{
    if (index < 0 || index >= (int)k.layers.size()) return;
    CommitText(k, true);
    CommitPending(k); /* while its own layer is still the active one */
    DropFloat(k);
    k.active = index;
    Layout(k);
    InvalidateRect(k.window, nullptr, FALSE);
    const Layer &l = k.layers[(size_t)index];
    HMENU menu = CreatePopupMenu();
    HMENU opacity = CreatePopupMenu();
    if (!menu || !opacity) {
        if (menu) DestroyMenu(menu);
        if (opacity) DestroyMenu(opacity);
        return;
    }
    const int levels[] = { 100, 75, 50, 25 };
    for (int i = 0; i < 4; ++i) {
        wchar_t text[16];
        swprintf(text, 16, L"%d%%", levels[i]);
        bool on = abs(l.opacity * 100 / 255 - levels[i]) <= 1;
        AppendMenuW(opacity, MF_STRING | (on ? MF_CHECKED : 0), (UINT_PTR)(20 + i), text);
    }
    AppendMenuW(menu, MF_STRING, 1, L"Rename");
    AppendMenuW(menu, MF_STRING | (l.visible ? MF_CHECKED : 0), 2, L"Show");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)opacity, L"See-through");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 10 + LC_NEW, L"New layer above");
    AppendMenuW(menu, MF_STRING, 10 + LC_COPY, L"Copy layer");
    AppendMenuW(menu, MF_STRING | (index > 0 ? 0 : MF_GRAYED), 10 + LC_MERGE, L"Merge down");
    AppendMenuW(menu, MF_STRING, 3, L"Clear layer");
    AppendMenuW(menu, MF_STRING | (k.layers.size() > 1 ? 0 : MF_GRAYED), 10 + LC_DELETE, L"Delete layer");
    UINT pick = (UINT)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, at.x, at.y, 0, k.window, nullptr);
    DestroyMenu(menu); /* the submenu goes with it */
    if (pick == 1) {
        StartRename(k, index);
    } else if (pick == 2) {
        PushUndo(k);
        k.layers[(size_t)index].visible = !k.layers[(size_t)index].visible;
        ChangedAll(k);
    } else if (pick == 3) {
        PushUndo(k);
        Layer &layer = k.layers[(size_t)index];
        layer.px = std::make_shared<Pixels>((size_t)k.canvas_w * k.canvas_h, layer.background ? 0xFFFFFFFFu : 0u);
        ChangedAll(k);
    } else if (pick >= 20 && pick < 24) {
        PushUndo(k);
        k.layers[(size_t)index].opacity = levels[pick - 20] * 255 / 100;
        ChangedAll(k);
    } else if (pick >= 10 && pick < 10 + LC_COUNT) {
        LayerCommand(k, (int)pick - 10);
    }
}

/* ---- Undo, and finishing whatever is in progress ---------------------------------------------------------------- */
/* The shape, text or floating piece being placed becomes part of the picture. */
void CommitAll(Sketch &k)
{
    CommitText(k, true);
    CommitPending(k);
    DropFloat(k);
}

void UndoStep(Sketch &k)
{
    CommitText(k, false);
    if (k.drag != D_NONE) return;
    CommitPending(k);
    DropFloat(k);
    if (k.undo.empty()) {
        MessageBeep(MB_ICONASTERISK);
        return;
    }
    k.redo.push_back(Snapshot(k));
    DocState s = std::move(k.undo.back());
    k.undo.pop_back();
    Restore(k, s);
    k.wand_live = false;
}

void RedoStep(Sketch &k)
{
    CommitText(k, true);
    if (k.drag != D_NONE) return;
    CommitPending(k);
    DropFloat(k);
    if (k.redo.empty()) {
        MessageBeep(MB_ICONASTERISK);
        return;
    }
    k.undo.push_back(Snapshot(k));
    DocState s = std::move(k.redo.back());
    k.redo.pop_back();
    Restore(k, s);
    k.wand_live = false;
}

/* ---- The ribbon ------------------------------------------------------------------------------------------ */
struct ToolInfo {
    Icon icon;
    const wchar_t *tip;
};

const ToolInfo kTools[SKETCH_TOOL_COUNT] = {
    { I_PEN, L"Pencil (P) - draw freely. Right button: colour 2" },
    { I_LINE, L"Line (L) - Shift: straight across, down or at 45 degrees" },
    { I_ARROW, L"Arrow (A) - Shift: straight across, down or at 45 degrees" },
    { I_BOX, L"Rectangle (R) - Shift: a square" },
    { I_CIRCLE, L"Oval (O) - Shift: a circle" },
    { I_MARKER, L"Highlighter (H) - see-through marker" },
    { I_TEXT, L"Text (T) - click, or drag a box, then type" },
    { I_ERASER, L"Eraser (E) - rubs out: see-through on a layer, white on the background" },
    { I_STEP, L"Numbered steps (N) - each click adds the next number: 1, 2, 3..." },
    { I_BOX, L"" },
    { I_SELECT, L"Select (S) - drag a box. Then drag it to move it, use the handles to resize or turn it. "
                L"Shift adds, Ctrl takes away. Drawing stays inside a picked area" },
    { I_WAND, L"Smart select (W) - click a colour: the area of similar colour is picked. Shift adds, Ctrl takes away" },
    { I_LASSO, L"Free-form select (F) - draw around an area. Shift adds, Ctrl takes away" },
    { I_SELECT, L"" },
    { I_SELECT, L"" },
    { I_SELECT, L"" },
    { I_FILL, L"Fill with colour (K) - fills the area of one colour you click. Right button: colour 2" },
    { I_PICKER, L"Colour picker (I) - click the picture to take its colour. Right button: colour 2" },
    { I_RRECT, L"Rounded rectangle" },
    { I_TRIANGLE, L"Triangle" },
    { I_DIAMOND, L"Diamond" },
    { I_STAR, L"Star" },
    { I_CALLOUT, L"Speech bubble" },
};

struct CmdInfo {
    Icon icon;
    const wchar_t *text;
    const wchar_t *tip;
};

const CmdInfo kCmds[C_COUNT] = {
    { I_PASTE, L"Paste", L"Paste a picture (Ctrl+V). The arrow: paste from a file" },
    { I_CUT, L"Cut", L"Cut the picked area (Ctrl+X)" },
    { I_COPY, L"Copy", L"Copy the picked area, or the whole picture (Ctrl+C)" },
    { I_NONE, L"", L"" },
    { I_NONE, L"", L"" },
    { I_NONE, L"", L"" },
    { I_SELECT, L"Select ▾", L"Select all, nothing, the opposite; delete or soften the picked area" },
    { I_CROP, L"Crop", L"Keep only the picked area (Ctrl+Shift+X)" },
    { I_RESIZE, L"Resize ▾", L"Make the picture larger or smaller; trim the empty edges" },
    { I_ROTATE, L"Rotate ▾", L"Turn the picked area - or the whole picture - by 90 or 180 degrees" },
    { I_FLIP, L"Flip ▾", L"Mirror the picked area - or the whole picture" },
    { I_NONE, L"Outline", L"Shapes get an outline in colour 1" },
    { I_NONE, L"Fill", L"Shapes are filled with colour 2" },
    { I_UNDO, L"", L"Undo (Ctrl+Z)" },
    { I_REDO, L"", L"Redo (Ctrl+Y)" },
    { I_NONE, L"", L"Font and size of the text" },
    { I_NONE, L"B", L"Bold" },
    { I_NONE, L"I", L"Italic" },
    { I_NONE, L"U", L"Underline" },
    { I_NONE, L"Background", L"Text on a box of colour 2, or see-through" },
    { I_NONE, L"−", L"Less alike: picks fewer colours" },
    { I_NONE, L"", L"How alike the colours picked by smart select are" },
    { I_NONE, L"+", L"More alike: picks more colours" },
    { I_NONE, L"Options ▾", L"How smart select works" },
};

const int kShapeTools[] = { SKETCH_LINE, SKETCH_ARROW, SKETCH_BOX, SKETCH_RRECT, SKETCH_CIRCLE,
                            SKETCH_TRIANGLE, SKETCH_DIAMOND, SKETCH_STAR, SKETCH_CALLOUT };

bool TextMode(const Sketch &k) { return k.tool == SKETCH_TEXT || k.edit != nullptr; }

void Layout(Sketch &k)
{
    RECT client;
    GetClientRect(k.window, &client);
    k.buttons.clear();
    k.groups.clear();
    auto add = [&](ButtonKind kind, int index, int x0, int y0, int x1, int y1) {
        k.buttons.push_back({ kind, index, { x0, y0, x1, y1 } });
    };
    auto cell = [&](ButtonKind kind, int index, int x, int row, int w) {
        int y = row == 0 ? ROW_A : ROW_B;
        add(kind, index, x, y, x + w, y + BTN_H);
    };
    const int tall_bottom = ROW_B + BTN_H;
    int x = 8;
    /* Clipboard */
    int gx = x;
    add(B_CMD, C_PASTE, x, ROW_A, x + 52, tall_bottom);
    cell(B_CMD, C_CUT, x + 56, 0, 66);
    cell(B_CMD, C_COPY, x + 56, 1, 66);
    x += 122;
    k.groups.push_back({ gx, x, L"Clipboard" });
    x += 20;
    /* Image: the ways to pick an area, and what to do with the picture */
    gx = x;
    cell(B_TOOL, SKETCH_SELECT, x, 0, 34);
    cell(B_TOOL, SKETCH_LASSO, x + 36, 0, 34);
    cell(B_TOOL, SKETCH_WAND, x + 72, 0, 34);
    cell(B_CMD, C_SELECT_MORE, x, 1, 106);
    cell(B_CMD, C_CROP, x + 110, 0, 88);
    cell(B_CMD, C_RESIZE, x + 110, 1, 88);
    cell(B_CMD, C_ROTATE, x + 202, 0, 86);
    cell(B_CMD, C_FLIP, x + 202, 1, 86);
    x += 288;
    k.groups.push_back({ gx, x, L"Image" });
    x += 20;
    /* Tools */
    gx = x;
    const int tools[2][4] = { { SKETCH_PEN, SKETCH_MARKER, SKETCH_FILL, SKETCH_TEXT },
                              { SKETCH_ERASER, SKETCH_PICKER, SKETCH_STEP, -1 } };
    for (int row = 0; row < 2; ++row)
        for (int col = 0; col < 4; ++col)
            if (tools[row][col] >= 0) cell(B_TOOL, tools[row][col], x + col * 36, row, 34);
    x += 142;
    k.groups.push_back({ gx, x, L"Tools" });
    x += 20;
    /* The group that depends on the tool: text, smart select, or shapes */
    gx = x;
    if (TextMode(k)) {
        cell(B_CMD, C_FONT, x, 0, 240);
        cell(B_CMD, C_BOLD, x, 1, 30);
        cell(B_CMD, C_ITALIC, x + 34, 1, 30);
        cell(B_CMD, C_UNDERLINE, x + 68, 1, 30);
        cell(B_CMD, C_TEXT_BG, x + 108, 1, 132);
        x += 240;
        k.groups.push_back({ gx, x, L"Text" });
    } else if (k.tool == SKETCH_WAND) {
        cell(B_CMD, C_TOL_DOWN, x, 0, 30);
        cell(B_CMD, C_TOL_VALUE, x + 34, 0, 100);
        cell(B_CMD, C_TOL_UP, x + 138, 0, 30);
        cell(B_CMD, C_WAND_MORE, x, 1, 168);
        x += 240;
        k.groups.push_back({ gx, x, L"Smart select" });
    } else {
        for (int i = 0; i < 9; ++i) cell(B_TOOL, kShapeTools[i], x + (i % 5) * 31, i / 5, 29);
        cell(B_CMD, C_OUTLINE, x + 160, 0, 80);
        cell(B_CMD, C_FILL, x + 160, 1, 80);
        x += 240;
        k.groups.push_back({ gx, x, L"Shapes" });
    }
    x += 20;
    /* Size */
    gx = x;
    add(B_SIZE, 0, x, ROW_A, x + 128, tall_bottom);
    x += 128;
    k.groups.push_back({ gx, x, L"Size" });
    x += 20;
    /* Colours: colour 1 and 2, the palette, and any colour */
    gx = x;
    add(B_COLOR1, 0, x, ROW_A, x + 46, tall_bottom);
    add(B_COLOR2, 0, x + 48, ROW_A, x + 94, tall_bottom);
    for (int i = 0; i < PALETTE_COUNT; ++i) {
        int sx = x + 102 + (i % 14) * 18, sy = ROW_A + (i / 14) * 16;
        add(B_COLOR, i, sx, sy, sx + 15, sy + 13);
    }
    /* under the palette, set a little apart: the five colours used last */
    for (int i = 0; i < RECENT_COUNT; ++i) {
        int sx = x + 102 + i * 18, sy = ROW_A + 51;
        add(B_RECENT, i, sx, sy, sx + 15, sy + 13);
    }
    add(B_COLOR_EDIT, 0, x + 102 + 250 + 4, ROW_A, x + 102 + 250 + 4 + 56, tall_bottom);
    x += 102 + 250 + 4 + 56;
    k.groups.push_back({ gx, x, L"Colours" });

    /* the layers panel: the list (top layer first), then the buttons under it */
    int footer_top = client.bottom - FOOTER_H;
    {
        int px = client.right - PANEL_W + 10, pw = PANEL_W - 20;
        int list_top = TOOLBAR_H + 36;
        int cmd_top = footer_top - 2 * 30 - 12;
        int rows = max(1, (cmd_top - 6 - list_top - (k.film ? STRIP_H : k.anim ? LAYER_ROW_H + 6 : 0)) / LAYER_ROW_H);
        int count = (int)k.layers.size();
        int first_max = max(0, count - rows);
        if (k.active != k.layer_seen_active) { /* another layer became the one in use: scroll it into view */
            int active_row = count - 1 - k.active;
            if (active_row < k.layer_first) k.layer_first = active_row;
            if (active_row >= k.layer_first + rows) k.layer_first = active_row - rows + 1;
            k.layer_seen_active = k.active;
        }
        k.layer_first = max(0, min(k.layer_first, first_max));
        for (int row = 0; row < rows && k.layer_first + row < count; ++row) {
            int index = count - 1 - (k.layer_first + row);
            int y = list_top + row * LAYER_ROW_H;
            add(B_LAYER, index, px + 26, y, px + pw, y + LAYER_ROW_H - 2);
            add(B_LAYER_EYE, index, px, y, px + 24, y + LAYER_ROW_H - 2);
        }
        for (int c = 0; c < LC_COUNT; ++c) {
            int bw = (pw - 8) / 3;
            int cx = px + (c % 3) * (bw + 4), cy = cmd_top + (c / 3) * 32;
            add(B_LAYER_CMD, c, cx, cy, cx + bw, cy + 28);
        }
    }
    if (k.anim) LayoutAnim(k, client);
    /* the status bar */
    int fy0 = footer_top + 6, fy1 = footer_top + FOOTER_H - 6;
    add(B_CMD, C_UNDO, 10, fy0, 42, fy1);
    add(B_CMD, C_REDO, 46, fy0, 78, fy1);
    int rx = client.right - 12;
    add(B_INSERT, 0, rx - 140, fy0, rx, fy1);
    rx -= 148;
    add(B_CANCEL, 0, rx - 84, fy0, rx, fy1);
    rx -= 92;
    if (!k.editing) add(B_PLACE, 0, rx - 190, fy0, rx, fy1); /* an edited picture stays where it is */
    rx -= 206;
    add(B_ZOOM_IN, 0, rx - 28, fy0, rx, fy1);
    rx -= 30;
    add(B_ZOOM_LABEL, 0, rx - 62, fy0, rx, fy1);
    rx -= 64;
    add(B_ZOOM_OUT, 0, rx - 28, fy0, rx, fy1);

    /* where the canvas is shown */
    int shown_w = max(1, (int)lroundf(k.canvas_w * k.zoom)), shown_h = max(1, (int)lroundf(k.canvas_h * k.zoom));
    int view_w = client.right - PANEL_W, view_h = client.bottom - TOOLBAR_H - FOOTER_H - (k.film ? STRIP_H : 0);
    int left, top;
    if (k.centered) {
        left = shown_w + 2 * PADDING <= view_w ? (view_w - shown_w) / 2 : PADDING;
        top = shown_h + 2 * PADDING <= view_h ? TOOLBAR_H + (view_h - shown_h) / 2 : TOOLBAR_H + PADDING;
        k.pan_x = PADDING - left;
        k.pan_y = TOOLBAR_H + PADDING - top;
    } else {
        /* moved or zoomed: it goes where it was put, with at least a strip of it still in view */
        const int keep = 60;
        left = max(keep - shown_w, min(PADDING - k.pan_x, view_w - keep));
        top = max(TOOLBAR_H + keep - shown_h, min(TOOLBAR_H + PADDING - k.pan_y, TOOLBAR_H + view_h - keep));
        k.pan_x = PADDING - left;
        k.pan_y = TOOLBAR_H + PADDING - top;
    }
    SetRect(&k.canvas, left, top, left + shown_w, top + shown_h);
    PlaceTextEdit(k);

    if (k.tooltip) {
        TOOLINFOW info = { sizeof(info) };
        info.hwnd = k.window;
        for (UINT i = 0; i < (UINT)k.tip_count + 8; ++i) {
            info.uId = i + 1;
            SendMessageW(k.tooltip, TTM_DELTOOLW, 0, (LPARAM)&info);
        }
        k.tip_count = k.buttons.size();
        info.uFlags = TTF_SUBCLASS;
        for (size_t i = 0; i < k.buttons.size(); ++i) {
            const Button &b = k.buttons[i];
            const wchar_t *tip =
                b.kind == B_TOOL ? kTools[b.index].tip
                : b.kind == B_CMD ? kCmds[b.index].tip
                : b.kind == B_COLOR ? kColorNames[b.index]
                : b.kind == B_COLOR1 ? L"Colour 1: the pen, outlines and text. Click it, then a colour of the palette"
                : b.kind == B_COLOR2 ? L"Colour 2: the right mouse button, fills and the text background. Click it, "
                                       L"then a colour of the palette. X swaps the two"
                : b.kind == B_COLOR_EDIT ? L"Edit colours - make any colour"
                : b.kind == B_RECENT ? L"Recent colours"
                : b.kind == B_SIZE ? L"Size of the pencil, highlighter, eraser, lines and numbers ([ and ] keys)"
                : b.kind == B_PLACE ? L"How the drawing sits with the text once it is in the note"
                : b.kind == B_ZOOM_OUT ? L"Zoom out (Ctrl+mouse wheel, Ctrl+-)"
                : b.kind == B_ZOOM_IN ? L"Zoom in (Ctrl+mouse wheel, Ctrl++)"
                : b.kind == B_ZOOM_LABEL ? L"Click: the whole picture in the window, or 100% (Ctrl+0 / Ctrl+1)"
                : b.kind == B_LAYER ? L"Click to draw on this layer. Double-click to rename it, right-click for more"
                : b.kind == B_LAYER_EYE ? L"Show or hide this layer"
                : b.kind == B_LAYER_CMD ? kLayerCmdTip[b.index]
                : b.kind == B_INSERT ? (k.editing ? L"Put the changed picture back in the note, where it was (Ctrl+Enter)"
                                                  : L"Put the drawing into the note (Ctrl+Enter)")
                : b.kind == B_CANCEL ? L"Close without putting anything in the note"
                                     : nullptr;
            if (!tip || !*tip) continue;
            info.uId = (UINT_PTR)(i + 1);
            info.rect = b.rect;
            info.lpszText = const_cast<wchar_t *>(Tr(tip));
            SendMessageW(k.tooltip, TTM_ADDTOOLW, 0, (LPARAM)&info);
        }
    }
}

int HitButton(const Sketch &k, POINT p)
{
    for (size_t i = 0; i < k.buttons.size(); ++i)
        if (PtInRect(&k.buttons[i].rect, p)) return (int)i;
    return -1;
}

/* ---- Icons (line drawings, like the ribbon of Paint) ------------------------------------------------------------ */
void DrawIcon(Graphics &g, Icon icon, RectF r, Color c)
{
    float x = r.X, y = r.Y, w = r.Width, h = r.Height;
    Pen pen(c, 1.5f);
    pen.SetLineJoin(LineJoinRound);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    SolidBrush ink(c);
    Pen dash(c, 1.3f);
    dash.SetDashStyle(DashStyleDash);
    switch (icon) {
    case I_PASTE: {
        g.DrawRectangle(&pen, x + w * 0.12f, y + h * 0.14f, w * 0.62f, h * 0.8f);
        SolidBrush clip(c);
        g.FillRectangle(&clip, x + w * 0.28f, y + h * 0.04f, w * 0.3f, h * 0.16f);
        SolidBrush paper(Color(255, 255, 255, 255));
        g.FillRectangle(&paper, x + w * 0.42f, y + h * 0.42f, w * 0.52f, h * 0.56f);
        g.DrawRectangle(&pen, x + w * 0.42f, y + h * 0.42f, w * 0.52f, h * 0.56f);
        break;
    }
    case I_CUT:
        g.DrawEllipse(&pen, x + w * 0.08f, y + h * 0.64f, w * 0.3f, h * 0.3f);
        g.DrawEllipse(&pen, x + w * 0.62f, y + h * 0.64f, w * 0.3f, h * 0.3f);
        g.DrawLine(&pen, x + w * 0.32f, y + h * 0.66f, x + w * 0.74f, y + h * 0.04f);
        g.DrawLine(&pen, x + w * 0.68f, y + h * 0.66f, x + w * 0.26f, y + h * 0.04f);
        break;
    case I_COPY:
        g.DrawRectangle(&pen, x + w * 0.08f, y + h * 0.06f, w * 0.56f, h * 0.64f);
        {
            SolidBrush paper(Color(255, 255, 255, 255));
            g.FillRectangle(&paper, x + w * 0.36f, y + h * 0.3f, w * 0.56f, h * 0.64f);
        }
        g.DrawRectangle(&pen, x + w * 0.36f, y + h * 0.3f, w * 0.56f, h * 0.64f);
        break;
    case I_SELECT:
        g.DrawRectangle(&dash, x + w * 0.08f, y + h * 0.14f, w * 0.84f, h * 0.72f);
        break;
    case I_LASSO:
        g.DrawEllipse(&dash, x + w * 0.06f, y + h * 0.08f, w * 0.88f, h * 0.6f);
        g.DrawBezier(&pen, PointF(x + w * 0.3f, y + h * 0.66f), PointF(x + w * 0.22f, y + h * 0.8f),
                     PointF(x + w * 0.4f, y + h * 0.84f), PointF(x + w * 0.3f, y + h * 0.98f));
        break;
    case I_WAND: {
        Pen stick(c, 2.4f);
        stick.SetStartCap(LineCapRound);
        stick.SetEndCap(LineCapRound);
        g.DrawLine(&stick, x + w * 0.1f, y + h * 0.92f, x + w * 0.6f, y + h * 0.42f);
        float cx = x + w * 0.74f, cy = y + h * 0.26f, s = w * 0.2f;
        g.DrawLine(&pen, cx - s, cy, cx + s, cy);
        g.DrawLine(&pen, cx, cy - s, cx, cy + s);
        g.DrawLine(&pen, cx - s * 0.6f, cy - s * 0.6f, cx + s * 0.6f, cy + s * 0.6f);
        g.DrawLine(&pen, cx - s * 0.6f, cy + s * 0.6f, cx + s * 0.6f, cy - s * 0.6f);
        break;
    }
    case I_CROP:
        g.DrawLine(&pen, x + w * 0.24f, y, x + w * 0.24f, y + h * 0.76f);
        g.DrawLine(&pen, x + w * 0.24f, y + h * 0.76f, x + w, y + h * 0.76f);
        g.DrawLine(&pen, x, y + h * 0.24f, x + w * 0.76f, y + h * 0.24f);
        g.DrawLine(&pen, x + w * 0.76f, y + h * 0.24f, x + w * 0.76f, y + h);
        break;
    case I_RESIZE:
        g.DrawRectangle(&pen, x + w * 0.04f, y + h * 0.04f, w * 0.92f, h * 0.92f);
        g.DrawRectangle(&pen, x + w * 0.04f, y + h * 0.5f, w * 0.46f, h * 0.46f);
        g.DrawLine(&pen, x + w * 0.5f, y + h * 0.5f, x + w * 0.82f, y + h * 0.18f);
        g.DrawLine(&pen, x + w * 0.82f, y + h * 0.18f, x + w * 0.6f, y + h * 0.18f);
        g.DrawLine(&pen, x + w * 0.82f, y + h * 0.18f, x + w * 0.82f, y + h * 0.4f);
        break;
    case I_ROTATE:
        g.DrawArc(&pen, x + w * 0.1f, y + h * 0.12f, w * 0.8f, h * 0.8f, 200, 270);
        g.DrawLine(&pen, x + w * 0.12f, y + h * 0.3f, x + w * 0.12f, y + h * 0.56f);
        g.DrawLine(&pen, x + w * 0.12f, y + h * 0.56f, x + w * 0.36f, y + h * 0.5f);
        break;
    case I_FLIP: {
        PointF left[3] = { PointF(x + w * 0.42f, y + h * 0.15f), PointF(x + w * 0.42f, y + h * 0.85f), PointF(x + w * 0.04f, y + h * 0.85f) };
        PointF right[3] = { PointF(x + w * 0.58f, y + h * 0.15f), PointF(x + w * 0.58f, y + h * 0.85f), PointF(x + w * 0.96f, y + h * 0.85f) };
        g.FillPolygon(&ink, left, 3);
        g.DrawPolygon(&pen, right, 3);
        break;
    }
    case I_PEN: {
        PointF body[5] = { PointF(x + w * 0.72f, y + h * 0.06f), PointF(x + w * 0.94f, y + h * 0.28f),
                           PointF(x + w * 0.32f, y + h * 0.9f), PointF(x + w * 0.06f, y + h * 0.94f),
                           PointF(x + w * 0.1f, y + h * 0.68f) };
        g.DrawPolygon(&pen, body, 5);
        g.DrawLine(&pen, x + w * 0.1f, y + h * 0.68f, x + w * 0.32f, y + h * 0.9f);
        break;
    }
    case I_MARKER: {
        Pen thick(Color(150, c.GetR(), c.GetG(), c.GetB()), h * 0.3f);
        thick.SetStartCap(LineCapFlat);
        thick.SetEndCap(LineCapFlat);
        g.DrawLine(&thick, x + w * 0.04f, y + h * 0.78f, x + w * 0.96f, y + h * 0.78f);
        PointF body[4] = { PointF(x + w * 0.56f, y + h * 0.04f), PointF(x + w * 0.86f, y + h * 0.24f),
                           PointF(x + w * 0.56f, y + h * 0.62f), PointF(x + w * 0.3f, y + h * 0.44f) };
        g.DrawPolygon(&pen, body, 4);
        break;
    }
    case I_ERASER: {
        PointF body[4] = { PointF(x + w * 0.5f, y + h * 0.08f), PointF(x + w * 0.94f, y + h * 0.5f),
                           PointF(x + w * 0.56f, y + h * 0.88f), PointF(x + w * 0.1f, y + h * 0.46f) };
        g.DrawPolygon(&pen, body, 4);
        PointF tip[4] = { PointF(x + w * 0.3f, y + h * 0.66f), PointF(x + w * 0.56f, y + h * 0.88f),
                          PointF(x + w * 0.75f, y + h * 0.69f), PointF(x + w * 0.5f, y + h * 0.46f) };
        g.FillPolygon(&ink, tip, 4);
        g.DrawLine(&pen, x + w * 0.3f, y + h * 0.96f, x + w * 0.96f, y + h * 0.96f);
        break;
    }
    case I_FILL: {
        PointF bucket[4] = { PointF(x + w * 0.42f, y + h * 0.1f), PointF(x + w * 0.8f, y + h * 0.48f),
                             PointF(x + w * 0.46f, y + h * 0.82f), PointF(x + w * 0.08f, y + h * 0.44f) };
        g.DrawPolygon(&pen, bucket, 4);
        g.DrawLine(&pen, x + w * 0.08f, y + h * 0.44f, x + w * 0.8f, y + h * 0.48f);
        g.FillEllipse(&ink, x + w * 0.8f, y + h * 0.58f, w * 0.16f, h * 0.26f);
        break;
    }
    case I_PICKER: {
        Pen stem(c, 2.0f);
        g.DrawLine(&stem, x + w * 0.12f, y + h * 0.88f, x + w * 0.62f, y + h * 0.38f);
        g.FillEllipse(&ink, x + w * 0.56f, y + h * 0.06f, w * 0.38f, h * 0.38f);
        g.DrawLine(&pen, x + w * 0.42f, y + h * 0.3f, x + w * 0.7f, y + h * 0.58f);
        break;
    }
    case I_TEXT: {
        FontFamily family(L"Georgia");
        Font font(&family, h * 0.95f, FontStyleBold, UnitPixel);
        StringFormat f;
        f.SetAlignment(StringAlignmentCenter);
        f.SetLineAlignment(StringAlignmentCenter);
        g.DrawString(L"A", -1, &font, RectF(x - 4, y - 2, w + 8, h + 4), &f, &ink);
        break;
    }
    case I_STEP: {
        g.FillEllipse(&ink, x + w * 0.06f, y + h * 0.06f, w * 0.88f, h * 0.88f);
        FontFamily family(UI_FONT);
        Font font(&family, h * 0.6f, FontStyleBold, UnitPixel);
        StringFormat f;
        f.SetAlignment(StringAlignmentCenter);
        f.SetLineAlignment(StringAlignmentCenter);
        SolidBrush white(Color(255, 255, 255, 255));
        g.DrawString(L"1", -1, &font, RectF(x, y + 1, w, h), &f, &white);
        break;
    }
    case I_UNDO:
    case I_REDO: {
        bool undo = icon == I_UNDO;
        GraphicsState s = g.Save();
        if (!undo) {
            g.TranslateTransform(x + w / 2, 0);
            g.ScaleTransform(-1, 1);
            g.TranslateTransform(-(x + w / 2), 0);
        }
        g.DrawArc(&pen, x + w * 0.2f, y + h * 0.18f, w * 0.7f, h * 0.66f, 270, 180);
        g.DrawLine(&pen, x + w * 0.55f, y + h * 0.18f, x + w * 0.12f, y + h * 0.18f);
        g.DrawLine(&pen, x + w * 0.12f, y + h * 0.18f, x + w * 0.3f, y + h * 0.02f);
        g.DrawLine(&pen, x + w * 0.12f, y + h * 0.18f, x + w * 0.3f, y + h * 0.34f);
        g.DrawLine(&pen, x + w * 0.55f, y + h * 0.84f, x + w * 0.3f, y + h * 0.84f);
        g.Restore(s);
        break;
    }
    case I_LINE:
    case I_ARROW:
    case I_BOX:
    case I_RRECT:
    case I_CIRCLE:
    case I_TRIANGLE:
    case I_DIAMOND:
    case I_STAR:
    case I_CALLOUT: {
        Pending p;
        p.tool = icon == I_LINE ? SKETCH_LINE : icon == I_ARROW ? SKETCH_ARROW : icon == I_BOX ? SKETCH_BOX
                 : icon == I_RRECT ? SKETCH_RRECT : icon == I_CIRCLE ? SKETCH_CIRCLE : icon == I_TRIANGLE ? SKETCH_TRIANGLE
                 : icon == I_DIAMOND ? SKETCH_DIAMOND : icon == I_STAR ? SKETCH_STAR : SKETCH_CALLOUT;
        p.line = RGB(c.GetR(), c.GetG(), c.GetB());
        p.width = 1.5f;
        if (TwoPoint(p.tool)) {
            p.a = PointF(x + 1, y + h - 1);
            p.b = PointF(x + w - 1, y + 1);
            if (p.tool == SKETCH_ARROW) p.width = 1.6f;
        } else {
            p.a = PointF(x + 1, y + 2);
            p.b = PointF(x + w - 1, y + h - 2);
        }
        DrawShape(g, p);
        break;
    }
    case I_EYE:
    case I_MORE:
    case I_NONE:
        break;
    }
}

/* ---- Painting ---------------------------------------------------------------------------------------------- */
/* The picture is shown over a chequerboard where it is see-through. */
inline uint32_t Checker(int x, int y)
{
    return ((x >> 3) + (y >> 3)) & 1 ? 0xFFDCDAE2u : 0xFFFFFFFFu;
}

void DrawCanvasPixels(Sketch &k, HDC dc, const RECT &box)
{
    RECT view = ViewRect(k), shown;
    if (!IntersectRect(&shown, &k.canvas, &view) || !IntersectRect(&shown, &shown, &box)) return;
    /* the part of the canvas behind `shown` */
    int sx0 = max(0, (int)floorf((shown.left - k.canvas.left) / k.zoom));
    int sy0 = max(0, (int)floorf((shown.top - k.canvas.top) / k.zoom));
    int sx1 = min(k.canvas_w, (int)ceilf((shown.right - k.canvas.left) / k.zoom) + 1);
    int sy1 = min(k.canvas_h, (int)ceilf((shown.bottom - k.canvas.top) / k.zoom) + 1);
    if (sx1 <= sx0 || sy1 <= sy0) return;
    int sw = sx1 - sx0, sh = sy1 - sy0;
    std::vector<uint32_t> part((size_t)sw * sh);
    for (int y = 0; y < sh; ++y) {
        const uint32_t *in = &k.comp[(size_t)(y + sy0) * k.canvas_w + sx0];
        uint32_t *out = &part[(size_t)y * sw];
        for (int x = 0; x < sw; ++x) {
            uint32_t p = in[x];
            const Film *film = k.film;
            if (film && k.playing && film->show_px.size() == k.comp.size()) p = film->show_px[(size_t)(y + sy0) * k.canvas_w + x + sx0];
            unsigned a = p >> 24;
            if (a == 255) {
                out[x] = p;
                continue;
            }
            uint32_t under = Checker(x + sx0, y + sy0);
            if (!k.backdrop.empty()) {
                uint32_t b = k.backdrop[(size_t)(y + sy0) * k.canvas_w + x + sx0];
                under = Blend(under, b, b >> 24);
            }
            if (film && film->onion > 0 && !k.playing && !film->picking && film->onion_px.size() == k.comp.size()) {
                uint32_t o = film->onion_px[(size_t)(y + sy0) * k.canvas_w + x + sx0];
                under = Blend(under, o, (o >> 24) * (unsigned)film->onion / 100);
            }
            out[x] = Blend(under, p, a);
        }
    }
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = sw;
    info.bmiHeader.biHeight = -sh;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    int dx0 = k.canvas.left + (int)lroundf(sx0 * k.zoom), dy0 = k.canvas.top + (int)lroundf(sy0 * k.zoom);
    int dx1 = k.canvas.left + (int)lroundf(sx1 * k.zoom), dy1 = k.canvas.top + (int)lroundf(sy1 * k.zoom);
    int saved = SaveDC(dc);
    IntersectClipRect(dc, shown.left, shown.top, shown.right, shown.bottom);
    SetStretchBltMode(dc, k.zoom < 1.0f ? HALFTONE : COLORONCOLOR);
    SetBrushOrgEx(dc, 0, 0, nullptr);
    StretchDIBits(dc, dx0, dy0, dx1 - dx0, dy1 - dy0, 0, 0, sw, sh, part.data(), &info, DIB_RGB_COLORS, SRCCOPY);
    RestoreDC(dc, saved);
}

void DrawHandle(Graphics &g, POINT p, bool round)
{
    SolidBrush white(Color(255, 255, 255, 255));
    Pen edge(Color(255, 30, 100, 210), 1.2f);
    float s = (float)HANDLE;
    if (round) {
        g.FillEllipse(&white, p.x - s - 1, p.y - s - 1, 2 * s + 2, 2 * s + 2);
        g.DrawEllipse(&edge, p.x - s - 1, p.y - s - 1, 2 * s + 2, 2 * s + 2);
    } else {
        g.FillRectangle(&white, p.x - s + 0.5f, p.y - s + 0.5f, 2 * s - 1, 2 * s - 1);
        g.DrawRectangle(&edge, p.x - s + 0.5f, p.y - s + 0.5f, 2 * s - 1, 2 * s - 1);
    }
}

/* The three handles that change the size of the canvas, on the screen. */
void CanvasHandles(const Sketch &k, POINT *out)
{
    out[0] = POINT{ k.canvas.right + 4, (k.canvas.top + k.canvas.bottom) / 2 };
    out[1] = POINT{ (k.canvas.left + k.canvas.right) / 2, k.canvas.bottom + 4 };
    out[2] = POINT{ k.canvas.right + 4, k.canvas.bottom + 4 };
}

void DrawOverlays(Sketch &k, HDC dc, const RECT &box)
{
    RECT view = ViewRect(k), clip;
    if (!IntersectRect(&clip, &view, &box)) return;
    /* marching ants around the picked area: white under black dashes (seen on any colour) */
    if (!k.ants.empty() && k.drag != D_RECT_SELECT && k.drag != D_LASSO) {
        std::vector<POINT> pts(k.ants.size());
        std::vector<DWORD> counts(k.ants.size() / 2, 2);
        for (size_t i = 0; i < k.ants.size(); ++i)
            pts[i] = POINT{ k.canvas.left + (LONG)lroundf(k.ants[i].x * k.zoom), k.canvas.top + (LONG)lroundf(k.ants[i].y * k.zoom) };
        int saved = SaveDC(dc);
        IntersectClipRect(dc, clip.left, clip.top, clip.right, clip.bottom);
        HPEN white = CreatePen(PS_SOLID, 1, RGB(255, 255, 255));
        LOGBRUSH lb = { BS_SOLID, RGB(20, 20, 20), 0 };
        DWORD style[2] = { 4, 4 };
        HPEN black = ExtCreatePen(PS_COSMETIC | PS_USERSTYLE, 1, &lb, 2, style);
        SelectObject(dc, white);
        PolyPolyline(dc, pts.data(), counts.data(), (DWORD)counts.size());
        SelectObject(dc, black);
        PolyPolyline(dc, pts.data(), counts.data(), (DWORD)counts.size());
        RestoreDC(dc, saved);
        DeleteObject(white);
        DeleteObject(black);
    }
    Graphics g(dc);
    g.SetClip(Rect(clip.left, clip.top, clip.right - clip.left, clip.bottom - clip.top));
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    Pen blue(Color(255, 30, 100, 210), 1.0f);
    Pen blue_dash(Color(255, 30, 100, 210), 1.0f);
    blue_dash.SetDashStyle(DashStyleDash);
    /* the floating piece */
    if (k.flo.on) {
        const Floating &f = k.flo;
        {
            GraphicsState s = g.Save();
            g.TranslateTransform((REAL)k.canvas.left, (REAL)k.canvas.top);
            g.ScaleTransform(k.zoom, k.zoom);
            PointF c = FloatCentre(f);
            g.TranslateTransform(c.X, c.Y);
            g.RotateTransform((REAL)f.angle);
            g.TranslateTransform(-f.w / 2, -f.h / 2);
            bool sharp = k.zoom >= 1.0f && FloatIsPlain(f);
            g.SetInterpolationMode(sharp ? InterpolationModeNearestNeighbor : InterpolationModeHighQualityBilinear);
            g.SetPixelOffsetMode(PixelOffsetModeHalf);
            Wrap src(f.img, f.iw, f.ih);
            ImageAttributes edge;
            edge.SetWrapMode(WrapModeClamp, Color(0, 0, 0, 0));
            g.DrawImage(&src.bmp, RectF(0, 0, f.w, f.h), 0, 0, (REAL)f.iw, (REAL)f.ih, UnitPixel, &edge);
            g.Restore(s);
        }
        POINT h[9];
        FloatHandles(k, f, h);
        POINT corners[4] = { h[0], h[2], h[4], h[6] };
        PointF poly[4];
        for (int i = 0; i < 4; ++i) poly[i] = PointF((REAL)corners[i].x, (REAL)corners[i].y);
        g.DrawPolygon(&blue_dash, poly, 4);
        g.DrawLine(&blue, h[1].x, h[1].y, h[8].x, h[8].y);
        for (int i = 0; i < 8; ++i) DrawHandle(g, h[i], false);
        DrawHandle(g, h[8], true);
    }
    /* the shape being placed: its frame and handles */
    if (k.pending.on) {
        PointF hp[8];
        int n = PendingHandles(k.pending, hp);
        if (n == 8) {
            POINT a = ToScreen(k, hp[0]), b = ToScreen(k, hp[4]);
            g.DrawRectangle(&blue_dash, (REAL)a.x, (REAL)a.y, (REAL)(b.x - a.x), (REAL)(b.y - a.y));
        }
        for (int i = 0; i < n; ++i) DrawHandle(g, ToScreen(k, hp[i]), n == 2);
    }
    /* the box or outline being dragged */
    if (k.drag == D_RECT_SELECT || (k.drag == D_TEXT_BOX)) {
        int x0 = min(k.sel_a.x, k.sel_b.x), y0 = min(k.sel_a.y, k.sel_b.y);
        g.DrawRectangle(&blue_dash, x0, y0, abs(k.sel_b.x - k.sel_a.x), abs(k.sel_b.y - k.sel_a.y));
    }
    if (k.drag == D_LASSO && k.lasso.size() > 1) {
        std::vector<PointF> pts;
        for (POINT q : k.lasso) pts.push_back(PointF((REAL)q.x, (REAL)q.y));
        g.DrawLines(&blue_dash, pts.data(), (INT)pts.size());
    }
    /* the text box */
    if (k.edit) {
        POINT a = ToScreen(k, PointF((REAL)k.text_rect.left, (REAL)k.text_rect.top));
        POINT b = ToScreen(k, PointF((REAL)k.text_rect.right, (REAL)k.text_rect.bottom));
        g.DrawRectangle(&blue_dash, a.x - 2, a.y - 2, b.x - a.x + 3, b.y - a.y + 3);
    }
    /* the canvas size handles, or the new size while dragging them */
    if (k.drag == D_CANVAS_SIZE) {
        g.DrawRectangle(&blue_dash, (REAL)k.canvas.left, (REAL)k.canvas.top, k.new_w * k.zoom, k.new_h * k.zoom);
    } else if (!k.flo.on && !k.pending.on && k.drag == D_NONE) {
        POINT ch[3];
        CanvasHandles(k, ch);
        for (POINT p : ch) DrawHandle(g, p, false);
    }
    /* the size of the pencil, eraser or highlighter, around the mouse */
    bool brush = k.tool == SKETCH_PEN || k.tool == SKETCH_ERASER || k.tool == SKETCH_MARKER;
    if (brush && k.mouse_in && !k.space && (k.drag == D_NONE || k.drag == D_STROKE)) {
        float d = PenWidth(k) * k.zoom;
        if (d >= 5.0f) {
            Pen ring_w(Color(200, 255, 255, 255), 2.5f), ring(Color(220, 40, 40, 48), 1.0f);
            g.DrawEllipse(&ring_w, k.mouse.x - d / 2, k.mouse.y - d / 2, d, d);
            g.DrawEllipse(&ring, k.mouse.x - d / 2, k.mouse.y - d / 2, d, d);
        }
    }
}

RECT BrushRingRect(const Sketch &k, POINT p)
{
    int r = (int)(PenWidth(k) * k.zoom / 2) + 4;
    return RECT{ p.x - r, p.y - r, p.x + r + 1, p.y + r + 1 };
}

void Paint(Sketch &k, HDC dc)
{
    RECT client;
    GetClientRect(k.window, &client);
    int w = client.right, h = client.bottom;
    if (w < 1 || h < 1) return;
    if (!k.back_dc || k.back_w != w || k.back_h != h) { /* (re)make the picture of the window */
        if (k.back_dc) {
            SelectObject(k.back_dc, k.back_old);
            DeleteDC(k.back_dc);
            k.back_dc = nullptr;
        }
        if (k.back_bmp) DeleteObject(k.back_bmp);
        k.back_bmp = nullptr;
        BITMAPINFO info = {};
        info.bmiHeader.biSize = sizeof(info.bmiHeader);
        info.bmiHeader.biWidth = w;
        info.bmiHeader.biHeight = -h;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        void *bits = nullptr;
        k.back_dc = CreateCompatibleDC(dc);
        k.back_bmp = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!k.back_dc || !k.back_bmp) return;
        k.back_old = SelectObject(k.back_dc, k.back_bmp);
        k.back_w = w;
        k.back_h = h;
        k.back_ok = false;
    }
    if (!k.comp_ok || k.comp.size() != (size_t)k.canvas_w * k.canvas_h) Recomposite(k, RECT{ 0, 0, k.canvas_w, k.canvas_h });
    HDC memory = k.back_dc;
    RECT view = ViewRect(k);
    RECT box;
    GetClipBox(dc, &box);
    /* only the canvas needs painting (drawing, dragging): the ribbon and panels in the picture are still right */
    bool partial = k.back_ok && !IsRectEmpty(&box) && box.left >= view.left && box.top >= view.top &&
                   box.right <= view.right && box.bottom <= view.bottom;
    if (!partial) box = RECT{ 0, 0, w, h };

    if (!partial) {
        RdBegin(memory, w, h);
        RdFillRect(&box, C_GROUND);
        RECT top = { 0, 0, w, TOOLBAR_H };
        RdFillRect(&top, C_BAR);
        RdLine(0, TOOLBAR_H - 1, w, TOOLBAR_H - 1, C_BORDER, 1.0f);
        RECT bottom = { 0, h - FOOTER_H, w, h };
        RdFillRect(&bottom, C_BAR);
        RdLine(0, h - FOOTER_H, w, h - FOOTER_H, C_BORDER, 1.0f);
        RECT panel = { w - PANEL_W, TOOLBAR_H, w, h - FOOTER_H };
        RdFillRect(&panel, C_BAR);
        RdLine(panel.left, panel.top, panel.left, panel.bottom, C_BORDER, 1.0f);
        if (k.film) {
            RECT strip = { 0, h - FOOTER_H - STRIP_H, w - PANEL_W, h - FOOTER_H };
            RdFillRect(&strip, C_BAR);
            RdLine(0, strip.top, strip.right, strip.top, C_BORDER, 1.0f);
        }
        RECT title = { panel.left + 12, panel.top + 8, panel.right - 8, panel.top + 30 };
        RdText(L"Layers", &title, UI_FONT, 13.0f, 600, C_TEXT, RD_ALIGN_LEFT);
        bool area = HasMask(k) || k.flo.on;
        for (size_t i = 0; i < k.buttons.size(); ++i) {
            const Button &b = k.buttons[i];
            RECT r = b.rect;
            bool hot = (int)i == k.hot;
            switch (b.kind) {
            case B_PLAY:
            case B_FILM:
            case B_FRAME:
                PaintAnimButton(k, b, hot);
                break;
            case B_TOOL: {
                bool on = b.index == k.tool;
                if (on) {
                    RdFillRound(&r, 5.0f, C_SELECTED);
                    RdStrokeRound(&r, 5.0f, C_SELECTED_EDGE, 1.0f);
                } else if (hot) {
                    RdFillRound(&r, 5.0f, C_HOVER);
                }
                break;
            }
            case B_CMD: {
                int c = b.index;
                bool on = (c == C_OUTLINE && k.shape_outline) || (c == C_FILL && k.shape_filled) ||
                          (c == C_BOLD && k.font.lfWeight >= FW_BOLD) || (c == C_ITALIC && k.font.lfItalic) ||
                          (c == C_UNDERLINE && k.font.lfUnderline) || (c == C_TEXT_BG && k.text_opaque);
                bool usable = !((c == C_CUT || c == C_CROP) && !area) && !(c == C_UNDO && k.undo.empty() && !k.pending.on && !k.flo.on) &&
                              !(c == C_REDO && k.redo.empty());
                if (c == C_TOL_VALUE) {
                    wchar_t value[32];
                    swprintf(value, 32, Tr(L"Tolerance %d%%"), k.tolerance);
                    RdText(value, &r, UI_FONT, 12.0f, 400, C_TEXT, RD_ALIGN_CENTER);
                    break;
                }
                bool framed = c == C_SELECT_MORE || c == C_FONT || c == C_WAND_MORE || c == C_TOL_DOWN || c == C_TOL_UP ||
                              c == C_OUTLINE || c == C_FILL || c == C_BOLD || c == C_ITALIC || c == C_UNDERLINE ||
                              c == C_TEXT_BG;
                if (on) {
                    RdFillRound(&r, 5.0f, C_SELECTED);
                    RdStrokeRound(&r, 5.0f, C_SELECTED_EDGE, 1.0f);
                } else if (hot && usable) {
                    RdFillRound(&r, 5.0f, C_HOVER);
                } else if (framed) {
                    RdFillRound(&r, 5.0f, RGB(255, 255, 255));
                    RdStrokeRound(&r, 5.0f, C_BORDER, 1.0f);
                }
                COLORREF tc = usable ? C_TEXT : C_DISABLED;
                if (c == C_PASTE) {
                    RECT label = { r.left, r.bottom - 26, r.right, r.bottom - 4 };
                    RdText(L"Paste", &label, UI_FONT, 12.0f, 400, tc, RD_ALIGN_CENTER);
                    RECT arrow = { r.left, r.bottom - 12, r.right, r.bottom + 2 };
                    RdText(L"▾", &arrow, UI_FONT, 9.0f, 400, tc, RD_ALIGN_CENTER);
                } else if (c == C_FONT) {
                    wchar_t label[LF_FACESIZE + 32];
                    swprintf(label, LF_FACESIZE + 32, L"%ls, %d px  ▾", k.font.lfFaceName, FontPixels(k));
                    RdText(label, &r, UI_FONT, 12.0f, 400, tc, RD_ALIGN_CENTER);
                } else if (c == C_BOLD || c == C_ITALIC || c == C_UNDERLINE) {
                    RdStyledText(kCmds[c].text, &r, L"Georgia", 15.0f, c == C_BOLD ? 800 : 400,
                                 c == C_ITALIC ? RD_STYLE_ITALIC : c == C_UNDERLINE ? RD_STYLE_UNDERLINE : 0, tc,
                                 RD_ALIGN_CENTER);
                } else if (c == C_OUTLINE || c == C_FILL) {
                    RECT label = { r.left + 30, r.top, r.right, r.bottom };
                    RdText(kCmds[c].text, &label, UI_FONT, 12.0f, 400, tc, RD_ALIGN_LEFT);
                } else if (c == C_TEXT_BG) {
                    RdText(k.text_opaque ? L"Background: filled" : L"Background: none", &r, UI_FONT, 12.0f, 400, tc, RD_ALIGN_CENTER);
                } else if (kCmds[c].icon != I_NONE && *kCmds[c].text) {
                    RECT label = { r.left + 30, r.top, r.right - 2, r.bottom };
                    RdText(kCmds[c].text, &label, UI_FONT, 12.0f, 400, tc, RD_ALIGN_LEFT);
                } else if (kCmds[c].icon == I_NONE) {
                    RdText(kCmds[c].text, &r, UI_FONT, c == C_TOL_DOWN || c == C_TOL_UP ? 16.0f : 12.0f, 400, tc, RD_ALIGN_CENTER);
                }
                break;
            }
            case B_SIZE: {
                /* the line it draws, in numbers above, the slider under them: 1 ... 100 pixels */
                int d = max(1, min(24, (int)k.size));
                RECT dot = { r.left + 8, (r.top + 18) - d / 2, r.left + 56, (r.top + 18) - d / 2 + d };
                RdFillRound(&dot, d / 2.0f, k.c1 == RGB(255, 255, 255) ? RGB(150, 150, 158) : k.c1);
                wchar_t value[24];
                swprintf(value, 24, L"%d px", (int)(k.size + 0.5f));
                RECT label = { r.left + 66, r.top + 4, r.right, r.top + 32 };
                RdText(value, &label, UI_FONT, 13.0f, 600, C_TEXT, RD_ALIGN_LEFT);
                int tx0 = r.left + 8, tx1 = r.right - 8, ty = r.bottom - 14;
                RdLine(tx0, ty, tx1, ty, RGB(205, 200, 215), 4.0f);
                float t = sqrtf((k.size - BRUSH_MIN) / (BRUSH_MAX - BRUSH_MIN));
                int thumb = tx0 + (int)(t * (tx1 - tx0));
                RdLine(tx0, ty, thumb, ty, C_ACCENT, 4.0f);
                RECT knob = { thumb - 7, ty - 7, thumb + 7, ty + 7 };
                RdFillRound(&knob, 7.0f, RGB(255, 255, 255));
                RdStrokeRound(&knob, 7.0f, C_ACCENT, 2.0f);
                break;
            }
            case B_COLOR1:
            case B_COLOR2: {
                bool on = (b.kind == B_COLOR1) == (k.slot == 0);
                if (on) {
                    RdFillRound(&r, 5.0f, C_SELECTED);
                    RdStrokeRound(&r, 5.0f, C_SELECTED_EDGE, 1.0f);
                } else if (hot) {
                    RdFillRound(&r, 5.0f, C_HOVER);
                }
                int s = b.kind == B_COLOR1 ? 30 : 24;
                int cx = (r.left + r.right) / 2, cy = r.top + 20;
                RECT sw = { cx - s / 2, cy - s / 2, cx + s / 2, cy + s / 2 };
                RdFillRound(&sw, 3.0f, b.kind == B_COLOR1 ? k.c1 : k.c2);
                RdStrokeRound(&sw, 3.0f, RGB(150, 146, 160), 1.0f);
                RECT label = { r.left - 2, r.bottom - 24, r.right + 2, r.bottom - 2 };
                RdText(b.kind == B_COLOR1 ? L"Colour 1" : L"Colour 2", &label, UI_FONT, 11.0f, 400, C_TEXT, RD_ALIGN_CENTER);
                break;
            }
            case B_COLOR: {
                COLORREF c = kColors[b.index];
                if (hot) {
                    RECT ring = { r.left - 2, r.top - 2, r.right + 2, r.bottom + 2 };
                    RdStrokeRound(&ring, 3.0f, C_SELECTED_EDGE, 1.5f);
                }
                RdFillRound(&r, 2.0f, c);
                RdStrokeRound(&r, 2.0f, RGB(180, 178, 188), 1.0f);
                break;
            }
            case B_RECENT: {
                bool filled = b.index < g_recent_used; /* empty places show as outlines */
                if (hot && filled) {
                    RECT ring = { r.left - 2, r.top - 2, r.right + 2, r.bottom + 2 };
                    RdStrokeRound(&ring, 3.0f, C_SELECTED_EDGE, 1.5f);
                }
                if (filled) RdFillRound(&r, 2.0f, g_recent_colours[b.index]);
                RdStrokeRound(&r, 2.0f, RGB(180, 178, 188), 1.0f);
                break;
            }
            case B_COLOR_EDIT: {
                if (hot) RdFillRound(&r, 5.0f, C_HOVER);
                RECT line1 = { r.left - 4, r.bottom - 32, r.right + 4, r.bottom - 17 };
                RECT line2 = { r.left - 4, r.bottom - 17, r.right + 4, r.bottom - 2 };
                RdText(L"Edit", &line1, UI_FONT, 11.0f, 400, C_TEXT, RD_ALIGN_CENTER);
                RdText(L"colours", &line2, UI_FONT, 11.0f, 400, C_TEXT, RD_ALIGN_CENTER);
                break;
            }
            case B_INSERT:
                RdFillRound(&r, 5.0f, hot ? RGB(46, 120, 205) : C_ACCENT);
                RdText(k.editing ? L"Save to note" : L"Insert into note", &r, UI_FONT, 13.0f, 600, RGB(255, 255, 255), RD_ALIGN_CENTER);
                break;
            case B_PLACE: {
                RdFillRound(&r, 5.0f, hot ? C_HOVER : RGB(255, 255, 255));
                RdStrokeRound(&r, 5.0f, C_BORDER, 1.0f);
                wchar_t label[64];
                swprintf(label, 64, Tr(L"Place: %ls ▾"), Tr(kPlaceShort[k.placement]));
                RdText(label, &r, UI_FONT, 12.0f, 400, C_TEXT, RD_ALIGN_CENTER);
                break;
            }
            case B_CANCEL:
                RdFillRound(&r, 5.0f, hot ? C_HOVER : RGB(255, 255, 255));
                RdStrokeRound(&r, 5.0f, C_BORDER, 1.0f);
                RdText(L"Cancel", &r, UI_FONT, 13.0f, 400, C_TEXT, RD_ALIGN_CENTER);
                break;
            case B_ZOOM_OUT:
            case B_ZOOM_IN:
            case B_ZOOM_LABEL: {
                if (hot) RdFillRound(&r, 5.0f, C_HOVER);
                wchar_t label[16];
                if (b.kind == B_ZOOM_OUT) wcscpy_s(label, L"−");
                else if (b.kind == B_ZOOM_IN) wcscpy_s(label, L"+");
                else swprintf(label, 16, L"%d%%", (int)(k.zoom * 100.0f + 0.5f));
                RdText(label, &r, UI_FONT, b.kind == B_ZOOM_LABEL ? 12.5f : 17.0f, 400, C_TEXT, RD_ALIGN_CENTER);
                break;
            }
            case B_LAYER: {
                bool on = b.index == k.active;
                const Layer &layer = k.layers[(size_t)b.index];
                if (on) {
                    RdFillRound(&r, 5.0f, C_SELECTED);
                    RdStrokeRound(&r, 5.0f, C_SELECTED_EDGE, 1.0f);
                } else if (hot) {
                    RdFillRound(&r, 5.0f, C_HOVER);
                }
                RECT label = { r.left + 58, r.top, r.right - 4, r.bottom };
                std::wstring name = layer.name;
                if (layer.opacity < 255) name += L"  " + std::to_wstring(layer.opacity * 100 / 255 + (layer.opacity * 100 % 255 > 127)) + L"%";
                RdText(name.c_str(), &label, UI_FONT, 12.5f, on ? 600 : 400, layer.visible ? C_TEXT : C_DISABLED, RD_ALIGN_LEFT);
                break;
            }
            case B_LAYER_EYE: {
                const Layer &layer = k.layers[(size_t)b.index];
                RECT tick = { r.left + 3, r.top + 10, r.left + 21, r.top + 28 };
                RdFillRound(&tick, 4.0f, layer.visible ? C_ACCENT : RGB(255, 255, 255));
                RdStrokeRound(&tick, 4.0f, layer.visible ? C_ACCENT : RGB(150, 146, 160), 1.0f);
                if (layer.visible) RdText(L"✓", &tick, UI_FONT, 12.0f, 700, RGB(255, 255, 255), RD_ALIGN_CENTER);
                break;
            }
            case B_LAYER_CMD: {
                bool usable = !((b.index == LC_UP && k.active >= (int)k.layers.size() - 1) ||
                                (b.index == LC_DOWN && k.active <= 0) || (b.index == LC_MERGE && k.active <= 0) ||
                                (b.index == LC_DELETE && k.layers.size() <= 1));
                RdFillRound(&r, 5.0f, hot && usable ? C_HOVER : RGB(255, 255, 255));
                RdStrokeRound(&r, 5.0f, C_BORDER, 1.0f);
                RdText(kLayerCmdText[b.index], &r, UI_FONT, 12.0f, 400, usable ? C_TEXT : C_DISABLED, RD_ALIGN_CENTER);
                break;
            }
            }
        }
        for (size_t gi = 0; gi < k.groups.size(); ++gi) {
            const Group &grp = k.groups[gi];
            int mid = (grp.x0 + grp.x1) / 2;
            RECT cap = { mid - 90, TOOLBAR_H - 21, mid + 90, TOOLBAR_H - 4 };
            RdText(grp.text, &cap, UI_FONT, 11.5f, 400, C_MUTED, RD_ALIGN_CENTER);
            if (gi + 1 < k.groups.size()) RdLine(grp.x1 + 10, 8, grp.x1 + 10, TOOLBAR_H - 8, C_BORDER, 1.0f);
        }
        /* the status bar: where the mouse is, the size of the picked area, the size of the picture, then the hint */
        {
            int fy = h - FOOTER_H;
            wchar_t text[64];
            RECT r = { 92, fy, 210, h };
            PointF m = ToCanvas(k, k.mouse);
            if (k.mouse_in && m.X >= 0 && m.Y >= 0 && m.X < k.canvas_w && m.Y < k.canvas_h)
                swprintf(text, 64, L"✛  %d, %d px", (int)m.X, (int)m.Y);
            else
                text[0] = 0;
            RdText(text, &r, UI_FONT, 12.0f, 400, C_MUTED, RD_ALIGN_LEFT);
            r = RECT{ 214, fy, 336, h };
            text[0] = 0;
            if (k.flo.on) swprintf(text, 64, L"⬚  %d × %d px", (int)lroundf(k.flo.w), (int)lroundf(k.flo.h));
            else if (HasMask(k)) swprintf(text, 64, L"⬚  %d × %d px", (int)(k.mask_box.right - k.mask_box.left), (int)(k.mask_box.bottom - k.mask_box.top));
            else if (k.drag == D_RECT_SELECT) {
                PointF a = ToCanvas(k, k.sel_a), b2 = ToCanvas(k, k.sel_b);
                swprintf(text, 64, L"⬚  %d × %d px", (int)fabsf(b2.X - a.X), (int)fabsf(b2.Y - a.Y));
            }
            RdText(text, &r, UI_FONT, 12.0f, 400, C_MUTED, RD_ALIGN_LEFT);
            r = RECT{ 340, fy, 470, h };
            swprintf(text, 64, L"▣  %d × %d px", k.drag == D_CANVAS_SIZE ? k.new_w : k.canvas_w,
                     k.drag == D_CANVAS_SIZE ? k.new_h : k.canvas_h);
            RdText(text, &r, UI_FONT, 12.0f, 400, C_MUTED, RD_ALIGN_LEFT);
            int right = w;
            for (const Button &b : k.buttons)
                if (b.kind == B_ZOOM_OUT) right = b.rect.left - 12;
            r = RECT{ 478, fy, right, h };
            RdText(k.hint.c_str(), &r, UI_FONT, 12.0f, 400, C_MUTED, RD_ALIGN_LEFT);
        }
        RdEnd();

        /* the pictures on the buttons, the layer thumbnails */
        Graphics g(memory);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);
        for (const Button &b : k.buttons) {
            const RECT &r = b.rect;
            Color ink(255, 50, 50, 58), dim(255, 170, 168, 176);
            if (b.kind == B_PLAY || b.kind == B_FRAME) {
                PaintAnimPicture(k, g, b);
            } else if (b.kind == B_TOOL) {
                float s = b.index == SKETCH_TEXT ? 18.0f : 18.0f;
                float cx = (r.left + r.right) / 2.0f, cy = (r.top + r.bottom) / 2.0f;
                DrawIcon(g, kTools[b.index].icon, RectF(cx - s / 2, cy - s / 2, s, s), ink);
            } else if (b.kind == B_CMD) {
                int c = b.index;
                Icon icon = kCmds[c].icon;
                if (icon == I_NONE && c != C_OUTLINE && c != C_FILL) continue;
                bool usable = !((c == C_CUT || c == C_CROP) && !(HasMask(k) || k.flo.on)) &&
                              !(c == C_UNDO && k.undo.empty() && !k.pending.on && !k.flo.on) && !(c == C_REDO && k.redo.empty());
                Color col = usable ? ink : dim;
                if (c == C_PASTE) {
                    DrawIcon(g, icon, RectF((r.left + r.right) / 2.0f - 13, (REAL)r.top + 4, 26, 26), col);
                } else if (c == C_OUTLINE || c == C_FILL) {
                    RectF sw((REAL)r.left + 8, (REAL)r.top + 8, 16, 14);
                    if (c == C_FILL) {
                        SolidBrush fill(ToColor(k.c2));
                        g.FillRectangle(&fill, sw);
                        Pen edge(Color(255, 150, 146, 160), 1.0f);
                        g.DrawRectangle(&edge, sw);
                    } else {
                        Pen edge(ToColor(k.c1 == RGB(255, 255, 255) ? RGB(150, 146, 160) : k.c1), 2.0f);
                        g.DrawRectangle(&edge, sw);
                    }
                } else if (c == C_UNDO || c == C_REDO) {
                    float cx = (r.left + r.right) / 2.0f, cy = (r.top + r.bottom) / 2.0f;
                    DrawIcon(g, icon, RectF(cx - 9, cy - 8, 18, 16), col);
                } else {
                    DrawIcon(g, icon, RectF((REAL)r.left + 7, (r.top + r.bottom) / 2.0f - 9, 18, 18), col);
                }
            } else if (b.kind == B_COLOR_EDIT) {
                /* a colour wheel */
                float cx = (r.left + r.right) / 2.0f, cy = (REAL)r.top + 16, rad = 11;
                for (int i = 0; i < 12; ++i) {
                    float hue = i / 12.0f * 6.0f;
                    int sector = (int)hue;
                    float f = hue - sector;
                    BYTE q = (BYTE)(255 * (1 - f)), t = (BYTE)(255 * f);
                    BYTE rr = 0, gg = 0, bb = 0;
                    switch (sector) {
                    case 0: rr = 255; gg = t; break;
                    case 1: rr = q; gg = 255; break;
                    case 2: gg = 255; bb = t; break;
                    case 3: gg = q; bb = 255; break;
                    case 4: rr = t; bb = 255; break;
                    default: rr = 255; bb = q; break;
                    }
                    SolidBrush slice(Color(255, rr, gg, bb));
                    g.FillPie(&slice, cx - rad, cy - rad, 2 * rad, 2 * rad, i * 30.0f - 90, 31.0f);
                }
            } else if (b.kind == B_LAYER) {
                /* a small picture of the layer */
                const Layer &l = k.layers[(size_t)b.index];
                const int tw = 44, th = 30;
                Pixels thumb((size_t)tw * th);
                float s = max((float)k.canvas_w / tw, (float)k.canvas_h / th);
                for (int y = 0; y < th; ++y)
                    for (int x = 0; x < tw; ++x) {
                        int sx = (int)((x + 0.5f) * s), sy = (int)((y + 0.5f) * s);
                        uint32_t bg = ((x >> 2) + (y >> 2)) & 1 ? 0xFFDCDAE2u : 0xFFFFFFFFu;
                        if (sx >= k.canvas_w || sy >= k.canvas_h) {
                            thumb[(size_t)y * tw + x] = 0xFFEEECF2u;
                            continue;
                        }
                        uint32_t p = (*l.px)[(size_t)sy * k.canvas_w + sx];
                        thumb[(size_t)y * tw + x] = Blend(bg, p, p >> 24);
                    }
                Wrap pic(thumb, tw, th);
                int ty = (r.top + r.bottom) / 2 - th / 2;
                g.DrawImage(&pic.bmp, r.left + 6, ty, tw, th);
                Pen edge(Color(255, 200, 196, 210), 1.0f);
                g.DrawRectangle(&edge, r.left + 6, ty, tw, th);
            }
        }
    } else {
        HBRUSH ground = CreateSolidBrush(C_GROUND);
        FillRect(memory, &box, ground);
        DeleteObject(ground);
    }

    /* the canvas: shadow, the picture, the frame, then everything drawn over it */
    {
        RECT clip;
        if (IntersectRect(&clip, &view, &box)) {
            int saved = SaveDC(memory);
            IntersectClipRect(memory, clip.left, clip.top, clip.right, clip.bottom);
            if (!partial) {
                HBRUSH ground = CreateSolidBrush(C_GROUND);
                FillRect(memory, &view, ground);
                DeleteObject(ground);
            }
            HBRUSH shade = CreateSolidBrush(RGB(214, 210, 222));
            RECT shadow = { k.canvas.left + 3, k.canvas.top + 3, k.canvas.right + 3, k.canvas.bottom + 3 };
            FillRect(memory, &shadow, shade);
            DeleteObject(shade);
            DrawCanvasPixels(k, memory, clip);
            RestoreDC(memory, saved);
            DrawOverlays(k, memory, clip);
        }
    }
    BitBlt(dc, box.left, box.top, box.right - box.left, box.bottom - box.top, memory, box.left, box.top, SRCCOPY);
    if (!partial) k.back_ok = true;
}

/* ---- Commands --------------------------------------------------------------------------------------------- */
void SetTool(Sketch &k, int tool)
{
    if (tool < 0 || tool >= SKETCH_TOOL_COUNT) return;
    if (tool == SKETCH_MOVE || tool == SKETCH_ROTATE || tool == SKETCH_OBJECT) tool = SKETCH_SELECT;
    if (tool == SKETCH_BLOCK) tool = SKETCH_BOX;
    CommitText(k, true);
    CommitRename(k, true);
    CommitPending(k);
    if (tool != SKETCH_SELECT && tool != SKETCH_LASSO && tool != SKETCH_WAND) DropFloat(k);
    if (tool != SKETCH_PICKER) k.prev_tool = tool;
    k.tool = tool;
    k.wand_live = false;
    const wchar_t *hint =
        tool == SKETCH_SELECT ? L"Drag a box to pick an area - then drag it to move it. Shift adds, Ctrl takes away"
        : tool == SKETCH_LASSO ? L"Draw around an area to pick it - then drag it to move it. Shift adds, Ctrl takes away"
        : tool == SKETCH_WAND ? L"Click a colour - drag left or right while holding the button to pick fewer or more colours"
        : tool == SKETCH_TEXT ? L"Click where the text goes, or drag a box for it"
        : tool == SKETCH_FILL ? L"Click an area to fill it with colour 1 (right button: colour 2)"
        : tool == SKETCH_PICKER ? L"Click the picture to take its colour (right button: colour 2)"
        : IsShape(tool) ? L"Drag to draw - then use the handles to change it, or drag it. Shift keeps it even"
        : HasMask(k) ? L"Drawing stays inside the picked area - Ctrl+D picks nothing"
                     : L"Right mouse button: draws with colour 2";
    SetHint(k, hint);
    Layout(k);
    InvalidateRect(k.window, nullptr, FALSE);
}

/* Colour 1, colour 2 and the colours used last (newest first) come back the next time the board opens. */
void RememberBoardColour(const Sketch &k, COLORREF c)
{
    int at = 0;
    while (at < g_recent_used && g_recent_colours[at] != c) ++at;
    if (at == g_recent_used && g_recent_used < RECENT_COUNT) ++g_recent_used;
    if (at >= RECENT_COUNT) at = RECENT_COUNT - 1;
    for (; at > 0; --at) g_recent_colours[at] = g_recent_colours[at - 1];
    g_recent_colours[0] = c;
    if (!g_colour_file[0]) return;
    wchar_t text[96] = L"";
    for (int i = 0; i < g_recent_used; ++i) {
        size_t used = wcslen(text);
        _snwprintf_s(text + used, _countof(text) - used, _TRUNCATE, L"%s%06lX", i ? L"," : L"",
                     (unsigned long)g_recent_colours[i]);
    }
    WritePrivateProfileStringW(L"Colors", L"Board", text, g_colour_file);
    _snwprintf_s(text, _countof(text), _TRUNCATE, L"%06lX,%06lX", (unsigned long)k.c1, (unsigned long)k.c2);
    WritePrivateProfileStringW(L"Colors", L"BoardPair", text, g_colour_file);
}

int ReadColours(const wchar_t *key, COLORREF *out, int most)
{
    wchar_t text[96] = L"";
    if (!g_colour_file[0]) return 0;
    GetPrivateProfileStringW(L"Colors", key, L"", text, (DWORD)_countof(text), g_colour_file);
    const wchar_t *at = text;
    int count = 0;
    while (*at && count < most) {
        wchar_t *end = nullptr;
        unsigned long value = wcstoul(at, &end, 16);
        if (end == at) break;
        out[count++] = (COLORREF)(value & 0xFFFFFF);
        at = *end == L',' ? end + 1 : end;
    }
    return count;
}

/* A colour was chosen: it goes to colour 1 or 2, and to the shape being placed. */
void SetColour(Sketch &k, COLORREF c, int slot)
{
    if (slot == 0) k.c1 = c;
    else k.c2 = c;
    RememberBoardColour(k, c);
    if (k.pending.on) {
        RECT old = PendingBox(k.pending);
        k.pending.line = k.c1;
        k.pending.fill = k.c2;
        RedrawPending(k, old);
    }
    if (k.edit) InvalidateRect(k.edit, nullptr, TRUE);
    InvalidateRect(k.window, nullptr, FALSE);
}

void SizeFromMouse(Sketch &k, const RECT &r, int x)
{
    int tx0 = r.left + 8, tx1 = r.right - 8;
    float t = max(0.0f, min(1.0f, (float)(x - tx0) / (float)(tx1 - tx0)));
    k.size = floorf(BRUSH_MIN + (BRUSH_MAX - BRUSH_MIN) * t * t + 0.5f);
    if (k.pending.on) {
        RECT old = PendingBox(k.pending);
        k.pending.width = k.size;
        RedrawPending(k, old);
    }
    InvalidateRect(k.window, nullptr, FALSE);
}

void ShapeStyleChanged(Sketch &k)
{
    if (!k.pending.on) return;
    RECT old = PendingBox(k.pending);
    k.pending.outline = k.shape_outline;
    k.pending.filled = k.shape_filled && !TwoPoint(k.pending.tool);
    RedrawPending(k, old);
}

UINT MenuAt(Sketch &k, HMENU menu, const RECT &under)
{
    POINT at = { under.left, under.bottom };
    ClientToScreen(k.window, &at);
    UINT pick = (UINT)TrackPopupMenu(menu, TPM_RETURNCMD, at.x, at.y, 0, k.window, nullptr);
    DestroyMenu(menu);
    return pick;
}

void SmartMenu(Sketch &k, const RECT &under)
{
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING | (k.connected ? MF_CHECKED : 0), 1, L"Connected only (the area touching the click)");
    AppendMenuW(menu, MF_STRING | (k.ignore_shading ? MF_CHECKED : 0), 2, L"Ignore shading (lit and shaded parts of one colour)");
    AppendMenuW(menu, MF_STRING | (k.respect_edges ? MF_CHECKED : 0), 3, L"Keep to edges (do not leak across a sharp edge)");
    AppendMenuW(menu, MF_STRING | (k.soft_edges ? MF_CHECKED : 0), 4, L"Smooth edges");
    AppendMenuW(menu, MF_STRING | (k.sample_avg ? MF_CHECKED : 0), 5, L"Average the clicked colour (not one noisy pixel)");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 6, L"Select the background (the colour of the top-left corner)");
    UINT pick = MenuAt(k, menu, under);
    if (pick == 1) k.connected = !k.connected;
    else if (pick == 2) k.ignore_shading = !k.ignore_shading;
    else if (pick == 3) k.respect_edges = !k.respect_edges;
    else if (pick == 4) k.soft_edges = !k.soft_edges;
    else if (pick == 5) k.sample_avg = !k.sample_avg;
    if (pick >= 1 && pick <= 5 && k.wand_live) RunWand(k);
    if (pick == 6) {
        DropFloat(k);
        k.wand_x = k.wand_y = 0;
        k.wand_mode = 0;
        k.wand_before.clear();
        int keep = k.tolerance;
        k.tolerance = max(k.tolerance, 8);
        RunWand(k);
        k.tolerance = keep;
        k.wand_live = false;
    }
}

void SelectMenu(Sketch &k, const RECT &under)
{
    HMENU menu = CreatePopupMenu(), soften = CreatePopupMenu();
    if (!menu || !soften) {
        if (menu) DestroyMenu(menu);
        if (soften) DestroyMenu(soften);
        return;
    }
    bool area = HasMask(k) || k.flo.on;
    static const int sizes[] = { 2, 5, 10, 20 };
    for (int i = 0; i < 4; ++i) {
        wchar_t text[32];
        swprintf(text, 32, Tr(L"%d pixels"), sizes[i]);
        AppendMenuW(soften, MF_STRING, (UINT_PTR)(20 + i), text);
    }
    AppendMenuW(menu, MF_STRING, 1, L"Select all\tCtrl+A");
    AppendMenuW(menu, MF_STRING | (area ? 0 : MF_GRAYED), 2, L"Select nothing\tCtrl+D");
    AppendMenuW(menu, MF_STRING, 3, L"Invert selection\tCtrl+Shift+I");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (area ? 0 : MF_GRAYED), 4, L"Delete the picked area\tDel");
    AppendMenuW(menu, MF_POPUP | (HasMask(k) ? 0 : MF_GRAYED), (UINT_PTR)soften, L"Soften the edge");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 5, L"Select the background (the colour of the top-left corner)");
    UINT pick = MenuAt(k, menu, under);
    CommitText(k, true);
    CommitPending(k);
    if (pick == 1) SelectAll(k);
    else if (pick == 2) SelectNone(k);
    else if (pick == 3) InvertSelection(k);
    else if (pick == 4) DeleteSelection(k);
    else if (pick >= 20 && pick < 24) SoftenSelection(k, sizes[pick - 20]);
    else if (pick == 5) {
        DropFloat(k);
        k.wand_x = k.wand_y = 0;
        k.wand_mode = 0;
        k.wand_before.clear();
        int keep = k.tolerance;
        k.tolerance = max(k.tolerance, 8);
        RunWand(k);
        k.tolerance = keep;
    }
}

void ResizeMenu(Sketch &k, const RECT &under)
{
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    static const int percent[] = { 25, 50, 75, 125, 150, 200 };
    for (int i = 0; i < 6; ++i) {
        wchar_t text[64];
        swprintf(text, 64, Tr(L"Make the picture %d%%  (%d × %d px)"), percent[i], k.canvas_w * percent[i] / 100,
                 k.canvas_h * percent[i] / 100);
        AppendMenuW(menu, MF_STRING, (UINT_PTR)(1 + i), text);
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 10, L"Trim the empty edges (the canvas fits the drawing)");
    AppendMenuW(menu, MF_STRING | MF_GRAYED, 11, L"Canvas size: drag the squares on the edges of the canvas");
    UINT pick = MenuAt(k, menu, under);
    if (pick == 0) return;
    CommitAll(k);
    if (pick >= 1 && pick <= 6) {
        ScaleCanvas(k, k.canvas_w * percent[pick - 1] / 100, k.canvas_h * percent[pick - 1] / 100);
        k.zoom = FitZoom(k);
        k.centered = true;
        Layout(k);
    } else if (pick == 10) {
        RECT b;
        if (!ContentBox(k, &b)) {
            MessageBeep(MB_ICONASTERISK);
            return;
        }
        b = ClipToCanvas(k, RECT{ b.left - 8, b.top - 8, b.right + 8, b.bottom + 8 });
        ResizeCanvas(k, b.right - b.left, b.bottom - b.top, -b.left, -b.top);
        k.zoom = FitZoom(k);
        k.centered = true;
        Layout(k);
    }
    InvalidateRect(k.window, nullptr, FALSE);
}

void TurnMenu(Sketch &k, const RECT &under, bool flip)
{
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    if (flip) {
        AppendMenuW(menu, MF_STRING, 1, L"Flip vertical (upside down)");
        AppendMenuW(menu, MF_STRING, 2, L"Flip horizontal (mirror)");
    } else {
        AppendMenuW(menu, MF_STRING, 1, L"Rotate right 90°");
        AppendMenuW(menu, MF_STRING, 2, L"Rotate left 90°");
        AppendMenuW(menu, MF_STRING, 3, L"Rotate 180°");
    }
    UINT pick = MenuAt(k, menu, under);
    if (flip && pick) MirrorCommand(k, pick == 2);
    else if (pick) TurnCommand(k, pick == 1 ? 1 : pick == 2 ? 3 : 2);
    InvalidateRect(k.window, nullptr, FALSE);
}

void FontDialog(Sketch &k)
{
    LOGFONTW lf = k.font;
    HDC screen = GetDC(nullptr);
    int dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(nullptr, screen);
    lf.lfHeight = -MulDiv(FontPixels(k), dpi, 96);
    CHOOSEFONTW cf = { sizeof(cf) };
    cf.hwndOwner = k.window;
    cf.lpLogFont = &lf;
    cf.rgbColors = k.c1;
    cf.Flags = CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT | CF_EFFECTS | CF_NOVERTFONTS;
    if (!ChooseFontW(&cf)) return;
    int px = max(4, min(400, MulDiv(cf.iPointSize, 96, 720)));
    k.font = lf;
    k.font.lfHeight = -px;
    k.font.lfWidth = 0;
    k.font.lfStrikeOut = FALSE;
    SetColour(k, cf.rgbColors, 0);
    UpdateEditFont(k);
    Layout(k);
}

void PasteMenu(Sketch &k, const RECT &under)
{
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, 1, L"Paste\tCtrl+V");
    AppendMenuW(menu, MF_STRING, 2, L"Paste from a file...");
    UINT pick = MenuAt(k, menu, under);
    if (pick == 1) {
        PasteImage(k);
    } else if (pick == 2) {
        wchar_t path[MAX_PATH] = {};
        OPENFILENAMEW of = { sizeof(of) };
        of.hwndOwner = k.window;
        of.lpstrFilter = L"Pictures\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tif;*.tiff;*.ico\0All files\0*.*\0";
        of.lpstrFile = path;
        of.nMaxFile = MAX_PATH;
        of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
        if (!GetOpenFileNameW(&of)) return;
        Pixels px;
        int w = 0, h = 0;
        if (!PixelsOfFile(path, px, &w, &h)) {
            MessageBoxW(k.window, L"That file could not be opened as a picture.", L"Noted", MB_OK | MB_ICONINFORMATION);
            return;
        }
        const wchar_t *name = wcsrchr(path, L'\\');
        PlacePicture(k, std::move(px), w, h, name ? name + 1 : path);
    }
}

void StartRename(Sketch &k, int index)
{
    CommitText(k, true);
    CommitRename(k, true);
    for (const Button &b : k.buttons) {
        if (b.kind != B_LAYER || b.index != index) continue;
        k.rename_index = index;
        k.rename_edit = CreateWindowExW(0, L"EDIT", k.layers[(size_t)index].name.c_str(),
                                        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, b.rect.left + 54, b.rect.top + 8,
                                        b.rect.right - b.rect.left - 58, b.rect.bottom - b.rect.top - 14, k.window, nullptr,
                                        (HINSTANCE)GetWindowLongPtrW(k.window, GWLP_HINSTANCE), nullptr);
        if (!k.rename_edit) return;
        SendMessageW(k.rename_edit, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
        SendMessageW(k.rename_edit, EM_SETLIMITTEXT, 40, 0);
        SetWindowSubclass(k.rename_edit, EditProc, 1, reinterpret_cast<DWORD_PTR>(&k));
        SetFocus(k.rename_edit);
        SendMessageW(k.rename_edit, EM_SETSEL, 0, -1);
        return;
    }
}

bool Export(Sketch &k, SketchResult *result)
{
    Recomposite(k, RECT{ 0, 0, k.canvas_w, k.canvas_h });
    RECT b = { 0, 0, k.canvas_w, k.canvas_h };
    if (k.crop_export) { /* a new drawing: only what was drawn, with a small margin */
        if (!ContentBox(k, &b)) return false;
        b = ClipToCanvas(k, RECT{ b.left - 12, b.top - 12, b.right + 12, b.bottom + 12 });
    }
    int w = b.right - b.left, h = b.bottom - b.top;
    if (w < 1 || h < 1) return false;
    Pixels out((size_t)w * h);
    for (int y = 0; y < h; ++y) memcpy(&out[(size_t)y * w], &k.comp[(size_t)(y + b.top) * k.canvas_w + b.left], (size_t)w * 4);
    Wrap pic(out, w, h);
    IStream *stream = PngStream(pic.bmp);
    if (!stream) return false;
    result->png = stream;
    result->width = (UINT)w;
    result->height = (UINT)h;
    return true;
}

void Finish(Sketch &k, bool accept)
{
    if (accept && k.film) {
        Film &f = *k.film;
        if (f.picking) {
            SetHint(k, L"Drag over the frames you want to edit, then press Edit these frames");
            MessageBeep(MB_ICONASTERISK);
            return;
        }
        StopPlaying(k);
        StoreFrame(k);
        bool any = false;
        for (const auto &d : f.drawing) any = any || !d.empty();
        if (!any && !f.had_drawings) {
            SetHint(k, L"Draw something first, or press Cancel.");
            MessageBeep(MB_ICONASTERISK);
            return;
        }
    } else if (accept) {
        CommitAll(k);
        if (!AnyDrawing(k) && !g_edit_layer) { /* rubbing out last time's drawing is a change too */
            SetHint(k, L"Draw something first, or press Cancel.");
            MessageBeep(MB_ICONASTERISK);
            return;
        }
    } else if (k.changed) {
        int answer = MessageBoxW(k.window, L"Close the drawing board and throw this drawing away?", L"Noted",
                                 MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2);
        if (answer != IDYES) return;
    }
    CommitText(k, accept);
    CommitRename(k, false);
    k.accepted = accept;
    k.done = true;
    DestroyWindow(k.window);
}

void PressButton(Sketch &k, const Button &b, POINT p, bool right)
{
    switch (b.kind) {
    case B_TOOL:
        SetTool(k, b.index);
        return;
    case B_COLOR:
        SetColour(k, kColors[b.index], right ? 1 : k.slot);
        return;
    case B_RECENT:
        if (b.index < g_recent_used) SetColour(k, g_recent_colours[b.index], right ? 1 : k.slot);
        return;
    case B_COLOR1:
    case B_COLOR2:
        k.slot = b.kind == B_COLOR1 ? 0 : 1;
        break;
    case B_COLOR_EDIT: {
        static COLORREF custom[16] = { RGB(255, 255, 255), RGB(255, 255, 255), RGB(255, 255, 255), RGB(255, 255, 255),
                                       RGB(255, 255, 255), RGB(255, 255, 255), RGB(255, 255, 255), RGB(255, 255, 255),
                                       RGB(255, 255, 255), RGB(255, 255, 255), RGB(255, 255, 255), RGB(255, 255, 255),
                                       RGB(255, 255, 255), RGB(255, 255, 255), RGB(255, 255, 255), RGB(255, 255, 255) };
        CHOOSECOLORW choose = { sizeof(choose) };
        choose.hwndOwner = k.window;
        choose.rgbResult = k.slot == 0 ? k.c1 : k.c2;
        choose.lpCustColors = custom;
        choose.Flags = CC_FULLOPEN | CC_RGBINIT;
        if (ChooseColorW(&choose)) {
            kColors[PALETTE_COUNT] = choose.rgbResult;
            SetColour(k, choose.rgbResult, k.slot);
        }
        break;
    }
    case B_SIZE:
        break; /* dragged: see the mouse */
    case B_CMD:
        switch (b.index) {
        case C_PASTE:
            if (p.y >= b.rect.bottom - 26) PasteMenu(k, b.rect);
            else PasteImage(k);
            break;
        case C_CUT: CutImage(k); break;
        case C_COPY: CopyImage(k); break;
        case C_SELECT_MORE: SelectMenu(k, b.rect); break;
        case C_CROP: Crop(k); break;
        case C_RESIZE: ResizeMenu(k, b.rect); break;
        case C_ROTATE: TurnMenu(k, b.rect, false); break;
        case C_FLIP: TurnMenu(k, b.rect, true); break;
        case C_OUTLINE:
            k.shape_outline = !k.shape_outline;
            if (!k.shape_outline && !k.shape_filled) k.shape_filled = true;
            ShapeStyleChanged(k);
            break;
        case C_FILL:
            k.shape_filled = !k.shape_filled;
            if (!k.shape_outline && !k.shape_filled) k.shape_outline = true;
            ShapeStyleChanged(k);
            break;
        case C_UNDO: UndoStep(k); break;
        case C_REDO: RedoStep(k); break;
        case C_FONT: FontDialog(k); break;
        case C_BOLD:
            k.font.lfWeight = k.font.lfWeight >= FW_BOLD ? FW_NORMAL : FW_BOLD;
            UpdateEditFont(k);
            break;
        case C_ITALIC:
            k.font.lfItalic = !k.font.lfItalic;
            UpdateEditFont(k);
            break;
        case C_UNDERLINE:
            k.font.lfUnderline = !k.font.lfUnderline;
            UpdateEditFont(k);
            break;
        case C_TEXT_BG:
            k.text_opaque = !k.text_opaque;
            if (k.edit) InvalidateRect(k.edit, nullptr, TRUE);
            break;
        case C_TOL_DOWN:
        case C_TOL_UP:
            k.tolerance = max(0, min(100, k.tolerance + (b.index == C_TOL_UP ? 5 : -5)));
            if (k.wand_live) RunWand(k);
            break;
        case C_WAND_MORE: SmartMenu(k, b.rect); break;
        default: break;
        }
        if (k.edit && b.index >= C_FONT && b.index <= C_TEXT_BG) SetFocus(k.edit); /* keep typing */
        break;
    case B_LAYER: {
        CommitText(k, true);
        DWORD now = GetTickCount();
        bool again = k.layer_click_index == b.index && now - k.layer_click_tick <= GetDoubleClickTime();
        k.layer_click_tick = now;
        k.layer_click_index = b.index;
        if (b.index != k.active) {
            CommitPending(k);
            DropFloat(k);
            k.active = b.index;
        }
        Layout(k);
        if (again) {
            k.layer_click_index = -1;
            StartRename(k, b.index);
        }
        break;
    }
    case B_LAYER_EYE:
        CommitAll(k);
        PushUndo(k);
        k.layers[(size_t)b.index].visible = !k.layers[(size_t)b.index].visible;
        ChangedAll(k);
        break;
    case B_LAYER_CMD:
        LayerCommand(k, b.index);
        break;
    case B_PLACE: {
        HMENU menu = CreatePopupMenu();
        if (!menu) break;
        for (int i = 1; i <= 6; ++i) {
            AppendMenuW(menu, MF_STRING | (i == k.placement ? MF_CHECKED : 0), (UINT_PTR)i, kPlaceLong[i]);
            if (i == 2) AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        }
        POINT at = { b.rect.left, b.rect.top };
        ClientToScreen(k.window, &at);
        UINT pick = (UINT)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_BOTTOMALIGN, at.x, at.y, 0, k.window, nullptr);
        DestroyMenu(menu);
        if (pick >= 1 && pick <= 6) {
            k.placement = (int)pick;
            g_last_placement = k.placement;
        }
        break;
    }
    case B_ZOOM_OUT:
        SetZoom(k, NextZoom(k.zoom, false), ViewCentre(k));
        break;
    case B_ZOOM_IN:
        SetZoom(k, NextZoom(k.zoom, true), ViewCentre(k));
        break;
    case B_ZOOM_LABEL: {
        float fit = FitZoom(k);
        ZoomTo(k, fabsf(k.zoom - fit) < 0.01f ? 1.0f : fit);
        break;
    }
    case B_CANCEL:
        Finish(k, false);
        return;
    case B_INSERT:
        Finish(k, true);
        return;
    }
    InvalidateRect(k.window, nullptr, FALSE);
}

/* ---- The mouse ------------------------------------------------------------------------------------------------ */
int HitCanvasHandle(const Sketch &k, POINT p)
{
    POINT h[3];
    CanvasHandles(k, h);
    for (int i = 2; i >= 0; --i)
        if (abs(p.x - h[i].x) <= HANDLE + 3 && abs(p.y - h[i].y) <= HANDLE + 3) return i + 1;
    return 0;
}

int HitPendingHandle(const Sketch &k, POINT p)
{
    if (!k.pending.on) return -1;
    PointF h[8];
    int n = PendingHandles(k.pending, h);
    for (int i = 0; i < n; ++i) {
        POINT s = ToScreen(k, h[i]);
        if (abs(p.x - s.x) <= HANDLE + 3 && abs(p.y - s.y) <= HANDLE + 3) return i;
    }
    return -1;
}

bool InsidePending(const Sketch &k, POINT p)
{
    if (!k.pending.on) return false;
    PointF c = ToCanvas(k, p);
    const Pending &s = k.pending;
    if (TwoPoint(s.tool)) {
        float dx = s.b.X - s.a.X, dy = s.b.Y - s.a.Y, len2 = dx * dx + dy * dy;
        float t = len2 > 0 ? max(0.0f, min(1.0f, ((c.X - s.a.X) * dx + (c.Y - s.a.Y) * dy) / len2)) : 0;
        float ex = s.a.X + t * dx - c.X, ey = s.a.Y + t * dy - c.Y;
        return sqrtf(ex * ex + ey * ey) * k.zoom <= max(6.0f, s.width * k.zoom / 2 + 4);
    }
    return c.X >= min(s.a.X, s.b.X) && c.X <= max(s.a.X, s.b.X) && c.Y >= min(s.a.Y, s.b.Y) && c.Y <= max(s.a.Y, s.b.Y);
}

bool InsideMask(const Sketch &k, POINT p)
{
    if (!HasMask(k)) return false;
    PointF c = ToCanvas(k, p);
    int x = (int)floorf(c.X), y = (int)floorf(c.Y);
    return MaskAt(k, x, y) >= 64;
}

void BeginDrag(Sketch &k, Drag d, POINT p)
{
    k.drag = d;
    k.drag_from = p;
    k.drag_from_canvas = ToCanvas(k, p);
    SetCapture(k.window);
}

void BeginFloatMove(Sketch &k, POINT p)
{
    if ((GetKeyState(VK_CONTROL) & 0x8000) && k.flo.on) { /* Ctrl+drag leaves a copy behind */
        Floating copy = k.flo;
        DropFloat(k);
        k.flo = std::move(copy);
    }
    k.flo_before = k.flo;
    BeginDrag(k, D_FLOAT_MOVE, p);
}

void MouseDown(Sketch &k, POINT p, bool right, bool middle)
{
    SetFocus(k.window);
    if (middle || k.space) {
        BeginDrag(k, D_PAN, p);
        return;
    }
    if (!InView(k, p)) return;
    PointF c = ToCanvas(k, p);
    if (k.edit) { /* a click outside the text box finishes the text */
        CommitText(k, true);
        Layout(k);
        return;
    }
    if (!right && k.flo.on) {
        int h = HitFloatHandle(k, p);
        if (h == 8) {
            k.flo_before = k.flo;
            BeginDrag(k, D_FLOAT_ROTATE, p);
            return;
        }
        if (h >= 0) {
            k.flo_before = k.flo;
            k.flo_handle = h;
            BeginDrag(k, D_FLOAT_SCALE, p);
            return;
        }
        if (InsideFloat(k, p)) {
            BeginFloatMove(k, p);
            return;
        }
        DropFloat(k); /* a click outside puts it down */
        if (k.tool == SKETCH_SELECT || k.tool == SKETCH_LASSO || k.tool == SKETCH_WAND) {
            InvalidateRect(k.window, nullptr, FALSE);
            return;
        }
    }
    if (!right && k.pending.on) {
        int h = HitPendingHandle(k, p);
        if (h >= 0 || InsidePending(k, p)) {
            k.pending_before = k.pending;
            k.pending_handle = h;
            if (h >= 0 && !TwoPoint(k.pending.tool)) { /* work from the box as drawn, corners in order */
                Pending &s = k.pending_before;
                PointF a(min(s.a.X, s.b.X), min(s.a.Y, s.b.Y)), b(max(s.a.X, s.b.X), max(s.a.Y, s.b.Y));
                s.a = a;
                s.b = b;
            }
            BeginDrag(k, h >= 0 ? D_SHAPE_HANDLE : D_SHAPE_MOVE, p);
            return;
        }
        CommitPending(k);
    }
    if (!right && !k.pending.on && !k.flo.on && HitCanvasHandle(k, p)) {
        k.canvas_handle = HitCanvasHandle(k, p);
        k.new_w = k.canvas_w;
        k.new_h = k.canvas_h;
        BeginDrag(k, D_CANVAS_SIZE, p);
        return;
    }
    k.right_button = right;
    switch (k.tool) {
    case SKETCH_PEN:
    case SKETCH_MARKER:
    case SKETCH_ERASER:
        BeginStroke(k, k.tool == SKETCH_ERASER, k.tool == SKETCH_MARKER ? 110 : 255);
        k.pts.clear();
        k.pts.push_back(c);
        StrokeSegment(k);
        BeginDrag(k, D_STROKE, p);
        break;
    case SKETCH_STEP:
        PlaceStep(k, c, right);
        break;
    case SKETCH_FILL:
        FloodFill(k, (int)floorf(c.X), (int)floorf(c.Y), right ? k.c2 : k.c1);
        break;
    case SKETCH_PICKER: {
        int x = (int)floorf(c.X), y = (int)floorf(c.Y);
        if (x < 0 || y < 0 || x >= k.canvas_w || y >= k.canvas_h) break;
        uint32_t px = k.comp[(size_t)y * k.canvas_w + x];
        if (!k.backdrop.empty()) px = Blend(k.backdrop[(size_t)y * k.canvas_w + x], px, px >> 24);
        COLORREF colour = (px >> 24) < 128 ? RGB(255, 255, 255) : FromArgb(px);
        SetColour(k, colour, right ? 1 : 0);
        SetTool(k, k.prev_tool);
        break;
    }
    case SKETCH_TEXT:
        if (right) break;
        k.sel_a = k.sel_b = p;
        BeginDrag(k, D_TEXT_BOX, p);
        break;
    case SKETCH_SELECT:
    case SKETCH_LASSO:
    case SKETCH_WAND:
        if (right) break;
        if (PickMode() == 0 && InsideMask(k, p)) { /* drag the picked area */
            if (LiftFloat(k)) BeginFloatMove(k, p);
            break;
        }
        if (k.tool == SKETCH_WAND) {
            int x = (int)floorf(c.X), y = (int)floorf(c.Y);
            if (x < 0 || y < 0 || x >= k.canvas_w || y >= k.canvas_h) {
                if (PickMode() == 0) SelectNone(k);
                break;
            }
            k.wand_x = x;
            k.wand_y = y;
            k.wand_mode = PickMode();
            k.wand_before = k.wand_mode ? k.mask : std::vector<unsigned char>();
            Recomposite(k, RECT{ 0, 0, k.canvas_w, k.canvas_h });
            RunWand(k);
            k.wand_live = true;
            k.pending_handle = k.tolerance; /* the tolerance the drag starts from */
            BeginDrag(k, D_WAND, p);
        } else if (k.tool == SKETCH_SELECT) {
            k.sel_a = k.sel_b = p;
            BeginDrag(k, D_RECT_SELECT, p);
        } else {
            k.lasso.clear();
            k.lasso.push_back(p);
            BeginDrag(k, D_LASSO, p);
        }
        break;
    default:
        if (IsShape(k.tool)) {
            StartPending(k, k.tool, c, right);
            BeginDrag(k, D_SHAPE_NEW, p);
        }
        break;
    }
    InvalidateRect(k.window, nullptr, FALSE);
}

void MouseMove(Sketch &k, POINT p)
{
    PointF c = ToCanvas(k, p);
    bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    switch (k.drag) {
    case D_STROKE: {
        PointF last = k.pts.back();
        float dx = c.X - last.X, dy = c.Y - last.Y;
        if (dx * dx + dy * dy * 1.0f < 0.6f * 0.6f) break;
        k.pts.push_back(c);
        StrokeSegment(k);
        break;
    }
    case D_SHAPE_NEW: {
        RECT old = PendingBox(k.pending);
        k.pending.b = shift ? Constrain(k.pending.tool, k.pending.a, c) : c;
        RedrawPending(k, old);
        break;
    }
    case D_SHAPE_MOVE: {
        RECT old = PendingBox(k.pending);
        float dx = c.X - k.drag_from_canvas.X, dy = c.Y - k.drag_from_canvas.Y;
        k.pending.a = PointF(k.pending_before.a.X + dx, k.pending_before.a.Y + dy);
        k.pending.b = PointF(k.pending_before.b.X + dx, k.pending_before.b.Y + dy);
        RedrawPending(k, old);
        break;
    }
    case D_SHAPE_HANDLE: {
        RECT old = PendingBox(k.pending);
        const Pending &s = k.pending_before;
        int h = k.pending_handle;
        if (TwoPoint(s.tool)) {
            if (h == 0) k.pending.a = shift ? Constrain(s.tool, s.b, c) : c;
            else k.pending.b = shift ? Constrain(s.tool, s.a, c) : c;
        } else {
            float l = s.a.X, t = s.a.Y, r = s.b.X, b = s.b.Y;
            if (h == 0 || h == 6 || h == 7) l = c.X;
            if (h == 2 || h == 3 || h == 4) r = c.X;
            if (h == 0 || h == 1 || h == 2) t = c.Y;
            if (h == 4 || h == 5 || h == 6) b = c.Y;
            k.pending.a = PointF(l, t);
            k.pending.b = PointF(r, b);
        }
        RedrawPending(k, old);
        break;
    }
    case D_RECT_SELECT:
    case D_TEXT_BOX:
        k.sel_b = p;
        InvalidateView(k);
        break;
    case D_LASSO:
        if (abs(p.x - k.lasso.back().x) + abs(p.y - k.lasso.back().y) >= 2) {
            k.lasso.push_back(p);
            InvalidateView(k);
        }
        break;
    case D_WAND: {
        int tolerance = max(0, min(100, k.pending_handle + (p.x - k.drag_from.x) / 3));
        if (tolerance != k.tolerance) {
            k.tolerance = tolerance;
            RunWand(k);
        }
        break;
    }
    case D_FLOAT_MOVE: {
        RECT old = FloatBounds(k.flo);
        float dx = c.X - k.drag_from_canvas.X, dy = c.Y - k.drag_from_canvas.Y;
        if (shift) { /* straight across or down */
            if (fabsf(dx) > fabsf(dy)) dy = 0;
            else dx = 0;
        }
        k.flo.x = k.flo_before.x + dx;
        k.flo.y = k.flo_before.y + dy;
        if (fabs(k.flo.angle) < 0.001) {
            k.flo.x = roundf(k.flo.x);
            k.flo.y = roundf(k.flo.y);
        }
        InvalidateCanvasRect(k, Union(old, FloatBounds(k.flo)));
        break;
    }
    case D_FLOAT_SCALE:
        ScaleFloat(k, k.flo_handle, c, shift);
        break;
    case D_FLOAT_ROTATE: {
        RECT old = FloatBounds(k.flo);
        PointF centre = FloatCentre(k.flo);
        double a = atan2(c.Y - centre.Y, c.X - centre.X) * 180.0 / 3.14159265358979 + 90.0;
        if (shift) a = floor(a / 15.0 + 0.5) * 15.0;
        else {
            double q = floor(a / 90.0 + 0.5) * 90.0; /* it clicks into place at 0, 90, 180, 270 */
            if (fabs(a - q) < 5.0) a = q;
        }
        a = fmod(fmod(a, 360.0) + 360.0, 360.0);
        if (a > 359.999) a = 0;
        k.flo.angle = a;
        InvalidateCanvasRect(k, Union(old, FloatBounds(k.flo)));
        wchar_t hint[64];
        swprintf(hint, 64, Tr(L"Turned %d° - Shift: steps of 15°"), (int)lround(a) % 360);
        SetHint(k, hint);
        break;
    }
    case D_CANVAS_SIZE:
        if (k.canvas_handle != 2) k.new_w = max(1, min(MAX_SIDE, (int)lroundf(c.X)));
        if (k.canvas_handle != 1) k.new_h = max(1, min(MAX_SIDE, (int)lroundf(c.Y)));
        InvalidateRect(k.window, nullptr, FALSE);
        break;
    case D_PAN:
        k.centered = false;
        k.pan_x -= p.x - k.drag_from.x;
        k.pan_y -= p.y - k.drag_from.y;
        k.drag_from = p;
        Layout(k);
        InvalidateView(k);
        break;
    case D_SIZE_SLIDER:
        for (const Button &b : k.buttons)
            if (b.kind == B_SIZE) SizeFromMouse(k, b.rect, p.x);
        break;
    default:
        break;
    }
}

void MouseUp(Sketch &k, POINT p)
{
    Drag d = k.drag;
    k.drag = D_NONE;
    if (GetCapture() == k.window) ReleaseCapture();
    switch (d) {
    case D_STROKE:
        StrokeFinish(k);
        EndStroke(k);
        break;
    case D_SHAPE_NEW:
        if (fabsf(k.pending.a.X - k.pending.b.X) * k.zoom + fabsf(k.pending.a.Y - k.pending.b.Y) * k.zoom < 3) CancelPending(k);
        break;
    case D_RECT_SELECT: {
        PointF a = ToCanvas(k, k.sel_a), b = ToCanvas(k, p);
        RECT r = { (LONG)floorf(min(a.X, b.X) + 0.5f), (LONG)floorf(min(a.Y, b.Y) + 0.5f), (LONG)floorf(max(a.X, b.X) + 0.5f),
                   (LONG)floorf(max(a.Y, b.Y) + 0.5f) };
        if (abs(p.x - k.sel_a.x) + abs(p.y - k.sel_a.y) < 3) {
            if (PickMode() == 0) SelectNone(k); /* a click picks nothing: the whole picture is free again */
        } else {
            CombineMask(k, RectMask(k, r), PickMode());
        }
        break;
    }
    case D_LASSO:
        if (k.lasso.size() > 2) {
            std::vector<PointF> poly;
            for (POINT q : k.lasso) poly.push_back(ToCanvas(k, q));
            CombineMask(k, PolygonMask(k, poly, true), PickMode());
        } else if (PickMode() == 0) {
            SelectNone(k);
        }
        k.lasso.clear();
        break;
    case D_TEXT_BOX: {
        PointF a = ToCanvas(k, k.sel_a), b = ToCanvas(k, p);
        RECT r = { (LONG)min(a.X, b.X), (LONG)min(a.Y, b.Y), (LONG)max(a.X, b.X), (LONG)max(a.Y, b.Y) };
        if (abs(p.x - k.sel_a.x) + abs(p.y - k.sel_a.y) < 6) r.right = r.left, r.bottom = r.top;
        StartText(k, r);
        Layout(k);
        break;
    }
    case D_FLOAT_ROTATE:
        SetHint(k, L"Click outside the picked area to put it down - Esc does the same, Delete throws it away");
        break;
    case D_CANVAS_SIZE:
        if (k.new_w != k.canvas_w || k.new_h != k.canvas_h) {
            CommitAll(k);
            ResizeCanvas(k, k.new_w, k.new_h, 0, 0);
        }
        break;
    case D_SIZE_SLIDER:
    case D_PAN:
    default:
        break;
    }
    InvalidateRect(k.window, nullptr, FALSE);
}

HCURSOR CursorFor(Sketch &k, POINT p)
{
    static HCURSOR arrow = LoadCursorW(nullptr, IDC_ARROW), cross = LoadCursorW(nullptr, IDC_CROSS),
                   all = LoadCursorW(nullptr, IDC_SIZEALL), hand = LoadCursorW(nullptr, IDC_HAND),
                   beam = LoadCursorW(nullptr, IDC_IBEAM), we = LoadCursorW(nullptr, IDC_SIZEWE),
                   ns = LoadCursorW(nullptr, IDC_SIZENS), nwse = LoadCursorW(nullptr, IDC_SIZENWSE),
                   nesw = LoadCursorW(nullptr, IDC_SIZENESW);
    HCURSOR by_handle[8] = { nwse, ns, nesw, we, nwse, ns, nesw, we };
    switch (k.drag) {
    case D_PAN: return hand;
    case D_FLOAT_MOVE:
    case D_SHAPE_MOVE: return all;
    case D_FLOAT_ROTATE: return ShapesRotateCursor();
    case D_FLOAT_SCALE: return by_handle[k.flo_handle & 7];
    case D_SHAPE_HANDLE: return TwoPoint(k.pending.tool) ? all : by_handle[k.pending_handle & 7];
    case D_CANVAS_SIZE: return k.canvas_handle == 1 ? we : k.canvas_handle == 2 ? ns : nwse;
    case D_NONE: break;
    default: return k.tool == SKETCH_TEXT ? beam : cross;
    }
    if (!InView(k, p)) return arrow;
    if (k.space) return hand;
    if (k.flo.on) {
        int h = HitFloatHandle(k, p);
        if (h == 8) return ShapesRotateCursor();
        if (h >= 0) {
            /* the handle's direction, turned with the piece (in steps of 45 degrees) */
            int step = (int)lround(k.flo.angle / 45.0);
            return by_handle[(h + step + 8) & 7];
        }
        if (InsideFloat(k, p)) return all;
    }
    if (k.pending.on) {
        int h = HitPendingHandle(k, p);
        if (h >= 0) return TwoPoint(k.pending.tool) ? all : by_handle[h];
        if (InsidePending(k, p)) return all;
    }
    if (!k.flo.on && !k.pending.on) {
        int ch = HitCanvasHandle(k, p);
        if (ch) return ch == 1 ? we : ch == 2 ? ns : nwse;
    }
    if (k.tool == SKETCH_TEXT) return beam;
    if ((k.tool == SKETCH_SELECT || k.tool == SKETCH_LASSO || k.tool == SKETCH_WAND) && PickMode() == 0 && InsideMask(k, p))
        return all;
    if (k.tool == SKETCH_PEN || k.tool == SKETCH_ERASER || k.tool == SKETCH_MARKER) {
        if (PenWidth(k) * k.zoom >= 5.0f) { /* the ring shows the size: a small dot in the middle is enough */
            static HCURSOR dot = nullptr;
            if (!dot) {
                BYTE and_mask[32 * 4], xor_mask[32 * 4];
                memset(and_mask, 0xFF, sizeof(and_mask));
                memset(xor_mask, 0, sizeof(xor_mask));
                for (int y = 15; y <= 16; ++y)
                    for (int x = 15; x <= 16; ++x) {
                        and_mask[y * 4 + x / 8] &= (BYTE)~(0x80 >> (x % 8));
                    }
                dot = CreateCursor(GetModuleHandleW(nullptr), 15, 15, 32, 32, and_mask, xor_mask);
            }
            if (dot) return dot;
        }
        return cross;
    }
    return cross;
}

/* ---- Keys ---------------------------------------------------------------------------------------------------- */
void Nudge(Sketch &k, int dx, int dy)
{
    if (k.pending.on) {
        RECT old = PendingBox(k.pending);
        k.pending.a.X += dx; k.pending.a.Y += dy; k.pending.b.X += dx; k.pending.b.Y += dy;
        RedrawPending(k, old);
        return;
    }
    if (!k.flo.on && !(HasMask(k) && LiftFloat(k))) return;
    RECT old = FloatBounds(k.flo);
    k.flo.x += dx;
    k.flo.y += dy;
    InvalidateCanvasRect(k, Union(old, FloatBounds(k.flo)));
}

bool KeyDown(Sketch &k, WPARAM key)
{
    bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0, shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    if (ctrl) {
        /* not in the middle of a drag: pasting or undoing can change the size of the canvas under it */
        if (k.drag != D_NONE && (key == 'Z' || key == 'Y' || key == 'V' || key == 'X' || key == 'A' || key == 'D' ||
                                 key == 'I' || key == VK_RETURN))
            return true;
        switch (key) {
        case 'Z': if (shift) RedoStep(k); else UndoStep(k); break;
        case 'Y': RedoStep(k); break;
        case 'A': CommitText(k, true); CommitPending(k); SelectAll(k); break;
        case 'D': CommitText(k, true); CommitPending(k); SelectNone(k); break;
        case 'I': if (shift) { CommitPending(k); InvertSelection(k); } break;
        case 'C': CopyImage(k); break;
        case 'X': if (shift) Crop(k); else CutImage(k); break;
        case 'V': PasteImage(k); break;
        case '0': { float fit = FitZoom(k); ZoomTo(k, fit); break; }
        case '1': ZoomTo(k, 1.0f); break;
        case VK_OEM_PLUS: case VK_ADD: SetZoom(k, NextZoom(k.zoom, true), ViewCentre(k)); break;
        case VK_OEM_MINUS: case VK_SUBTRACT: SetZoom(k, NextZoom(k.zoom, false), ViewCentre(k)); break;
        case VK_RETURN: Finish(k, true); return true;
        default: return false;
        }
        InvalidateRect(k.window, nullptr, FALSE);
        return true;
    }
    switch (key) {
    case VK_ESCAPE:
        if (k.drag != D_NONE) {
            Drag d = k.drag;
            k.drag = D_NONE;
            ReleaseCapture();
            if (d == D_STROKE) CancelStroke(k);
            else if (d == D_SHAPE_NEW) CancelPending(k);
            else if (d == D_FLOAT_MOVE || d == D_FLOAT_SCALE || d == D_FLOAT_ROTATE) k.flo = k.flo_before;
            else if (d == D_SHAPE_MOVE || d == D_SHAPE_HANDLE) {
                RECT old = PendingBox(k.pending);
                k.pending = k.pending_before;
                RedrawPending(k, old);
            }
            k.lasso.clear();
        } else if (k.pending.on) {
            CommitPending(k);
        } else if (k.flo.on) {
            DropFloat(k);
        } else if (HasMask(k)) {
            SelectNone(k);
        } else {
            Finish(k, false);
            return true;
        }
        break;
    case VK_RETURN:
        CommitPending(k);
        DropFloat(k);
        break;
    case VK_DELETE:
        if (k.pending.on) CancelPending(k);
        else DeleteSelection(k);
        break;
    case VK_LEFT: Nudge(k, shift ? -10 : -1, 0); break;
    case VK_RIGHT: Nudge(k, shift ? 10 : 1, 0); break;
    case VK_UP: Nudge(k, 0, shift ? -10 : -1); break;
    case VK_DOWN: Nudge(k, 0, shift ? 10 : 1); break;
    case VK_SPACE:
        k.space = true;
        break;
    case VK_OEM_4: /* [ */
    case VK_OEM_6: /* ] */ {
        float t = sqrtf((k.size - BRUSH_MIN) / (BRUSH_MAX - BRUSH_MIN));
        t = max(0.0f, min(1.0f, t + (key == VK_OEM_6 ? 0.05f : -0.05f)));
        float size = floorf(BRUSH_MIN + (BRUSH_MAX - BRUSH_MIN) * t * t + 0.5f);
        if (size == k.size) size = max(BRUSH_MIN, min(BRUSH_MAX, k.size + (key == VK_OEM_6 ? 1 : -1)));
        k.size = size;
        if (k.pending.on) {
            RECT old = PendingBox(k.pending);
            k.pending.width = k.size;
            RedrawPending(k, old);
        }
        break;
    }
    case 'X': {
        COLORREF c = k.c1;
        k.c1 = k.c2;
        k.c2 = c;
        SetColour(k, k.c1, 0);
        break;
    }
    case 'P': SetTool(k, SKETCH_PEN); break;
    case 'H': SetTool(k, SKETCH_MARKER); break;
    case 'E': SetTool(k, SKETCH_ERASER); break;
    case 'K': SetTool(k, SKETCH_FILL); break;
    case 'I': SetTool(k, SKETCH_PICKER); break;
    case 'T': SetTool(k, SKETCH_TEXT); break;
    case 'L': SetTool(k, SKETCH_LINE); break;
    case 'A': SetTool(k, SKETCH_ARROW); break;
    case 'R': SetTool(k, SKETCH_BOX); break;
    case 'O': SetTool(k, SKETCH_CIRCLE); break;
    case 'N': SetTool(k, SKETCH_STEP); break;
    case 'S': SetTool(k, SKETCH_SELECT); break;
    case 'F': SetTool(k, SKETCH_LASSO); break;
    case 'W': SetTool(k, SKETCH_WAND); break;
    default: return false;
    }
    InvalidateRect(k.window, nullptr, FALSE);
    return true;
}

/* ---- The window ------------------------------------------------------------------------------------------- */

/* ---- animated GIFs: playing under the drawing, and frame by frame -------------------------------------------- */
bool Anim::Frame(int i, Pixels &px, int *w, int *h, bool turned)
{
    if (!bmp) return false;
    if (count > 1 && bmp->SelectActiveFrame(&FrameDimensionTime, (UINT)i) != Ok) return false;
    if (!PixelsOfImage(bmp, px, w, h)) return false;
    if (turned && quarters) {
        int nw = *w, nh = *h;
        px = Turned(px, *w, *h, quarters, &nw, &nh);
        *w = nw;
        *h = nh;
    }
    return true;
}

const UINT_PTR PLAY_TIMER = 2;

/* a stored drawing as canvas-sized pixels (see-through where there is none) */
Pixels DrawingPixels(const std::vector<BYTE> &png, int w, int h)
{
    Pixels out((size_t)w * h, 0);
    if (png.empty()) return out;
    IStream *stream = SHCreateMemStream(png.data(), (UINT)png.size());
    if (!stream) return out;
    {
        Bitmap *source = Bitmap::FromStream(stream);
        if (source && source->GetLastStatus() == Ok) {
            Wrap dst(out, w, h);
            Graphics g(&dst.bmp);
            g.SetCompositingMode(CompositingModeSourceCopy);
            g.SetInterpolationMode((int)source->GetWidth() == w ? InterpolationModeNearestNeighbor : InterpolationModeHighQualityBicubic);
            g.SetPixelOffsetMode(PixelOffsetModeHalf);
            g.DrawImage(source, Rect(0, 0, w, h), 0, 0, (INT)source->GetWidth(), (INT)source->GetHeight(), UnitPixel);
        }
        delete source;
    }
    stream->Release();
    return out;
}

std::vector<BYTE> PngBytes(Pixels &px, int w, int h)
{
    std::vector<BYTE> out;
    Wrap pic(px, w, h);
    IStream *stream = PngStream(pic.bmp);
    if (!stream) return out;
    STATSTG stat = {};
    if (stream->Stat(&stat, STATFLAG_NONAME) == S_OK && stat.cbSize.QuadPart > 0) {
        out.resize((size_t)stat.cbSize.QuadPart);
        ULONG got = 0;
        if (stream->Read(out.data(), (ULONG)out.size(), &got) != S_OK || got != out.size()) out.clear();
    }
    stream->Release();
    return out;
}

void ShowBackdrop(Sketch &k, int frame)
{
    int w = 0, h = 0;
    Pixels px;
    if (k.anim->Frame(frame, px, &w, &h, true) && w == k.canvas_w && h == k.canvas_h) k.backdrop.swap(px);
}

void StoreFrame(Sketch &k)
{
    CommitAll(k);
    Film &f = *k.film;
    if (f.picking) return; /* it was stored on the way in; f.cur is only the frame on show */
    Recomposite(k, RECT{ 0, 0, k.canvas_w, k.canvas_h });
    bool any = false;
    for (uint32_t p : k.comp)
        if (p >> 24) {
            any = true;
            break;
        }
    f.drawing[(size_t)f.cur] = any ? PngBytes(k.comp, k.canvas_w, k.canvas_h) : std::vector<BYTE>();
}

/* puts frame `i` and its drawing on the canvas */
void LoadFrame(Sketch &k, int i)
{
    Film &f = *k.film;
    f.cur = f.show = i;
    ShowBackdrop(k, i);
    Layer l;
    l.name = L"Drawing";
    l.px = std::make_shared<Pixels>(DrawingPixels(f.drawing[(size_t)i], k.canvas_w, k.canvas_h));
    k.layers.assign(1, l);
    k.active = 0;
    k.undo.clear();
    k.redo.clear();
    k.stroke.clear();
    ClearMask(k);
    f.onion_px.clear();
    if (i > 0) { /* the frame before this one, with what is drawn on it */
        int w = 0, h = 0;
        Pixels before;
        if (k.anim->Frame(i - 1, before, &w, &h, true) && w == k.canvas_w && h == k.canvas_h) {
            Pixels drawn = DrawingPixels(f.drawing[(size_t)i - 1], w, h);
            for (size_t j = 0; j < before.size(); ++j)
                if (drawn[j] >> 24) before[j] = Blend(before[j], drawn[j], drawn[j] >> 24);
            f.onion_px.swap(before);
        }
    }
    int left = i * THUMB_STEP;
    RECT client = {};
    if (k.window) {
        GetClientRect(k.window, &client);
        if (left < f.scroll) f.scroll = left;
        if (left + THUMB_STEP > f.scroll + client.right - PANEL_W - 24) f.scroll = left + THUMB_STEP - (client.right - PANEL_W - 24);
        Layout(k);
        ChangedAll(k);
    }
}

void StopPlaying(Sketch &k)
{
    if (!k.playing) return;
    k.playing = false;
    if (k.film) {
        k.film->show = k.film->cur;
        ShowBackdrop(k, k.film->cur);
    }
    Layout(k);
    InvalidateRect(k.window, nullptr, FALSE);
}

void PlayTick(Sketch &k)
{
    if (!k.playing || !k.anim || IsIconic(k.window)) return;
    ULONGLONG now = GetTickCount64();
    if (now < k.next_frame_at) return;
    int next;
    if (k.film) {
        Film &f = *k.film;
        next = f.show + 1 > f.last || f.show < f.first ? f.first : f.show + 1;
        f.show = next;
        f.show_px = DrawingPixels(f.drawing[(size_t)next], k.canvas_w, k.canvas_h);
    } else {
        next = (k.play_frame + 1) % k.anim->count;
    }
    k.play_frame = next;
    ShowBackdrop(k, next);
    k.next_frame_at = now + (ULONGLONG)k.anim->delay[(size_t)next];
    RECT view = ViewRect(k), shown;
    if (IntersectRect(&shown, &view, &k.canvas)) InvalidateRect(k.window, &shown, FALSE);
}

void GoToFrame(Sketch &k, int i)
{
    Film &f = *k.film;
    StopPlaying(k);
    i = max(f.first, min(f.last, i));
    if (i == f.cur) return;
    StoreFrame(k);
    LoadFrame(k, i);
}

void FilmButton(Sketch &k, int which)
{
    Film &f = *k.film;
    if (f.picking && (which == FB_NEXT || which == FB_ALL)) return; /* no frame is being drawn on */
    switch (which) {
    case FB_PLAY:
        if (k.playing) {
            StopPlaying(k);
        } else {
            StoreFrame(k);
            k.playing = true;
            f.show = k.play_frame = f.cur;
            f.show_px = DrawingPixels(f.drawing[(size_t)f.cur], k.canvas_w, k.canvas_h);
            k.next_frame_at = GetTickCount64() + (ULONGLONG)k.anim->delay[(size_t)f.cur];
        }
        break;
    case FB_ONION:
        break; /* the slider: see OnionFromMouse */
    case FB_NEXT:
        StopPlaying(k);
        if (f.cur < f.last) {
            StoreFrame(k);
            f.drawing[(size_t)f.cur + 1] = f.drawing[(size_t)f.cur];
            LoadFrame(k, f.cur + 1);
            k.changed = true;
            SetHint(k, L"Copied to the next frame");
        }
        break;
    case FB_ALL:
        StopPlaying(k);
        StoreFrame(k);
        if (f.drawing[(size_t)f.cur].empty()) {
            SetHint(k, L"Draw something on this frame first");
        } else if (MessageBoxW(k.window, L"Put this drawing on all the frames you are editing? What is drawn on the other frames is replaced.",
                               L"Noted", MB_YESNO | MB_ICONQUESTION) == IDYES) {
            for (int i = f.first; i <= f.last; ++i) f.drawing[(size_t)i] = f.drawing[(size_t)f.cur];
            LoadFrame(k, f.cur);
            k.changed = true;
            SetHint(k, L"Copied to all the frames");
        }
        break;
    case FB_PART:
        StopPlaying(k);
        if (f.picking) {
            f.picking = false;
            int go = f.cur < f.first || f.cur > f.last ? f.first : f.cur;
            LoadFrame(k, go);
            SetHint(k, L"Click a frame and draw on it");
        } else {
            StoreFrame(k);
            f.picking = true;
            SetHint(k, L"Drag over the frames you want to edit, then press Edit these frames");
        }
        break;
    }
    Layout(k);
    InvalidateRect(k.window, nullptr, FALSE);
}

/* the track of the "previous frame" slider inside its box */
void OnionTrack(const RECT &box, int *x0, int *x1)
{
    *x0 = box.left + 164;
    *x1 = box.right - 14;
}

void OnionFromMouse(Sketch &k, int x)
{
    for (const Button &b : k.buttons) {
        if (b.kind != B_FILM || b.index != FB_ONION) continue;
        int x0, x1;
        OnionTrack(b.rect, &x0, &x1);
        k.film->onion = max(0, min(90, (x - x0) * 90 / max(1, x1 - x0)));
        InvalidateRect(k.window, nullptr, FALSE);
    }
}

int FrameAt(const Sketch &k, int x)
{
    int i = (x - 12 + k.film->scroll) / THUMB_STEP;
    return max(0, min(i, k.anim->count - 1));
}

void FrameDown(Sketch &k, int i, bool shift)
{
    Film &f = *k.film;
    if (f.picking) {
        StopPlaying(k);
        if (!shift) f.anchor = i;
        f.first = min(f.anchor, i);
        f.last = max(f.anchor, i);
        f.selecting = true;
        SetCapture(k.window);
        f.cur = f.show = i;
        ShowBackdrop(k, i);
        Layout(k);
        InvalidateRect(k.window, nullptr, FALSE);
    } else if (i >= f.first && i <= f.last) {
        GoToFrame(k, i);
    } else {
        SetHint(k, L"That frame is outside the part you chose. Press Other frames to change it.");
    }
}

void FrameDrag(Sketch &k, int x)
{
    Film &f = *k.film;
    RECT client;
    GetClientRect(k.window, &client);
    int most = max(0, k.anim->count * THUMB_STEP + 24 - ((int)client.right - PANEL_W));
    if (x < 30) f.scroll = max(0, f.scroll - 24);
    if (x > client.right - PANEL_W - 30) f.scroll = min(most, f.scroll + 24);
    int i = FrameAt(k, x);
    f.first = min(f.anchor, i);
    f.last = max(f.anchor, i);
    if (f.cur != i) {
        f.cur = f.show = i;
        ShowBackdrop(k, i);
    }
    Layout(k);
    InvalidateRect(k.window, nullptr, FALSE);
}

/* a few thumbnails at a time, the ones in view first, so a long GIF opens at once */
void ThumbTick(Sketch &k)
{
    Film &f = *k.film;
    if (k.drag != D_NONE) return;
    RECT client;
    GetClientRect(k.window, &client);
    ULONGLONG start = GetTickCount64();
    int from = max(0, f.scroll / THUMB_STEP), to = min(k.anim->count - 1, (f.scroll + (int)client.right) / THUMB_STEP);
    bool made = false;
    for (int i = from; i <= to && GetTickCount64() - start < 25; ++i) {
        if (!f.thumb[(size_t)i].empty()) continue;
        Pixels px;
        int w = 0, h = 0;
        if (!k.anim->Frame(i, px, &w, &h, true)) continue;
        Pixels t((size_t)THUMB_W * THUMB_H, 0xFFEEECF2u);
        float s = max((float)w / THUMB_W, (float)h / THUMB_H);
        int tw = max(1, (int)(w / s)), th = max(1, (int)(h / s)), ox = (THUMB_W - tw) / 2, oy = (THUMB_H - th) / 2;
        for (int y = 0; y < th; ++y)
            for (int x = 0; x < tw; ++x) {
                uint32_t p = px[(size_t)min(h - 1, (int)((y + 0.5f) * s)) * w + min(w - 1, (int)((x + 0.5f) * s))];
                t[(size_t)(y + oy) * THUMB_W + x + ox] = Blend(0xFFFFFFFFu, p, p >> 24);
            }
        f.thumb[(size_t)i].swap(t);
        made = true;
    }
    if (made) InvalidateRect(k.window, nullptr, FALSE);
}

void LayoutAnim(Sketch &k, const RECT &client)
{
    int footer_top = client.bottom - FOOTER_H;
    if (!k.film) {
        int px = client.right - PANEL_W + 10, pw = PANEL_W - 20;
        int y = footer_top - 2 * 30 - 12 - LAYER_ROW_H - 6;
        k.buttons.push_back({ B_PLAY, 0, { px + pw - 40, y + 4, px + pw - 4, y + LAYER_ROW_H - 6 } });
        return;
    }
    Film &f = *k.film;
    int top = footer_top - STRIP_H, x = 12;
    auto add = [&](int which, int w) {
        k.buttons.push_back({ B_FILM, which, { x, top + 8, x + w, top + 38 } });
        x += w + 8;
    };
    add(FB_PLAY, 100);
    if (f.picking) {
        add(FB_PART, 190);
    } else {
        add(FB_ONION, 270);
        add(FB_NEXT, 160);
        add(FB_ALL, 160);
        if (k.anim->count > LONG_GIF) add(FB_PART, 130);
    }
    int most = max(0, k.anim->count * THUMB_STEP + 24 - ((int)client.right - PANEL_W));
    f.scroll = max(0, min(f.scroll, most));
    for (int i = f.scroll / THUMB_STEP; i < k.anim->count; ++i) {
        int fx = 12 + i * THUMB_STEP - f.scroll;
        if (fx + THUMB_W + 4 > client.right - PANEL_W) break;
        k.buttons.push_back({ B_FRAME, i, { fx, top + 48, fx + THUMB_W + 4, top + 48 + THUMB_H + 26 } });
    }
}

void PaintAnimButton(Sketch &k, const Button &b, bool hot)
{
    RECT r = b.rect;
    if (b.kind == B_PLAY) {
        RECT row = { r.left - (PANEL_W - 20 - 40) + 4, r.top - 4, r.right + 4, r.bottom + 4 };
        RdFillRound(&row, 5.0f, RGB(244, 242, 248));
        RdStrokeRound(&row, 5.0f, C_BORDER, 1.0f);
        RECT label = { row.left + 74, row.top, r.left - 2, row.bottom };
        RdText(L"GIF", &label, UI_FONT, 12.5f, 600, C_TEXT, RD_ALIGN_LEFT);
        RECT lock = { row.left + 2, row.top, row.left + 26, row.bottom };
        RdText(L"🔒", &lock, L"Segoe UI Emoji", 12.0f, 400, C_MUTED, RD_ALIGN_CENTER);
        RdFillRound(&r, 5.0f, hot ? C_HOVER : RGB(255, 255, 255));
        RdStrokeRound(&r, 5.0f, C_BORDER, 1.0f);
        RdText(k.playing ? L"❚❚" : L"▶", &r, L"Segoe UI Symbol", 11.0f, 400, C_ACCENT, RD_ALIGN_CENTER);
        return;
    }
    Film &f = *k.film;
    if (b.kind == B_FILM && b.index == FB_ONION) {
        RdFillRound(&r, 5.0f, RGB(255, 255, 255));
        RdStrokeRound(&r, 5.0f, C_BORDER, 1.0f);
        wchar_t text[96];
        swprintf(text, 96, Tr(L"Previous frame: %d%%"), f.onion);
        RECT label = { r.left + 10, r.top, r.left + 156, r.bottom };
        RdText(text, &label, UI_FONT, 12.0f, 400, C_TEXT, RD_ALIGN_LEFT);
        int x0, x1, y = (r.top + r.bottom) / 2;
        OnionTrack(r, &x0, &x1);
        RdLine(x0, y, x1, y, RGB(205, 200, 215), 4.0f);
        int thumb = x0 + f.onion * (x1 - x0) / 90;
        if (thumb > x0) RdLine(x0, y, thumb, y, C_ACCENT, 4.0f);
        RECT knob = { thumb - 7, y - 7, thumb + 7, y + 7 };
        RdFillRound(&knob, 7.0f, RGB(255, 255, 255));
        RdStrokeRound(&knob, 7.0f, C_ACCENT, 2.0f);
        return;
    }
    if (b.kind == B_FILM) {
        bool main_one = b.index == FB_PART && f.picking;
        RdFillRound(&r, 5.0f, main_one ? (hot ? RGB(46, 120, 205) : C_ACCENT) : hot ? C_HOVER : RGB(255, 255, 255));
        RdStrokeRound(&r, 5.0f, main_one ? C_ACCENT : C_BORDER, 1.0f);
        const wchar_t *text = b.index == FB_PLAY ? (k.playing ? L"Pause" : L"Play")
                              : b.index == FB_NEXT ? L"Copy to next frame"
                              : b.index == FB_ALL ? L"Copy to all frames"
                              : f.picking ? L"Edit these frames" : L"Other frames";
        RdText(text, &r, UI_FONT, 12.0f, main_one ? 600 : 400, main_one ? RGB(255, 255, 255) : C_TEXT, RD_ALIGN_CENTER);
        return;
    }
    bool inside = b.index >= f.first && b.index <= f.last;
    bool on = b.index == f.cur;
    if (on) {
        RdFillRound(&r, 6.0f, C_SELECTED);
        RdStrokeRound(&r, 6.0f, C_ACCENT, 2.0f);
    } else if (inside && f.picking) {
        RdFillRound(&r, 6.0f, C_SELECTED);
    } else if (hot && inside) {
        RdFillRound(&r, 6.0f, C_HOVER);
    }
    wchar_t number[24];
    swprintf(number, 24, f.drawing[(size_t)b.index].empty() ? L"%d" : L"%d  ●", b.index + 1);
    RECT label = { r.left, r.bottom - 22, r.right, r.bottom };
    RdText(number, &label, UI_FONT, 11.0f, on ? 600 : 400, inside ? C_TEXT : C_DISABLED, RD_ALIGN_CENTER);
}

void PaintAnimPicture(Sketch &k, Graphics &g, const Button &b)
{
    if (b.kind == B_PLAY) {
        const int tw = 44, th = 30;
        if (k.backdrop.empty()) return;
        Wrap pic(k.backdrop, k.canvas_w, k.canvas_h);
        int x = b.rect.left - (PANEL_W - 20 - 40) + 32, y = b.rect.top;
        g.DrawImage(&pic.bmp, Rect(x, y, tw - 6, th));
    } else if (b.kind == B_FRAME) {
        Film &f = *k.film;
        Pixels &t = f.thumb[(size_t)b.index];
        Rect where(b.rect.left + 2, b.rect.top + 3, THUMB_W, THUMB_H);
        if (t.empty()) {
            SolidBrush wait(Color(255, 232, 229, 238));
            g.FillRectangle(&wait, where);
        } else {
            Wrap pic(t, THUMB_W, THUMB_H);
            g.DrawImage(&pic.bmp, where);
        }
        if (b.index < f.first || b.index > f.last) {
            SolidBrush veil(Color(150, 250, 249, 252));
            g.FillRectangle(&veil, where);
        }
    }
}

/* ---- making a GIF again (Windows Imaging Component) ---- */
bool WriteGif(Anim &anim, Film &film, const WCHAR *destination)
{
    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    bool ok = false;
    IWICImagingFactory *factory = nullptr;
    IWICStream *file = nullptr;
    IWICBitmapEncoder *encoder = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) &&
        SUCCEEDED(factory->CreateStream(&file)) && SUCCEEDED(file->InitializeFromFilename(destination, GENERIC_WRITE)) &&
        SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatGif, nullptr, &encoder)) &&
        SUCCEEDED(encoder->Initialize(file, WICBitmapEncoderNoCache))) {
        IWICMetadataQueryWriter *meta = nullptr;
        if (SUCCEEDED(encoder->GetMetadataQueryWriter(&meta))) {
            BYTE app[11] = { 'N', 'E', 'T', 'S', 'C', 'A', 'P', 'E', '2', '.', '0' };
            BYTE loop[5] = { 3, 1, 0, 0, 0 }; /* round and round for ever */
            PROPVARIANT v;
            PropVariantInit(&v);
            v.vt = VT_UI1 | VT_VECTOR;
            v.caub.cElems = 11;
            v.caub.pElems = app;
            meta->SetMetadataByName(L"/appext/application", &v);
            v.caub.cElems = 5;
            v.caub.pElems = loop;
            meta->SetMetadataByName(L"/appext/data", &v);
            meta->Release();
        }
        ok = true;
        for (int i = 0; ok && i < anim.count; ++i) {
            Pixels px;
            int w = 0, h = 0;
            if (!anim.Frame(i, px, &w, &h, false)) {
                ok = false;
                break;
            }
            if (!film.drawing[(size_t)i].empty()) {
                /* the drawing is kept the way up it is shown; the file wants it the way up the file is */
                int sw = anim.quarters & 1 ? h : w, sh = anim.quarters & 1 ? w : h;
                Pixels top = DrawingPixels(film.drawing[(size_t)i], sw, sh);
                int nw = sw, nh = sh;
                if (anim.quarters) top = Turned(top, sw, sh, 4 - anim.quarters, &nw, &nh);
                for (size_t j = 0; j < px.size(); ++j)
                    if (top[j] >> 24) px[j] = Blend(px[j], top[j], top[j] >> 24);
            }
            bool clear = false;
            for (uint32_t &p : px) {
                if ((p >> 24) < 128) {
                    p = 0;
                    clear = true;
                } else {
                    p |= 0xFF000000u;
                }
            }
            IWICBitmap *bitmap = nullptr;
            IWICPalette *palette = nullptr;
            IWICFormatConverter *indexed = nullptr;
            IWICBitmapFrameEncode *frame = nullptr;
            WICPixelFormatGUID format = GUID_WICPixelFormat8bppIndexed;
            ok = SUCCEEDED(factory->CreateBitmapFromMemory((UINT)w, (UINT)h, GUID_WICPixelFormat32bppBGRA, (UINT)w * 4,
                                                           (UINT)(px.size() * 4), (BYTE *)px.data(), &bitmap)) &&
                 SUCCEEDED(factory->CreatePalette(&palette)) &&
                 SUCCEEDED(palette->InitializeFromBitmap(bitmap, 256, clear)) &&
                 SUCCEEDED(factory->CreateFormatConverter(&indexed)) &&
                 SUCCEEDED(indexed->Initialize(bitmap, GUID_WICPixelFormat8bppIndexed, WICBitmapDitherTypeErrorDiffusion,
                                               palette, 50.0, WICBitmapPaletteTypeCustom)) &&
                 SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) && SUCCEEDED(frame->Initialize(nullptr)) &&
                 SUCCEEDED(frame->SetSize((UINT)w, (UINT)h)) && SUCCEEDED(frame->SetPixelFormat(&format)) &&
                 SUCCEEDED(frame->SetPalette(palette));
            if (ok) {
                IWICMetadataQueryWriter *info = nullptr;
                if (SUCCEEDED(frame->GetMetadataQueryWriter(&info))) {
                    PROPVARIANT v;
                    PropVariantInit(&v);
                    v.vt = VT_UI2;
                    v.uiVal = (USHORT)(anim.delay[(size_t)i] / 10);
                    info->SetMetadataByName(L"/grctlext/Delay", &v);
                    v.vt = VT_UI1;
                    v.bVal = clear ? 2 : 1;
                    info->SetMetadataByName(L"/grctlext/Disposal", &v);
                    if (clear) {
                        UINT colours = 0;
                        WICColor table[256];
                        palette->GetColors(256, table, &colours);
                        for (UINT c = 0; c < colours; ++c)
                            if (!(table[c] >> 24)) {
                                v.vt = VT_BOOL;
                                v.boolVal = VARIANT_TRUE;
                                info->SetMetadataByName(L"/grctlext/TransparencyFlag", &v);
                                v.vt = VT_UI1;
                                v.bVal = (BYTE)c;
                                info->SetMetadataByName(L"/grctlext/TransparentColorIndex", &v);
                                break;
                            }
                    }
                    info->Release();
                }
                ok = SUCCEEDED(frame->WriteSource(indexed, nullptr)) && SUCCEEDED(frame->Commit());
            }
            if (frame) frame->Release();
            if (indexed) indexed->Release();
            if (palette) palette->Release();
            if (bitmap) bitmap->Release();
        }
        ok = ok && SUCCEEDED(encoder->Commit());
    }
    if (encoder) encoder->Release();
    if (file) file->Release();
    if (factory) factory->Release();
    if (SUCCEEDED(com)) CoUninitialize();
    if (!ok) DeleteFileW(destination);
    return ok;
}

bool ReadWholeFile(const WCHAR *path, std::vector<BYTE> &out)
{
    ::HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == (::HANDLE)(LONG_PTR)-1) return false;
    LARGE_INTEGER length = {};
    DWORD read = 0;
    bool ok = GetFileSizeEx(file, &length) && length.QuadPart > 8 && length.QuadPart < 512LL * 1024 * 1024;
    if (ok) {
        out.resize((size_t)length.QuadPart);
        ok = ReadFile(file, out.data(), (DWORD)out.size(), &read, nullptr) && read == out.size();
    }
    CloseHandle(file);
    return ok;
}

bool WriteWholeFile(const WCHAR *path, const std::vector<BYTE> &data)
{
    ::HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (file == (::HANDLE)(LONG_PTR)-1) return false;
    DWORD written = 0;
    bool ok = WriteFile(file, data.data(), (DWORD)data.size(), &written, nullptr) && written == data.size();
    CloseHandle(file);
    if (!ok) DeleteFileW(path);
    return ok;
}

/* A project file: "NFR1", the original GIF, then the drawings, each with the number of its frame. */
bool OpenProject(const std::vector<BYTE> &data, std::vector<BYTE> &gif, std::vector<std::pair<int, std::vector<BYTE>>> &drawings)
{
    size_t at = 4;
    auto number = [&](uint32_t *out) {
        if (at + 4 > data.size()) return false;
        memcpy(out, &data[at], 4);
        at += 4;
        return true;
    };
    uint32_t length = 0, count = 0;
    if (data.size() < 12 || memcmp(data.data(), "NFR1", 4) != 0 || !number(&length) || length > data.size() - at) return false;
    gif.assign(data.begin() + at, data.begin() + at + length);
    at += length;
    if (!number(&count) || count > 5000) return false;
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t index = 0, size = 0;
        if (!number(&index) || !number(&size) || size > data.size() - at) return false;
        drawings.push_back({ (int)index, std::vector<BYTE>(data.begin() + at, data.begin() + at + size) });
        at += size;
    }
    return true;
}

std::vector<BYTE> MakeProject(const std::vector<BYTE> &gif, const Film &film)
{
    std::vector<BYTE> out = { 'N', 'F', 'R', '1' };
    auto number = [&](uint32_t v) {
        const BYTE *p = (const BYTE *)&v;
        out.insert(out.end(), p, p + 4);
    };
    number((uint32_t)gif.size());
    out.insert(out.end(), gif.begin(), gif.end());
    uint32_t count = 0;
    for (const auto &d : film.drawing) count += d.empty() ? 0 : 1;
    number(count);
    for (size_t i = 0; i < film.drawing.size(); ++i) {
        if (film.drawing[i].empty()) continue;
        number((uint32_t)i);
        number((uint32_t)film.drawing[i].size());
        out.insert(out.end(), film.drawing[i].begin(), film.drawing[i].end());
    }
    return out;
}

/* what the board does differently with an animated GIF on it; true when the message is dealt with */
bool AnimMessage(Sketch &k, UINT message, WPARAM wparam, LPARAM lparam, LRESULT *result)
{
    *result = 0;
    Film *f = k.film;
    POINT p = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
    switch (message) {
    case WM_TIMER:
        if (wparam != PLAY_TIMER) return false;
        PlayTick(k);
        if (f) ThumbTick(k);
        return true;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK: {
        if (k.drag != D_NONE) return false;
        int hit = HitButton(k, p);
        if (hit >= 0) {
            Button b = k.buttons[(size_t)hit];
            if (b.kind == B_PLAY) {
                k.playing = !k.playing;
                InvalidateRect(k.window, nullptr, FALSE);
                return true;
            }
            if (b.kind == B_FILM && b.index == FB_ONION) {
                f->sliding = true;
                SetCapture(k.window);
                OnionFromMouse(k, p.x);
                return true;
            }
            if (b.kind == B_FILM) {
                FilmButton(k, b.index);
                return true;
            }
            if (b.kind == B_FRAME) {
                FrameDown(k, b.index, (wparam & MK_SHIFT) != 0);
                return true;
            }
            return false;
        }
        if (f && InView(k, p) && !k.space && (k.playing || f->picking)) {
            if (k.playing) StopPlaying(k);
            else SetHint(k, L"Drag over the frames you want to edit, then press Edit these frames");
            return true;
        }
        return false;
    }
    case WM_RBUTTONDOWN:
        return f && InView(k, p) && (k.playing || f->picking);
    case WM_MOUSEMOVE:
        if (f && f->sliding) {
            OnionFromMouse(k, p.x);
            return true;
        }
        if (f && f->selecting) {
            FrameDrag(k, p.x);
            return true;
        }
        return false;
    case WM_LBUTTONUP:
        if (f && (f->selecting || f->sliding)) {
            f->selecting = f->sliding = false;
            ReleaseCapture();
            return true;
        }
        return false;
    case WM_CAPTURECHANGED:
        if (f) f->selecting = f->sliding = false;
        return false;
    case WM_MOUSEWHEEL:
        if (f) {
            POINT at = p;
            ScreenToClient(k.window, &at);
            RECT client;
            GetClientRect(k.window, &client);
            if (at.y >= client.bottom - FOOTER_H - STRIP_H && at.y < client.bottom - FOOTER_H) {
                f->scroll -= GET_WHEEL_DELTA_WPARAM(wparam) * THUMB_STEP * 2 / WHEEL_DELTA;
                Layout(k);
                InvalidateRect(k.window, nullptr, FALSE);
                return true;
            }
        }
        return false;
    case WM_KEYDOWN:
        if (!f) return false;
        if (wparam == VK_PRIOR || wparam == VK_NEXT) {
            if (!f->picking) GoToFrame(k, f->cur + (wparam == VK_NEXT ? 1 : -1));
            return true;
        }
        if ((k.playing || f->picking) && wparam != VK_ESCAPE && wparam != VK_SPACE) return true;
        return false;
    case WM_DROPFILES:
        if (f && (k.playing || f->picking)) {
            DragFinish((HDROP)wparam);
            return true;
        }
        return false;
    }
    return false;
}

LRESULT CALLBACK SketchProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    Sketch *k = reinterpret_cast<Sketch *>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (k && k->anim) {
        LRESULT handled = 0;
        if (AnimMessage(*k, message, wparam, lparam, &handled)) return handled;
    }
    switch (message) {
    case WM_NCCREATE: {
        k = reinterpret_cast<Sketch *>(((CREATESTRUCTW *)lparam)->lpCreateParams);
        k->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)k);
        break;
    }
    case WM_CREATE:
        k->tooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, 0, 0,
                                     0, 0, window, nullptr, ((CREATESTRUCTW *)lparam)->hInstance, nullptr);
        if (k->tooltip) SendMessageW(k->tooltip, TTM_SETMAXTIPWIDTH, 0, 420);
        DragAcceptFiles(window, TRUE);
        Layout(*k);
        return 0;
    case WM_SIZE:
        if (k) {
            if (k->centered) k->zoom = min(k->zoom, max(ZOOM_MIN, k->zoom)); /* keep the zoom; re-centre */
            Layout(*k);
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lparam;
        mm->ptMinTrackSize.x = 900;
        mm->ptMinTrackSize.y = TOOLBAR_H + FOOTER_H + 300;
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(window, &ps);
        Paint(*k, dc);
        EndPaint(window, &ps);
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lparam) == HTCLIENT && (HWND)wparam == window) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(window, &p);
            SetCursor(CursorFor(*k, p));
            return TRUE;
        }
        break;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN: {
        POINT p = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        if (k->drag != D_NONE) return 0;
        int hit = HitButton(*k, p);
        if (hit >= 0 && message != WM_MBUTTONDOWN) {
            Button b = k->buttons[(size_t)hit];
            SetFocus(window);
            if (message == WM_RBUTTONDOWN) {
                if (b.kind == B_COLOR) PressButton(*k, b, p, true);
                else if (b.kind == B_LAYER || b.kind == B_LAYER_EYE) {
                    POINT at = p;
                    ClientToScreen(window, &at);
                    LayerMenu(*k, b.index, at);
                } else if (b.kind == B_TOOL && b.index == SKETCH_WAND) {
                    SetTool(*k, SKETCH_WAND);
                    SmartMenu(*k, b.rect);
                }
                InvalidateRect(window, nullptr, FALSE);
                return 0;
            }
            if (b.kind == B_SIZE) {
                SizeFromMouse(*k, b.rect, p.x);
                BeginDrag(*k, D_SIZE_SLIDER, p);
                return 0;
            }
            PressButton(*k, b, p, false);
            return 0;
        }
        MouseDown(*k, p, message == WM_RBUTTONDOWN, message == WM_MBUTTONDOWN);
        return 0;
    }
    case WM_MOUSEMOVE: {
        POINT p = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        POINT before = k->mouse;
        bool was_in = k->mouse_in;
        k->mouse = p;
        k->mouse_in = InView(*k, p);
        if (!k->tracking) {
            TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE, window, 0 };
            TrackMouseEvent(&track);
            k->tracking = true;
        }
        if (k->drag != D_NONE) {
            MouseMove(*k, p);
        } else {
            int hot = HitButton(*k, p);
            if (hot != k->hot) {
                k->hot = hot;
                InvalidateRect(window, nullptr, FALSE);
            }
        }
        /* the ring that shows the size of the pen follows the mouse, and the position in the status bar */
        if (was_in) {
            RECT ring = BrushRingRect(*k, before);
            InvalidateRect(window, &ring, FALSE);
        }
        if (k->mouse_in) {
            RECT ring = BrushRingRect(*k, p);
            InvalidateRect(window, &ring, FALSE);
        }
        RECT client;
        GetClientRect(window, &client);
        RECT status = { 84, client.bottom - FOOTER_H + 1, 476, client.bottom };
        if (was_in || k->mouse_in) InvalidateRect(window, &status, FALSE);
        return 0;
    }
    case WM_MOUSELEAVE: {
        k->tracking = false;
        k->mouse_in = false;
        if (k->hot != -1) k->hot = -1;
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    }
    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
    case WM_MBUTTONUP: {
        POINT p = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        if (k->drag != D_NONE) MouseUp(*k, p);
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (k->drag != D_NONE && (HWND)lparam != window) {
            POINT p = k->mouse;
            MouseUp(*k, p);
        }
        return 0;
    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wparam);
        POINT p = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        ScreenToClient(window, &p);
        WORD keys = GET_KEYSTATE_WPARAM(wparam);
        RECT client;
        GetClientRect(window, &client);
        if (p.x >= client.right - PANEL_W && p.y > TOOLBAR_H && p.y < client.bottom - FOOTER_H) { /* the layers list */
            k->layer_first += delta > 0 ? -1 : 1;
            k->layer_seen_active = k->active;
            Layout(*k);
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        if (keys & MK_CONTROL) {
            SetZoom(*k, NextZoom(k->zoom, delta > 0), InView(*k, p) ? p : ViewCentre(*k));
        } else if (keys & MK_SHIFT) {
            ScrollBy(*k, -delta * 60 / WHEEL_DELTA, 0);
        } else {
            ScrollBy(*k, 0, -delta * 60 / WHEEL_DELTA);
        }
        return 0;
    }
    case WM_MOUSEHWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wparam);
        ScrollBy(*k, delta * 60 / WHEEL_DELTA, 0);
        return 0;
    }
    case WM_KEYDOWN:
        if (KeyDown(*k, wparam)) return 0;
        break;
    case WM_KEYUP:
        if (wparam == VK_SPACE) {
            k->space = false;
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(window, &p);
            SetCursor(CursorFor(*k, p));
        }
        return 0;
    case WM_DROPFILES: {
        HDROP drop = (HDROP)wparam;
        wchar_t path[MAX_PATH] = {};
        if (DragQueryFileW(drop, 0, path, MAX_PATH)) {
            Pixels px;
            int w = 0, h = 0;
            if (PixelsOfFile(path, px, &w, &h)) {
                const wchar_t *name = wcsrchr(path, L'\\');
                PlacePicture(*k, std::move(px), w, h, name ? name + 1 : path);
            } else {
                MessageBeep(MB_ICONASTERISK);
                SetHint(*k, L"That file is not a picture the board can open");
            }
        }
        DragFinish(drop);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wparam) == 77 && HIWORD(wparam) == EN_CHANGE) GrowTextBox(*k);
        return 0;
    case WM_APP + 7: /* the text box lost focus (to another window, a dialog...) */
        if (k->edit && GetFocus() != k->edit && GetForegroundWindow() == window) CommitText(*k, true);
        if (k->rename_edit && GetFocus() != k->rename_edit) CommitRename(*k, true);
        Layout(*k);
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_CTLCOLOREDIT:
        if (k && (HWND)lparam == k->edit) {
            HDC dc = (HDC)wparam;
            COLORREF back = k->text_opaque ? k->c2 : RGB(255, 255, 255);
            SetTextColor(dc, k->c1);
            SetBkColor(dc, back);
            if (k->edit_brush) DeleteObject(k->edit_brush);
            k->edit_brush = CreateSolidBrush(back);
            return (LRESULT)k->edit_brush;
        }
        break;
    case WM_CLOSE:
        Finish(*k, false);
        return 0;
    case WM_DESTROY:
        if (k->tooltip) DestroyWindow(k->tooltip);
        k->tooltip = nullptr;
        k->done = true;
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

} // namespace

extern "C" BOOL SketchQuickShape(int tool, COLORREF color, SketchResult *result)
{
    if (!result) return FALSE;
    result->png = nullptr;
    int w, h;
    Pending s;
    s.tool = tool;
    s.line = color;
    s.width = 4.0f;
    const float pad = 8.0f;
    switch (tool) {
    case SKETCH_BOX: w = 180; h = 110; s.a = PointF(pad, pad); s.b = PointF(w - pad, h - pad); break;
    case SKETCH_CIRCLE: w = 160; h = 110; s.a = PointF(pad, pad); s.b = PointF(w - pad, h - pad); break;
    case SKETCH_ARROW: w = 180; h = 56; s.a = PointF(pad, h / 2.0f); s.b = PointF(w - pad, h / 2.0f); break;
    case SKETCH_LINE: w = 180; h = 20; s.a = PointF(pad, h / 2.0f); s.b = PointF(w - pad, h / 2.0f); break;
    default: return FALSE;
    }
    Bitmap out(w, h, PixelFormat32bppARGB);
    {
        Graphics g(&out);
        g.Clear(Color(0, 0, 0, 0));
        Quality(g);
        DrawShape(g, s);
    }
    IStream *stream = PngStream(out);
    if (!stream) return FALSE;
    result->png = stream;
    result->placement = 1;
    result->width = (UINT)w;
    result->height = (UINT)h;
    return TRUE;
}

extern "C" void SketchSetSettingsPath(const WCHAR *path)
{
    wcsncpy_s(g_colour_file, _countof(g_colour_file), path ? path : L"", _TRUNCATE);
}

extern "C" BOOL SketchClipboardHasImage(void)
{
    return IsClipboardFormatAvailable(CF_BITMAP) || IsClipboardFormatAvailable(CF_DIB) ||
           IsClipboardFormatAvailable(RegisterClipboardFormatW(L"PNG"));
}

static int g_edit_w, g_edit_h;

extern "C" BOOL SketchRun(HWND owner, int tool, COLORREF paper, BOOL from_clipboard, SketchResult *result)
{
    if (!result) return FALSE;
    result->png = nullptr;
    result->width = result->height = 0;
    (void)paper; /* the board is white whatever the colour of the note */
    g_private_copy = g_private_source && owner && g_private_source(GetAncestor(owner, GA_ROOT));
    HINSTANCE instance = GetModuleHandleW(nullptr);
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc = { sizeof(wc) };
        wc.lpfnWndProc = SketchProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = SKETCH_CLASS;
        if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return FALSE;
        registered = true;
    }

    Sketch k;
    k.placement = g_last_placement;
    k.font.lfHeight = -24;
    k.font.lfWeight = FW_NORMAL;
    k.font.lfCharSet = DEFAULT_CHARSET;
    wcscpy_s(k.font.lfFaceName, UI_FONT);
    Layer base;
    base.background = true;
    if (g_edit_source) {
        /* a picture of the note: it is the bottom layer as it is, see-through parts included */
        Pixels px;
        int w = 0, h = 0;
        if (!PixelsOfImage(g_edit_source, px, &w, &h)) return FALSE;
        g_edit_w = w;
        g_edit_h = h;
        k.canvas_w = w;
        k.canvas_h = h;
        base.background = false; /* the eraser makes it see-through */
        if (g_edit_overlay) {
            k.backdrop = std::move(px);
            Pixels top((size_t)w * h, 0);
            if (g_edit_layer) {
                Bitmap sized(w, h, PixelFormat32bppARGB);
                {
                    Graphics g(&sized);
                    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
                    g.DrawImage(g_edit_layer, 0, 0, w, h);
                }
                int lw = 0, lh = 0;
                Pixels last;
                if (PixelsOfImage(&sized, last, &lw, &lh) && lw == w && lh == h) top.swap(last);
            }
            base.name = L"Drawing";
            base.px = std::make_shared<Pixels>(std::move(top));
        } else {
            base.name = L"Picture";
            base.px = std::make_shared<Pixels>(std::move(px));
        }
        k.markup = true;
        k.editing = true;
        k.crop_export = false;
        if (g_edit_overlay) k.anim = g_edit_anim;
    } else if (g_edit_film) {
        k.anim = g_edit_anim;
        k.film = g_edit_film;
        int w = 0, h = 0;
        Pixels px;
        if (!k.anim->Frame(0, px, &w, &h, true)) return FALSE;
        k.canvas_w = w;
        k.canvas_h = h;
        k.backdrop = std::move(px);
        k.markup = true;
        k.editing = true;
        k.crop_export = false;
        base.name = L"Drawing";
        base.px = std::make_shared<Pixels>(DrawingPixels(k.film->drawing[0], w, h));
    } else if (from_clipboard) {
        Pixels px;
        int w = 0, h = 0;
        if (!ClipboardPixels(owner, px, &w, &h)) {
            MessageBoxW(owner, L"Copy a picture first (for example a screenshot with Windows+Shift+S), then try again.",
                        L"Noted", MB_OK | MB_ICONINFORMATION);
            return FALSE;
        }
        k.canvas_w = w;
        k.canvas_h = h;
        for (uint32_t &p : px) p = Blend(0xFFFFFFFFu, p, p >> 24); /* the picture on white paper */
        base.name = L"Picture";
        base.px = std::make_shared<Pixels>(std::move(px));
        k.markup = true;
        k.crop_export = false;
        tool = tool == SKETCH_PEN ? SKETCH_ARROW : tool;
    } else {
        base.name = L"Background";
        base.px = std::make_shared<Pixels>((size_t)k.canvas_w * k.canvas_h, 0xFFFFFFFFu);
    }
    /* the colours from last time; marking up a picture always starts with a black pen */
    g_recent_used = ReadColours(L"Board", g_recent_colours, RECENT_COUNT);
    COLORREF pair[2];
    if (ReadColours(L"BoardPair", pair, 2) == 2) {
        k.c1 = pair[0];
        k.c2 = pair[1];
    }
    if (k.markup) k.c1 = RGB(0, 0, 0);
    k.layers.push_back(base);
    k.active = 0;
    if (tool < 0 || tool >= SKETCH_TOOL_COUNT) tool = SKETCH_PEN;
    if (tool == SKETCH_MOVE || tool == SKETCH_ROTATE || tool == SKETCH_OBJECT) tool = SKETCH_SELECT;
    if (tool == SKETCH_BLOCK) tool = SKETCH_BOX;
    k.tool = k.prev_tool = tool;
    k.hint = g_edit_overlay ? L"The GIF keeps playing underneath: what you draw stays on top of it" : L"Right mouse button: draws with colour 2 - Ctrl+mouse wheel zooms, the wheel scrolls, Space+drag moves the view";

    /* The window: as large as the ribbon needs (or the screen allows), the picture at 100% if it fits. */
    RECT work = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    MONITORINFO monitor = { sizeof(monitor) };
    if (GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &monitor)) work = monitor.rcWork;
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_MAXIMIZEBOX;
    RECT frame = { 0, 0, 100, 100 };
    AdjustWindowRectEx(&frame, style, FALSE, WS_EX_DLGMODALFRAME);
    int frame_w = (frame.right - frame.left) - 100, frame_h = (frame.bottom - frame.top) - 100;
    int max_w = (work.right - work.left) - frame_w - 24, max_h = (work.bottom - work.top) - frame_h - 24;
    int client_w = min(max_w, max(1440, k.canvas_w + PADDING * 2 + PANEL_W));
    int strip_h = k.film ? STRIP_H : 0;
    int client_h = min(max_h, max(TOOLBAR_H + FOOTER_H + 480, TOOLBAR_H + FOOTER_H + k.canvas_h + PADDING * 2) + strip_h);
    float fw = (float)(client_w - PANEL_W - 2 * PADDING) / k.canvas_w, fh = (float)(client_h - TOOLBAR_H - FOOTER_H - strip_h - 2 * PADDING) / k.canvas_h;
    k.zoom = max(ZOOM_MIN, min(1.0f, min(fw, fh)));
    int w = client_w + frame_w, h = client_h + frame_h;
    int x = work.left + ((work.right - work.left) - w) / 2;
    int y = work.top + ((work.bottom - work.top) - h) / 2;
    Recomposite(k, RECT{ 0, 0, k.canvas_w, k.canvas_h });

    HWND window = CreateWindowExW(WS_EX_DLGMODALFRAME, SKETCH_CLASS, k.editing ? L"Noted - Edit picture" : from_clipboard ? L"Noted - Mark up picture" : L"Noted - Drawing",
                                  style, x, y, w, h, owner, nullptr, instance, &k);
    if (!window) return FALSE;
    if (owner) EnableWindow(owner, FALSE);
    if (k.anim) {
        if (k.film) {
            if (k.film->picking) k.hint = L"This is a long GIF: drag over the frames you want to edit, then press Edit these frames";
            else k.hint = L"Click a frame and draw on it";
        } else if (k.anim->count > 1) {
            k.playing = true;
            k.next_frame_at = GetTickCount64() + (ULONGLONG)k.anim->delay[0];
        }
        SetTimer(window, PLAY_TIMER, 15, nullptr);
    }
    ShowWindow(window, SW_SHOW);
    SetForegroundWindow(window);
    SetFocus(window);
    MSG msg = { 0 };
    int status = 1;
    while (!k.done && (status = GetMessageW(&msg, nullptr, 0, 0)) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (status == 0) PostQuitMessage((int)msg.wParam);
    if (owner) {
        EnableWindow(owner, TRUE);
        SetForegroundWindow(owner);
    }
    g_edit_empty = !AnyDrawing(k);
    BOOL ok = k.accepted && Export(k, result);
    if (ok) result->placement = k.placement;
    return ok;
}

/* The Drawing board on a picture of the note (PNG, JPEG, GIF, BMP or TIFF bytes). `shown_w`/`shown_h` get the
 * size of the picture as it opened on the board (it is shrunk when very large), to keep the size it is shown at. */
extern "C" BOOL SketchEditPicture(HWND owner, const BYTE *bytes, size_t size, int quarter_turns, int *shown_w,
                                  int *shown_h, SketchResult *result)
{
    if (!bytes || size < 8 || !result) return FALSE;
    IStream *stream = SHCreateMemStream(bytes, (UINT)size);
    if (!stream) return FALSE;
    Bitmap *source = Bitmap::FromStream(stream);
    BOOL ok = FALSE;
    if (source && source->GetLastStatus() == Ok) {
        static const RotateFlipType turns[] = { RotateNoneFlipNone, Rotate90FlipNone, Rotate180FlipNone,
                                                Rotate270FlipNone };
        if (quarter_turns & 3) source->RotateFlip(turns[quarter_turns & 3]);
        g_edit_source = source;
        g_edit_w = g_edit_h = 0;
        ok = SketchRun(owner, SKETCH_PEN, RGB(255, 255, 255), FALSE, result);
        g_edit_source = nullptr;
        if (shown_w) *shown_w = g_edit_w;
        if (shown_h) *shown_h = g_edit_h;
    }
    delete source;
    stream->Release();
    return ok;
}

extern "C" BOOL SketchEditFrames(HWND owner, const WCHAR *source, int quarter_turns, const WCHAR *gif_out,
                                 const WCHAR *project_out, BOOL *no_drawings)
{
    if (no_drawings) *no_drawings = FALSE;
    std::vector<BYTE> data, gif;
    std::vector<std::pair<int, std::vector<BYTE>>> saved;
    if (!ReadWholeFile(source, data)) return FALSE;
    if (memcmp(data.data(), "NFR1", 4) == 0) {
        if (!OpenProject(data, gif, saved)) return FALSE;
    } else {
        gif.swap(data);
    }
    Anim anim;
    if (!anim.Open(gif, quarter_turns)) return FALSE;
    Film film;
    film.drawing.resize((size_t)anim.count);
    film.thumb.resize((size_t)anim.count);
    film.last = anim.count - 1;
    for (auto &d : saved)
        if (d.first >= 0 && d.first < anim.count) film.drawing[(size_t)d.first].swap(d.second);
    film.had_drawings = !saved.empty();
    if (anim.count > LONG_GIF) {
        film.picking = true;
        film.last = LONG_GIF - 1;
    }
    g_edit_anim = &anim;
    g_edit_film = &film;
    SketchResult result = { 0 };
    BOOL ok = SketchRun(owner, SKETCH_PEN, RGB(255, 255, 255), FALSE, &result);
    g_edit_anim = nullptr;
    g_edit_film = nullptr;
    if (!ok) return FALSE;
    result.png->Release();
    bool any = false;
    for (const auto &d : film.drawing) any = any || !d.empty();
    if (!any) {
        if (no_drawings) *no_drawings = TRUE;
        return WriteWholeFile(gif_out, gif);
    }
    HCURSOR before = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    ok = WriteGif(anim, film, gif_out) && WriteWholeFile(project_out, MakeProject(gif, film));
    SetCursor(before);
    if (!ok) {
        DeleteFileW(gif_out);
        DeleteFileW(project_out);
        MessageBoxW(owner, L"Noted could not make the GIF again, so nothing was changed.", L"Noted", MB_OK | MB_ICONERROR);
    }
    return ok;
}

extern "C" BOOL SketchEditOverlay(HWND owner, const WCHAR *gif, int quarter_turns, const WCHAR *overlay,
                                  const WCHAR *destination, BOOL *empty)
{
    static const RotateFlipType turns[] = { RotateNoneFlipNone, Rotate90FlipNone, Rotate180FlipNone, Rotate270FlipNone };
    if (empty) *empty = FALSE;
    std::vector<BYTE> data;
    Anim anim;
    if (!ReadWholeFile(gif, data) || !anim.Open(std::move(data), quarter_turns)) return FALSE;
    Bitmap *source = anim.bmp->Clone(0, 0, (INT)anim.bmp->GetWidth(), (INT)anim.bmp->GetHeight(), PixelFormat32bppARGB);
    if (!source || source->GetLastStatus() != Ok) {
        delete source;
        return FALSE;
    }
    if (quarter_turns & 3) source->RotateFlip(turns[quarter_turns & 3]);
    Bitmap *layer = overlay ? Bitmap::FromFile(overlay) : nullptr;
    if (layer && layer->GetLastStatus() != Ok) {
        delete layer;
        layer = nullptr;
    }
    if (layer && (quarter_turns & 3)) layer->RotateFlip(turns[quarter_turns & 3]);
    g_edit_source = source;
    g_edit_layer = layer;
    g_edit_overlay = true;
    g_edit_anim = &anim;
    g_edit_empty = false;
    SketchResult result = { 0 };
    BOOL ok = SketchRun(owner, SKETCH_PEN, RGB(255, 255, 255), FALSE, &result);
    g_edit_source = nullptr;
    g_edit_layer = nullptr;
    g_edit_overlay = false;
    g_edit_anim = nullptr;
    delete layer;
    delete source;
    if (!ok) return FALSE;
    if (g_edit_empty) {
        result.png->Release();
        if (empty) *empty = TRUE;
        return TRUE;
    }
    ok = FALSE;
    LARGE_INTEGER zero = { 0 };
    result.png->Seek(zero, STREAM_SEEK_SET, nullptr);
    Bitmap *drawn = Bitmap::FromStream(result.png);
    CLSID png;
    if (drawn && drawn->GetLastStatus() == Ok && PngEncoder(&png)) {
        /* it is kept the way up the GIF file is; the picture's quarter turns are applied to both when shown */
        if (quarter_turns & 3) drawn->RotateFlip(turns[4 - (quarter_turns & 3)]);
        ok = drawn->Save(destination, &png, nullptr) == Ok;
    }
    delete drawn;
    result.png->Release();
    if (!ok) DeleteFileW(destination);
    return ok;
}

/* The same for a picture file: the changed picture is saved as a PNG at `destination`. The sizes are those of
 * the picture as it opened (after its quarter turns) and as it was saved. */
extern "C" BOOL SketchEditFile(HWND owner, const WCHAR *source, int quarter_turns, const WCHAR *destination,
                               int *old_w, int *old_h, int *new_w, int *new_h)
{
    const ::HANDLE kNoFile = (::HANDLE)(LONG_PTR)-1;
    ::HANDLE file = CreateFileW(source, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == kNoFile) return FALSE;
    LARGE_INTEGER length = { 0 };
    std::vector<BYTE> bytes;
    DWORD read = 0;
    BOOL ok = GetFileSizeEx(file, &length) && length.QuadPart > 8 && length.QuadPart < 512LL * 1024 * 1024;
    if (ok) {
        bytes.resize((size_t)length.QuadPart);
        ok = ReadFile(file, bytes.data(), (DWORD)bytes.size(), &read, nullptr) && read == bytes.size();
    }
    CloseHandle(file);
    if (!ok) return FALSE;
    SketchResult result = { 0 };
    if (!SketchEditPicture(owner, bytes.data(), bytes.size(), quarter_turns, old_w, old_h, &result)) return FALSE;
    STATSTG stat = { 0 };
    ok = FALSE;
    if (result.png->Stat(&stat, STATFLAG_NONAME) == S_OK && stat.cbSize.QuadPart > 0) {
        std::vector<BYTE> png((size_t)stat.cbSize.QuadPart);
        LARGE_INTEGER zero = { 0 };
        ULONG got = 0;
        result.png->Seek(zero, STREAM_SEEK_SET, nullptr);
        if (result.png->Read(png.data(), (ULONG)png.size(), &got) == S_OK && got == png.size()) {
            ::HANDLE out = CreateFileW(destination, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
            DWORD written = 0;
            ok = out != kNoFile && WriteFile(out, png.data(), got, &written, nullptr) && written == got;
            if (out != kNoFile) CloseHandle(out);
        }
    }
    result.png->Release();
    if (ok) {
        if (new_w) *new_w = (int)result.width;
        if (new_h) *new_h = (int)result.height;
    } else {
        DeleteFileW(destination);
    }
    return ok;
}

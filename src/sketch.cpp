/* The drawing canvas behind the ribbon's Draw tab. Shapes are kept as a list
 * (so Undo is exact) and rendered with GDI+; the toolbar is drawn with the
 * ribbon's Direct2D helpers so the emoji match the rest of the manager. */
#include "sketch.h"
#include "ribbon_draw.h"
#include "picture_editor.h"
#include "pixel_ops.h"
#include "shapes.h"

#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <commctrl.h>

#include <math.h>
#include <string>
#include <vector>

using namespace Gdiplus;

namespace {

const wchar_t SKETCH_CLASS[] = L"NotedSketchWindow";
const wchar_t UI_FONT[] = L"Segoe UI";
const int ROW1_H = 58;      /* the tools, colours and widths */
const int TOOLBAR_H = 100;   /* ...and under them a row for the selection tools */
const int FOOTER_H = 48;
const int PADDING = 14;
const int BLANK_W = 760;
const int BLANK_H = 420;
const int MAX_IMAGE_SIDE = 2400;

const COLORREF kColors[] = {
    RGB(225, 38, 38),  RGB(245, 128, 0),  RGB(242, 196, 0),  RGB(24, 150, 72),
    RGB(30, 100, 220), RGB(128, 52, 182), RGB(32, 32, 36),   RGB(255, 255, 255),
};
const wchar_t *const kColorNames[] = {
    L"Red", L"Orange", L"Yellow", L"Green", L"Blue", L"Purple", L"Black", L"White",
};
const int COLOR_COUNT = (int)(sizeof(kColors) / sizeof(kColors[0]));
const float kWidths[] = { 2.0f, 4.0f, 8.0f };
const wchar_t *const kWidthNames[] = { L"Thin", L"Medium", L"Thick" };
const int WIDTH_COUNT = 3;

/* "@502" and the like are pictures inside the program (see ribbon_draw.cpp). */
const wchar_t *const kToolEmoji[SKETCH_TOOL_COUNT] = {
    L"\U0001F58A\uFE0F", L"\U0001F4CF", L"\u27A1\uFE0F", L"\U0001F532",
    L"\u2B55",           L"\U0001F58D\uFE0F", L"\U0001F524",
    L"@502", L"@503", L"@504",
    L"\U0001F532", L"\u2728", L"\u27B0", L"\u270B", L"\U0001F504",
};
const wchar_t *const kToolNames[SKETCH_TOOL_COUNT] = {
    L"Pen - draw freely", L"Line", L"Arrow - point at something",
    L"Box", L"Circle", L"Marker - see-through highlighter", L"Text label",
    L"Eraser - rub out parts of your drawing", L"Number - numbered steps 1, 2, 3...",
    L"Cover up - a solid box that hides something",
    L"Select an area - drag a box. Shift adds, Ctrl takes away, both keep the overlap",
    L"Smart select - click a colour and the area of similar colour is picked. Shift adds, Ctrl takes away, both keep the overlap",
    L"Lasso - draw around an area to pick it. Shift adds, Ctrl takes away, both keep the overlap",
    L"Move - drag the picked area somewhere else",
    L"Rotate - turn the picked area (or the whole picture) by dragging the round handle. Shift: steps of 15 degrees",
};

enum ButtonKind { B_TOOL, B_COLOR, B_WIDTH, B_UNDO, B_REDO, B_CLEAR, B_CANCEL, B_INSERT, B_PLACE,
                  B_ZOOM_OUT, B_ZOOM_IN, B_ZOOM_LABEL, B_PICTURE, B_OPT };

/* The second toolbar row: how smart select picks, and what can be done with the picked area. */
enum { OPT_LABEL_SELECT, OPT_TOL_DOWN, OPT_TOL_VALUE, OPT_TOL_UP, OPT_SMART, OPT_BACKGROUND, OPT_INVERT,
       OPT_NONE, OPT_FEATHER, OPT_LABEL_AREA, OPT_MIRROR_AREA_H, OPT_MIRROR_AREA_V, OPT_LABEL_ALL, OPT_MIRROR_ALL_H,
       OPT_MIRROR_ALL_V, OPT_ERASE, OPT_COUNT };
struct OptDef {
    const wchar_t *text;
    int width;
    const wchar_t *tip;
};
const OptDef kOpts[OPT_COUNT] = {
    { L"Smart select:", 84, nullptr },
    { L"-", 28, L"Pick fewer colours as similar" },
    { L"", 44, nullptr },
    { L"+", 28, L"Pick more colours as similar" },
    { L"Options...", 80, L"How smart select works: connected only, ignore shading, keep to edges, smooth edges, average the clicked colour" },
    { L"Background", 86, L"Pick the background (the colour in the top-left corner)" },
    { L"Invert", 58, L"Swap what is picked and what is not" },
    { L"None", 52, L"Pick nothing" },
    { L"Feather", 66, L"Soft edge: the picked area fades out at its border, so mirroring, moving or making it see-through blends in" },
    { L"Mirror area:", 76, nullptr },
    { L"L-R", 44, L"Mirror the picked area left-right" },
    { L"T-B", 44, L"Mirror the picked area top-bottom" },
    { L"picture:", 54, nullptr },
    { L"L-R", 44, L"Mirror the whole picture left-right" },
    { L"T-B", 44, L"Mirror the whole picture top-bottom" },
    { L"See-through", 94, L"Make the picked area see-through" },
};
const wchar_t kDefaultHint[] = L"Wheel zooms at the pointer - Space+drag moves - Shift = straight lines";

const float ZOOM_MIN = 0.1f, ZOOM_MAX = 8.0f;

const wchar_t *const kPlaceShort[7] = { L"", L"In line", L"In line, centred", L"In front of text", L"Behind text",
                                        L"Text around it", L"Above and below" };
const wchar_t *const kPlaceLong[7] = { L"", L"In line with the text", L"In line, in the centre",
                                       L"Floating - in front of the text", L"Floating - behind the text",
                                       L"Floating - text around it", L"Floating - text above and below" };
int g_last_placement = 1; /* the choice is remembered for the next drawing */

struct Button {
    ButtonKind kind;
    int index;
    RECT rect;
};

struct Shape {
    int tool;
    COLORREF color;
    float width;
    std::vector<PointF> points;
    std::wstring text;
};

/* what the pixel tools can undo: the picture and the drawing as they were before */
struct PxStateData {
    Bitmap *background = nullptr;
    std::vector<Shape> shapes;
    int w = 0, h = 0;
    bool keep_alpha = false;
};

struct Sketch {
    HWND window = nullptr;
    HWND edit = nullptr;
    HWND tooltip = nullptr;
    HFONT edit_font = nullptr;
    HBRUSH edit_brush = nullptr;
    int tool = SKETCH_PEN;
    int color = 0;
    int width = 1;
    COLORREF paper = RGB(255, 255, 255);
    Bitmap *background = nullptr;
    int canvas_w = BLANK_W, canvas_h = BLANK_H;
    float zoom = 1.0f;
    int pan_x = 0, pan_y = 0;     /* how far a zoomed-in canvas is moved (screen pixels) */
    bool centered = true;         /* the canvas sits in the middle until the first zoom */
    bool panning = false;
    POINT pan_from = { 0, 0 };
    bool keep_alpha = false;      /* the picture tools made see-through areas: keep them when inserting */
    pixops::Doc pick;             /* the drawing as pixels, with the area picked by the selection tools */
    int tolerance = 20;           /* smart select: how alike colours must be (percent) */
    bool connected = true;        /* smart select: only the area touching the click */
    bool ignore_shading = false;  /* smart select: lit and shaded parts of one colour count as alike */
    bool respect_edges = false;   /* smart select: do not leak across a sharp edge */
    bool soft_edges = true;       /* smart select: a soft border instead of a jagged one */
    bool sample_avg = true;       /* smart select: the clicked colour is the average of the pixels around the click */
    bool wanding = false;         /* click-and-drag with smart select sets how similar */
    POINT wand_from = { 0, 0 };
    int wand_x = 0, wand_y = 0, wand_mode = 0, wand_tolerance = 0;
    DWORD wand_tick = 0;
    std::vector<unsigned char> wand_before;
    bool selecting = false;       /* dragging a selection box */
    POINT select_a = { 0, 0 }, select_b = { 0, 0 };
    std::vector<PxStateData> px_undo;
    std::vector<POINT> lasso;     /* the outline being drawn */
    bool lassoing = false;
    bool moving = false;          /* dragging the picked area */
    POINT move_from = { 0, 0 };
    int move_dx = 0, move_dy = 0;
    std::vector<uint32_t> move_layer, move_base;
    bool rotating = false;        /* dragging the round handle of the rotate tool */
    double rot_angle = 0.0;       /* degrees clockwise, while dragging */
    float rot_cx = 0, rot_cy = 0; /* the middle it turns about (picture coordinates) */
    bool rot_area = false;        /* turning the picked area (otherwise the whole picture) */
    RECT canvas = { 0, 0, 0, 0 }; /* on screen, client coordinates */
    std::vector<Shape> shapes;
    std::vector<Shape> cleared;
    std::vector<Shape> redo;
    bool drawing = false;
    Shape current;
    PointF text_at;
    std::vector<Button> buttons;
    int hot = -1;
    bool tracking = false;
    int placement = 1;
    bool done = false;
    bool accepted = false;
    const wchar_t *hint = kDefaultHint;
};

PointF ToCanvas(const Sketch &k, POINT p);
bool RotateTarget(const Sketch &k, float *cx, float *cy, float *top);
POINT RotateHandleAt(const Sketch &k);

Color ToColor(COLORREF color, BYTE alpha = 255)
{
    return Color(alpha, GetRValue(color), GetGValue(color), GetBValue(color));
}

float TextSize(float width)
{
    return width <= 2.0f ? 18.0f : width <= 4.0f ? 24.0f : 34.0f;
}

/* Size of a numbered badge, and of the eraser, for the thin / medium / thick choices. */
float BadgeSize(float width)
{
    return width <= 2.0f ? 28.0f : width <= 4.0f ? 38.0f : 52.0f;
}

float EraserSize(float width)
{
    return width * 4.0f + 4.0f;
}

bool Freehand(int tool)
{
    return tool == SKETCH_PEN || tool == SKETCH_MARKER || tool == SKETCH_ERASER;
}

/* ---- Rendering ----------------------------------------------------------- */
void RenderShape(Graphics &g, const Shape &s)
{
    if (s.points.empty()) return;
    Color color = ToColor(s.color);
    switch (s.tool) {
    case SKETCH_PEN:
    case SKETCH_MARKER: {
        bool marker = s.tool == SKETCH_MARKER;
        Pen pen(marker ? ToColor(s.color, 110) : color,
                marker ? s.width * 3.0f + 8.0f : s.width);
        pen.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
        pen.SetLineJoin(LineJoinRound);
        if (s.points.size() == 1) {
            float r = pen.GetWidth() / 2.0f;
            SolidBrush brush(marker ? ToColor(s.color, 110) : color);
            g.FillEllipse(&brush, s.points[0].X - r, s.points[0].Y - r, r * 2, r * 2);
        } else {
            g.DrawLines(&pen, s.points.data(), (INT)s.points.size());
        }
        break;
    }
    case SKETCH_LINE:
    case SKETCH_ARROW: {
        Pen pen(color, s.width);
        pen.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
        AdjustableArrowCap cap(s.width <= 2.0f ? 5.0f : s.width <= 4.0f ? 4.0f : 3.0f,
                               s.width <= 2.0f ? 5.0f : s.width <= 4.0f ? 4.0f : 3.0f,
                               TRUE);
        if (s.tool == SKETCH_ARROW) pen.SetCustomEndCap(&cap);
        g.DrawLine(&pen, s.points.front(), s.points.back());
        break;
    }
    case SKETCH_BOX:
    case SKETCH_CIRCLE: {
        PointF a = s.points.front(), b = s.points.back();
        RectF r(min(a.X, b.X), min(a.Y, b.Y), fabsf(b.X - a.X), fabsf(b.Y - a.Y));
        Pen pen(color, s.width);
        pen.SetLineJoin(LineJoinRound);
        if (s.tool == SKETCH_BOX) g.DrawRectangle(&pen, r);
        else g.DrawEllipse(&pen, r);
        break;
    }
    case SKETCH_TEXT: {
        FontFamily family(UI_FONT);
        Font font(&family, TextSize(s.width), FontStyleBold, UnitPixel);
        SolidBrush brush(color);
        g.DrawString(s.text.c_str(), -1, &font, s.points[0], &brush);
        break;
    }
    case SKETCH_BLOCK: {
        PointF a = s.points.front(), b = s.points.back();
        RectF r(min(a.X, b.X), min(a.Y, b.Y), fabsf(b.X - a.X), fabsf(b.Y - a.Y));
        SolidBrush brush(color);
        g.FillRectangle(&brush, r);
        break;
    }
    case SKETCH_STEP: {
        float d = BadgeSize(s.width);
        PointF c = s.points[0];
        SolidBrush fill(color);
        g.FillEllipse(&fill, c.X - d / 2, c.Y - d / 2, d, d);
        bool light = GetRValue(s.color) * 299 + GetGValue(s.color) * 587 + GetBValue(s.color) * 114 > 150000;
        SolidBrush ink(light ? Color(255, 32, 32, 36) : Color(255, 255, 255, 255));
        FontFamily family(UI_FONT);
        Font font(&family, d * 0.52f, FontStyleBold, UnitPixel);
        StringFormat format;
        format.SetAlignment(StringAlignmentCenter);
        format.SetLineAlignment(StringAlignmentCenter);
        g.DrawString(s.text.c_str(), -1, &font, RectF(c.X - d / 2, c.Y - d / 2, d, d), &format, &ink);
        break;
    }
    case SKETCH_ERASER: {
        /* Only meaningful on the drawing layer: it punches see-through holes. */
        g.SetCompositingMode(CompositingModeSourceCopy);
        Pen pen(Color(0, 0, 0, 0), s.width);
        pen.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
        pen.SetLineJoin(LineJoinRound);
        if (s.points.size() == 1) {
            SolidBrush brush(Color(0, 0, 0, 0));
            float r = s.width / 2.0f;
            g.FillEllipse(&brush, s.points[0].X - r, s.points[0].Y - r, r * 2, r * 2);
        } else {
            g.DrawLines(&pen, s.points.data(), (INT)s.points.size());
        }
        g.SetCompositingMode(CompositingModeSourceOver);
        break;
    }
    }
}

void RenderCanvas(Graphics &g, const Sketch &k, bool with_current)
{
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    SolidBrush paper(ToColor(k.paper));
    if (!(k.keep_alpha && !with_current)) {
        /* no smoothing here: it would leave half-see-through pixels along the edge of the paper */
        g.SetSmoothingMode(SmoothingModeNone);
        g.FillRectangle(&paper, 0, 0, k.canvas_w, k.canvas_h);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
    }
    if (k.background) g.DrawImage(k.background, 0, 0, k.canvas_w, k.canvas_h);
    bool erasing = with_current && k.drawing && k.current.tool == SKETCH_ERASER;
    for (const Shape &s : k.shapes) {
        if (s.tool == SKETCH_ERASER) erasing = true;
    }
    if (!erasing) {
        for (const Shape &s : k.shapes) RenderShape(g, s);
        if (with_current && k.drawing) RenderShape(g, k.current);
        return;
    }
    /* With an eraser the drawing goes onto its own transparent layer first, so the eraser
     * can rub out the drawing without touching the paper or the picture underneath. */
    Bitmap layer(k.canvas_w, k.canvas_h, PixelFormat32bppARGB);
    {
        Graphics lg(&layer);
        lg.SetSmoothingMode(SmoothingModeAntiAlias);
        lg.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        for (const Shape &s : k.shapes) RenderShape(lg, s);
        if (with_current && k.drawing) RenderShape(lg, k.current);
    }
    ImageAttributes attributes;
    attributes.SetWrapMode(WrapModeTileFlipXY);
    g.DrawImage(&layer, Rect(0, 0, k.canvas_w, k.canvas_h), 0, 0, k.canvas_w, k.canvas_h, UnitPixel,
                &attributes);
}

/* Bounding box of everything drawn, with room for the stroke. */
bool ContentBounds(const Sketch &k, RectF *bounds)
{
    bool any = false;
    float left = 0, top = 0, right = 0, bottom = 0;
    Bitmap scratch(1, 1, PixelFormat32bppARGB);
    Graphics measure(&scratch);
    for (const Shape &s : k.shapes) {
        if (s.tool == SKETCH_ERASER) continue;
        float pad = (s.tool == SKETCH_MARKER ? s.width * 3.0f + 8.0f : s.width) +
                    (s.tool == SKETCH_ARROW ? s.width * 5.0f : 0.0f) + 2.0f;
        if (s.tool == SKETCH_STEP) pad = BadgeSize(s.width) / 2.0f + 3.0f;
        if (s.tool == SKETCH_BLOCK) pad = 2.0f;
        std::vector<PointF> pts = s.points;
        if (s.tool == SKETCH_TEXT && !pts.empty()) {
            FontFamily family(UI_FONT);
            Font font(&family, TextSize(s.width), FontStyleBold, UnitPixel);
            RectF box;
            measure.MeasureString(s.text.c_str(), -1, &font, pts[0], &box);
            pts.push_back(PointF(box.X + box.Width, box.Y + box.Height));
            pad = 2.0f;
        }
        for (const PointF &p : pts) {
            if (!any) {
                left = right = p.X;
                top = bottom = p.Y;
                any = true;
            }
            left = min(left, p.X - pad);
            top = min(top, p.Y - pad);
            right = max(right, p.X + pad);
            bottom = max(bottom, p.Y + pad);
        }
    }
    if (!any) return false;
    *bounds = RectF(left, top, right - left, bottom - top);
    return true;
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

bool Export(const Sketch &k, SketchResult *result)
{
    int ox = 0, oy = 0, w = k.canvas_w, h = k.canvas_h;
    if (!k.background) {
        RectF b;
        if (!ContentBounds(k, &b)) return false;
        ox = max(0, (int)floorf(b.X) - 12);
        oy = max(0, (int)floorf(b.Y) - 12);
        w = min(k.canvas_w, (int)ceilf(b.X + b.Width) + 12) - ox;
        h = min(k.canvas_h, (int)ceilf(b.Y + b.Height) + 12) - oy;
        if (w < 8 || h < 8) return false;
    }
    Bitmap out(w, h, PixelFormat32bppARGB);
    {
        Graphics g(&out);
        g.TranslateTransform((REAL)-ox, (REAL)-oy);
        RenderCanvas(g, k, false);
    }
    CLSID png;
    IStream *stream = nullptr;
    if (!PngEncoder(&png) || CreateStreamOnHGlobal(nullptr, TRUE, &stream) != S_OK) {
        return false;
    }
    if (out.Save(stream, &png, nullptr) != Ok) {
        stream->Release();
        return false;
    }
    LARGE_INTEGER zero = {};
    stream->Seek(zero, STREAM_SEEK_SET, nullptr);
    result->png = stream;
    result->width = (UINT)w;
    result->height = (UINT)h;
    return true;
}

/* ---- Layout -------------------------------------------------------------- */
void Layout(Sketch &k)
{
    RECT client;
    GetClientRect(k.window, &client);
    k.buttons.clear();
    int x = 12;
    for (int i = 0; i < SKETCH_TOOL_COUNT; ++i) {
        k.buttons.push_back({ B_TOOL, i, { x, 9, x + 40, 49 } });
        x += 42;
    }
    x += 14;
    for (int i = 0; i < COLOR_COUNT; ++i) {
        k.buttons.push_back({ B_COLOR, i, { x, 16, x + 26, 42 } });
        x += 28;
    }
    x += 14;
    for (int i = 0; i < WIDTH_COUNT; ++i) {
        k.buttons.push_back({ B_WIDTH, i, { x, 9, x + 34, 49 } });
        x += 36;
    }
    x += 14;
    k.buttons.push_back({ B_UNDO, 0, { x, 9, x + 40, 49 } });
    x += 42;
    k.buttons.push_back({ B_REDO, 0, { x, 9, x + 40, 49 } });
    x += 42;
    k.buttons.push_back({ B_CLEAR, 0, { x, 9, x + 40, 49 } });

    {
        int ox = 12;
        for (int i = 0; i < OPT_COUNT; ++i) {
            if (i == OPT_LABEL_AREA || i == OPT_LABEL_ALL || i == OPT_TOL_DOWN || i == OPT_ERASE) ox += 8;
            k.buttons.push_back({ B_OPT, i, { ox, ROW1_H + 5, ox + kOpts[i].width, ROW1_H + 35 } });
            ox += kOpts[i].width + 4;
        }
    }
    int footer_top = client.bottom - FOOTER_H;
    k.buttons.push_back({ B_ZOOM_OUT, 0, { 14, footer_top + 9, 46, footer_top + 39 } });
    k.buttons.push_back({ B_ZOOM_LABEL, 0, { 50, footer_top + 9, 118, footer_top + 39 } });
    k.buttons.push_back({ B_ZOOM_IN, 0, { 122, footer_top + 9, 154, footer_top + 39 } });
    k.buttons.push_back({ B_PICTURE, 0, { 166, footer_top + 9, 318, footer_top + 39 } });
    k.buttons.push_back({ B_INSERT, 0,
                          { client.right - 152, footer_top + 9, client.right - 14,
                            footer_top + 39 } });
    k.buttons.push_back({ B_CANCEL, 0,
                          { client.right - 246, footer_top + 9, client.right - 160,
                            footer_top + 39 } });
    k.buttons.push_back({ B_PLACE, 0,
                          { client.right - 246 - 8 - 196, footer_top + 9, client.right - 254,
                            footer_top + 39 } });

    int shown_w = (int)(k.canvas_w * k.zoom), shown_h = (int)(k.canvas_h * k.zoom);
    int view_w = client.right, view_h = client.bottom - TOOLBAR_H - FOOTER_H;
    int left, top;
    if (k.centered) {
        /* as opened: in the middle if it fits, otherwise from the top left */
        left = shown_w + 2 * PADDING <= view_w ? (client.right - shown_w) / 2 : PADDING;
        top = TOOLBAR_H + PADDING;
        k.pan_x = PADDING - left;
        k.pan_y = 0;
    } else {
        /* moved or zoomed: it goes where the pointer put it, with at least a strip of it still in view */
        const int keep = 80;
        left = max(keep - shown_w, min(PADDING - k.pan_x, view_w - keep));
        top = max(TOOLBAR_H + keep - shown_h, min(TOOLBAR_H + PADDING - k.pan_y, TOOLBAR_H + view_h - keep));
        k.pan_x = PADDING - left;
        k.pan_y = TOOLBAR_H + PADDING - top;
    }
    SetRect(&k.canvas, left, top, left + shown_w, top + shown_h);

    if (k.tooltip) {
        TOOLINFOW info = { sizeof(info) };
        info.hwnd = k.window;
        for (UINT i = 0; i < 64; ++i) {
            info.uId = i + 1;
            SendMessageW(k.tooltip, TTM_DELTOOLW, 0, (LPARAM)&info);
        }
        info.uFlags = TTF_SUBCLASS;
        for (size_t i = 0; i < k.buttons.size(); ++i) {
            const Button &b = k.buttons[i];
            const wchar_t *tip =
                b.kind == B_TOOL    ? kToolNames[b.index]
                : b.kind == B_COLOR ? kColorNames[b.index]
                : b.kind == B_WIDTH ? kWidthNames[b.index]
                : b.kind == B_UNDO  ? L"Undo  (Ctrl+Z)"
                : b.kind == B_REDO  ? L"Redo  (Ctrl+Y)"
                : b.kind == B_CLEAR ? L"Clear everything (Undo brings it back)"
                : b.kind == B_PLACE ? L"How the drawing sits with the text once it is in the note"
                : b.kind == B_ZOOM_OUT ? L"Zoom out  (mouse wheel, Ctrl+-)"
                : b.kind == B_ZOOM_IN ? L"Zoom in  (mouse wheel, Ctrl++)"
                : b.kind == B_ZOOM_LABEL ? L"Click: fit the whole picture in the window, or back to 100%  (Ctrl+0)"
                : b.kind == B_PICTURE ? L"Turn at any angle, mirror, pick an area by colour... (edits the picture, drawing included)"
                : b.kind == B_OPT ? kOpts[b.index].tip
                                    : nullptr;
            if (!tip) continue;
            info.uId = (UINT_PTR)(i + 1);
            info.rect = b.rect;
            info.lpszText = const_cast<wchar_t *>(tip);
            SendMessageW(k.tooltip, TTM_ADDTOOLW, 0, (LPARAM)&info);
        }
    }
}

/* ---- Painting ------------------------------------------------------------ */
void Paint(Sketch &k, HDC dc)
{
    RECT client;
    GetClientRect(k.window, &client);
    int w = client.right, h = client.bottom;
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void *bits = nullptr;
    HDC memory = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!memory || !bitmap) {
        if (memory) DeleteDC(memory);
        if (bitmap) DeleteObject(bitmap);
        return;
    }
    HGDIOBJ old = SelectObject(memory, bitmap);

    const COLORREF ground = RGB(238, 236, 242), bar = RGB(250, 249, 252);
    const COLORREF border = RGB(222, 217, 230), text = RGB(36, 36, 40);
    const COLORREF hover = RGB(240, 231, 248), selected = RGB(234, 221, 246);
    const COLORREF accent = RGB(16, 92, 176);
    RdBegin(memory, w, h);
    RECT all = { 0, 0, w, h };
    RdFillRect(&all, ground);
    RECT top = { 0, 0, w, TOOLBAR_H };
    RdFillRect(&top, bar);
    RdLine(0, ROW1_H - 1, w, ROW1_H - 1, border, 1.0f);
    RdLine(0, TOOLBAR_H - 1, w, TOOLBAR_H - 1, border, 1.0f);
    RECT bottom = { 0, h - FOOTER_H, w, h };
    RdFillRect(&bottom, bar);
    RdLine(0, h - FOOTER_H, w, h - FOOTER_H, border, 1.0f);

    for (size_t i = 0; i < k.buttons.size(); ++i) {
        const Button &b = k.buttons[i];
        RECT r = b.rect;
        bool hot = (int)i == k.hot;
        switch (b.kind) {
        case B_TOOL:
        case B_WIDTH:
        case B_UNDO:
        case B_REDO:
        case B_CLEAR: {
            bool on = (b.kind == B_TOOL && b.index == k.tool) ||
                      (b.kind == B_WIDTH && b.index == k.width);
            if (on) {
                RdFillRound(&r, 6.0f, selected);
                RdStrokeRound(&r, 6.0f, RGB(170, 120, 210), 1.0f);
            } else if (hot) {
                RdFillRound(&r, 6.0f, hover);
            }
            if (b.kind == B_TOOL) {
                RdEmoji(kToolEmoji[b.index], &r, 20.0f, FALSE);
            } else if (b.kind == B_UNDO) {
                RdEmoji(L"\u21A9\uFE0F", &r, 20.0f, k.shapes.empty() && k.cleared.empty() && k.px_undo.empty());
            } else if (b.kind == B_REDO) {
                RdEmoji(L"\u21AA\uFE0F", &r, 20.0f, k.redo.empty());
            } else if (b.kind == B_CLEAR) {
                RdEmoji(L"\U0001F5D1\uFE0F", &r, 20.0f, k.shapes.empty());
            } else {
                int d = (int)kWidths[b.index] + 4;
                int cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2;
                RECT dot = { cx - d / 2, cy - d / 2, cx - d / 2 + d, cy - d / 2 + d };
                RdFillRound(&dot, d / 2.0f, kColors[k.color] == RGB(255, 255, 255)
                                                ? RGB(120, 120, 128) : kColors[k.color]);
            }
            break;
        }
        case B_COLOR: {
            if (b.index == k.color) {
                RECT ring = { r.left - 2, r.top - 2, r.right + 2, r.bottom + 2 };
                RdStrokeRound(&ring, 15.0f, accent, 2.0f);
            }
            RECT dot = { r.left + 3, r.top + 3, r.right - 3, r.bottom - 3 };
            RdFillRound(&dot, 10.0f, kColors[b.index]);
            if (kColors[b.index] == RGB(255, 255, 255)) {
                RdStrokeRound(&dot, 10.0f, RGB(190, 190, 198), 1.0f);
            }
            break;
        }
        case B_INSERT:
            RdFillRound(&r, 6.0f, hot ? RGB(46, 120, 205) : accent);
            RdText(L"Insert into note", &r, UI_FONT, 13.0f, 600, RGB(255, 255, 255),
                   RD_ALIGN_CENTER);
            break;
        case B_PLACE: {
            RdFillRound(&r, 6.0f, hot ? hover : RGB(255, 255, 255));
            RdStrokeRound(&r, 6.0f, border, 1.0f);
            wchar_t label[64];
            swprintf(label, 64, L"Place: %ls \u25BE", kPlaceShort[k.placement]);
            RdText(label, &r, UI_FONT, 12.0f, 400, text, RD_ALIGN_CENTER);
            break;
        }
        case B_CANCEL:
            RdFillRound(&r, 6.0f, hot ? hover : RGB(255, 255, 255));
            RdStrokeRound(&r, 6.0f, border, 1.0f);
            RdText(L"Cancel", &r, UI_FONT, 13.0f, 400, text, RD_ALIGN_CENTER);
            break;
        case B_OPT: {
            int o = b.index;
            if (o == OPT_LABEL_SELECT || o == OPT_LABEL_AREA || o == OPT_LABEL_ALL) {
                RdText(kOpts[o].text, &r, UI_FONT, 12.0f, 600, RGB(112, 108, 120), RD_ALIGN_LEFT);
                break;
            }
            if (o == OPT_TOL_VALUE) {
                wchar_t value[16];
                swprintf(value, 16, L"%d%%", k.tolerance);
                RdText(value, &r, UI_FONT, 12.0f, 400, text, RD_ALIGN_CENTER);
                break;
            }
            bool needs_area = o == OPT_MIRROR_AREA_H || o == OPT_MIRROR_AREA_V || o == OPT_ERASE || o == OPT_FEATHER;
            bool usable = !needs_area || (k.pick.w == k.canvas_w && k.pick.h == k.canvas_h && pixops::Count(k.pick) > 0);
            bool on = false;
            RdFillRound(&r, 6.0f, on ? selected : (hot && usable ? hover : RGB(255, 255, 255)));
            RdStrokeRound(&r, 6.0f, on ? RGB(170, 120, 210) : border, 1.0f);
            RdText(kOpts[o].text, &r, UI_FONT, 12.0f, 400, usable ? text : RGB(170, 168, 176), RD_ALIGN_CENTER);
            break;
        }
        case B_ZOOM_OUT:
        case B_ZOOM_IN:
        case B_ZOOM_LABEL:
        case B_PICTURE: {
            RdFillRound(&r, 6.0f, hot ? hover : RGB(255, 255, 255));
            RdStrokeRound(&r, 6.0f, border, 1.0f);
            wchar_t label[40];
            if (b.kind == B_ZOOM_OUT) wcscpy(label, L"-");
            else if (b.kind == B_ZOOM_IN) wcscpy(label, L"+");
            else if (b.kind == B_ZOOM_LABEL) swprintf(label, 40, L"%d%%", (int)(k.zoom * 100.0f + 0.5f));
            else wcscpy(label, L"Picture tools...");
            RdText(label, &r, UI_FONT, b.kind == B_ZOOM_OUT || b.kind == B_ZOOM_IN ? 18.0f : 13.0f,
                   b.kind == B_PICTURE ? 600 : 400, text, RD_ALIGN_CENTER);
            break;
        }
        }
    }
    /* Group separators in the toolbar */
    int seps[3] = { k.buttons[SKETCH_TOOL_COUNT].rect.left - 8,
                    k.buttons[SKETCH_TOOL_COUNT + COLOR_COUNT].rect.left - 8,
                    k.buttons[SKETCH_TOOL_COUNT + COLOR_COUNT + WIDTH_COUNT].rect.left - 8 };
    for (int s : seps) RdLine(s, 14, s, ROW1_H - 14, border, 1.0f);

    RECT hint = { 330, h - FOOTER_H, k.buttons.back().rect.left - 12, h };
    RdText(k.hint, &hint, UI_FONT, 12.0f, 400, RGB(112, 108, 120), RD_ALIGN_LEFT);
    RECT view_area = { 0, TOOLBAR_H, w, h - FOOTER_H };
    RECT shadow = { k.canvas.left + 2, k.canvas.top + 3, k.canvas.right + 2,
                    k.canvas.bottom + 3 };
    RECT shadow_in_view;
    if (IntersectRect(&shadow_in_view, &shadow, &view_area)) RdFillRect(&shadow_in_view, RGB(214, 210, 222));
    RdEnd();

    {
        Graphics g(memory);
        GraphicsState state = g.Save();
        RECT clip;
        if (!IntersectRect(&clip, &k.canvas, &view_area)) clip = RECT{ 0, 0, 0, 0 };
        g.SetClip(Rect(clip.left, clip.top, clip.right - clip.left, clip.bottom - clip.top));
        g.TranslateTransform((REAL)k.canvas.left, (REAL)k.canvas.top);
        g.ScaleTransform(k.zoom, k.zoom);
        if (k.rotating && !k.rot_area) { /* the whole picture turning */
            g.TranslateTransform(k.rot_cx, k.rot_cy);
            g.RotateTransform((REAL)k.rot_angle);
            g.TranslateTransform(-k.rot_cx, -k.rot_cy);
        }
        RenderCanvas(g, k, true);
        if (k.rotating && !k.rot_area) {
            g.ResetTransform();
            g.TranslateTransform((REAL)k.canvas.left, (REAL)k.canvas.top);
            g.ScaleTransform(k.zoom, k.zoom);
        }
        if (k.rotating && k.rot_area && k.move_layer.size() == (size_t)k.canvas_w * k.canvas_h) {
            Bitmap carried(k.canvas_w, k.canvas_h, k.canvas_w * 4, PixelFormat32bppARGB, (BYTE *)k.move_layer.data());
            GraphicsState inner = g.Save();
            g.TranslateTransform(k.rot_cx, k.rot_cy);
            g.RotateTransform((REAL)k.rot_angle);
            g.TranslateTransform(-k.rot_cx, -k.rot_cy);
            g.DrawImage(&carried, 0, 0, k.canvas_w, k.canvas_h);
            g.Restore(inner);
        }
        if (k.moving && k.move_layer.size() == (size_t)k.canvas_w * k.canvas_h) {
            Bitmap carried(k.canvas_w, k.canvas_h, k.canvas_w * 4, PixelFormat32bppARGB, (BYTE *)k.move_layer.data());
            g.DrawImage(&carried, k.move_dx, k.move_dy, k.canvas_w, k.canvas_h);
        } else if (k.pick.w == k.canvas_w && k.pick.h == k.canvas_h && pixops::Count(k.pick) > 0) {
            std::vector<uint32_t> tint(k.pick.px.size(), 0);
            for (size_t i = 0; i < tint.size(); ++i) {
                unsigned s = k.pick.sel[i];
                tint[i] = s ? ((max(24u, 128u * s / 255u) << 24) | 0x3C8CFFu) : 0u;
            }
            Bitmap overlay(k.canvas_w, k.canvas_h, k.canvas_w * 4, PixelFormat32bppARGB, (BYTE *)tint.data());
            g.SetInterpolationMode(k.zoom > 1.0f ? InterpolationModeNearestNeighbor : InterpolationModeBilinear);
            g.DrawImage(&overlay, 0, 0, k.canvas_w, k.canvas_h);
        }
        if (k.tool == SKETCH_ROTATE && !k.moving) {
            /* the round handle, on a stem above the middle of what will turn */
            float cx, cy, top;
            if (RotateTarget(k, &cx, &cy, &top)) {
                POINT hp = RotateHandleAt(k);
                REAL r = 6.0f / k.zoom;
                Pen stem(Color(255, 45, 125, 240), 1.6f / k.zoom);
                if (k.rotating) {
                    g.TranslateTransform(cx, cy);
                    g.RotateTransform((REAL)k.rot_angle);
                    g.TranslateTransform(-cx, -cy);
                }
                g.DrawLine(&stem, cx, top, (REAL)hp.x, (REAL)hp.y);
                SolidBrush white(Color(255, 255, 255, 255));
                g.FillEllipse(&white, hp.x - r, hp.y - r, 2 * r, 2 * r);
                g.DrawEllipse(&stem, hp.x - r, hp.y - r, 2 * r, 2 * r);
                g.ResetTransform();
                g.TranslateTransform((REAL)k.canvas.left, (REAL)k.canvas.top);
                g.ScaleTransform(k.zoom, k.zoom);
            }
        }
        if (k.lassoing && k.lasso.size() > 1) {
            std::vector<PointF> outline;
            for (const POINT &q : k.lasso) outline.push_back(PointF((REAL)q.x, (REAL)q.y));
            Pen pen(Color(255, 20, 90, 200), 1.0f / k.zoom);
            pen.SetDashStyle(DashStyleDash);
            g.DrawLines(&pen, outline.data(), (INT)outline.size());
            g.DrawLine(&pen, outline.back(), outline.front());
        }
        if (k.selecting) {
            PointF a = ToCanvas(k, k.select_a), b = ToCanvas(k, k.select_b);
            Pen pen(Color(255, 20, 90, 200), 1.0f / k.zoom);
            pen.SetDashStyle(DashStyleDash);
            g.DrawRectangle(&pen, min(a.X, b.X), min(a.Y, b.Y), fabsf(b.X - a.X), fabsf(b.Y - a.Y));
        }
        g.Restore(state);
        Pen frame(Color(255, 205, 200, 214), 1.0f);
        g.SetClip(Rect(view_area.left, view_area.top, view_area.right - view_area.left,
                       view_area.bottom - view_area.top));
        g.DrawRectangle(&frame, k.canvas.left, k.canvas.top,
                        k.canvas.right - k.canvas.left - 1,
                        k.canvas.bottom - k.canvas.top - 1);
    }
    BitBlt(dc, 0, 0, w, h, memory, 0, 0, SRCCOPY);
    SelectObject(memory, old);
    DeleteObject(bitmap);
    DeleteDC(memory);
}

/* ---- Text labels --------------------------------------------------------- */
void CommitText(Sketch &k, bool keep)
{
    if (!k.edit) return;
    HWND edit = k.edit;
    k.edit = nullptr;
    if (keep) {
        int length = GetWindowTextLengthW(edit);
        if (length > 0) {
            std::wstring text((size_t)length + 1, L'\0');
            GetWindowTextW(edit, &text[0], length + 1);
            text.resize((size_t)length);
            Shape s;
            s.tool = SKETCH_TEXT;
            s.color = kColors[k.color];
            s.width = kWidths[k.width];
            s.points.push_back(k.text_at);
            s.text = text;
            k.shapes.push_back(s);
            k.cleared.clear();
            k.redo.clear();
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

LRESULT CALLBACK EditProc(HWND edit, UINT message, WPARAM wparam, LPARAM lparam,
                          UINT_PTR, DWORD_PTR data)
{
    Sketch *k = reinterpret_cast<Sketch *>(data);
    if (message == WM_KEYDOWN && (wparam == VK_RETURN || wparam == VK_ESCAPE)) {
        CommitText(*k, wparam == VK_RETURN);
        return 0;
    }
    if (message == WM_CHAR && (wparam == VK_RETURN || wparam == VK_ESCAPE)) return 0;
    if (message == WM_KILLFOCUS && k->edit == edit) {
        LRESULT result = DefSubclassProc(edit, message, wparam, lparam);
        PostMessageW(GetParent(edit), WM_APP + 7, 0, 0);
        return result;
    }
    if (message == WM_NCDESTROY) RemoveWindowSubclass(edit, EditProc, 1);
    return DefSubclassProc(edit, message, wparam, lparam);
}

void StartText(Sketch &k, PointF at)
{
    CommitText(k, true);
    k.text_at = at;
    int size = (int)(TextSize(kWidths[k.width]) * k.zoom);
    k.edit_font = CreateFontW(-size, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, DEFAULT_PITCH, UI_FONT);
    int x = k.canvas.left + (int)(at.X * k.zoom);
    int y = k.canvas.top + (int)(at.Y * k.zoom);
    int width = k.canvas.right - x - 4;
    if (width < 60) width = 60;
    k.edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                             x, y, width, size + 10, k.window, nullptr,
                             (HINSTANCE)GetWindowLongPtrW(k.window, GWLP_HINSTANCE),
                             nullptr);
    if (!k.edit) return;
    SendMessageW(k.edit, WM_SETFONT, (WPARAM)k.edit_font, TRUE);
    SendMessageW(k.edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
    SetWindowSubclass(k.edit, EditProc, 1, reinterpret_cast<DWORD_PTR>(&k));
    SetFocus(k.edit);
}

/* ---- Input --------------------------------------------------------------- */
RECT ViewRect(const Sketch &k)
{
    RECT client;
    GetClientRect(k.window, &client);
    return RECT{ 0, TOOLBAR_H, client.right, client.bottom - FOOTER_H };
}

bool InView(const Sketch &k, POINT p)
{
    RECT view = ViewRect(k);
    return PtInRect(&view, p) != FALSE;
}

float FitZoom(const Sketch &k)
{
    RECT view = ViewRect(k);
    float fw = (float)(view.right - view.left - 2 * PADDING) / k.canvas_w;
    float fh = (float)(view.bottom - view.top - 2 * PADDING) / k.canvas_h;
    return max(ZOOM_MIN, min(4.0f, min(fw, fh)));
}

/* Zoom, keeping the point of the canvas under `anchor` (client coordinates) where it is. */
void SetZoom(Sketch &k, float zoom, POINT anchor)
{
    zoom = max(ZOOM_MIN, min(ZOOM_MAX, zoom));
    if (fabsf(zoom - k.zoom) < 0.001f) return;
    CommitText(k, true);
    float cx = (anchor.x - k.canvas.left) / k.zoom, cy = (anchor.y - k.canvas.top) / k.zoom;
    k.zoom = zoom;
    k.centered = false;
    k.pan_x = PADDING - (int)(anchor.x - cx * zoom);
    k.pan_y = TOOLBAR_H + PADDING - (int)(anchor.y - cy * zoom);
    Layout(k);
    InvalidateRect(k.window, nullptr, FALSE);
}

POINT ViewCentre(const Sketch &k)
{
    RECT view = ViewRect(k);
    return POINT{ (view.left + view.right) / 2, (view.top + view.bottom) / 2 };
}

void FitOrActual(Sketch &k)
{
    float fit = FitZoom(k);
    bool at_fit = fabsf(k.zoom - fit) < 0.01f;
    k.zoom = at_fit ? 1.0f : fit;
    k.centered = true;
    k.pan_x = k.pan_y = 0;
    Layout(k);
    InvalidateRect(k.window, nullptr, FALSE);
}

/* Footer > Picture tools: the drawing (with its picture, if any) goes through the picture editor - any
 * angle, mirror, pick an area by colour - and comes back as the picture of the drawing board. */
void PictureTools(Sketch &k)
{
    CommitText(k, true);
    wchar_t folder[MAX_PATH], from[MAX_PATH], to[MAX_PATH];
    GetTempPathW(MAX_PATH, folder);
    swprintf(from, MAX_PATH, L"%snoted_board_%lu_in.png", folder, (unsigned long)GetCurrentProcessId());
    swprintf(to, MAX_PATH, L"%snoted_board_%lu_out.png", folder, (unsigned long)GetCurrentProcessId());
    CLSID png;
    if (!PngEncoder(&png)) return;
    {
        Bitmap flat(k.canvas_w, k.canvas_h, PixelFormat32bppARGB);
        Graphics g(&flat);
        RenderCanvas(g, k, false);
        if (flat.Save(from, &png, nullptr) != Ok) return;
    }
    int ow = 0, oh = 0, nw = 0, nh = 0;
    BOOL ok = PictureEditorRun(k.window, from, 0, to, &ow, &oh, &nw, &nh);
    DeleteFileW(from);
    if (ok) {
        Bitmap *copy = nullptr;
        {
            Bitmap loaded(to);
            if (loaded.GetLastStatus() == Ok && loaded.GetWidth() > 0 && loaded.GetHeight() > 0) {
                UINT w = loaded.GetWidth(), h = loaded.GetHeight();
                float scale = min(1.0f, (float)MAX_IMAGE_SIDE / (float)max(w, h));
                int cw = max(1, (int)(w * scale)), ch = max(1, (int)(h * scale));
                copy = new Bitmap(cw, ch, PixelFormat32bppARGB);
                Graphics g(copy);
                g.Clear(Color(0, 0, 0, 0));
                g.SetCompositingMode(CompositingModeSourceCopy);
                g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
                g.DrawImage(&loaded, 0, 0, cw, ch);
            }
        }
        if (copy) {
            delete k.background;
            k.background = copy;
            k.canvas_w = (int)copy->GetWidth();
            k.canvas_h = (int)copy->GetHeight();
            k.shapes.clear(); /* the drawing is part of the picture now */
            k.cleared.clear();
            k.redo.clear();
            k.keep_alpha = true;
            k.pan_x = k.pan_y = 0;
            k.centered = true;
            k.zoom = FitZoom(k);
            Layout(k);
        }
    }
    DeleteFileW(to);
    InvalidateRect(k.window, nullptr, FALSE);
}

/* ---- selection tools (pick an area by box or by colour, then mirror / turn / make see-through) ---------- */
int PickModeKeys()
{
    bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0, ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    if (shift && ctrl) return 3; /* both: only what is in both */
    if (ctrl) return 2;          /* Ctrl takes away */
    if (shift) return 1;         /* Shift adds */
    return 0;
}

bool HasPick(const Sketch &k)
{
    return k.pick.w == k.canvas_w && k.pick.h == k.canvas_h && pixops::Count(k.pick) > 0;
}

/* The drawing (picture, paper, strokes) as pixels, ready to pick from. The picked area is kept while the
 * size stays the same. */
void FlattenPick(Sketch &k)
{
    bool same = k.pick.w == k.canvas_w && k.pick.h == k.canvas_h;
    std::vector<unsigned char> keep;
    if (same) keep = k.pick.sel;
    Bitmap flat(k.canvas_w, k.canvas_h, PixelFormat32bppARGB);
    {
        Graphics g(&flat);
        g.Clear(Color(0, 0, 0, 0));
        RenderCanvas(g, k, false);
    }
    BitmapData data;
    Rect all(0, 0, k.canvas_w, k.canvas_h);
    if (flat.LockBits(&all, ImageLockModeRead, PixelFormat32bppARGB, &data) != Ok) return;
    k.pick.w = k.canvas_w;
    k.pick.h = k.canvas_h;
    k.pick.px.assign((size_t)k.canvas_w * k.canvas_h, 0);
    for (int y = 0; y < k.canvas_h; ++y)
        memcpy(&k.pick.px[(size_t)y * k.canvas_w], (char *)data.Scan0 + (size_t)y * data.Stride, (size_t)k.canvas_w * 4);
    flat.UnlockBits(&data);
    if (same && keep.size() == k.pick.px.size()) k.pick.sel = keep;
    else k.pick.sel.assign(k.pick.px.size(), 0);
}

void RememberPixels(Sketch &k)
{
    PxStateData s;
    s.background = k.background ? k.background->Clone(0, 0, k.canvas_w, k.canvas_h, PixelFormat32bppARGB) : nullptr;
    s.shapes = k.shapes;
    s.w = k.canvas_w;
    s.h = k.canvas_h;
    s.keep_alpha = k.keep_alpha;
    k.px_undo.push_back(s);
    if (k.px_undo.size() > 8) {
        delete k.px_undo.front().background;
        k.px_undo.erase(k.px_undo.begin());
    }
}

void DropLastPixelState(Sketch &k)
{
    if (k.px_undo.empty()) return;
    delete k.px_undo.back().background;
    k.px_undo.pop_back();
}

/* After a pixel tool changed k.pick: it becomes the picture, and the strokes are part of it. */
void BakePick(Sketch &k)
{
    Bitmap wrap(k.pick.w, k.pick.h, k.pick.w * 4, PixelFormat32bppARGB, (BYTE *)k.pick.px.data());
    Bitmap *copy = wrap.Clone(0, 0, k.pick.w, k.pick.h, PixelFormat32bppARGB);
    if (!copy) return;
    bool resized = k.pick.w != k.canvas_w || k.pick.h != k.canvas_h;
    delete k.background;
    k.background = copy;
    k.canvas_w = k.pick.w;
    k.canvas_h = k.pick.h;
    k.shapes.clear();
    k.cleared.clear();
    k.redo.clear();
    k.keep_alpha = true;
    if (resized) {
        k.pan_x = k.pan_y = 0;
        k.centered = true;
        k.zoom = FitZoom(k);
    }
    Layout(k);
    InvalidateRect(k.window, nullptr, FALSE);
}

void RestorePixels(Sketch &k)
{
    PxStateData s = k.px_undo.back();
    k.px_undo.pop_back();
    delete k.background;
    k.background = s.background;
    k.shapes = s.shapes;
    k.canvas_w = s.w;
    k.canvas_h = s.h;
    k.keep_alpha = s.keep_alpha;
    k.cleared.clear();
    k.redo.clear();
    k.pick = pixops::Doc();
    k.pan_x = k.pan_y = 0;
    k.centered = true;
    k.zoom = FitZoom(k);
    Layout(k);
}

/* The rotate tool's round handle: above the middle of what will turn (the picked area, or the whole picture). */
bool RotateTarget(const Sketch &k, float *cx, float *cy, float *top)
{
    if (HasPick(k)) {
        int x0 = k.pick.w, y0 = k.pick.h, x1 = -1, y1 = -1;
        for (int y = 0; y < k.pick.h; ++y)
            for (int x = 0; x < k.pick.w; ++x)
                if (k.pick.sel[(size_t)y * k.pick.w + x]) {
                    x0 = min(x0, x); y0 = min(y0, y); x1 = max(x1, x); y1 = max(y1, y);
                }
        if (x1 < 0) return false;
        *cx = (x0 + x1 + 1) / 2.0f;
        *cy = (y0 + y1 + 1) / 2.0f;
        *top = (float)y0;
        return true;
    }
    *cx = k.canvas_w / 2.0f;
    *cy = k.canvas_h / 2.0f;
    *top = 0.0f;
    return true;
}

POINT RotateHandleAt(const Sketch &k)
{
    float cx, cy, top;
    RotateTarget(k, &cx, &cy, &top);
    float hy = top - 34.0f / k.zoom;
    if (hy < 6.0f / k.zoom) hy = top + 22.0f / k.zoom; /* no room above: inside */
    return POINT{ (LONG)cx, (LONG)hy };
}

/* A layer (and a picked-area mask) turned about a point, same size; what falls off the edge is lost. */
void TurnPixels(const std::vector<uint32_t> &in, int w, int h, float cx, float cy, double degrees, std::vector<uint32_t> &out)
{
    std::vector<uint32_t> copy = in;
    Bitmap source(w, h, w * 4, PixelFormat32bppARGB, (BYTE *)copy.data());
    Bitmap target(w, h, PixelFormat32bppARGB);
    {
        Graphics g(&target);
        g.Clear(Color(0, 0, 0, 0));
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        g.TranslateTransform(cx, cy);
        g.RotateTransform((REAL)degrees);
        g.TranslateTransform(-cx, -cy);
        g.DrawImage(&source, 0, 0, w, h);
    }
    BitmapData data;
    Rect all(0, 0, w, h);
    out.assign((size_t)w * h, 0);
    if (target.LockBits(&all, ImageLockModeRead, PixelFormat32bppARGB, &data) != Ok) return;
    for (int y = 0; y < h; ++y) memcpy(&out[(size_t)y * w], (char *)data.Scan0 + (size_t)y * data.Stride, (size_t)w * 4);
    target.UnlockBits(&data);
}

void FinishRotate(Sketch &k)
{
    double angle = k.rot_angle;
    k.rotating = false;
    k.rot_angle = 0.0;
    if (fabs(angle) < 0.5) {
        if (k.rot_area) {
            /* nothing turned: put the area back as it was */
            pixops::DropShifted(k.pick, k.move_layer, k.move_base, 0, 0);
            k.move_layer.clear();
            k.move_base.clear();
            BakePick(k);
            if (!k.px_undo.empty()) DropLastPixelState(k);
        }
        InvalidateRect(k.window, nullptr, FALSE);
        return;
    }
    if (k.rot_area) {
        int w = k.pick.w, h = k.pick.h;
        std::vector<uint32_t> turned, mask(k.pick.px.size()), turned_mask;
        TurnPixels(k.move_layer, w, h, k.rot_cx, k.rot_cy, angle, turned);
        for (size_t i = 0; i < mask.size(); ++i) mask[i] = (uint32_t)k.pick.sel[i] << 24;
        TurnPixels(mask, w, h, k.rot_cx, k.rot_cy, angle, turned_mask);
        k.pick.px = k.move_base;
        for (size_t i = 0; i < k.pick.px.size(); ++i) {
            k.pick.px[i] = pixops::Over(k.pick.px[i], turned[i]);
            k.pick.sel[i] = (unsigned char)(turned_mask[i] >> 24);
        }
        k.move_layer.clear();
        k.move_base.clear();
        BakePick(k);
    } else {
        FlattenPick(k);
        RememberPixels(k);
        if (pixops::Rotate(k.pick, angle)) BakePick(k);
        else DropLastPixelState(k);
    }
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

/* Run smart select from (x, y) with this tolerance on top of the pick as it was before the click. */
void RunWand(Sketch &k, int tolerance)
{
    pixops::SmartOptions o = SmartOptionsOf(k, tolerance);
    pixops::CombineSoft(k.pick, k.wand_before, pixops::SmartMask(k.pick, k.wand_x, k.wand_y, o), k.wand_mode);
}

void SmartMenu(Sketch &k, const Button &b)
{
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING | (k.connected ? MF_CHECKED : 0), 1, L"Connected only (the area touching the click)");
    AppendMenuW(menu, MF_STRING | (k.ignore_shading ? MF_CHECKED : 0), 2, L"Ignore shading (lit and shaded parts of one colour)");
    AppendMenuW(menu, MF_STRING | (k.respect_edges ? MF_CHECKED : 0), 3, L"Keep to edges (do not leak across a sharp edge)");
    AppendMenuW(menu, MF_STRING | (k.soft_edges ? MF_CHECKED : 0), 4, L"Smooth edges");
    AppendMenuW(menu, MF_STRING | (k.sample_avg ? MF_CHECKED : 0), 5, L"Average the clicked colour (not one noisy pixel)");
    POINT at = { b.rect.left, b.rect.bottom };
    ClientToScreen(k.window, &at);
    UINT pick = (UINT)TrackPopupMenu(menu, TPM_RETURNCMD, at.x, at.y, 0, k.window, nullptr);
    DestroyMenu(menu);
    if (pick == 1) k.connected = !k.connected;
    else if (pick == 2) k.ignore_shading = !k.ignore_shading;
    else if (pick == 3) k.respect_edges = !k.respect_edges;
    else if (pick == 4) k.soft_edges = !k.soft_edges;
    else if (pick == 5) k.sample_avg = !k.sample_avg;
}

void FeatherMenu(Sketch &k, const Button &b)
{
    static const int sizes[] = { 2, 5, 10, 20, 40 };
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    for (int i = 0; i < 5; ++i) {
        wchar_t text[48];
        swprintf(text, 48, L"Soften the edge by %d pixels", sizes[i]);
        AppendMenuW(menu, MF_STRING, (UINT_PTR)(1 + i), text);
    }
    POINT at = { b.rect.left, b.rect.bottom };
    ClientToScreen(k.window, &at);
    UINT pick = (UINT)TrackPopupMenu(menu, TPM_RETURNCMD, at.x, at.y, 0, k.window, nullptr);
    DestroyMenu(menu);
    if (pick < 1 || pick > 5) return;
    FlattenPick(k);
    if (pixops::Count(k.pick) == 0) {
        MessageBeep(MB_ICONASTERISK);
        return;
    }
    pixops::Feather(k.pick, sizes[pick - 1]);
}

void RunOption(Sketch &k, int o)
{
    CommitText(k, true);
    switch (o) {
    case OPT_TOL_DOWN: k.tolerance = max(0, k.tolerance - 5); return;
    case OPT_TOL_UP: k.tolerance = min(100, k.tolerance + 5); return;
    case OPT_BACKGROUND:
        FlattenPick(k);
        pixops::SmartPick(k.pick, 0, 0, SmartOptionsOf(k, max(k.tolerance, 8)), 0);
        return;
    case OPT_INVERT:
        FlattenPick(k);
        pixops::Invert(k.pick);
        return;
    case OPT_NONE:
        FlattenPick(k);
        std::fill(k.pick.sel.begin(), k.pick.sel.end(), 0);
        return;
    case OPT_MIRROR_AREA_H:
    case OPT_MIRROR_AREA_V:
    case OPT_MIRROR_ALL_H:
    case OPT_MIRROR_ALL_V:
    case OPT_ERASE: {
        FlattenPick(k);
        RememberPixels(k);
        bool ok = true;
        if (o == OPT_MIRROR_AREA_H) ok = pixops::MirrorSelection(k.pick, true);
        else if (o == OPT_MIRROR_AREA_V) ok = pixops::MirrorSelection(k.pick, false);
        else if (o == OPT_MIRROR_ALL_H) pixops::MirrorAll(k.pick, true);
        else if (o == OPT_MIRROR_ALL_V) pixops::MirrorAll(k.pick, false);
        else ok = pixops::EraseSelection(k.pick);
        if (ok) BakePick(k);
        else {
            DropLastPixelState(k);
            MessageBeep(MB_ICONASTERISK);
        }
        return;
    }
    }
}

int HitButton(const Sketch &k, POINT p)
{
    for (size_t i = 0; i < k.buttons.size(); ++i) {
        if (PtInRect(&k.buttons[i].rect, p)) return (int)i;
    }
    return -1;
}

PointF ToCanvas(const Sketch &k, POINT p)
{
    float x = (p.x - k.canvas.left) / k.zoom;
    float y = (p.y - k.canvas.top) / k.zoom;
    x = max(0.0f, min((float)k.canvas_w, x));
    y = max(0.0f, min((float)k.canvas_h, y));
    return PointF(x, y);
}

/* Shift: lines snap to 45 degrees, boxes and circles become even. */
PointF Constrain(const Shape &s, PointF p)
{
    if (!(GetKeyState(VK_SHIFT) & 0x8000) || s.points.empty()) return p;
    PointF a = s.points.front();
    float dx = p.X - a.X, dy = p.Y - a.Y;
    if (s.tool == SKETCH_BOX || s.tool == SKETCH_CIRCLE || s.tool == SKETCH_BLOCK) {
        float side = max(fabsf(dx), fabsf(dy));
        return PointF(a.X + (dx < 0 ? -side : side), a.Y + (dy < 0 ? -side : side));
    }
    float angle = atan2f(dy, dx);
    float step = 3.14159265f / 4.0f;
    angle = floorf(angle / step + 0.5f) * step;
    float length = sqrtf(dx * dx + dy * dy);
    return PointF(a.X + cosf(angle) * length, a.Y + sinf(angle) * length);
}

void Finish(Sketch &k, bool accept)
{
    CommitText(k, accept);
    k.accepted = accept;
    k.done = true;
    DestroyWindow(k.window);
}

void PressButton(Sketch &k, const Button &b)
{
    switch (b.kind) {
    case B_TOOL:
        CommitText(k, true);
        k.tool = b.index;
        k.hint = k.tool == SKETCH_WAND ? L"Click a colour - or click and drag to set how similar. Shift adds, Ctrl takes away"
                 : k.tool == SKETCH_SELECT ? L"Drag a box - Shift adds, Ctrl takes away"
                 : k.tool == SKETCH_LASSO ? L"Draw around an area - Shift adds, Ctrl takes away"
                 : k.tool == SKETCH_MOVE ? L"Drag the picked area - or use the arrow keys (Shift = 10 pixels)"
                 : k.tool == SKETCH_ROTATE ? L"Drag the round handle to turn - Shift = steps of 15 degrees"
                                           : kDefaultHint;
        break;
    case B_COLOR:
        k.color = b.index;
        break;
    case B_WIDTH:
        k.width = b.index;
        break;
    case B_UNDO:
        CommitText(k, true);
        if (!k.shapes.empty()) {
            k.redo.push_back(k.shapes.back());
            k.shapes.pop_back();
        } else if (!k.cleared.empty()) {
            k.shapes.swap(k.cleared);
        } else if (!k.px_undo.empty()) {
            RestorePixels(k);
        }
        break;
    case B_REDO:
        CommitText(k, true);
        if (!k.redo.empty()) {
            k.shapes.push_back(k.redo.back());
            k.redo.pop_back();
        }
        break;
    case B_CLEAR:
        CommitText(k, true);
        if (!k.shapes.empty()) {
            k.cleared.swap(k.shapes);
            k.shapes.clear();
            k.redo.clear();
        }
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
        SetZoom(k, k.zoom / 1.25f, ViewCentre(k));
        break;
    case B_ZOOM_IN:
        SetZoom(k, k.zoom * 1.25f, ViewCentre(k));
        break;
    case B_ZOOM_LABEL:
        FitOrActual(k);
        break;
    case B_PICTURE:
        PictureTools(k);
        break;
    case B_OPT: {
        int o = b.index;
        if (o == OPT_LABEL_SELECT || o == OPT_LABEL_AREA || o == OPT_LABEL_ALL || o == OPT_TOL_VALUE) return;
        if (o == OPT_SMART) SmartMenu(k, b);
        else if (o == OPT_FEATHER) FeatherMenu(k, b);
        else RunOption(k, o);
        break;
    }
    case B_CANCEL:
        Finish(k, false);
        return;
    case B_INSERT:
        CommitText(k, true);
        if (k.shapes.empty() && !k.background) {
            k.hint = L"Draw something first, or press Cancel.";
            break;
        }
        Finish(k, true);
        return;
    }
    InvalidateRect(k.window, nullptr, FALSE);
}

LRESULT CALLBACK SketchProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    Sketch *k = reinterpret_cast<Sketch *>(GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message) {
    case WM_NCCREATE: {
        k = reinterpret_cast<Sketch *>(((CREATESTRUCTW *)lparam)->lpCreateParams);
        k->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)k);
        break;
    }
    case WM_CREATE:
        k->tooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                                     WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, 0, 0, 0, 0,
                                     window, nullptr,
                                     ((CREATESTRUCTW *)lparam)->hInstance, nullptr);
        Layout(*k);
        return 0;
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
        if (LOWORD(lparam) == HTCLIENT) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(window, &p);
            if (k->panning || (GetKeyState(VK_SPACE) & 0x8000)) {
                SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
                return TRUE;
            }
            if (k->rotating) { /* turning: the cursor stays the turning one */
                SetCursor(ShapesRotateCursor());
                return TRUE;
            }
            if (k->moving) {
                SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
                return TRUE;
            }
            if (PtInRect(&k->canvas, p) && InView(*k, p)) {
                if (k->tool == SKETCH_ROTATE) {
                    /* the turning cursor over the round handle, a plain arrow elsewhere (nothing to draw here) */
                    POINT hp = RotateHandleAt(*k);
                    float hx = k->canvas.left + hp.x * k->zoom, hy = k->canvas.top + hp.y * k->zoom;
                    SetCursor(fabsf(p.x - hx) <= 12 && fabsf(p.y - hy) <= 12 ? ShapesRotateCursor()
                                                                              : LoadCursorW(nullptr, IDC_ARROW));
                    return TRUE;
                }
                if (k->tool == SKETCH_MOVE) {
                    /* the four arrows only over the picked area, which is what can be dragged */
                    int cx = (int)((p.x - k->canvas.left) / k->zoom), cy = (int)((p.y - k->canvas.top) / k->zoom);
                    bool over = k->pick.w == k->canvas_w && k->pick.h == k->canvas_h && cx >= 0 && cy >= 0 &&
                                cx < k->canvas_w && cy < k->canvas_h && k->pick.sel[(size_t)cy * k->canvas_w + cx] != 0;
                    SetCursor(LoadCursorW(nullptr, over ? IDC_SIZEALL : IDC_ARROW));
                    return TRUE;
                }
                SetCursor(LoadCursorW(nullptr, k->tool == SKETCH_TEXT ? IDC_IBEAM : IDC_CROSS));
                return TRUE;
            }
        }
        break;
    case WM_MOUSEMOVE: {
        POINT p = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        if (k->panning) {
            k->pan_x -= p.x - k->pan_from.x;
            k->pan_y -= p.y - k->pan_from.y;
            k->centered = false;
            k->pan_from = p;
            Layout(*k);
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        if (k->selecting) {
            k->select_b = p;
            InvalidateRect(window, &k->canvas, FALSE);
            return 0;
        }
        if (k->lassoing) {
            PointF c = ToCanvas(*k, p);
            POINT q = { (LONG)c.X, (LONG)c.Y };
            const POINT &last = k->lasso.back();
            if (abs(q.x - last.x) + abs(q.y - last.y) >= 2) k->lasso.push_back(q);
            InvalidateRect(window, &k->canvas, FALSE);
            return 0;
        }
        if (k->wanding) {
            int t = (int)(sqrt((double)(p.x - k->wand_from.x) * (p.x - k->wand_from.x) +
                               (double)(p.y - k->wand_from.y) * (p.y - k->wand_from.y)) / 2.5);
            if (t >= 2) {
                t = max(0, min(100, t));
                DWORD now = GetTickCount();
                if (t != k->wand_tolerance && now - k->wand_tick >= 30) {
                    k->wand_tolerance = t;
                    k->wand_tick = now;
                    RunWand(*k, t);
                    static wchar_t note[64];
                    swprintf(note, 64, L"Similar: %d%% - release to keep", t);
                    k->hint = note;
                    InvalidateRect(window, nullptr, FALSE);
                }
            }
            return 0;
        }
        if (k->rotating) {
            float mx = (p.x - k->canvas.left) / k->zoom - k->rot_cx, my = (p.y - k->canvas.top) / k->zoom - k->rot_cy;
            double a = atan2((double)mx, -(double)my) * 180.0 / 3.14159265358979323846;
            if (GetKeyState(VK_SHIFT) & 0x8000) a = floor(a / 15.0 + 0.5) * 15.0;
            k->rot_angle = a;
            InvalidateRect(window, &k->canvas, FALSE);
            return 0;
        }
        if (k->moving) {
            k->move_dx = (int)((p.x - k->move_from.x) / k->zoom);
            k->move_dy = (int)((p.y - k->move_from.y) / k->zoom);
            InvalidateRect(window, &k->canvas, FALSE);
            return 0;
        }
        if (k->drawing) {
            PointF c = ToCanvas(*k, p);
            Shape &s = k->current;
            if (Freehand(s.tool)) {
                const PointF &last = s.points.back();
                if (fabsf(last.X - c.X) + fabsf(last.Y - c.Y) >= 1.5f) s.points.push_back(c);
            } else {
                s.points.back() = Constrain(s, c);
            }
            InvalidateRect(window, &k->canvas, FALSE);
            return 0;
        }
        int hot = HitButton(*k, p);
        if (hot != k->hot) {
            k->hot = hot;
            InvalidateRect(window, nullptr, FALSE);
        }
        if (!k->tracking) {
            TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE, window, 0 };
            k->tracking = TrackMouseEvent(&track) != FALSE;
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        k->tracking = false;
        if (k->hot >= 0) {
            k->hot = -1;
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        POINT p = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        int hit = HitButton(*k, p);
        if (hit >= 0) {
            Button b = k->buttons[(size_t)hit];
            PressButton(*k, b);
            return 0;
        }
        if (!PtInRect(&k->canvas, p) || !InView(*k, p)) return 0;
        if (GetKeyState(VK_SPACE) & 0x8000) { /* Space + drag moves the canvas around */
            k->panning = true;
            k->pan_from = p;
            SetCapture(window);
            return 0;
        }
        PointF c = ToCanvas(*k, p);
        if (k->tool == SKETCH_TEXT) {
            StartText(*k, c);
            return 0;
        }
        CommitText(*k, true);
        if (k->tool == SKETCH_ROTATE) {
            FlattenPick(*k);
            POINT hp = RotateHandleAt(*k);
            float sx = k->canvas.left + hp.x * k->zoom, sy = k->canvas.top + hp.y * k->zoom;
            if (fabsf(p.x - sx) <= 12 && fabsf(p.y - sy) <= 12) {
                float top;
                RotateTarget(*k, &k->rot_cx, &k->rot_cy, &top);
                k->rot_area = HasPick(*k);
                if (k->rot_area) {
                    RememberPixels(*k);
                    pixops::Lift(k->pick, k->move_layer, k->move_base);
                    k->pick.px = k->move_base; /* the picture without the area while it turns */
                    BakePick(*k);
                }
                k->rotating = true;
                k->rot_angle = 0.0;
                SetCapture(window);
            }
            return 0;
        }
        if (k->tool == SKETCH_LASSO) {
            k->lassoing = true;
            k->lasso.clear();
            k->lasso.push_back(POINT{ (LONG)c.X, (LONG)c.Y });
            SetCapture(window);
            return 0;
        }
        if (k->tool == SKETCH_MOVE) {
            FlattenPick(*k);
            int mx = min(k->canvas_w - 1, (int)c.X), my = min(k->canvas_h - 1, (int)c.Y);
            if (!HasPick(*k) || !k->pick.sel[(size_t)my * k->canvas_w + mx]) {
                k->hint = L"Pick an area first, then drag from inside it";
                InvalidateRect(window, nullptr, FALSE);
                return 0;
            }
            RememberPixels(*k);
            pixops::Lift(k->pick, k->move_layer, k->move_base);
            k->pick.px = k->move_base; /* the picture without the area, while it is being carried */
            BakePick(*k);
            k->moving = true;
            k->move_from = p;
            k->move_dx = k->move_dy = 0;
            SetCapture(window);
            return 0;
        }
        if (k->tool == SKETCH_WAND) {
            FlattenPick(*k);
            k->wand_x = min(k->canvas_w - 1, (int)c.X);
            k->wand_y = min(k->canvas_h - 1, (int)c.Y);
            k->wand_mode = PickModeKeys();
            k->wand_before = k->pick.sel;
            k->wand_from = p;
            k->wand_tolerance = k->tolerance;
            RunWand(*k, k->tolerance);
            k->wanding = true; /* drag to set how similar, like GIMP's fuzzy select */
            k->wand_tick = GetTickCount();
            SetCapture(window);
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        if (k->tool == SKETCH_SELECT) {
            k->selecting = true;
            k->select_a = k->select_b = p;
            SetCapture(window);
            return 0;
        }
        if (k->tool == SKETCH_STEP) {
            /* one click places the next numbered badge */
            int number = 1;
            for (const Shape &s : k->shapes) {
                if (s.tool == SKETCH_STEP) ++number;
            }
            Shape badge;
            badge.tool = SKETCH_STEP;
            badge.color = kColors[k->color];
            badge.width = kWidths[k->width];
            badge.points.push_back(c);
            badge.text = std::to_wstring(number);
            k->shapes.push_back(badge);
            k->cleared.clear();
            k->redo.clear();
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        k->current = Shape();
        k->current.tool = k->tool;
        k->current.color = kColors[k->color];
        k->current.width = k->tool == SKETCH_ERASER ? EraserSize(kWidths[k->width]) : kWidths[k->width];
        k->current.points.push_back(c);
        if (!Freehand(k->tool)) {
            k->current.points.push_back(c);
        }
        k->drawing = true;
        SetCapture(window);
        return 0;
    }
    case WM_MBUTTONDOWN: {
        POINT p = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        if (InView(*k, p)) {
            k->panning = true;
            k->pan_from = p;
            SetCapture(window);
        }
        return 0;
    }
    case WM_MBUTTONUP:
        if (k->panning) {
            k->panning = false;
            ReleaseCapture();
        }
        return 0;
    case WM_MOUSEWHEEL: {
        POINT p = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        ScreenToClient(window, &p);
        int notches = GET_WHEEL_DELTA_WPARAM(wparam);
        if (GetKeyState(VK_SHIFT) & 0x8000) { /* Shift+wheel moves sideways, Alt+wheel up and down */
            k->pan_x -= notches * 60 / 120;
            k->centered = false;
            CommitText(*k, true);
            Layout(*k);
            InvalidateRect(window, nullptr, FALSE);
        } else if (GetKeyState(VK_MENU) & 0x8000) {
            k->pan_y -= notches * 60 / 120;
            k->centered = false;
            CommitText(*k, true);
            Layout(*k);
            InvalidateRect(window, nullptr, FALSE);
        } else {
            SetZoom(*k, k->zoom * powf(1.15f, (float)notches / 120.0f), p); /* the wheel zooms where the pointer is */
        }
        return 0;
    }
    case WM_LBUTTONUP:
        if (k->panning) {
            k->panning = false;
            ReleaseCapture();
            return 0;
        }
        if (k->wanding) {
            k->wanding = false;
            ReleaseCapture();
            RunWand(*k, k->wand_tolerance); /* the last value, whatever the 30 ms pause skipped */
            k->tolerance = k->wand_tolerance;
            k->wand_before.clear();
            k->hint = L"Click a colour - or click and drag to set how similar. Shift adds, Ctrl takes away";
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        if (k->rotating) {
            double turned = k->rot_angle;
            k->rotating = false; /* first: ReleaseCapture reports a capture change, which must not cancel this */
            ReleaseCapture();
            k->rot_angle = turned;
            FinishRotate(*k);
            return 0;
        }
        if (k->lassoing) {
            k->lassoing = false;
            ReleaseCapture();
            if (k->lasso.size() >= 3) {
                FlattenPick(*k);
                pixops::PickPolygon(k->pick, k->lasso, PickModeKeys());
            }
            k->lasso.clear();
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        if (k->moving) {
            k->moving = false;
            ReleaseCapture();
            pixops::DropShifted(k->pick, k->move_layer, k->move_base, k->move_dx, k->move_dy);
            k->move_layer.clear();
            k->move_base.clear();
            BakePick(*k);
            return 0;
        }
        if (k->selecting) {
            k->selecting = false;
            ReleaseCapture();
            PointF a = ToCanvas(*k, k->select_a), b2 = ToCanvas(*k, k->select_b);
            RECT box = { (int)floorf(min(a.X, b2.X)), (int)floorf(min(a.Y, b2.Y)), (int)ceilf(max(a.X, b2.X)),
                         (int)ceilf(max(a.Y, b2.Y)) };
            if (box.right - box.left >= 1 && box.bottom - box.top >= 1) {
                FlattenPick(*k);
                pixops::PickRect(k->pick, box, PickModeKeys());
            }
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        if (k->drawing) {
            k->drawing = false;
            ReleaseCapture();
            const Shape &s = k->current;
            PointF a = s.points.front(), b = s.points.back();
            bool tiny = !Freehand(s.tool) && fabsf(a.X - b.X) + fabsf(a.Y - b.Y) < 4.0f;
            if (!tiny) {
                k->shapes.push_back(s);
                k->cleared.clear();
                k->redo.clear();
            }
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    case WM_CAPTURECHANGED:
        if (k && k->panning && (HWND)lparam != window) k->panning = false;
        if (k && k->selecting && (HWND)lparam != window) k->selecting = false;
        if (k && k->wanding && (HWND)lparam != window) { k->wanding = false; k->wand_before.clear(); }
        if (k && k->rotating && (HWND)lparam != window) { k->rotating = false; k->rot_angle = 0.0; }
        if (k && k->lassoing && (HWND)lparam != window) { k->lassoing = false; k->lasso.clear(); }
        if (k && k->drawing && (HWND)lparam != window) {
            k->drawing = false;
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    case WM_KEYDOWN:
        if ((wparam == VK_LEFT || wparam == VK_RIGHT || wparam == VK_UP || wparam == VK_DOWN) && GetFocus() == window &&
            !k->drawing && !k->moving) {
            /* the arrow keys nudge the picked area by a pixel (Shift: ten) */
            FlattenPick(*k);
            if (HasPick(*k)) {
                int step = (GetKeyState(VK_SHIFT) & 0x8000) ? 10 : 1;
                int dx = wparam == VK_LEFT ? -step : wparam == VK_RIGHT ? step : 0;
                int dy = wparam == VK_UP ? -step : wparam == VK_DOWN ? step : 0;
                RememberPixels(*k);
                pixops::Lift(k->pick, k->move_layer, k->move_base);
                pixops::DropShifted(k->pick, k->move_layer, k->move_base, dx, dy);
                k->move_layer.clear();
                k->move_base.clear();
                BakePick(*k);
                return 0;
            }
        }
        if (wparam == 'Z' && (GetKeyState(VK_CONTROL) & 0x8000)) {
            PressButton(*k, { (GetKeyState(VK_SHIFT) & 0x8000) ? B_REDO : B_UNDO, 0, {} });
            return 0;
        }
        if (wparam == 'Y' && (GetKeyState(VK_CONTROL) & 0x8000)) {
            PressButton(*k, { B_REDO, 0, {} });
            return 0;
        }
        if ((GetKeyState(VK_CONTROL) & 0x8000) &&
            (wparam == VK_OEM_PLUS || wparam == VK_ADD || wparam == VK_OEM_MINUS || wparam == VK_SUBTRACT || wparam == '0')) {
            if (wparam == '0') FitOrActual(*k);
            else SetZoom(*k, (wparam == VK_OEM_PLUS || wparam == VK_ADD) ? k->zoom * 1.25f : k->zoom / 1.25f,
                         ViewCentre(*k));
            return 0;
        }
        if (wparam == VK_ESCAPE) {
            Finish(*k, false);
            return 0;
        }
        if (wparam == VK_RETURN) {
            PressButton(*k, { B_INSERT, 0, {} });
            return 0;
        }
        break;
    case WM_APP + 7: /* the text box lost focus */
        CommitText(*k, true);
        return 0;
    case WM_CTLCOLOREDIT:
        if (k && (HWND)lparam == k->edit) {
            HDC dc = (HDC)wparam;
            SetTextColor(dc, kColors[k->color]);
            SetBkColor(dc, k->paper);
            if (k->edit_brush) DeleteObject(k->edit_brush);
            k->edit_brush = CreateSolidBrush(k->paper);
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

Bitmap *LoadClipboardImage()
{
    if (!IsClipboardFormatAvailable(CF_BITMAP) || !OpenClipboard(nullptr)) return nullptr;
    Bitmap *copy = nullptr;
    HBITMAP handle = (HBITMAP)GetClipboardData(CF_BITMAP);
    if (handle) {
        Bitmap *source = Bitmap::FromHBITMAP(handle, nullptr);
        if (source && source->GetLastStatus() == Ok && source->GetWidth() > 0 &&
            source->GetHeight() > 0) {
            UINT w = source->GetWidth(), h = source->GetHeight();
            float scale = min(1.0f, (float)MAX_IMAGE_SIDE / (float)max(w, h));
            int cw = max(1, (int)(w * scale)), ch = max(1, (int)(h * scale));
            copy = new Bitmap(cw, ch, PixelFormat32bppARGB);
            Graphics g(copy);
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            g.DrawImage(source, 0, 0, cw, ch);
        }
        delete source;
    }
    CloseClipboard();
    return copy;
}

} // namespace

extern "C" BOOL SketchQuickShape(int tool, COLORREF color, SketchResult *result)
{
    if (!result) return FALSE;
    result->png = nullptr;
    int w, h;
    Shape s;
    s.tool = tool;
    s.color = color;
    s.width = 4.0f;
    const float pad = 8.0f;
    switch (tool) {
    case SKETCH_BOX: w = 180; h = 110; s.points = { PointF(pad, pad), PointF(w - pad, h - pad) }; break;
    case SKETCH_CIRCLE: w = 160; h = 110; s.points = { PointF(pad, pad), PointF(w - pad, h - pad) }; break;
    case SKETCH_ARROW: w = 180; h = 56; s.points = { PointF(pad, h / 2.0f), PointF(w - pad, h / 2.0f) }; break;
    case SKETCH_LINE: w = 180; h = 20; s.points = { PointF(pad, h / 2.0f), PointF(w - pad, h / 2.0f) }; break;
    default: return FALSE;
    }
    Bitmap out(w, h, PixelFormat32bppARGB);
    {
        Graphics g(&out);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        RenderShape(g, s);
    }
    CLSID png;
    IStream *stream = nullptr;
    if (!PngEncoder(&png) || CreateStreamOnHGlobal(nullptr, TRUE, &stream) != S_OK) return FALSE;
    if (out.Save(stream, &png, nullptr) != Ok) {
        stream->Release();
        return FALSE;
    }
    LARGE_INTEGER zero = {};
    stream->Seek(zero, STREAM_SEEK_SET, nullptr);
    result->png = stream;
    result->placement = 1;
    result->width = (UINT)w;
    result->height = (UINT)h;
    return TRUE;
}

extern "C" BOOL SketchClipboardHasImage(void)
{
    return IsClipboardFormatAvailable(CF_BITMAP) || IsClipboardFormatAvailable(CF_DIB);
}

extern "C" BOOL SketchRun(HWND owner, int tool, COLORREF paper, BOOL from_clipboard,
                          SketchResult *result)
{
    if (!result) return FALSE;
    result->png = nullptr;
    result->width = result->height = 0;
    HINSTANCE instance = GetModuleHandleW(nullptr);
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc = { sizeof(wc) };
        wc.lpfnWndProc = SketchProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = SKETCH_CLASS;
        if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            return FALSE;
        }
        registered = true;
    }

    Sketch k;
    k.placement = g_last_placement;
    k.tool = tool >= 0 && tool < SKETCH_TOOL_COUNT ? tool : SKETCH_PEN;
    k.paper = paper;
    if (from_clipboard) {
        k.background = LoadClipboardImage();
        if (!k.background) {
            MessageBoxW(owner,
                        L"Copy a picture first (for example a screenshot with "
                        L"Windows+Shift+S), then try again.",
                        L"Noted", MB_OK | MB_ICONINFORMATION);
            return FALSE;
        }
        k.canvas_w = (int)k.background->GetWidth();
        k.canvas_h = (int)k.background->GetHeight();
        k.tool = tool == SKETCH_PEN ? SKETCH_ARROW : k.tool;
        k.color = 0;
    } else {
        k.color = paper == RGB(45, 47, 53) ? 7 : 6;
    }

    /* Fit the canvas on the screen the owner is on. */
    RECT work = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    MONITORINFO monitor = { sizeof(monitor) };
    if (GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &monitor)) {
        work = monitor.rcWork;
    }
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    RECT frame = { 0, 0, 100, 100 };
    AdjustWindowRectEx(&frame, style, FALSE, WS_EX_DLGMODALFRAME);
    int frame_w = (frame.right - frame.left) - 100, frame_h = (frame.bottom - frame.top) - 100;
    int room_w = (work.right - work.left) - frame_w - 40 - PADDING * 2;
    int room_h = (work.bottom - work.top) - frame_h - 40 - TOOLBAR_H - FOOTER_H - PADDING * 2;
    k.zoom = min(1.0f, min((float)room_w / k.canvas_w, (float)room_h / k.canvas_h));
    int client_w = max(1180, (int)(k.canvas_w * k.zoom) + PADDING * 2);
    int client_h = TOOLBAR_H + (int)(k.canvas_h * k.zoom) + PADDING * 2 + FOOTER_H;
    int w = client_w + frame_w, h = client_h + frame_h;
    int x = work.left + ((work.right - work.left) - w) / 2;
    int y = work.top + ((work.bottom - work.top) - h) / 2;

    HWND window = CreateWindowExW(WS_EX_DLGMODALFRAME, SKETCH_CLASS,
                                  from_clipboard ? L"Noted - Mark up picture"
                                                 : L"Noted - Drawing",
                                  style, x, y, w, h, owner, nullptr, instance, &k);
    if (!window) {
        delete k.background;
        return FALSE;
    }
    if (owner) EnableWindow(owner, FALSE);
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
    BOOL ok = k.accepted && Export(k, result);
    if (ok) result->placement = k.placement;
    if (k.edit_brush) DeleteObject(k.edit_brush);
    if (k.edit_font) DeleteObject(k.edit_font);
    for (PxStateData &s : k.px_undo) delete s.background;
    delete k.background;
    return ok;
}

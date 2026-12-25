#include "picture_editor.h"
#include "pixel_ops.h"

#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <commctrl.h>

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>
#include "i18n.h"

using namespace Gdiplus;

namespace {

const wchar_t EDITOR_CLASS[] = L"NotedPictureEditor";
const int CANVAS_W = 620, CANVAS_H = 590, MARGIN = 12;
const int PANEL_X = CANVAS_W + 2 * MARGIN;
const int PANEL_W = 270;
const int CLIENT_W = PANEL_X + PANEL_W + MARGIN;
const int CLIENT_H = CANVAS_H + 2 * MARGIN + 44;
const size_t UNDO_MAX = 12;

enum {
    ID_TOOL_RECT = 301, ID_TOOL_WAND, ID_TOLERANCE, ID_CONNECTED, ID_BACKGROUND, ID_ALL, ID_NONE, ID_INVERT, ID_TOOL_LASSO, ID_FEATHER,
    ID_MIRROR_SEL_H = 320, ID_MIRROR_SEL_V, ID_MIRROR_ALL_H, ID_MIRROR_ALL_V,
    ID_ANGLE = 330, ID_TURN_RIGHT, ID_TURN_LEFT, ID_RIGHT_90, ID_LEFT_90,
    ID_ERASE = 340, ID_UNDO, ID_INFO
};

using pixops::Doc;

struct Editor {
    HWND window = nullptr;
    Doc doc;
    std::vector<Doc> undo;
    int tool = 1; /* 0 rectangle, 1 smart (colour) */
    double scale = 1.0;
    int origin_x = 0, origin_y = 0; /* where the picture starts, in window coordinates */
    bool dragging = false;
    std::vector<POINT> lasso; /* the outline being drawn, in picture coordinates */
    bool lassoing = false;
    POINT drag_a = { 0, 0 }, drag_b = { 0, 0 };
    HFONT font = nullptr;
    bool accepted = false;
    std::wstring destination;
    int old_w = 0, old_h = 0;
};

HWND Add(HWND parent, const wchar_t *klass, const wchar_t *text, DWORD style, int x, int y, int w, int h, int id,
         HFONT font, DWORD ex = 0)
{
    HWND c = CreateWindowExW(ex, klass, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, parent,
                             (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
    if (c) SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE);
    return c;
}

bool EncoderClsid(const wchar_t *mime, CLSID *out)
{
    UINT count = 0, bytes = 0;
    if (GetImageEncodersSize(&count, &bytes) != Ok || !bytes) return false;
    ImageCodecInfo *codecs = (ImageCodecInfo *)malloc(bytes);
    if (!codecs) return false;
    bool found = false;
    if (GetImageEncoders(count, bytes, codecs) == Ok) {
        for (UINT i = 0; i < count && !found; ++i) {
            if (wcscmp(codecs[i].MimeType, mime) == 0) {
                *out = codecs[i].Clsid;
                found = true;
            }
        }
    }
    free(codecs);
    return found;
}

/* ---- picture <-> pixels -------------------------------------------------------------------------------- */
int g_why = 0;

/* The file is read into memory first: the note itself keeps the picture file open. */
IStream *StreamOfFile(const wchar_t *path)
{
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return nullptr;
    LARGE_INTEGER size;
    IStream *stream = nullptr;
    if (GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart < 256LL * 1024 * 1024) {
        HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, (SIZE_T)size.QuadPart);
        void *data = memory ? GlobalLock(memory) : nullptr;
        DWORD got = 0;
        bool ok = data && ReadFile(file, data, (DWORD)size.QuadPart, &got, nullptr) && got == (DWORD)size.QuadPart;
        if (data) GlobalUnlock(memory);
        if (!ok || CreateStreamOnHGlobal(memory, TRUE, &stream) != S_OK) {
            if (memory) GlobalFree(memory);
            stream = nullptr;
        }
    }
    CloseHandle(file);
    return stream;
}

bool LoadDoc(const wchar_t *path, int quarter_turns, Doc *doc)
{
    IStream *stream = StreamOfFile(path);
    if (!stream) {
        g_why = 90;
        return false;
    }
    Bitmap source(stream);
    UINT sw = source.GetWidth(), sh = source.GetHeight();
    if (source.GetLastStatus() != Ok || sw == 0 || sh == 0) {
        g_why = 100 + (int)source.GetLastStatus();
        stream->Release();
        return false;
    }
    for (int i = 0; i < (quarter_turns & 3); ++i) source.RotateFlip(Rotate90FlipNone);
    int w = (int)source.GetWidth(), h = (int)source.GetHeight();
    if (w > 8000 || h > 8000) { g_why = 200; stream->Release(); return false; }
    Bitmap copy(w, h, PixelFormat32bppARGB);
    {
        Graphics g(&copy);
        g.Clear(Color(0, 0, 0, 0));
        g.SetCompositingMode(CompositingModeSourceCopy);
        g.DrawImage(&source, 0, 0, w, h);
    }
    BitmapData data;
    Rect all(0, 0, w, h);
    Status locked = copy.LockBits(&all, ImageLockModeRead, PixelFormat32bppARGB, &data);
    if (locked != Ok) { g_why = 300 + (int)locked; stream->Release(); return false; }
    doc->w = w;
    doc->h = h;
    doc->px.assign((size_t)w * h, 0);
    for (int y = 0; y < h; ++y) memcpy(&doc->px[(size_t)y * w], (char *)data.Scan0 + (size_t)y * data.Stride, (size_t)w * 4);
    copy.UnlockBits(&data);
    doc->sel.assign((size_t)w * h, 0);
    stream->Release();
    return true;
}

bool SaveDoc(const Doc &doc, const wchar_t *path)
{
    CLSID png;
    if (!EncoderClsid(L"image/png", &png)) return false;
    Bitmap out(doc.w, doc.h, doc.w * 4, PixelFormat32bppARGB, (BYTE *)doc.px.data());
    return out.Save(path, &png, nullptr) == Ok;
}

using namespace pixops;

/* ---- the window --------------------------------------------------------------------------------------------- */
void Remember(Editor *e)
{
    e->undo.push_back(e->doc);
    if (e->undo.size() > UNDO_MAX) e->undo.erase(e->undo.begin());
}

RECT CanvasRect() { RECT r = { MARGIN, MARGIN, MARGIN + CANVAS_W, MARGIN + CANVAS_H }; return r; }

void Layout(Editor *e)
{
    double sx = (double)CANVAS_W / e->doc.w, sy = (double)CANVAS_H / e->doc.h;
    e->scale = min(sx, sy);
    if (e->scale > 4.0) e->scale = 4.0;
    int iw = (int)(e->doc.w * e->scale), ih = (int)(e->doc.h * e->scale);
    e->origin_x = MARGIN + (CANVAS_W - iw) / 2;
    e->origin_y = MARGIN + (CANVAS_H - ih) / 2;
}

bool ToImage(Editor *e, POINT p, int *x, int *y)
{
    *x = (int)floor((p.x - e->origin_x) / e->scale);
    *y = (int)floor((p.y - e->origin_y) / e->scale);
    return *x >= 0 && *y >= 0 && *x < e->doc.w && *y < e->doc.h;
}

void UpdateInfo(Editor *e)
{
    wchar_t text[160];
    size_t n = Count(e->doc);
    swprintf(text, sizeof(text) / sizeof(text[0]), Tr(L"%d x %d pixels.  %s"), e->doc.w, e->doc.h,
             n ? (std::wstring(Tr(L"Picked: ")) + std::to_wstring(n) + Tr(L" pixels")).c_str() : Tr(L"Nothing picked."));
    SetDlgItemTextW(e->window, ID_INFO, text);
    RECT r = CanvasRect();
    InvalidateRect(e->window, &r, FALSE);
}

void Paint(Editor *e, HDC dc)
{
    RECT canvas = CanvasRect();
    HDC memory = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, CANVAS_W, CANVAS_H);
    HGDIOBJ old = SelectObject(memory, bitmap);
    {
        Graphics g(memory);
        g.Clear(Color(255, 236, 238, 241));
        int iw = (int)(e->doc.w * e->scale), ih = (int)(e->doc.h * e->scale);
        int ox = e->origin_x - MARGIN, oy = e->origin_y - MARGIN;
        /* chequerboard behind, so see-through areas can be seen */
        SolidBrush light(Color(255, 255, 255, 255)), dark(Color(255, 214, 217, 222));
        g.FillRectangle(&light, ox, oy, iw, ih);
        for (int y = 0; y < ih; y += 10)
            for (int x = ((y / 10) % 2) * 10; x < iw; x += 20)
                g.FillRectangle(&dark, ox + x, oy + y, min(10, iw - x), min(10, ih - y));
        Bitmap image(e->doc.w, e->doc.h, e->doc.w * 4, PixelFormat32bppARGB, (BYTE *)e->doc.px.data());
        g.SetInterpolationMode(e->scale > 1.0 ? InterpolationModeNearestNeighbor : InterpolationModeHighQualityBilinear);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        g.DrawImage(&image, ox, oy, iw, ih);
        /* the picked area: a blue tint */
        if (Count(e->doc)) {
            std::vector<uint32_t> tint(e->doc.px.size(), 0);
            for (size_t i = 0; i < tint.size(); ++i) {
                unsigned s = e->doc.sel[i];
                tint[i] = s ? ((max(24u, 128u * s / 255u) << 24) | 0x3C8CFFu) : 0u;
            }
            Bitmap overlay(e->doc.w, e->doc.h, e->doc.w * 4, PixelFormat32bppARGB, (BYTE *)tint.data());
            g.DrawImage(&overlay, ox, oy, iw, ih);
        }
        if (e->lassoing && e->lasso.size() > 1) {
            std::vector<PointF> outline;
            for (const POINT &q : e->lasso)
                outline.push_back(PointF((REAL)(q.x * e->scale + e->origin_x - MARGIN), (REAL)(q.y * e->scale + e->origin_y - MARGIN)));
            Pen lasso_pen(Color(255, 20, 90, 200), 1.0f);
            lasso_pen.SetDashStyle(DashStyleDash);
            g.DrawLines(&lasso_pen, outline.data(), (INT)outline.size());
            g.DrawLine(&lasso_pen, outline.back(), outline.front());
        }
        if (e->dragging) {
            Pen pen(Color(255, 20, 90, 200), 1.0f);
            pen.SetDashStyle(DashStyleDash);
            int x0 = min(e->drag_a.x, e->drag_b.x) - MARGIN, y0 = min(e->drag_a.y, e->drag_b.y) - MARGIN;
            g.DrawRectangle(&pen, x0, y0, abs(e->drag_b.x - e->drag_a.x), abs(e->drag_b.y - e->drag_a.y));
        }
    }
    BitBlt(dc, canvas.left, canvas.top, CANVAS_W, CANVAS_H, memory, 0, 0, SRCCOPY);
    SelectObject(memory, old);
    DeleteObject(bitmap);
    DeleteDC(memory);
}

int PickMode()
{
    bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0, ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    if (shift && ctrl) return 3; /* both: only what is in both */
    if (ctrl) return 2;          /* Ctrl takes away */
    if (shift) return 1;         /* Shift adds */
    return 0;
}

int Tolerance(Editor *e)
{
    return (int)SendDlgItemMessageW(e->window, ID_TOLERANCE, TBM_GETPOS, 0, 0);
}

bool Connected(Editor *e)
{
    return SendDlgItemMessageW(e->window, ID_CONNECTED, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

void Apply(Editor *e, bool changed_ok)
{
    if (!changed_ok) {
        e->undo.pop_back();
        MessageBeep(MB_ICONASTERISK);
        return;
    }
    Layout(e);
    UpdateInfo(e);
    InvalidateRect(e->window, nullptr, FALSE);
}

LRESULT CALLBACK EditorProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    Editor *e = (Editor *)GetWindowLongPtrW(window, GWLP_USERDATA);
    switch (message) {
    case WM_CREATE: {
        e = (Editor *)((CREATESTRUCTW *)lparam)->lpCreateParams;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)e);
        e->window = window;
        HFONT f = e->font;
        int y = MARGIN;
        Add(window, L"STATIC", L"Pick an area", SS_LEFT, PANEL_X, y, PANEL_W, 20, 0, f);
        y += 22;
        Add(window, L"BUTTON", L"Smart select: click a colour", BS_AUTORADIOBUTTON | WS_GROUP, PANEL_X, y, PANEL_W, 22, ID_TOOL_WAND, f);
        y += 24;
        Add(window, L"BUTTON", L"Rectangle: drag a box", BS_AUTORADIOBUTTON, PANEL_X, y, PANEL_W, 22, ID_TOOL_RECT, f);
        y += 24;
        Add(window, L"BUTTON", L"Lasso: draw around an area", BS_AUTORADIOBUTTON, PANEL_X, y, PANEL_W, 22, ID_TOOL_LASSO, f);
        SendDlgItemMessageW(window, ID_TOOL_WAND, BM_SETCHECK, BST_CHECKED, 0);
        y += 28;
        Add(window, L"STATIC", L"Similar colours (low = exact):", SS_LEFT, PANEL_X, y, PANEL_W, 18, 0, f);
        y += 20;
        HWND slider = Add(window, TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_AUTOTICKS | WS_TABSTOP, PANEL_X, y, PANEL_W, 30, ID_TOLERANCE, f);
        SendMessageW(slider, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
        SendMessageW(slider, TBM_SETPOS, TRUE, 20);
        SendMessageW(slider, TBM_SETTICFREQ, 10, 0);
        y += 32;
        Add(window, L"BUTTON", L"Only the connected area", BS_AUTOCHECKBOX, PANEL_X, y, PANEL_W, 22, ID_CONNECTED, f);
        SendDlgItemMessageW(window, ID_CONNECTED, BM_SETCHECK, BST_CHECKED, 0);
        y += 28;
        Add(window, L"BUTTON", L"Pick the background", BS_PUSHBUTTON | WS_TABSTOP, PANEL_X, y, 130, 26, ID_BACKGROUND, f);
        Add(window, L"BUTTON", L"Invert", BS_PUSHBUTTON | WS_TABSTOP, PANEL_X + 136, y, 64, 26, ID_INVERT, f);
        y += 30;
        Add(window, L"BUTTON", L"Pick all", BS_PUSHBUTTON | WS_TABSTOP, PANEL_X, y, 130, 26, ID_ALL, f);
        Add(window, L"BUTTON", L"Pick none", BS_PUSHBUTTON | WS_TABSTOP, PANEL_X + 136, y, 100, 26, ID_NONE, f);
        y += 30;
        Add(window, L"BUTTON", L"Feather (soft edge)...", BS_PUSHBUTTON | WS_TABSTOP, PANEL_X, y, 130, 26, ID_FEATHER, f);
        y += 30;
        Add(window, L"STATIC", L"Shift adds, Ctrl takes away, both keep the overlap.", SS_LEFT, PANEL_X, y, PANEL_W, 18, 0, f);
        y += 30;
        Add(window, L"STATIC", L"Mirror", SS_LEFT, PANEL_X, y, PANEL_W, 20, 0, f);
        y += 22;
        Add(window, L"BUTTON", L"Area: left-right", BS_PUSHBUTTON | WS_TABSTOP, PANEL_X, y, 124, 26, ID_MIRROR_SEL_H, f);
        Add(window, L"BUTTON", L"Area: top-bottom", BS_PUSHBUTTON | WS_TABSTOP, PANEL_X + 130, y, 124, 26, ID_MIRROR_SEL_V, f);
        y += 30;
        Add(window, L"BUTTON", L"Picture: left-right", BS_PUSHBUTTON | WS_TABSTOP, PANEL_X, y, 124, 26, ID_MIRROR_ALL_H, f);
        Add(window, L"BUTTON", L"Picture: top-bottom", BS_PUSHBUTTON | WS_TABSTOP, PANEL_X + 130, y, 124, 26, ID_MIRROR_ALL_V, f);
        y += 38;
        Add(window, L"STATIC", L"Turn by any angle", SS_LEFT, PANEL_X, y, PANEL_W, 20, 0, f);
        y += 22;
        Add(window, L"EDIT", L"15", ES_AUTOHSCROLL | ES_NUMBER | WS_TABSTOP, PANEL_X, y, 52, 24, ID_ANGLE, f, WS_EX_CLIENTEDGE);
        Add(window, L"STATIC", L"degrees", SS_LEFT, PANEL_X + 58, y + 4, 54, 18, 0, f);
        Add(window, L"BUTTON", L"Turn right", BS_PUSHBUTTON | WS_TABSTOP, PANEL_X + 112, y - 1, 70, 26, ID_TURN_RIGHT, f);
        Add(window, L"BUTTON", L"Turn left", BS_PUSHBUTTON | WS_TABSTOP, PANEL_X + 186, y - 1, 70, 26, ID_TURN_LEFT, f);
        y += 30;
        Add(window, L"BUTTON", L"90 right", BS_PUSHBUTTON | WS_TABSTOP, PANEL_X, y, 80, 26, ID_RIGHT_90, f);
        Add(window, L"BUTTON", L"90 left", BS_PUSHBUTTON | WS_TABSTOP, PANEL_X + 86, y, 80, 26, ID_LEFT_90, f);
        y += 38;
        Add(window, L"BUTTON", L"Make the picked area see-through", BS_PUSHBUTTON | WS_TABSTOP, PANEL_X, y, 240, 26, ID_ERASE, f);
        y += 30;
        Add(window, L"BUTTON", L"Undo", BS_PUSHBUTTON | WS_TABSTOP, PANEL_X, y, 80, 26, ID_UNDO, f);
        int by = MARGIN + CANVAS_H + 10;
        Add(window, L"STATIC", L"", SS_LEFT, MARGIN, by + 6, 420, 20, ID_INFO, f);
        Add(window, L"BUTTON", L"Use this picture", BS_DEFPUSHBUTTON | WS_TABSTOP, CLIENT_W - MARGIN - 250, by, 140, 28, IDOK, f);
        Add(window, L"BUTTON", L"Cancel", BS_PUSHBUTTON | WS_TABSTOP, CLIENT_W - MARGIN - 100, by, 100, 28, IDCANCEL, f);
        Layout(e);
        UpdateInfo(e);
        return 0;
    }
    case WM_SETCURSOR:
        if (e && LOWORD(lparam) == HTCLIENT) {
            /* a crosshair over the picture, where the pick tools work */
            POINT cursor;
            GetCursorPos(&cursor);
            ScreenToClient(window, &cursor);
            int px, py;
            if (e->lassoing || e->dragging || ToImage(e, cursor, &px, &py)) {
                SetCursor(LoadCursorW(nullptr, IDC_CROSS));
                return TRUE;
            }
        }
        break;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(window, &ps);
        if (e) Paint(e, dc);
        EndPaint(window, &ps);
        return 0;
    }
    case WM_ERASEBKGND: {
        RECT rc;
        GetClientRect(window, &rc);
        FillRect((HDC)wparam, &rc, GetSysColorBrush(COLOR_BTNFACE));
        return 1;
    }
    case WM_CTLCOLORSTATIC:
        SetBkMode((HDC)wparam, TRANSPARENT);
        return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
    case WM_LBUTTONDOWN: {
        if (!e) break;
        POINT p = { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
        int x, y;
        if (!ToImage(e, p, &x, &y)) break;
        SetFocus(window);
        if (e->tool == 2) {
            e->lassoing = true;
            e->lasso.clear();
            e->lasso.push_back(POINT{ x, y });
            SetCapture(window);
        } else if (e->tool == 1) {
            Remember(e);
            PickColour(e->doc, x, y, Tolerance(e), Connected(e), PickMode());
            UpdateInfo(e);
        } else {
            e->dragging = true;
            e->drag_a = e->drag_b = p;
            SetCapture(window);
        }
        return 0;
    }
    case WM_MOUSEMOVE:
        if (e && e->lassoing) {
            int x = (int)floor((GET_X_LPARAM(lparam) - e->origin_x) / e->scale), y = (int)floor((GET_Y_LPARAM(lparam) - e->origin_y) / e->scale);
            x = max(0, min(e->doc.w - 1, x));
            y = max(0, min(e->doc.h - 1, y));
            const POINT &last = e->lasso.back();
            if (abs(x - last.x) + abs(y - last.y) >= 2) e->lasso.push_back(POINT{ x, y });
            RECT r = CanvasRect();
            InvalidateRect(window, &r, FALSE);
            return 0;
        }
        if (e && e->dragging) {
            e->drag_b.x = GET_X_LPARAM(lparam);
            e->drag_b.y = GET_Y_LPARAM(lparam);
            RECT r = CanvasRect();
            InvalidateRect(window, &r, FALSE);
        }
        return 0;
    case WM_LBUTTONUP:
        if (e && e->lassoing) {
            e->lassoing = false;
            ReleaseCapture();
            if (e->lasso.size() >= 3) {
                Remember(e);
                PickPolygon(e->doc, e->lasso, PickMode());
            }
            e->lasso.clear();
            UpdateInfo(e);
            return 0;
        }
        if (e && e->dragging) {
            e->dragging = false;
            ReleaseCapture();
            POINT a = e->drag_a, b = e->drag_b;
            int ax = (int)floor((min(a.x, b.x) - e->origin_x) / e->scale), ay = (int)floor((min(a.y, b.y) - e->origin_y) / e->scale);
            int bx = (int)ceil((max(a.x, b.x) - e->origin_x) / e->scale), by = (int)ceil((max(a.y, b.y) - e->origin_y) / e->scale);
            RECT r = { ax, ay, bx, by };
            if (bx - ax >= 1 && by - ay >= 1) {
                Remember(e);
                PickRect(e->doc, r, PickMode());
            }
            UpdateInfo(e);
        }
        return 0;
    case WM_COMMAND: {
        if (!e) break;
        int id = LOWORD(wparam);
        switch (id) {
        case ID_TOOL_RECT: e->tool = 0; return 0;
        case ID_TOOL_WAND: e->tool = 1; return 0;
        case ID_TOOL_LASSO: e->tool = 2; return 0;
        case ID_FEATHER: {
            static const int sizes[] = { 2, 5, 10, 20, 40 };
            if (Count(e->doc) == 0) {
                MessageBeep(MB_ICONASTERISK);
                return 0;
            }
            HMENU menu = CreatePopupMenu();
            for (int i = 0; i < 5; ++i) {
                wchar_t text[48];
                swprintf(text, 48, Tr(L"Soften the edge by %d pixels"), sizes[i]);
                AppendMenuW(menu, MF_STRING, (UINT_PTR)(1 + i), text);
            }
            RECT button;
            GetWindowRect(GetDlgItem(window, ID_FEATHER), &button);
            UINT pick = (UINT)TrackPopupMenu(menu, TPM_RETURNCMD, button.left, button.bottom, 0, window, nullptr);
            DestroyMenu(menu);
            if (pick >= 1 && pick <= 5) {
                Remember(e);
                Feather(e->doc, sizes[pick - 1]);
                UpdateInfo(e);
            }
            return 0;
        }
        case ID_BACKGROUND: {
            Remember(e);
            PickColour(e->doc, 0, 0, max(Tolerance(e), 8), Connected(e), 0);
            UpdateInfo(e);
            return 0;
        }
        case ID_INVERT: Remember(e); Invert(e->doc); UpdateInfo(e); return 0;
        case ID_ALL: Remember(e); std::fill(e->doc.sel.begin(), e->doc.sel.end(), 255); UpdateInfo(e); return 0;
        case ID_NONE: Remember(e); std::fill(e->doc.sel.begin(), e->doc.sel.end(), 0); UpdateInfo(e); return 0;
        case ID_MIRROR_SEL_H:
        case ID_MIRROR_SEL_V:
            Remember(e);
            Apply(e, MirrorSelection(e->doc, id == ID_MIRROR_SEL_H));
            return 0;
        case ID_MIRROR_ALL_H:
        case ID_MIRROR_ALL_V:
            Remember(e);
            MirrorAll(e->doc, id == ID_MIRROR_ALL_H);
            Apply(e, true);
            return 0;
        case ID_TURN_RIGHT:
        case ID_TURN_LEFT:
        case ID_RIGHT_90:
        case ID_LEFT_90: {
            double degrees = 90;
            if (id == ID_TURN_RIGHT || id == ID_TURN_LEFT) {
                wchar_t text[16] = L"";
                GetDlgItemTextW(window, ID_ANGLE, text, 16);
                degrees = _wtof(text);
            }
            if (id == ID_TURN_LEFT || id == ID_LEFT_90) degrees = -degrees;
            Remember(e);
            Apply(e, Rotate(e->doc, degrees));
            return 0;
        }
        case ID_ERASE:
            Remember(e);
            Apply(e, EraseSelection(e->doc));
            return 0;
        case ID_UNDO:
            if (!e->undo.empty()) {
                e->doc = e->undo.back();
                e->undo.pop_back();
                Layout(e);
                UpdateInfo(e);
                InvalidateRect(window, nullptr, FALSE);
            }
            return 0;
        case IDOK:
            e->accepted = SaveDoc(e->doc, e->destination.c_str());
            if (!e->accepted) MessageBoxW(window, L"The picture could not be saved.", L"Noted", MB_OK | MB_ICONERROR);
            else DestroyWindow(window);
            return 0;
        case IDCANCEL:
            DestroyWindow(window);
            return 0;
        }
        break;
    }
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

} // namespace

extern "C" BOOL PictureRotateFile(const WCHAR *source, int quarter_turns, double degrees, const WCHAR *destination,
                                  int *old_width, int *old_height, int *new_width, int *new_height)
{
    Doc doc;
    if (!source || !destination || !LoadDoc(source, quarter_turns, &doc)) return FALSE;
    int ow = doc.w, oh = doc.h;
    if (!Rotate(doc, degrees) || !SaveDoc(doc, destination)) return FALSE;
    if (old_width) *old_width = ow;
    if (old_height) *old_height = oh;
    if (new_width) *new_width = doc.w;
    if (new_height) *new_height = doc.h;
    return TRUE;
}

extern "C" BOOL PictureEditorRun(HWND owner, const WCHAR *source, int quarter_turns, const WCHAR *destination,
                                 int *old_width, int *old_height, int *new_width, int *new_height)
{
    if (!source || !destination) return FALSE;
    INITCOMMONCONTROLSEX controls = { sizeof(controls), ICC_BAR_CLASSES };
    InitCommonControlsEx(&controls);
    static bool registered = false;
    HINSTANCE instance = GetModuleHandleW(nullptr);
    if (!registered) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = EditorProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = EDITOR_CLASS;
        if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return FALSE;
        registered = true;
    }
    Editor editor;
    editor.destination = destination;
    if (!LoadDoc(source, quarter_turns, &editor.doc)) {
        wchar_t note[200];
        swprintf(note, 200, Tr(L"Noted could not open that picture to edit it (code %d)."), g_why);
        MessageBoxW(owner, note, L"Noted", MB_OK | MB_ICONWARNING);
        return FALSE;
    }
    editor.old_w = editor.doc.w;
    editor.old_h = editor.doc.h;
    editor.font = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                              CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    DWORD ex = WS_EX_DLGMODALFRAME;
    RECT bounds = { 0, 0, CLIENT_W, CLIENT_H };
    AdjustWindowRectEx(&bounds, style, FALSE, ex);
    int width = bounds.right - bounds.left, height = bounds.bottom - bounds.top;
    RECT owner_rect = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    if (owner && IsWindowVisible(owner)) GetWindowRect(owner, &owner_rect);
    int x = max(0, owner_rect.left + (owner_rect.right - owner_rect.left - width) / 2);
    int y = max(0, owner_rect.top + (owner_rect.bottom - owner_rect.top - height) / 2);
    HWND window = CreateWindowExW(ex, EDITOR_CLASS, L"Noted - Edit picture", style, x, y, width, height, owner, nullptr,
                                  instance, &editor);
    if (!window) {
        DeleteObject(editor.font);
        return FALSE;
    }
    if (owner) EnableWindow(owner, FALSE);
    ShowWindow(window, SW_SHOW);
    SetForegroundWindow(window);
    MSG msg = {};
    int result = 1;
    while (IsWindow(window) && (result = GetMessageW(&msg, nullptr, 0, 0)) > 0) {
        if (!IsDialogMessageW(window, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (result == 0) PostQuitMessage((int)msg.wParam);
    if (owner) {
        EnableWindow(owner, TRUE);
        SetForegroundWindow(owner);
    }
    DeleteObject(editor.font);
    if (editor.accepted) {
        if (old_width) *old_width = editor.old_w;
        if (old_height) *old_height = editor.old_h;
        if (new_width) *new_width = editor.doc.w;
        if (new_height) *new_height = editor.doc.h;
    }
    return editor.accepted ? TRUE : FALSE;
}

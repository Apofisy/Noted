/* The emoji picker window. Paints everything itself and answers the mouse and
 * the keyboard (arrows, Enter, Esc). */
#include "emoji_picker.h"
#include "noted_resources.h"

#include <objbase.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <wchar.h>
#include "i18n.h"

#ifdef _MSC_VER
#include "gdiplus_c_shim.h"
#else
#include <gdiplus/gdiplus.h>
#endif

#define PICKER_CLASS L"NotedEmojiPicker"
#define COLUMNS 8
#define ROWS 5
#define CELL 46
#define MARGIN 8
#define FOOTER 34

static const WCHAR *const kNames[EMOJI_COUNT] = {
    L"Smile", L"Laugh", L"Happy", L"Wink", L"Love it", L"Thinking", L"Surprised", L"Sad",
    L"Angry", L"Sleepy", L"Cool", L"Eye roll", L"Thumbs up", L"Thumbs down", L"Clap", L"Thanks",
    L"Strong", L"Wave", L"Heart", L"Broken heart", L"Star", L"Fire", L"Party", L"Idea",
    L"Done", L"No", L"Warning", L"Question", L"Important", L"Pin", L"Date", L"Alarm",
    L"Note", L"Clip", L"Link", L"Lock", L"Rocket", L"Target", L"Bug", L"Coffee",
};

typedef struct {
    HWND owner;
    ReminderColors colors;
    EmojiChosenFn chosen;
    void *context;
    int hot;       /* the cell under the mouse or keyboard; EMOJI_COUNT = the footer link */
    int scale_pct; /* 100 = 96 dpi */
    HFONT font;
    RECT link;     /* the "More emoji" link, client coordinates */
} Picker;

static GpImage *g_images[EMOJI_COUNT];
static HWND g_picker_window;

const WCHAR *EmojiName(int index)
{
    return (index >= 0 && index < EMOJI_COUNT) ? kNames[index] : L"";
}

BOOL EmojiPng(int index, const void **data, DWORD *size)
{
    if (index < 0 || index >= EMOJI_COUNT) return FALSE;
    HRSRC found = FindResourceW(NULL, MAKEINTRESOURCEW(IDR_EMOJI + index), RT_RCDATA);
    HGLOBAL loaded = found ? LoadResource(NULL, found) : NULL;
    const void *bytes = loaded ? LockResource(loaded) : NULL;
    DWORD length = found ? SizeofResource(NULL, found) : 0;
    if (!bytes || length == 0) return FALSE;
    *data = bytes;
    *size = length;
    return TRUE;
}

static GpImage *ImageFor(int index)
{
    if (g_images[index]) return g_images[index];
    const void *data = NULL;
    DWORD size = 0;
    if (!EmojiPng(index, &data, &size)) return NULL;
    HGLOBAL copy = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!copy) return NULL;
    void *target = GlobalLock(copy);
    if (!target) { GlobalFree(copy); return NULL; }
    memcpy(target, data, size);
    GlobalUnlock(copy);
    IStream *stream = NULL;
    if (CreateStreamOnHGlobal(copy, TRUE, &stream) != S_OK || !stream) { GlobalFree(copy); return NULL; }
    GpImage *image = NULL;
    /* GDI+ reads the stream lazily, so it stays open for the life of the program. */
    if (GdipLoadImageFromStream(stream, &image) != Ok || !image) return NULL;
    g_images[index] = image;
    return image;
}

static int S(const Picker *p, int value) { return value * p->scale_pct / 100; }

static RECT CellRect(const Picker *p, int index)
{
    int column = index % COLUMNS, row = index / COLUMNS;
    RECT r;
    r.left = S(p, MARGIN + column * CELL);
    r.top = S(p, MARGIN + row * CELL);
    r.right = r.left + S(p, CELL);
    r.bottom = r.top + S(p, CELL);
    return r;
}

static int HitTest(const Picker *p, int x, int y)
{
    POINT pt = { x, y };
    if (PtInRect(&p->link, pt)) return EMOJI_COUNT;
    for (int i = 0; i < EMOJI_COUNT; ++i) {
        RECT r = CellRect(p, i);
        if (PtInRect(&r, pt)) return i;
    }
    return -1;
}

static HBRUSH Solid(COLORREF c) { return CreateSolidBrush(c); }

static void Paint(HWND window, Picker *p)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(window, &ps);
    RECT client;
    GetClientRect(window, &client);
    HDC memory = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, client.right, client.bottom);
    HGDIOBJ old_bitmap = SelectObject(memory, bitmap);

    HBRUSH back = Solid(p->colors.window);
    FillRect(memory, &client, back);
    DeleteObject(back);

    GpGraphics *g = NULL;
    if (GdipCreateFromHDC(memory, &g) == Ok && g) {
        GdipSetSmoothingMode(g, SmoothingModeAntiAlias);
        GdipSetInterpolationMode(g, 7); /* high quality bicubic */
        for (int i = 0; i < EMOJI_COUNT; ++i) {
            RECT r = CellRect(p, i);
            if (i == p->hot) {
                HBRUSH hot = Solid(p->colors.accent_tint);
                HGDIOBJ old_pen = SelectObject(memory, GetStockObject(NULL_PEN));
                HGDIOBJ old_brush = SelectObject(memory, hot);
                RoundRect(memory, r.left + 1, r.top + 1, r.right - 1, r.bottom - 1, S(p, 10), S(p, 10));
                SelectObject(memory, old_brush);
                SelectObject(memory, old_pen);
                DeleteObject(hot);
            }
            GpImage *image = ImageFor(i);
            if (image) {
                int inset = S(p, 6);
                GdipDrawImageRectI(g, image, r.left + inset, r.top + inset,
                                   (r.right - r.left) - 2 * inset, (r.bottom - r.top) - 2 * inset);
            }
        }
        GdipDeleteGraphics(g);
    }

    /* Footer: the name of the emoji under the mouse, and the link to the full panel. */
    SetBkMode(memory, TRANSPARENT);
    HGDIOBJ old_font = SelectObject(memory, p->font);
    int footer_top = S(p, MARGIN + ROWS * CELL);
    HPEN line = CreatePen(PS_SOLID, 1, p->colors.muted);
    HGDIOBJ old_pen = SelectObject(memory, line);
    MoveToEx(memory, S(p, MARGIN), footer_top + S(p, 2), NULL);
    LineTo(memory, client.right - S(p, MARGIN), footer_top + S(p, 2));
    SelectObject(memory, old_pen);
    DeleteObject(line);

    RECT name = { S(p, MARGIN + 4), footer_top + S(p, 6), p->link.left - S(p, 8), client.bottom };
    SetTextColor(memory, p->colors.text);
    const WCHAR *label = (p->hot >= 0 && p->hot < EMOJI_COUNT) ? kNames[p->hot] : L"Pick an emoji";
    if (p->hot < 0) SetTextColor(memory, p->colors.muted);
    I18nDrawText(memory, label, -1, &name, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);

    SetTextColor(memory, p->colors.accent);
    RECT link = p->link;
    I18nDrawText(memory, L"More emoji  (Win + .)", -1, &link,
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE | (p->hot == EMOJI_COUNT ? 0 : 0));
    if (p->hot == EMOJI_COUNT) {
        HPEN under = CreatePen(PS_SOLID, 1, p->colors.accent);
        HGDIOBJ prev = SelectObject(memory, under);
        MoveToEx(memory, link.left, link.bottom - S(p, 8), NULL);
        LineTo(memory, link.right, link.bottom - S(p, 8));
        SelectObject(memory, prev);
        DeleteObject(under);
    }
    SelectObject(memory, old_font);

    BitBlt(dc, 0, 0, client.right, client.bottom, memory, 0, 0, SRCCOPY);
    SelectObject(memory, old_bitmap);
    DeleteObject(bitmap);
    DeleteDC(memory);
    EndPaint(window, &ps);
}

static void Finish(HWND window, Picker *p, int index)
{
    EmojiChosenFn chosen = p->chosen;
    void *context = p->context;
    DestroyWindow(window);
    if (index != -2 && chosen) chosen(context, index);
}

static LRESULT CALLBACK PickerProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    Picker *p = (Picker *)GetWindowLongPtrW(window, GWLP_USERDATA);
    switch (message) {
    case WM_NCCREATE: {
        CREATESTRUCTW *create = (CREATESTRUCTW *)lparam;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)create->lpCreateParams);
        return DefWindowProcW(window, message, wparam, lparam);
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        if (p) Paint(window, p);
        return 0;
    case WM_MOUSEMOVE: {
        if (!p) break;
        TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE, window, 0 };
        TrackMouseEvent(&track);
        int hot = HitTest(p, (short)LOWORD(lparam), (short)HIWORD(lparam));
        if (hot != p->hot) { p->hot = hot; InvalidateRect(window, NULL, FALSE); }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (p && p->hot != -1) { p->hot = -1; InvalidateRect(window, NULL, FALSE); }
        return 0;
    case WM_SETCURSOR:
        if (p && p->hot >= 0) { SetCursor(LoadCursorW(NULL, IDC_HAND)); return TRUE; }
        break;
    case WM_LBUTTONUP:
        if (p) {
            int hit = HitTest(p, (short)LOWORD(lparam), (short)HIWORD(lparam));
            if (hit == EMOJI_COUNT) Finish(window, p, EMOJI_PANEL);
            else if (hit >= 0) Finish(window, p, hit);
        }
        return 0;
    case WM_KEYDOWN:
        if (!p) break;
        if (wparam == VK_ESCAPE) { Finish(window, p, -2); return 0; }
        if (wparam == VK_RETURN || wparam == VK_SPACE) {
            if (p->hot >= 0 && p->hot < EMOJI_COUNT) Finish(window, p, p->hot);
            return 0;
        }
        {
            int hot = (p->hot >= 0 && p->hot < EMOJI_COUNT) ? p->hot : 0;
            if (wparam == VK_LEFT && hot > 0) --hot;
            else if (wparam == VK_RIGHT && hot < EMOJI_COUNT - 1) ++hot;
            else if (wparam == VK_UP && hot >= COLUMNS) hot -= COLUMNS;
            else if (wparam == VK_DOWN && hot + COLUMNS < EMOJI_COUNT) hot += COLUMNS;
            else if (wparam != VK_LEFT && wparam != VK_RIGHT && wparam != VK_UP && wparam != VK_DOWN) break;
            p->hot = hot;
            InvalidateRect(window, NULL, FALSE);
            return 0;
        }
    case WM_ACTIVATE:
        if (p && LOWORD(wparam) == WA_INACTIVE) { Finish(window, p, -2); return 0; }
        break;
    case WM_DESTROY:
        if (g_picker_window == window) g_picker_window = NULL;
        if (p) {
            if (p->font) DeleteObject(p->font);
            SetWindowLongPtrW(window, GWLP_USERDATA, 0);
            free(p);
        }
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

void ShowEmojiPicker(HWND owner, POINT at, const ReminderColors *colors,
                     EmojiChosenFn chosen, void *context)
{
    static BOOL registered;
    if (g_picker_window) { DestroyWindow(g_picker_window); g_picker_window = NULL; }
    if (!registered) {
        WNDCLASSW wc = { 0 };
        wc.lpfnWndProc = PickerProc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.lpszClassName = PICKER_CLASS;
        if (!RegisterClassW(&wc)) return;
        registered = TRUE;
    }
    Picker *p = (Picker *)calloc(1, sizeof(*p));
    if (!p) return;
    p->owner = owner;
    p->colors = *colors;
    p->chosen = chosen;
    p->context = context;
    p->hot = -1;
    HDC screen = GetDC(NULL);
    int dpi = screen ? GetDeviceCaps(screen, LOGPIXELSX) : 96;
    if (screen) ReleaseDC(NULL, screen);
    p->scale_pct = dpi > 0 ? dpi * 100 / 96 : 100;
    p->font = CreateFontW(-S(p, 13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                          DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");

    int width = S(p, MARGIN * 2 + COLUMNS * CELL);
    int height = S(p, MARGIN * 2 + ROWS * CELL + FOOTER - MARGIN);
    p->link.left = width / 2;
    p->link.right = width - S(p, MARGIN + 4);
    p->link.top = S(p, MARGIN + ROWS * CELL + 4);
    p->link.bottom = height - S(p, 2);

    /* Keep it on the screen that holds `at`. */
    HMONITOR monitor = MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info = { sizeof(info) };
    GetMonitorInfoW(monitor, &info);
    int x = at.x, y = at.y;
    if (x + width > info.rcWork.right) x = info.rcWork.right - width;
    if (y + height > info.rcWork.bottom) y = at.y - height;
    if (x < info.rcWork.left) x = info.rcWork.left;
    if (y < info.rcWork.top) y = info.rcWork.top;

    HWND window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, PICKER_CLASS, L"Emoji",
                                  WS_POPUP | WS_BORDER, x, y, width + 2, height + 2, owner, NULL,
                                  GetModuleHandleW(NULL), p);
    if (!window) { if (p->font) DeleteObject(p->font); free(p); return; }
    /* The border takes 1 px on each side of the client area. */
    RECT client;
    GetClientRect(window, &client);
    SetWindowPos(window, NULL, 0, 0, width + (width + 2 - client.right), height + (height + 2 - client.bottom),
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    g_picker_window = window;
    ShowWindow(window, SW_SHOW);
    SetForegroundWindow(window);
    SetFocus(window);
}

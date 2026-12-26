/* The question "Should Noted look for new versions?": a small window in the installer's colours
 * (setup.c), dark with a blue edge and the choices as cards. */
#include <windows.h>
#include <objidl.h>
#include <stdio.h>
#include <wchar.h>
#include "gdiplus_c_shim.h"
#include "i18n.h"
#include "update_ui.h"

#define ASK_CLASS L"NotedUpdateQuestion"
#define WIN_W 420
#define WIN_H 352
#define EDGE_H 5 /* the blue line along the top */
#define RIGHT_X 22
#define RIGHT_W 376
#define CARD_Y 140
#define CARD_H 60
#define CARD_STEP 68

#define ARGBC(a, r, g, b) ((DWORD)(((DWORD)(a) << 24) | ((DWORD)(r) << 16) | ((DWORD)(g) << 8) | (DWORD)(b)))
#define C_BACK RGB(22, 25, 39)
#define C_TEXT RGB(234, 238, 250)
#define C_MUTED RGB(138, 148, 178)
#define C_ACCENT RGB(66, 150, 255)

#define HIT_CLOSE 100 /* the cards are hit as the mode they stand for */

typedef struct {
    int modes[3], count;
    int hot, press, focus; /* focus: the card the keyboard is on */
    int chosen, scale;
    BOOL done;
} Ask;

static int S(const Ask *ask, int value) { return value * ask->scale / 100; }

static void Label(const Ask *ask, HDC dc, const WCHAR *text, int x, int y, int w, int h, int px, int weight,
                  COLORREF color, UINT flags)
{
    HFONT font = CreateFontW(-S(ask, px), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    RECT r = { S(ask, x), S(ask, y), S(ask, x + w), S(ask, y + h) };
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    HGDIOBJ old = SelectObject(dc, font);
    DrawTextW(dc, text, -1, &r, flags | DT_NOPREFIX);
    SelectObject(dc, old);
    DeleteObject(font);
}

static GpPath *RoundPath(int x, int y, int w, int h, int r)
{
    GpPath *path = NULL;
    if (GdipCreatePath(FillModeAlternate, &path) != Ok || !path) return NULL;
    int d = r * 2;
    GdipAddPathArcI(path, x, y, d, d, 180, 90);
    GdipAddPathArcI(path, x + w - d, y, d, d, 270, 90);
    GdipAddPathArcI(path, x + w - d, y + h - d, d, d, 0, 90);
    GdipAddPathArcI(path, x, y + h - d, d, d, 90, 90);
    GdipClosePathFigure(path);
    return path;
}

static void Card(GpGraphics *g, int x, int y, int w, int h, int r, DWORD fill, DWORD edge, float width)
{
    GpPath *path = RoundPath(x, y, w, h, r);
    GpSolidFill *brush = NULL;
    GpPen *pen = NULL;
    if (path && GdipCreateSolidFill(fill, &brush) == Ok) GdipFillPath(g, (GpBrush *)brush, path);
    if (path && GdipCreatePen1(edge, width, UnitPixel, &pen) == Ok) GdipDrawPath(g, pen, path);
    if (pen) GdipDeletePen(pen);
    if (brush) GdipDeleteBrush((GpBrush *)brush);
    if (path) GdipDeletePath(path);
}

static void PaintEdge(const Ask *ask, GpGraphics *g)
{
    GpRect rect = { 0, 0, S(ask, WIN_W), S(ask, EDGE_H) };
    GpLineGradient *brush = NULL;
    if (GdipCreateLineBrushFromRectI(&rect, ARGBC(255, 12, 36, 120), ARGBC(255, 44, 142, 246), 0, 0, &brush) == Ok) {
        GdipFillRectangleI(g, (GpBrush *)brush, 0, 0, rect.Width, rect.Height);
        GdipDeleteBrush((GpBrush *)brush);
    }
}

static void PaintChoices(const Ask *ask, HDC dc, GpGraphics *g)
{
    WCHAR heading[40];
    wcsncpy_s(heading, _countof(heading), Tr(L"Updates"), _TRUNCATE);
    CharUpperW(heading);
    Label(ask, dc, heading, RIGHT_X, 22, RIGHT_W, 16, 11, FW_SEMIBOLD, C_ACCENT, DT_LEFT | DT_SINGLELINE);
    Label(ask, dc, Tr(L"Should Noted look for new versions?"), RIGHT_X, 42, RIGHT_W, 48, 17, FW_SEMIBOLD, C_TEXT,
          DT_LEFT | DT_WORDBREAK);
    Label(ask, dc, Tr(L"Checking once a day contacts GitHub. None of your notes are sent. "
                      L"You can change this in Settings."),
          RIGHT_X, 92, RIGHT_W, 40, 12, FW_NORMAL, C_MUTED, DT_LEFT | DT_WORDBREAK);
    for (int i = 0; i < ask->count; ++i) {
        int mode = ask->modes[i], y = CARD_Y + i * CARD_STEP;
        BOOL hot = ask->hot == mode, on = ask->focus == i;
        Card(g, S(ask, RIGHT_X), S(ask, y), S(ask, RIGHT_W), S(ask, CARD_H), S(ask, 11),
             hot ? ARGBC(255, 41, 49, 78) : ARGBC(255, 31, 35, 54),
             hot || on ? ARGBC(255, 66, 150, 255) : ARGBC(255, 52, 60, 88), hot || on ? 1.8f : 1.2f);
        const WCHAR *name = mode == UPDATE_MODE_AUTOMATIC ? L"Automatic"
                          : mode == UPDATE_MODE_TELL ? L"Tell me" : L"Off";
        const WCHAR *what = mode == UPDATE_MODE_AUTOMATIC
                                ? L"Download new versions and install them when you exit Noted."
                          : mode == UPDATE_MODE_TELL
                                ? L"Show a small line at the bottom when there is a new version."
                                : L"Never check.";
        Label(ask, dc, Tr(name), RIGHT_X + 16, y + 8, RIGHT_W - 32, 18, 14, FW_SEMIBOLD, C_TEXT,
              DT_LEFT | DT_SINGLELINE);
        Label(ask, dc, Tr(what), RIGHT_X + 16, y + 27, RIGHT_W - 32, 30, 11, FW_NORMAL, C_MUTED,
              DT_LEFT | DT_WORDBREAK);
    }
}

static void PaintClose(const Ask *ask, GpGraphics *g)
{
    int x = WIN_W - 38, y = 12, w = 28, h = 26;
    if (ask->hot == HIT_CLOSE) {
        Card(g, S(ask, x), S(ask, y), S(ask, w), S(ask, h), S(ask, 8), ARGBC(255, 204, 52, 64),
             ARGBC(255, 204, 52, 64), 1.0f);
    }
    GpPen *pen = NULL;
    if (GdipCreatePen1(ARGBC(255, 190, 198, 222), 1.6f, UnitPixel, &pen) == Ok) {
        int cx = S(ask, x + w / 2), cy = S(ask, y + h / 2), d = S(ask, 6);
        GdipDrawLineI(g, pen, cx - d, cy - d, cx + d, cy + d);
        GdipDrawLineI(g, pen, cx - d, cy + d, cx + d, cy - d);
        GdipDeletePen(pen);
    }
}

static void Paint(HWND window, const Ask *ask)
{
    PAINTSTRUCT ps;
    HDC screen = BeginPaint(window, &ps);
    RECT client;
    GetClientRect(window, &client);
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, client.right, client.bottom);
    HGDIOBJ old = SelectObject(dc, bitmap);
    GpGraphics *g = NULL;
    if (GdipCreateFromHDC(dc, &g) == Ok && g) {
        GdipSetSmoothingMode(g, SmoothingModeAntiAlias);
        HBRUSH back = CreateSolidBrush(C_BACK);
        FillRect(dc, &client, back);
        DeleteObject(back);
        PaintEdge(ask, g);
        PaintChoices(ask, dc, g);
        PaintClose(ask, g);
        GdipDeleteGraphics(g);
    }
    BitBlt(screen, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    EndPaint(window, &ps);
}

static int HitAt(const Ask *ask, int x, int y)
{
    POINT at = { x, y };
    RECT close = { S(ask, WIN_W - 38), S(ask, 12), S(ask, WIN_W - 10), S(ask, 38) };
    if (PtInRect(&close, at)) return HIT_CLOSE;
    for (int i = 0; i < ask->count; ++i) {
        int top = CARD_Y + i * CARD_STEP;
        RECT card = { S(ask, RIGHT_X), S(ask, top), S(ask, RIGHT_X + RIGHT_W), S(ask, top + CARD_H) };
        if (PtInRect(&card, at)) return ask->modes[i];
    }
    return 0;
}

static LRESULT CALLBACK AskProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    Ask *ask = (Ask *)GetWindowLongPtrW(window, GWLP_USERDATA);
    if (message == WM_NCCREATE) {
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW *)lparam)->lpCreateParams);
    }
    if (!ask) return DefWindowProcW(window, message, wparam, lparam);
    int x = (short)LOWORD(lparam), y = (short)HIWORD(lparam);
    switch (message) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        Paint(window, ask);
        return 0;
    case WM_NCHITTEST: {
        LRESULT result = DefWindowProcW(window, message, wparam, lparam);
        if (result != HTCLIENT) return result;
        POINT at = { x, y };
        ScreenToClient(window, &at);
        if (HitAt(ask, at.x, at.y) == HIT_CLOSE) return HTCLIENT;
        return at.y < S(ask, 40) ? HTCAPTION : HTCLIENT;
    }
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE, window, 0 };
        TrackMouseEvent(&track);
        int hot = HitAt(ask, x, y);
        if (hot != ask->hot) {
            ask->hot = hot;
            InvalidateRect(window, NULL, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        ask->hot = 0;
        InvalidateRect(window, NULL, FALSE);
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lparam) == HTCLIENT && ask->hot) {
            SetCursor(LoadCursorW(NULL, IDC_HAND));
            return TRUE;
        }
        break;
    case WM_LBUTTONDOWN:
        ask->press = HitAt(ask, x, y);
        return 0;
    case WM_LBUTTONUP: {
        int released = HitAt(ask, x, y);
        if (released && released == ask->press) {
            ask->chosen = released == HIT_CLOSE ? 0 : released;
            DestroyWindow(window);
        } else {
            ask->press = 0;
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (wparam == VK_ESCAPE) {
            DestroyWindow(window);
        } else if (wparam == VK_TAB || wparam == VK_UP || wparam == VK_DOWN) {
            BOOL back = wparam == VK_UP || (wparam == VK_TAB && (GetKeyState(VK_SHIFT) & 0x8000));
            ask->focus = ask->focus < 0 ? 0 : (ask->focus + (back ? ask->count - 1 : 1)) % ask->count;
            InvalidateRect(window, NULL, FALSE);
        } else if (wparam == VK_RETURN && ask->focus >= 0 && !(lparam & 0x40000000)) {
            ask->chosen = ask->modes[ask->focus];
            DestroyWindow(window);
        }
        return 0;
    case WM_DESTROY:
        ask->done = TRUE;
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

int UpdateAsk(HWND owner, HINSTANCE instance, BOOL installed)
{
    static BOOL registered;
    if (!registered) {
        WNDCLASSEXW cls = { sizeof(cls) };
        cls.style = CS_DROPSHADOW;
        cls.lpfnWndProc = AskProc;
        cls.hInstance = instance;
        cls.hCursor = LoadCursorW(NULL, IDC_ARROW);
        cls.lpszClassName = ASK_CLASS;
        if (!RegisterClassExW(&cls)) return 0;
        registered = TRUE;
    }
    Ask ask = { 0 };
    ask.focus = -1; /* no card is marked until a key is used: the choice is the person's */
    if (installed) ask.modes[ask.count++] = UPDATE_MODE_AUTOMATIC;
    ask.modes[ask.count++] = UPDATE_MODE_TELL;
    ask.modes[ask.count++] = UPDATE_MODE_OFF;
    HDC screen = GetDC(NULL);
    int dpi = screen ? GetDeviceCaps(screen, LOGPIXELSX) : 96;
    if (screen) ReleaseDC(NULL, screen);
    ask.scale = dpi > 0 ? dpi * 100 / 96 : 100;

    int width = S(&ask, WIN_W), height = S(&ask, WIN_H);
    RECT bounds;
    GetWindowRect(owner, &bounds);
    int x = bounds.left + ((bounds.right - bounds.left) - width) / 2;
    int y = bounds.top + ((bounds.bottom - bounds.top) - height) / 2;
    HWND window = CreateWindowExW(0, ASK_CLASS, L"Noted", WS_POPUP, x, y, width, height, owner, NULL, instance, &ask);
    if (window) {
        int rounded = 2; /* DWMWCP_ROUND: rounded corners on Windows 11 */
        HMODULE dwm = LoadLibraryExW(L"dwmapi.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (dwm) {
            typedef HRESULT(WINAPI * SetAttribute)(HWND, DWORD, LPCVOID, DWORD);
            SetAttribute set_attribute = (SetAttribute)(void *)GetProcAddress(dwm, "DwmSetWindowAttribute");
            if (set_attribute) set_attribute(window, 33, &rounded, sizeof(rounded));
            FreeLibrary(dwm);
        }
        EnableWindow(owner, FALSE);
        ShowWindow(window, SW_SHOW);
        SetFocus(window);
        MSG message;
        while (!ask.done) {
            BOOL got = GetMessageW(&message, NULL, 0, 0);
            if (got <= 0) {
                if (!got) PostQuitMessage((int)message.wParam);
                break;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (IsWindow(owner)) {
            EnableWindow(owner, TRUE);
            SetForegroundWindow(owner);
        }
    }
    return ask.chosen;
}

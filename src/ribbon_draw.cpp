/* Direct2D/DirectWrite drawing for the manager ribbon, with a GDI fallback.
 * C++ only because the Direct2D headers have no C interface; everything is
 * exported with C linkage through ribbon_draw.h. */
#include "ribbon_draw.h"

#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <math.h>
#include <wchar.h>
#include "i18n.h"

namespace {

ID2D1Factory *g_factory;
IDWriteFactory *g_dwrite;
ID2D1DCRenderTarget *g_target;
ID2D1SolidColorBrush *g_brush;
bool g_factories_tried;
bool g_drawing;
HDC g_dc;

struct FormatEntry {
    wchar_t family[40];
    float size;
    int weight;
    IDWriteTextFormat *format;
};
FormatEntry g_formats[24];
int g_format_count;

/* Icons that are pictures inside the program ("@500" in the ribbon table). */
ID2D1Bitmap *g_icons[8];
int g_icon_ids[8];
int g_icon_count;

template <class T> void SafeRelease(T *&object)
{
    if (object) {
        object->Release();
        object = nullptr;
    }
}

D2D1_COLOR_F ToColor(COLORREF color, float alpha = 1.0f)
{
    return D2D1::ColorF(GetRValue(color) / 255.0f, GetGValue(color) / 255.0f,
                        GetBValue(color) / 255.0f, alpha);
}

D2D1_RECT_F ToRect(const RECT *rect)
{
    return D2D1::RectF((float)rect->left, (float)rect->top, (float)rect->right,
                       (float)rect->bottom);
}

bool EnsureFactories()
{
    if (g_factory && g_dwrite) return true;
    if (g_factories_tried) return false;
    g_factories_tried = true;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &g_factory))) {
        return false;
    }
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,
                                   __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown **>(&g_dwrite)))) {
        SafeRelease(g_factory);
        return false;
    }
    return true;
}

bool EnsureTarget()
{
    if (g_target && g_brush) return true;
    if (!EnsureFactories()) return false;
    D2D1_RENDER_TARGET_PROPERTIES properties = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE),
        96.0f, 96.0f);
    if (FAILED(g_factory->CreateDCRenderTarget(&properties, &g_target))) {
        return false;
    }
    if (FAILED(g_target->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0), &g_brush))) {
        SafeRelease(g_target);
        return false;
    }
    return true;
}

void ReleaseIcons()
{
    for (int i = 0; i < g_icon_count; ++i) SafeRelease(g_icons[i]);
    g_icon_count = 0;
}

ID2D1Bitmap *IconBitmap(int id)
{
    for (int i = 0; i < g_icon_count; ++i) {
        if (g_icon_ids[i] == id) return g_icons[i];
    }
    if (!g_target || g_icon_count >= 8) return nullptr;
    HRSRC found = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
    HGLOBAL loaded = found ? LoadResource(nullptr, found) : nullptr;
    const void *data = loaded ? LockResource(loaded) : nullptr;
    DWORD size = found ? SizeofResource(nullptr, found) : 0;
    if (!data || !size) return nullptr;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IWICImagingFactory *wic = nullptr;
    IWICStream *stream = nullptr;
    IWICBitmapDecoder *decoder = nullptr;
    IWICBitmapFrameDecode *frame = nullptr;
    IWICFormatConverter *converter = nullptr;
    ID2D1Bitmap *bitmap = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(&wic))) &&
        SUCCEEDED(wic->CreateStream(&stream)) &&
        SUCCEEDED(stream->InitializeFromMemory(static_cast<BYTE *>(const_cast<void *>(data)), size)) &&
        SUCCEEDED(wic->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnLoad, &decoder)) &&
        SUCCEEDED(decoder->GetFrame(0, &frame)) &&
        SUCCEEDED(wic->CreateFormatConverter(&converter)) &&
        SUCCEEDED(converter->Initialize(frame, GUID_WICPixelFormat32bppPBGRA,
                                        WICBitmapDitherTypeNone, nullptr, 0.0,
                                        WICBitmapPaletteTypeCustom))) {
        g_target->CreateBitmapFromWicBitmap(converter, nullptr, &bitmap);
    }
    SafeRelease(converter);
    SafeRelease(frame);
    SafeRelease(decoder);
    SafeRelease(stream);
    SafeRelease(wic);
    if (bitmap) {
        g_icon_ids[g_icon_count] = id;
        g_icons[g_icon_count++] = bitmap;
    }
    return bitmap;
}

void ReleaseFormats()
{
    for (int i = 0; i < g_format_count; ++i) SafeRelease(g_formats[i].format);
    g_format_count = 0;
}

IDWriteTextFormat *GetFormat(const wchar_t *family, float size, int weight)
{
    if (!EnsureFactories()) return nullptr;
    for (int i = 0; i < g_format_count; ++i) {
        if (g_formats[i].size == size && g_formats[i].weight == weight &&
            wcscmp(g_formats[i].family, family) == 0) {
            return g_formats[i].format;
        }
    }
    if (g_format_count == (int)(sizeof(g_formats) / sizeof(g_formats[0]))) {
        ReleaseFormats();
    }
    IDWriteTextFormat *format = nullptr;
    if (FAILED(g_dwrite->CreateTextFormat(
            family, nullptr, (DWRITE_FONT_WEIGHT)weight, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", &format))) {
        return nullptr;
    }
    format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    DWRITE_TRIMMING trimming = { DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
    IDWriteInlineObject *ellipsis = nullptr;
    if (SUCCEEDED(g_dwrite->CreateEllipsisTrimmingSign(format, &ellipsis))) {
        format->SetTrimming(&trimming, ellipsis);
        SafeRelease(ellipsis);
    }
    FormatEntry &entry = g_formats[g_format_count++];
    wcsncpy_s(entry.family, family, _TRUNCATE);
    entry.size = size;
    entry.weight = weight;
    entry.format = format;
    return format;
}

HFONT CreateGdiFont(const wchar_t *family, float size, int weight)
{
    return CreateFontW(-(int)(size + 0.5f), 0, 0, 0, weight, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, family);
}

void GdiText(const wchar_t *text, const RECT *rect, const wchar_t *family,
             float size, int weight, COLORREF color, UINT align)
{
    if (!g_dc) return;
    HFONT font = CreateGdiFont(family, size, weight);
    HGDIOBJ old = SelectObject(g_dc, font);
    SetBkMode(g_dc, TRANSPARENT);
    SetTextColor(g_dc, color);
    RECT area = *rect;
    DrawTextW(g_dc, text, -1, &area,
              DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX | align);
    SelectObject(g_dc, old);
    DeleteObject(font);
}

} // namespace

extern "C" void RdBegin(HDC dc, int width, int height)
{
    g_dc = dc;
    g_drawing = false;
    if (!EnsureTarget()) return;
    RECT area = { 0, 0, width, height };
    if (FAILED(g_target->BindDC(dc, &area))) return;
    g_target->BeginDraw();
    g_target->SetTransform(D2D1::Matrix3x2F::Identity());
    g_target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
    g_drawing = true;
}

extern "C" void RdEnd(void)
{
    if (g_drawing) {
        HRESULT result = g_target->EndDraw();
        if (result == D2DERR_RECREATE_TARGET) {
            ReleaseIcons();
            SafeRelease(g_brush);
            SafeRelease(g_target);
        }
    }
    g_drawing = false;
    g_dc = nullptr;
}

extern "C" void RdFillRect(const RECT *rect, COLORREF color)
{
    if (g_drawing) {
        g_brush->SetColor(ToColor(color));
        g_target->FillRectangle(ToRect(rect), g_brush);
        return;
    }
    if (!g_dc) return;
    COLORREF previous = SetDCBrushColor(g_dc, color);
    FillRect(g_dc, rect, (HBRUSH)GetStockObject(DC_BRUSH));
    SetDCBrushColor(g_dc, previous);
}

extern "C" void RdFillRound(const RECT *rect, float radius, COLORREF color)
{
    if (g_drawing) {
        g_brush->SetColor(ToColor(color));
        g_target->FillRoundedRectangle(
            D2D1::RoundedRect(ToRect(rect), radius, radius), g_brush);
        return;
    }
    if (!g_dc) return;
    HGDIOBJ old_pen = SelectObject(g_dc, GetStockObject(DC_PEN));
    HGDIOBJ old_brush = SelectObject(g_dc, GetStockObject(DC_BRUSH));
    SetDCPenColor(g_dc, color);
    SetDCBrushColor(g_dc, color);
    int diameter = (int)(radius * 2);
    RoundRect(g_dc, rect->left, rect->top, rect->right, rect->bottom, diameter,
              diameter);
    SelectObject(g_dc, old_pen);
    SelectObject(g_dc, old_brush);
}

extern "C" void RdStrokeRound(const RECT *rect, float radius, COLORREF color,
                              float width)
{
    if (g_drawing) {
        D2D1_RECT_F area = ToRect(rect);
        float inset = width / 2.0f;
        area.left += inset;
        area.top += inset;
        area.right -= inset;
        area.bottom -= inset;
        g_brush->SetColor(ToColor(color));
        g_target->DrawRoundedRectangle(D2D1::RoundedRect(area, radius, radius),
                                       g_brush, width);
        return;
    }
    if (!g_dc) return;
    HGDIOBJ old_pen = SelectObject(g_dc, GetStockObject(DC_PEN));
    HGDIOBJ old_brush = SelectObject(g_dc, GetStockObject(NULL_BRUSH));
    SetDCPenColor(g_dc, color);
    int diameter = (int)(radius * 2);
    RoundRect(g_dc, rect->left, rect->top, rect->right, rect->bottom, diameter,
              diameter);
    SelectObject(g_dc, old_pen);
    SelectObject(g_dc, old_brush);
}

extern "C" void RdLine(int x1, int y1, int x2, int y2, COLORREF color, float width)
{
    if (g_drawing) {
        float offset = fmodf(width, 2.0f) != 0.0f ? 0.5f : 0.0f;
        g_brush->SetColor(ToColor(color));
        g_target->DrawLine(D2D1::Point2F(x1 + offset, y1 + offset),
                           D2D1::Point2F(x2 + offset, y2 + offset), g_brush,
                           width);
        return;
    }
    if (!g_dc) return;
    HPEN pen = CreatePen(PS_SOLID, (int)width, color);
    HGDIOBJ old = SelectObject(g_dc, pen);
    MoveToEx(g_dc, x1, y1, nullptr);
    LineTo(g_dc, x2, y2);
    SelectObject(g_dc, old);
    DeleteObject(pen);
}

extern "C" void RdText(const wchar_t *english, const RECT *rect, const wchar_t *family,
                       float size, int weight, COLORREF color, int align)
{
    const wchar_t *text = Tr(english);
    if (!text || !*text) return;
    if (g_drawing) {
        IDWriteTextFormat *format = GetFormat(family, size, weight);
        if (format) {
            format->SetTextAlignment(align == RD_ALIGN_CENTER
                                         ? DWRITE_TEXT_ALIGNMENT_CENTER
                                     : align == RD_ALIGN_RIGHT
                                         ? DWRITE_TEXT_ALIGNMENT_TRAILING
                                         : DWRITE_TEXT_ALIGNMENT_LEADING);
            g_brush->SetColor(ToColor(color));
            g_target->DrawText(text, (UINT32)wcslen(text), format, ToRect(rect),
                               g_brush,
                               D2D1_DRAW_TEXT_OPTIONS_CLIP |
                                   D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
            return;
        }
    }
    GdiText(text, rect, family, size, weight, color,
            align == RD_ALIGN_CENTER ? DT_CENTER
            : align == RD_ALIGN_RIGHT ? DT_RIGHT : DT_LEFT);
}

extern "C" void RdStyledText(const wchar_t *text, const RECT *rect,
                             const wchar_t *family, float size, int weight, int style,
                             COLORREF color, int align)
{
    if (!text || !*text) return;
    IDWriteTextFormat *format = g_drawing ? GetFormat(family, size, weight) : nullptr;
    IDWriteTextLayout *layout = nullptr;
    UINT32 length = (UINT32)wcslen(text);
    if (format &&
        SUCCEEDED(g_dwrite->CreateTextLayout(text, length, format,
                                             (float)(rect->right - rect->left),
                                             (float)(rect->bottom - rect->top),
                                             &layout))) {
        DWRITE_TEXT_RANGE all = { 0, length };
        layout->SetTextAlignment(align == RD_ALIGN_CENTER ? DWRITE_TEXT_ALIGNMENT_CENTER
                                 : align == RD_ALIGN_RIGHT ? DWRITE_TEXT_ALIGNMENT_TRAILING
                                                           : DWRITE_TEXT_ALIGNMENT_LEADING);
        if (style & RD_STYLE_ITALIC) layout->SetFontStyle(DWRITE_FONT_STYLE_ITALIC, all);
        if (style & RD_STYLE_UNDERLINE) layout->SetUnderline(TRUE, all);
        if (style & RD_STYLE_STRIKE) layout->SetStrikethrough(TRUE, all);
        g_brush->SetColor(ToColor(color));
        g_target->DrawTextLayout(D2D1::Point2F((float)rect->left, (float)rect->top),
                                 layout, g_brush, D2D1_DRAW_TEXT_OPTIONS_CLIP);
        layout->Release();
        return;
    }
    if (!g_dc) return;
    HFONT font = CreateFontW(-(int)(size + 0.5f), 0, 0, 0, weight,
                             (style & RD_STYLE_ITALIC) != 0,
                             (style & RD_STYLE_UNDERLINE) != 0,
                             (style & RD_STYLE_STRIKE) != 0, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             DEFAULT_PITCH, family);
    HGDIOBJ old = SelectObject(g_dc, font);
    SetBkMode(g_dc, TRANSPARENT);
    SetTextColor(g_dc, color);
    RECT area = *rect;
    DrawTextW(g_dc, text, -1, &area,
              DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX |
                  (align == RD_ALIGN_CENTER ? DT_CENTER
                   : align == RD_ALIGN_RIGHT ? DT_RIGHT : DT_LEFT));
    SelectObject(g_dc, old);
    DeleteObject(font);
}

extern "C" void RdEmoji(const wchar_t *emoji, const RECT *rect, float size,
                        BOOL dimmed)
{
    if (!emoji || !*emoji) return;
    if (emoji[0] == L'@') { /* "@500": a picture from the program's resources */
        if (g_drawing) {
            ID2D1Bitmap *bitmap = IconBitmap(_wtoi(emoji + 1));
            if (bitmap) {
                float side = size * 1.12f;
                float cx = (rect->left + rect->right) / 2.0f, cy = (rect->top + rect->bottom) / 2.0f;
                D2D1_RECT_F target = D2D1::RectF(cx - side / 2, cy - side / 2, cx + side / 2, cy + side / 2);
                g_target->DrawBitmap(bitmap, target, dimmed ? 0.32f : 1.0f,
                                     D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            }
        }
        return;
    }
    if (g_drawing) {
        IDWriteTextFormat *format = GetFormat(L"Segoe UI Emoji", size, 400);
        if (format) {
            format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            ID2D1Layer *layer = nullptr;
            if (dimmed && SUCCEEDED(g_target->CreateLayer(nullptr, &layer))) {
                g_target->PushLayer(
                    D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr,
                                          D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                                          D2D1::IdentityMatrix(), 0.32f),
                    layer);
            }
            g_brush->SetColor(D2D1::ColorF(0.35f, 0.35f, 0.38f));
            /* Grayscale antialiasing keeps colour glyphs free of fringes. */
            g_target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
            g_target->DrawText(emoji, (UINT32)wcslen(emoji), format, ToRect(rect),
                               g_brush, D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
            g_target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
            if (layer) {
                g_target->PopLayer();
                layer->Release();
            }
            return;
        }
    }
    GdiText(emoji, rect, L"Segoe UI Emoji", size, FW_NORMAL,
            dimmed ? RGB(170, 170, 176) : RGB(70, 70, 78), DT_CENTER);
}

extern "C" int RdMeasure(const wchar_t *english, const wchar_t *family, float size,
                         int weight)
{
    const wchar_t *text = Tr(english);
    if (!text || !*text) return 0;
    IDWriteTextFormat *format = GetFormat(family, size, weight);
    if (format) {
        IDWriteTextLayout *layout = nullptr;
        if (SUCCEEDED(g_dwrite->CreateTextLayout(text, (UINT32)wcslen(text), format,
                                                 4096.0f, 200.0f, &layout))) {
            DWRITE_TEXT_METRICS metrics;
            HRESULT result = layout->GetMetrics(&metrics);
            layout->Release();
            if (SUCCEEDED(result)) {
                return (int)ceilf(metrics.widthIncludingTrailingWhitespace);
            }
        }
    }
    HDC screen = GetDC(nullptr);
    if (!screen) return (int)(wcslen(text) * size * 0.55f);
    HFONT font = CreateGdiFont(family, size, weight);
    HGDIOBJ old = SelectObject(screen, font);
    SIZE extent = { 0, 0 };
    GetTextExtentPoint32W(screen, text, (int)wcslen(text), &extent);
    SelectObject(screen, old);
    DeleteObject(font);
    ReleaseDC(nullptr, screen);
    return extent.cx;
}

extern "C" void RdShutdown(void)
{
    ReleaseFormats();
    ReleaseIcons();
    SafeRelease(g_brush);
    SafeRelease(g_target);
    SafeRelease(g_dwrite);
    SafeRelease(g_factory);
    g_factories_tried = false;
}

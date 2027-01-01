/* Text recognition with Windows.Media.Ocr. C++ only because C++/WinRT is the short way to it. */
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ocr.h"

#ifdef _MSC_VER
#include <algorithm>
#include <combaseapi.h>
#include <mutex>
#include <regex>
#include <string>
#include <thread>
#include <vector>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Media.Ocr.h>
#include <winrt/Windows.Security.Cryptography.h>
#include <winrt/Windows.Storage.Streams.h>

using namespace winrt;
using namespace winrt::Windows::Graphics::Imaging;
using namespace winrt::Windows::Media::Ocr;
using namespace winrt::Windows::Storage::Streams;

namespace {

struct Piece {
    double x, y, width, height;
    std::wstring text;
};

OcrEngine MakeEngine()
{
    OcrEngine engine = OcrEngine::TryCreateFromUserProfileLanguages();
    if (!engine) {
        for (auto const &language : OcrEngine::AvailableRecognizerLanguages()) {
            engine = OcrEngine::TryCreateFromLanguage(language);
            if (engine) break;
        }
    }
    return engine;
}

/* The recogniser gives lines in its own order; a table comes out column by column. Put what stands side by
 * side back on one row. */
std::wstring Rows(std::vector<Piece> &pieces)
{
    std::sort(pieces.begin(), pieces.end(),
              [](Piece const &a, Piece const &b) { return a.y + a.height / 2 < b.y + b.height / 2; });
    std::wstring out;
    for (size_t first = 0; first < pieces.size();) {
        double middle = pieces[first].y + pieces[first].height / 2;
        size_t end = first + 1;
        while (end < pieces.size() && pieces[end].y + pieces[end].height / 2 - middle < pieces[first].height * 0.6) ++end;
        std::sort(pieces.begin() + first, pieces.begin() + end,
                  [](Piece const &a, Piece const &b) { return a.x < b.x; });
        if (!out.empty()) out += L"\r\n";
        for (size_t i = first; i < end; ++i) {
            if (i > first) {
                double gap = pieces[i].x - (pieces[i - 1].x + pieces[i - 1].width);
                out += gap > pieces[i].height * 1.5 ? L'\t' : L' ';
            }
            out += pieces[i].text;
        }
        first = end;
    }
    return out;
}

std::wstring Degrees(std::wstring const &text);

/* A narrow "1" is taken for a word of its own, "15:00" read as "1 5:00", and a thousands comma is left
 * behind a space; zeros after the point can come out as letters. */
std::wstring Joined(std::wstring const &text)
{
    static const std::wregex comma(L"([0-9]) (?=,[0-9]{3}([^0-9]|$))");
    static const std::wregex zeros(L"([0-9][.,])[oO]{2}\\b");
    return std::regex_replace(std::regex_replace(text, comma, L"$1"), zeros, L"$01" L"00");
}

std::wstring Recognise(const BYTE *bytes, size_t length)
{
    InMemoryRandomAccessStream stream;
    DataWriter writer(stream);
    writer.WriteBytes(array_view<const uint8_t>(bytes, bytes + length));
    writer.StoreAsync().get();
    writer.DetachStream();
    stream.Seek(0);

    BitmapDecoder decoder = BitmapDecoder::CreateAsync(stream).get();
    uint32_t width = decoder.PixelWidth(), height = decoder.PixelHeight();
    bool turned = decoder.OrientedPixelWidth() != width;
    uint32_t longest = std::max(width, height);
    if (std::min(width, height) < 12) return L"";
    /* small print is read far better when the picture is made larger first */
    double scale = std::min(3.0, std::max(1.0, 1800.0 / longest));
    scale = std::min(scale, (double)OcrEngine::MaxImageDimension() / longest);
    BitmapTransform transform;
    transform.ScaledWidth(std::max(1u, (uint32_t)(width * scale)));
    transform.ScaledHeight(std::max(1u, (uint32_t)(height * scale)));
    transform.InterpolationMode(BitmapInterpolationMode::Fant);
    PixelDataProvider data = decoder.GetPixelDataAsync(BitmapPixelFormat::Bgra8, BitmapAlphaMode::Premultiplied,
                                                       transform, ExifOrientationMode::RespectExifOrientation,
                                                       ColorManagementMode::ColorManageToSRgb).get();
    com_array<uint8_t> pixels = data.DetachPixelData();
    /* drawings are often ink on nothing: lay them on white */
    for (uint32_t i = 0; i + 3 < pixels.size(); i += 4) {
        uint8_t clear = (uint8_t)(255 - pixels[i + 3]);
        pixels[i] += clear;
        pixels[i + 1] += clear;
        pixels[i + 2] += clear;
        pixels[i + 3] = 255;
    }
    int out_width = (int)(turned ? transform.ScaledHeight() : transform.ScaledWidth());
    int out_height = (int)(turned ? transform.ScaledWidth() : transform.ScaledHeight());
    auto buffer = winrt::Windows::Security::Cryptography::CryptographicBuffer::CreateFromByteArray(
        array_view<const uint8_t>(pixels.begin(), pixels.end()));
    SoftwareBitmap bitmap = SoftwareBitmap::CreateCopyFromBuffer(buffer, BitmapPixelFormat::Bgra8, out_width,
                                                                 out_height, BitmapAlphaMode::Premultiplied);
    OcrEngine engine = MakeEngine();
    if (!engine) throw hresult_error(E_FAIL);
    OcrResult result = engine.RecognizeAsync(bitmap).get();

    std::vector<Piece> pieces;
    for (auto const &line : result.Lines()) {
        double left = 1e9, top = 1e9, right = 0, bottom = 0;
        std::wstring said(line.Text());
        double one_ends = -1; /* where a word that is only "1" ends */
        for (auto const &word : line.Words()) {
            static const std::wregex time(L"[0-9]:[0-9]{2}.*");
            std::wstring here(word.Text());
            auto box = word.BoundingRect();
            left = std::min(left, (double)box.X);
            top = std::min(top, (double)box.Y);
            right = std::max(right, (double)box.X + box.Width);
            bottom = std::max(bottom, (double)box.Y + box.Height);
            /* a real space is nearly always wider than this */
            if (one_ends >= 0 && box.X - one_ends < box.Height * 0.38 && std::regex_match(here, time)) {
                size_t at = said.find(L"1 " + here);
                while (at != std::wstring::npos && at && said[at - 1] != L' ') at = said.find(L"1 " + here, at + 1);
                if (at != std::wstring::npos) said.erase(at + 1, 1);
            }
            one_ends = here == L"1" ? box.X + box.Width : -1;
        }
        pieces.push_back({ left, top, right - left, bottom - top, Joined(said) });
    }
    return Degrees(Rows(pieces));
}

/* The small degree sign is often read as a zero, so "1850C" is 185 degrees. Only an oven-like figure, on a line
 * (or under a first line) that speaks of heat: part numbers and room codes stay as they are. */
std::wstring Degrees(std::wstring const &text)
{
    static const std::wregex figure(L"\\b([12][0-9]{2}|300)0C\\b");
    static const std::wregex heat(L"\\b(oven|bak|roast|fry|fried|grill|heat|preheat|temp|fan\\b|cook|boil|simmer|"
                                  L"degree|forno|cuoc|cottura|frigg|gradi)",
                                  std::regex_constants::ECMAScript | std::regex_constants::icase);
    bool headed = std::regex_search(text.substr(0, text.find(L'\n')), heat);
    std::wstring out;
    for (size_t at = 0; at < text.size();) {
        size_t end = text.find(L'\n', at);
        end = end == std::wstring::npos ? text.size() : end + 1;
        std::wstring line = text.substr(at, end - at);
        out += headed || std::regex_search(line, heat) ? std::regex_replace(line, figure, L"$1\u00B0C") : line;
        at = end;
    }
    return out;
}

/* The calls wait for Windows, which is not allowed on a window's own thread: they get one of their own.
 * Windows.Media.Ocr goes on working after a call returns, so the COM apartment it lives in is kept until
 * Noted closes: taking it down after each picture crashed inside Windows.Media.Ocr.dll. */
template <typename Work> void OnOwnThread(Work work)
{
    static std::once_flag kept;
    std::call_once(kept, [] {
        CO_MTA_USAGE_COOKIE cookie;
        CoIncrementMTAUsage(&cookie);
    });
    std::thread thread([&] {
        try {
            init_apartment(apartment_type::multi_threaded);
            work();
        } catch (...) {
        }
    });
    thread.join();
}
} // namespace

extern "C" BOOL OcrAvailable(void)
{
    BOOL available = FALSE;
    try {
        OnOwnThread([&] { available = MakeEngine() ? TRUE : FALSE; });
    } catch (...) {
    }
    return available;
}

extern "C" wchar_t *OcrRead(const BYTE *bytes, size_t length)
{
    wchar_t *text = nullptr;
    if (!bytes || !length || length > (64u << 20)) return nullptr;
    try {
        OnOwnThread([&] { text = _wcsdup(Recognise(bytes, length).c_str()); });
    } catch (...) {
    }
    return text;
}

#else /* other compilers: no text recognition */

extern "C" BOOL OcrAvailable(void) { return FALSE; }
extern "C" wchar_t *OcrRead(const BYTE *, size_t) { return nullptr; }

#endif

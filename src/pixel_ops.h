#ifndef NOTED_PIXEL_OPS_H
#define NOTED_PIXEL_OPS_H
/* Pixel operations shared by the picture editor and the drawing board: a picture as an array of ARGB pixels
 * with a picked area (selection) on top - pick by rectangle or by colour (smart select), mirror, turn at any
 * angle, make see-through. */
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <utility>
#include <vector>

namespace pixops {
using namespace Gdiplus;

struct Doc {
    int w = 0, h = 0;
    std::vector<uint32_t> px;       /* 0xAARRGGBB, not premultiplied */
    std::vector<unsigned char> sel; /* 1 = picked */
};

/* ---- operations ------------------------------------------------------------------------------------------ */
inline size_t Count(const Doc &d)
{
    size_t n = 0;
    for (unsigned char s : d.sel) n += s ? 1 : 0;
    return n;
}

inline void Combine(Doc &d, const std::vector<unsigned char> &picked, int mode) /* 0 replace, 1 add, 2 subtract, 3 intersect */
{
    /* the picked area holds 0..255 (255 = fully picked; a feathered edge is in between) */
    for (size_t i = 0; i < d.sel.size(); ++i) {
        unsigned char now = picked[i] ? 255 : 0;
        if (mode == 0) d.sel[i] = now;
        else if (mode == 1 && now) d.sel[i] = 255;
        else if (mode == 2 && now) d.sel[i] = 0;
        else if (mode == 3 && !now) d.sel[i] = 0;
    }
}

inline void PickRect(Doc &d, RECT r, int mode)
{
    std::vector<unsigned char> picked((size_t)d.w * d.h, 0);
    for (int y = max(r.top, 0); y < min(r.bottom, d.h); ++y)
        for (int x = max(r.left, 0); x < min(r.right, d.w); ++x) picked[(size_t)y * d.w + x] = 1;
    Combine(d, picked, mode);
}


/* ---- Smart select (the "magic wand") ------------------------------------------------------------------
 * What it does beyond comparing colours one by one:
 *  - colours are compared the way the eye does (green counts more than blue), not channel by channel;
 *  - the clicked colour is the average of a few pixels around the click, so one noisy pixel does not decide;
 *  - "ignore shading": a shaded and a lit part of the same colour count as alike (chroma, not brightness);
 *  - "keep to edges": the pick does not leak across a sharp edge even when the colours on both sides are near;
 *  - soft edges: pixels just outside the tolerance are picked partly, so the border is not jagged;
 *  - small holes (noise) inside the pick are filled and small specks outside it are dropped. */
struct SmartOptions {
    int tolerance = 20;        /* 0..100 */
    bool connected = true;     /* only the area touching the click, otherwise every similar pixel */
    bool ignore_shading = false;
    bool respect_edges = false;
    bool soft_edges = true;
    int sample = 1;            /* radius of the square of pixels averaged around the click (0 = just that pixel) */
};

/* How far apart two pixels look, 0..255. See-through counts as a difference of its own. */
inline int Perceptual(uint32_t a, uint32_t b, bool ignore_shading)
{
    int aa = (int)(a >> 24), ba = (int)(b >> 24);
    if (aa == 0 && ba == 0) return 0; /* two fully see-through pixels are the same whatever colour they hide */
    int da = abs(aa - ba);
    float ar = (float)((a >> 16) & 255), ag = (float)((a >> 8) & 255), ab = (float)(a & 255);
    float br = (float)((b >> 16) & 255), bg = (float)((b >> 8) & 255), bb = (float)(b & 255);
    if (ignore_shading) {
        float sa = ar + ag + ab + 3.0f, sb = br + bg + bb + 3.0f;
        float cr = ar / sa - br / sb, cg = ag / sa - bg / sb, cb = ab / sa - bb / sb;
        float chroma = sqrtf(cr * cr + cg * cg + cb * cb) * 2.6f * 255.0f;
        float bright = fabsf((ar + ag + ab) - (br + bg + bb)) / 3.0f * 0.35f; /* brightness still counts a little */
        return max(da, (int)max(chroma, bright));
    }
    float rm = (ar + br) / 2.0f, dr = ar - br, dg = ag - bg, db = ab - bb; /* "redmean" weighting */
    float d = sqrtf((2.0f + rm / 256.0f) * dr * dr + 4.0f * dg * dg + (2.0f + (255.0f - rm) / 256.0f) * db * db) / 3.0f;
    return max(da, (int)d);
}

inline int Distance(uint32_t a, uint32_t b) { return Perceptual(a, b, false); }

/* Fill small holes in the pick and drop small specks (not the one holding the click). */
inline void CleanMask(std::vector<unsigned char> &mask, int w, int h, int keep_x, int keep_y)
{
    size_t n = (size_t)w * h;
    size_t limit = std::max<size_t>(4, n / 20000);
    for (int pass = 0; pass < 2; ++pass) {
        bool selected_pass = pass == 0; /* 0: drop small selected specks; 1: fill small unselected holes */
        std::vector<unsigned char> seen(n, 0);
        std::vector<int> stack, area;
        for (size_t start = 0; start < n; ++start) {
            bool is_selected = mask[start] >= 128;
            if (seen[start] || is_selected != selected_pass) continue;
            area.clear();
            stack.assign(1, (int)start);
            seen[start] = 1;
            bool touches_border = false, has_seed = false;
            while (!stack.empty()) {
                int at = stack.back();
                stack.pop_back();
                area.push_back(at);
                int cx = at % w, cy = at / w;
                if (cx == 0 || cy == 0 || cx == w - 1 || cy == h - 1) touches_border = true;
                if (cx == keep_x && cy == keep_y) has_seed = true;
                const int nx[4] = { cx - 1, cx + 1, cx, cx }, ny[4] = { cy, cy, cy - 1, cy + 1 };
                for (int k = 0; k < 4; ++k) {
                    if (nx[k] < 0 || ny[k] < 0 || nx[k] >= w || ny[k] >= h) continue;
                    size_t i = (size_t)ny[k] * w + nx[k];
                    if (seen[i] || (mask[i] >= 128) != selected_pass) continue;
                    seen[i] = 1;
                    stack.push_back((int)i);
                }
            }
            if (area.size() > limit || has_seed) continue;
            if (!selected_pass && touches_border) continue; /* an unselected area open to the edge is not a hole */
            for (int at : area) mask[(size_t)at] = selected_pass ? 0 : 255;
        }
    }
}

/* Take the jaggedness out of the border: only the soft border pixels (neither fully picked nor not picked) are
 * averaged with their neighbours, so the inside stays solid and small areas are not eaten away. */
inline void SmoothMask(std::vector<unsigned char> &mask, int w, int h)
{
    if (w < 3 || h < 3) return;
    std::vector<unsigned char> out = mask;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            unsigned char m = mask[(size_t)y * w + x];
            if (m == 0 || m == 255) continue;
            int sum = 0, count = 0;
            for (int yy = max(0, y - 1); yy <= min(h - 1, y + 1); ++yy)
                for (int xx = max(0, x - 1); xx <= min(w - 1, x + 1); ++xx) {
                    sum += mask[(size_t)yy * w + xx];
                    ++count;
                }
            out[(size_t)y * w + x] = (unsigned char)(sum / count);
        }
    mask.swap(out);
}
/* The pick (0..255 per pixel) that a click at (x, y) makes. */
inline std::vector<unsigned char> SmartMask(const Doc &d, int x, int y, const SmartOptions &o)
{
    size_t n = (size_t)d.w * d.h;
    std::vector<unsigned char> mask(n, 0);
    if (x < 0 || y < 0 || x >= d.w || y >= d.h) return mask;
    uint32_t seed = d.px[(size_t)y * d.w + x];
    if (o.sample > 0 && (seed >> 24) != 0) {
        long sr = 0, sg = 0, sb = 0, count = 0;
        for (int yy = max(0, y - o.sample); yy <= min(d.h - 1, y + o.sample); ++yy)
            for (int xx = max(0, x - o.sample); xx <= min(d.w - 1, x + o.sample); ++xx) {
                uint32_t q = d.px[(size_t)yy * d.w + xx];
                if ((q >> 24) == 0) continue;
                sr += (q >> 16) & 255;
                sg += (q >> 8) & 255;
                sb += q & 255;
                ++count;
            }
        if (count) seed = (seed & 0xFF000000u) | ((uint32_t)(sr / count) << 16) | ((uint32_t)(sg / count) << 8) | (uint32_t)(sb / count);
    }
    int limit = o.tolerance * 255 / 100;
    int band = o.soft_edges ? max(3, limit / 4) : 0;
    int edge = max(14, limit / 3);
    auto value_of = [&](int dd) -> unsigned char {
        if (dd <= limit) return 255;
        if (dd < limit + band) return (unsigned char)(255 * (limit + band - dd) / (band + 1));
        return 0;
    };
    if (!o.connected) {
        for (size_t i = 0; i < n; ++i) mask[i] = value_of(Perceptual(d.px[i], seed, o.ignore_shading));
    } else {
        std::vector<unsigned char> seen(n, 0); /* 1 partly picked, 2 fully picked */
        std::vector<int> stack;
        size_t start = (size_t)y * d.w + x;
        mask[start] = 255;
        seen[start] = 2;
        stack.push_back((int)start);
        while (!stack.empty()) {
            int at = stack.back();
            stack.pop_back();
            int cx = at % d.w, cy = at / d.w;
            const int nx[4] = { cx - 1, cx + 1, cx, cx }, ny[4] = { cy, cy, cy - 1, cy + 1 };
            for (int k = 0; k < 4; ++k) {
                if (nx[k] < 0 || ny[k] < 0 || nx[k] >= d.w || ny[k] >= d.h) continue;
                size_t i = (size_t)ny[k] * d.w + nx[k];
                if (seen[i] == 2) continue;
                if (o.respect_edges && Perceptual(d.px[at], d.px[i], false) > edge) continue; /* a sharp edge: stop */
                int dd = Perceptual(d.px[i], seed, o.ignore_shading);
                if (dd <= limit) {
                    seen[i] = 2;
                    mask[i] = 255;
                    stack.push_back((int)i);
                } else if (dd < limit + band && !seen[i]) {
                    seen[i] = 1;
                    mask[i] = value_of(dd); /* a soft border pixel: picked partly, the pick does not spread from it */
                }
            }
        }
    }
    if (o.soft_edges) SmoothMask(mask, d.w, d.h);
    CleanMask(mask, d.w, d.h, x, y);
    return mask;
}

/* Put `mask` together with the pick `before`: 0 replace, 1 add, 2 take away, 3 keep only the overlap. */
inline void CombineSoft(Doc &d, const std::vector<unsigned char> &before, const std::vector<unsigned char> &mask, int mode)
{
    for (size_t i = 0; i < d.sel.size(); ++i) {
        unsigned b = before[i], m = mask[i];
        unsigned v = mode == 0 ? m : mode == 1 ? max(b, m) : mode == 2 ? b * (255 - m) / 255 : min(b, m);
        d.sel[i] = (unsigned char)v;
    }
}

inline void SmartPick(Doc &d, int x, int y, const SmartOptions &o, int mode)
{
    std::vector<unsigned char> before = d.sel;
    CombineSoft(d, before, SmartMask(d, x, y, o), mode);
}

/* The simple call (used by the picture editor window): default options, a plain tolerance and "connected". */
inline void PickColour(Doc &d, int x, int y, int tolerance, bool connected, int mode)
{
    SmartOptions o;
    o.tolerance = tolerance;
    o.connected = connected;
    SmartPick(d, x, y, o, mode);
}

inline void Invert(Doc &d)
{
    for (auto &s : d.sel) s = (unsigned char)(255 - s);
}

inline void MirrorAll(Doc &d, bool horizontal)
{
    for (int y = 0; y < d.h; ++y) {
        for (int x = 0; x < d.w; ++x) {
            int mx = horizontal ? d.w - 1 - x : x, my = horizontal ? y : d.h - 1 - y;
            size_t a = (size_t)y * d.w + x, b = (size_t)my * d.w + mx;
            if (a < b) {
                std::swap(d.px[a], d.px[b]);
                std::swap(d.sel[a], d.sel[b]);
            }
        }
    }
}

/* The picked pixels, turned into their mirror image inside the box that holds them (left-right or
 * top-bottom). Pixels that were not picked stay as they are; where the mirrored area lands, it replaces them. */
/* Alpha-over for non-premultiplied ARGB pixels. */
inline uint32_t Over(uint32_t dst, uint32_t src)
{
    unsigned sa = src >> 24;
    if (sa == 0) return dst;
    if (sa == 255) return src;
    unsigned da = dst >> 24;
    float s = sa / 255.0f, d = da / 255.0f;
    float o = s + d * (1.0f - s);
    if (o <= 0.0f) return 0;
    uint32_t out = (uint32_t)(o * 255.0f + 0.5f) << 24;
    for (int shift = 16; shift >= 0; shift -= 8) {
        float sc = (float)((src >> shift) & 255), dc = (float)((dst >> shift) & 255);
        float c = (sc * s + dc * d * (1.0f - s)) / o; /* never above the larger of the two: no overflow into the next channel */
        int v = (int)(c + 0.5f);
        out |= (uint32_t)(v < 0 ? 0 : v > 255 ? 255 : v) << shift;
    }
    return out;
}

/* Take the picked area out: `layer` holds it (its see-through-ness following how strongly it is picked) and `base`
 * is the picture with the area removed to the same degree. */
inline void Lift(const Doc &d, std::vector<uint32_t> &layer, std::vector<uint32_t> &base)
{
    layer.assign(d.px.size(), 0);
    base = d.px;
    for (size_t i = 0; i < d.px.size(); ++i) {
        unsigned s = d.sel[i];
        if (!s) continue;
        uint32_t p = d.px[i];
        unsigned a = p >> 24;
        layer[i] = ((a * s / 255) << 24) | (p & 0xFFFFFFu);
        base[i] = ((a * (255 - s) / 255) << 24) | (p & 0xFFFFFFu);
    }
}

/* Put the lifted area back, moved by (dx, dy). The picked area moves with it. */
inline void DropShifted(Doc &d, const std::vector<uint32_t> &layer, const std::vector<uint32_t> &base, int dx, int dy)
{
    std::vector<unsigned char> old = d.sel;
    d.px = base;
    d.sel.assign(d.px.size(), 0);
    for (int y = 0; y < d.h; ++y)
        for (int x = 0; x < d.w; ++x) {
            size_t i = (size_t)y * d.w + x;
            if (!old[i]) continue;
            int tx = x + dx, ty = y + dy;
            if (tx < 0 || ty < 0 || tx >= d.w || ty >= d.h) continue;
            size_t t = (size_t)ty * d.w + tx;
            d.px[t] = Over(d.px[t], layer[i]);
            d.sel[t] = max(d.sel[t], old[i]);
        }
}

/* The picked pixels, turned into their mirror image inside the box that holds them (left-right or
 * top-bottom). What was not picked stays; where the mirrored area lands, it goes over it. */
inline bool MirrorSelection(Doc &d, bool horizontal)
{
    int x0 = d.w, y0 = d.h, x1 = -1, y1 = -1;
    for (int y = 0; y < d.h; ++y)
        for (int x = 0; x < d.w; ++x)
            if (d.sel[(size_t)y * d.w + x]) {
                x0 = min(x0, x); y0 = min(y0, y); x1 = max(x1, x); y1 = max(y1, y);
            }
    if (x1 < 0) return false;
    std::vector<uint32_t> layer, base;
    Lift(d, layer, base);
    std::vector<unsigned char> old = d.sel;
    d.px = base;
    d.sel.assign(d.px.size(), 0);
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            size_t i = (size_t)y * d.w + x;
            if (!old[i]) continue;
            int tx = horizontal ? x0 + x1 - x : x, ty = horizontal ? y : y0 + y1 - y;
            size_t t = (size_t)ty * d.w + tx;
            d.px[t] = Over(d.px[t], layer[i]);
            d.sel[t] = max(d.sel[t], old[i]);
        }
    return true;
}

inline bool EraseSelection(Doc &d)
{
    bool any = false;
    for (size_t i = 0; i < d.px.size(); ++i)
        if (d.sel[i]) {
            unsigned a = (d.px[i] >> 24) * (255 - d.sel[i]) / 255; /* a feathered edge fades out */
            d.px[i] = (a << 24) | (d.px[i] & 0xFFFFFFu);
            any = true;
        }
    return any;
}

/* A soft edge: the picked area is blurred by about `radius` pixels, so what is done to it fades out. */
inline void BlurLine(std::vector<int> &line, int n, int r)
{
    std::vector<int> out(n);
    long sum = 0;
    int count = 0;
    for (int i = 0; i <= min(r, n - 1); ++i) { sum += line[i]; ++count; }
    for (int i = 0; i < n; ++i) {
        out[i] = (int)(sum / count);
        int add = i + r + 1, drop = i - r;
        if (add < n) { sum += line[add]; ++count; }
        if (drop >= 0) { sum -= line[drop]; --count; }
    }
    line = out;
}

inline void Feather(Doc &d, int radius)
{
    if (radius < 1) return;
    std::vector<int> row(d.w), col(d.h);
    for (int pass = 0; pass < 2; ++pass) {
        for (int y = 0; y < d.h; ++y) {
            for (int x = 0; x < d.w; ++x) row[x] = d.sel[(size_t)y * d.w + x];
            BlurLine(row, d.w, radius);
            for (int x = 0; x < d.w; ++x) d.sel[(size_t)y * d.w + x] = (unsigned char)row[x];
        }
        for (int x = 0; x < d.w; ++x) {
            for (int y = 0; y < d.h; ++y) col[y] = d.sel[(size_t)y * d.w + x];
            BlurLine(col, d.h, radius);
            for (int y = 0; y < d.h; ++y) d.sel[(size_t)y * d.w + x] = (unsigned char)col[y];
        }
    }
}

/* Pick the inside of a freehand outline (points in picture coordinates). */
inline void PickPolygon(Doc &d, const std::vector<POINT> &outline, int mode)
{
    if (outline.size() < 3 || d.w < 1 || d.h < 1) return;
    std::vector<Point> points;
    for (const POINT &p : outline) points.push_back(Point(p.x, p.y));
    Bitmap mask(d.w, d.h, PixelFormat32bppARGB);
    {
        Graphics g(&mask);
        g.SetSmoothingMode(SmoothingModeNone);
        g.Clear(Color(0, 0, 0, 0));
        SolidBrush white(Color(255, 255, 255, 255));
        g.FillPolygon(&white, points.data(), (INT)points.size());
    }
    BitmapData data;
    Rect all(0, 0, d.w, d.h);
    if (mask.LockBits(&all, ImageLockModeRead, PixelFormat32bppARGB, &data) != Ok) return;
    std::vector<unsigned char> picked((size_t)d.w * d.h, 0);
    for (int y = 0; y < d.h; ++y) {
        const uint32_t *row = (const uint32_t *)((char *)data.Scan0 + (size_t)y * data.Stride);
        for (int x = 0; x < d.w; ++x) picked[(size_t)y * d.w + x] = (row[x] >> 24) ? 1 : 0;
    }
    mask.UnlockBits(&data);
    Combine(d, picked, mode);
}

/* Turn the whole picture by any angle (degrees clockwise). The corners it uncovers are see-through. */
inline bool Rotate(Doc &d, double degrees)
{
    {
        /* a quarter, half or three-quarter turn moves pixels without resampling: nothing gets soft or lost */
        double q = degrees / 90.0;
        if (fabs(q - floor(q + 0.5)) < 1e-9) {
            int n = (int)(((long long)floor(q + 0.5) % 4 + 4) % 4);
            if (n == 0) {
                d.sel.assign(d.px.size(), 0);
                return true;
            }
            int nw = n == 2 ? d.w : d.h, nh = n == 2 ? d.h : d.w;
            std::vector<uint32_t> out((size_t)nw * nh);
            for (int y = 0; y < d.h; ++y)
                for (int x = 0; x < d.w; ++x) {
                    int nx = n == 1 ? d.h - 1 - y : n == 2 ? d.w - 1 - x : y;
                    int ny = n == 1 ? x : n == 2 ? d.h - 1 - y : d.w - 1 - x;
                    out[(size_t)ny * nw + nx] = d.px[(size_t)y * d.w + x];
                }
            d.w = nw;
            d.h = nh;
            d.px.swap(out);
            d.sel.assign((size_t)nw * nh, 0);
            return true;
        }
    }
    double a = degrees * 3.14159265358979323846 / 180.0;
    double c = fabs(cos(a)), s = fabs(sin(a));
    /* (minus a hair: a quarter turn must not gain a row of see-through pixels from rounding) */
    int nw = (int)ceil(d.w * c + d.h * s - 1e-6), nh = (int)ceil(d.w * s + d.h * c - 1e-6);
    if (nw < 1 || nh < 1 || nw > 8000 || nh > 8000) return false;
    Bitmap source(d.w, d.h, d.w * 4, PixelFormat32bppARGB, (BYTE *)d.px.data());
    Bitmap target(nw, nh, PixelFormat32bppARGB);
    {
        Graphics g(&target);
        g.Clear(Color(0, 0, 0, 0));
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        g.SetCompositingMode(CompositingModeSourceOver);
        g.TranslateTransform(nw / 2.0f, nh / 2.0f);
        g.RotateTransform((REAL)degrees);
        g.DrawImage(&source, -d.w / 2.0f, -d.h / 2.0f, (REAL)d.w, (REAL)d.h);
    }
    BitmapData data;
    Rect all(0, 0, nw, nh);
    if (target.LockBits(&all, ImageLockModeRead, PixelFormat32bppARGB, &data) != Ok) return false;
    d.w = nw;
    d.h = nh;
    d.px.assign((size_t)nw * nh, 0);
    for (int y = 0; y < nh; ++y) memcpy(&d.px[(size_t)y * nw], (char *)data.Scan0 + (size_t)y * data.Stride, (size_t)nw * 4);
    target.UnlockBits(&data);
    d.sel.assign((size_t)nw * nh, 0);
    return true;
}

} // namespace pixops
#endif

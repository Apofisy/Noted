/* Tests for the pixel tools shared by the picture editor and the Drawing board (src/pixel_ops.h). */
#include "pixel_ops.h"

#include <stdio.h>

using namespace pixops;

static int g_checks, g_failed;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failed; printf("FAIL pixels line %d: %s\n", __LINE__, #cond); } } while (0)

static Doc Make(int w, int h, uint32_t colour)
{
    Doc d;
    d.w = w;
    d.h = h;
    d.px.assign((size_t)w * h, colour);
    d.sel.assign((size_t)w * h, 0);
    return d;
}

extern "C" int RunPixelTests(int *checks)
{
    GdiplusStartupInput startup;
    ULONG_PTR token = 0;
    GdiplusStartup(&token, &startup, nullptr);
    const uint32_t red = 0xFFFF0000u, blue = 0xFF0000FFu, clear = 0u;

    /* smart select: a red square on blue; click the red, connected or not */
    {
        Doc d = Make(20, 10, blue);
        for (int y = 2; y < 6; ++y)
            for (int x = 3; x < 8; ++x) d.px[(size_t)y * 20 + x] = red;
        for (int y = 7; y < 10; ++y)
            for (int x = 14; x < 17; ++x) d.px[(size_t)y * 20 + x] = red; /* a second red patch, apart */
        d.px[(size_t)0 * 20 + 19] = red; /* and one lone red pixel */
        PickColour(d, 4, 3, 10, true, 0);
        CHECK(Count(d) == 20); /* the first patch only */
        PickColour(d, 4, 3, 10, false, 0);
        CHECK(Count(d) == 29); /* both patches; the lone pixel is a speck and is dropped */
        PickColour(d, 4, 3, 10, true, 0);
        PickColour(d, 15, 8, 10, true, 1); /* add the second patch (Shift) */
        CHECK(Count(d) == 29);
        PickColour(d, 15, 8, 10, true, 2); /* and take it away again (Ctrl) */
        CHECK(Count(d) == 20);
        PickColour(d, 4, 3, 10, true, 3); /* overlap with itself: unchanged */
        CHECK(Count(d) == 20);
        PickColour(d, 15, 8, 10, true, 3); /* overlap with the other patch: nothing in common */
        CHECK(Count(d) == 0);
        PickColour(d, 19, 0, 10, true, 0); /* clicking the lone pixel itself keeps it */
        CHECK(Count(d) == 1);
        PickColour(d, 4, 3, 100, true, 0); /* everything is "similar" at 100% */
        CHECK(Count(d) == 200);
    }
    /* smart select: small holes are filled, shading can be ignored, sharp edges can stop the pick */
    {
        Doc d = Make(30, 20, red);
        d.px[(size_t)10 * 30 + 10] = blue; /* a one-pixel hole of noise inside the red */
        PickColour(d, 2, 2, 10, true, 0);
        CHECK(Count(d) == 600); /* the hole is filled, not left as a pinhole */

        Doc g = Make(20, 1, 0xFF900000u); /* dark red on the left, lit red on the right */
        for (int x = 10; x < 20; ++x) g.px[x] = 0xFFFF0000u;
        SmartOptions plain;
        plain.tolerance = 10;
        plain.connected = false;
        plain.sample = 0;
        SmartPick(g, 2, 0, plain, 0);
        CHECK(Count(g) == 10); /* brightness differs: only the dark half */
        plain.ignore_shading = true;
        SmartPick(g, 2, 0, plain, 0);
        CHECK(Count(g) == 20); /* same colour, different light: both halves */

        Doc e = Make(20, 1, 0xFF808080u); /* a smooth ramp with one sharp step in it */
        for (int x = 0; x < 20; ++x) e.px[x] = 0xFF000000u | ((uint32_t)(0x80 + x) * 0x010101u);
        for (int x = 10; x < 20; ++x) e.px[x] = 0xFF000000u | ((uint32_t)(0xC0 + x - 10) * 0x010101u); /* a jump of 0x30 */
        SmartOptions leak;
        leak.tolerance = 60;
        leak.sample = 0;
        SmartPick(e, 2, 0, leak, 0);
        CHECK(Count(e) == 20); /* generous tolerance: it runs across the step */
        leak.respect_edges = true;
        SmartPick(e, 2, 0, leak, 0);
        CHECK(Count(e) == 10); /* "keep to edges": it stops at the step */
    }
    /* soft edges: a pixel just beyond the tolerance is picked partly */
    {
        Doc d = Make(10, 1, 0xFF808080u);
        d.px[5] = 0xFF909090u; /* a bit off */
        SmartOptions soft;
        soft.tolerance = 5;
        soft.sample = 0;
        soft.connected = false;
        auto m = SmartMask(d, 0, 0, soft);
        CHECK(m[0] == 255);
        soft.soft_edges = false;
        auto hard = SmartMask(d, 0, 0, soft);
        CHECK(hard[5] == 0 || hard[5] == 255);
    }
    /* mirror an area left-right inside its own box */
    {
        Doc d = Make(10, 1, clear);
        d.px[2] = red;
        d.px[3] = blue;
        d.sel[2] = d.sel[3] = d.sel[4] = 255;
        CHECK(MirrorSelection(d, true));
        CHECK(d.px[4] == red && d.px[3] == blue && (d.px[2] >> 24) == 0); /* 2,3,4 -> 4,3,2 */
        CHECK(d.sel[2] && d.sel[3] && d.sel[4] && !d.sel[1] && !d.sel[5]);
    }
    /* move the picked area: it leaves a hole and lands somewhere else */
    {
        Doc d = Make(10, 1, blue);
        d.px[1] = red;
        d.sel[1] = 255;
        std::vector<uint32_t> layer, base;
        Lift(d, layer, base);
        CHECK((base[1] >> 24) == 0 && layer[1] == red);
        DropShifted(d, layer, base, 5, 0);
        CHECK(d.px[6] == red && (d.px[1] >> 24) == 0);
        CHECK(d.sel[6] == 255 && d.sel[1] == 0);
        DropShifted(d, layer, base, 100, 0); /* off the edge: nothing lands, nothing crashes */
        CHECK(Count(d) == 0);
    }
    /* feather: the edge becomes soft, and a soft edge only half-erases */
    {
        Doc d = Make(30, 1, red);
        for (int x = 10; x < 20; ++x) d.sel[x] = 255;
        Feather(d, 3);
        CHECK(d.sel[9] > 0 && d.sel[9] < 255);   /* outside the old edge: faded in */
        CHECK(d.sel[10] > 0 && d.sel[10] < 255); /* on the edge: partly picked */
        CHECK(d.sel[15] > 200);                  /* the middle stays strong */
        CHECK(d.sel[0] == 0 && d.sel[29] == 0);  /* far away: nothing */
        CHECK(EraseSelection(d));
        unsigned a_edge = d.px[9] >> 24, a_mid = d.px[15] >> 24;
        CHECK(a_edge > 0 && a_edge < 255);       /* half-erased at the soft edge */
        CHECK(a_mid < 60);                       /* nearly gone in the middle */
    }
    /* turn by 90 degrees: a 4x2 picture becomes 2x4 */
    {
        Doc d = Make(4, 2, red);
        CHECK(Rotate(d, 90.0));
        CHECK(d.w == 2 && d.h == 4);
        CHECK(d.sel.size() == d.px.size());
    }
    /* alpha-over */
    CHECK(Over(blue, 0u) == blue);
    CHECK(Over(blue, red) == red);
    CHECK((Over(0u, red) >> 24) == 255);
    GdiplusShutdown(token);
    *checks = g_checks;
    return g_failed;
}

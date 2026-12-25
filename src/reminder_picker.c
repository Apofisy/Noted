/* The reminder picker. One window that paints everything itself (calendar,
 * clock, chips) and answers the mouse and the keyboard. */
#include "reminder_picker.h"

#include <objbase.h>
#include <dwmapi.h>
#include <stdlib.h>
#include <math.h>
#include <stdio.h>
#include <wchar.h>
#include "i18n.h"

#ifdef _MSC_VER
#include "gdiplus_c_shim.h"
#else
#include <gdiplus/gdiplus.h>
#endif

#define PICKER_CLASS L"NotedReminderPicker"
#define CLIENT_W 720
#define CLIENT_H 548

/* Where things are (client coordinates). */
#define CAL_X 24
#define CAL_W 336
#define CAL_HEAD_Y 66
#define CAL_DAYS_Y 108
#define CAL_GRID_Y 132
#define CAL_CELL_W 48
#define CAL_CELL_H 40
#define PRESET_Y 388
#define RIGHT_X 392
#define RIGHT_W 304
#define CLOCK_CX 544
#define CLOCK_CY 226
#define CLOCK_R 92
#define REPEAT_LABEL_Y 332
#define REPEAT_Y 354
#define WEEKDAY_Y 398
#define SUMMARY_Y 454
#define BUTTON_Y 496

enum {
    HIT_NONE = 0, HIT_PREV, HIT_NEXT, HIT_HOUR, HIT_MINUTE, HIT_AM, HIT_PM, HIT_CLOCK,
    HIT_OK, HIT_CANCEL, HIT_CLEAR,
    HIT_DAY = 100,      /* + 0..41 */
    HIT_PRESET = 200,   /* + 0..3 */
    HIT_REPEAT = 300,   /* + 0..4 */
    HIT_WEEKDAY = 320   /* + 0..6 (Monday first) */
};

typedef struct {
    HWND window;
    ReminderColors c;
    WCHAR title[160];
    BOOL allow_clear;
    int result;
    BOOL done;
    int year, month, day;
    int view_year, view_month;
    int hour12, minute, pm;
    int mode; /* 0 = choosing the hour, 1 = choosing the minute */
    int kind;
    int weekdays;
    int hot;
    BOOL dragging;
    HFONT small_font, text_font, bold_font, title_font, big_font;
    FILETIME now_local;
} Picker;

static const WCHAR *kMonths[12] = { L"January", L"February", L"March", L"April", L"May", L"June",
                                    L"July", L"August", L"September", L"October", L"November",
                                    L"December" };
static const WCHAR *kShortMonths[12] = { L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun",
                                         L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec" };
static const WCHAR *kShortDays[7] = { L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat" };

/* ---- Dates ---------------------------------------------------------------- */
static int DaysInMonth(int year, int month)
{
    static const int days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (month == 2 && ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0)) return 29;
    return days[(month - 1 + 12) % 12];
}

static int DayOfWeek(int year, int month, int day) /* 0 = Sunday */
{
    SYSTEMTIME st = { 0 };
    st.wYear = (WORD)year;
    st.wMonth = (WORD)month;
    st.wDay = (WORD)day;
    FILETIME ft;
    SYSTEMTIME back;
    if (!SystemTimeToFileTime(&st, &ft) || !FileTimeToSystemTime(&ft, &back)) return 0;
    return back.wDayOfWeek;
}

static ULONGLONG Ticks(const FILETIME *ft)
{
    return ((ULONGLONG)ft->dwHighDateTime << 32) | ft->dwLowDateTime;
}

static void AddDays(int *year, int *month, int *day, int delta)
{
    SYSTEMTIME st = { 0 };
    st.wYear = (WORD)*year;
    st.wMonth = (WORD)*month;
    st.wDay = (WORD)*day;
    FILETIME ft;
    if (!SystemTimeToFileTime(&st, &ft)) return;
    ULONGLONG v = Ticks(&ft) + (ULONGLONG)((LONGLONG)delta * 86400LL * 10000000LL);
    ft.dwLowDateTime = (DWORD)(v & 0xFFFFFFFFu);
    ft.dwHighDateTime = (DWORD)(v >> 32);
    if (!FileTimeToSystemTime(&ft, &st)) return;
    *year = st.wYear;
    *month = st.wMonth;
    *day = st.wDay;
}

static int Hour24(const Picker *p)
{
    return (p->hour12 % 12) + (p->pm ? 12 : 0);
}

static ULONGLONG ChosenTicks(const Picker *p, int day_offset_year, int month, int day)
{
    SYSTEMTIME st = { 0 };
    st.wYear = (WORD)day_offset_year;
    st.wMonth = (WORD)month;
    st.wDay = (WORD)day;
    st.wHour = (WORD)Hour24(p);
    st.wMinute = (WORD)p->minute;
    FILETIME ft;
    if (!SystemTimeToFileTime(&st, &ft)) return 0;
    return Ticks(&ft);
}

/* The date the reminder will first go off on: for a weekly reminder the next
 * ticked weekday on or after the chosen date. */
static void FirstDate(const Picker *p, int *year, int *month, int *day)
{
    *year = p->year;
    *month = p->month;
    *day = p->day;
    if (p->kind == REMINDER_WEEKLY && p->weekdays) {
        for (int i = 0; i < 7; ++i) {
            if (p->weekdays & (1 << DayOfWeek(*year, *month, *day))) return;
            AddDays(year, month, day, 1);
        }
    }
}

/* The date it will really go off on first: a repeating reminder whose start has
 * already passed starts at its next turn. */
static void NextFuture(const Picker *p, int *year, int *month, int *day)
{
    FirstDate(p, year, month, day);
    if (p->kind == REMINDER_ONCE) return;
    ULONGLONG now = Ticks(&p->now_local);
    for (int guard = 0; guard < 4000 && ChosenTicks(p, *year, *month, *day) <= now; ++guard) {
        switch (p->kind) {
        case REMINDER_DAILY:
            AddDays(year, month, day, 1);
            break;
        case REMINDER_WEEKLY:
            for (int i = 0; i < 7; ++i) {
                AddDays(year, month, day, 1);
                if (!p->weekdays || (p->weekdays & (1 << DayOfWeek(*year, *month, *day)))) break;
            }
            break;
        case REMINDER_MONTHLY:
            if (++*month > 12) {
                *month = 1;
                ++*year;
            }
            *day = p->day < DaysInMonth(*year, *month) ? p->day : DaysInMonth(*year, *month);
            break;
        default: /* yearly */
            ++*year;
            *month = p->month;
            *day = p->day < DaysInMonth(*year, *month) ? p->day : DaysInMonth(*year, *month);
            break;
        }
    }
}

static BOOL TimeIsPast(const Picker *p)
{
    int y, m, d;
    FirstDate(p, &y, &m, &d);
    return ChosenTicks(p, y, m, d) <= Ticks(&p->now_local);
}

/* A one-time reminder needs a future time; a repeating one is always fine. */
static BOOL CanSet(const Picker *p)
{
    return p->kind != REMINDER_ONCE || !TimeIsPast(p);
}

static void Ordinal(int n, WCHAR *out, size_t cap)
{
    const WCHAR *suffix = (n % 100 >= 11 && n % 100 <= 13) ? L"th"
                          : n % 10 == 1 ? L"st" : n % 10 == 2 ? L"nd" : n % 10 == 3 ? L"rd" : L"th";
    swprintf_s(out, cap, L"%d%s", n, suffix);
}

static void Summary(const Picker *p, WCHAR *out, size_t cap)
{
    int y, m, d;
    NextFuture(p, &y, &m, &d);
    WCHAR when[96];
    swprintf_s(when, _countof(when), L"%s %d %s %d at %02d:%02d %s", Tr(kShortDays[DayOfWeek(y, m, d)]), d,
               Tr(kShortMonths[m - 1]), y, p->hour12, p->minute, p->pm ? L"PM" : L"AM");
    WCHAR repeat[120] = L"";
    switch (p->kind) {
    case REMINDER_DAILY:
        wcscpy_s(repeat, _countof(repeat), L"  \x00B7  every day");
        break;
    case REMINDER_WEEKLY: {
        WCHAR names[80] = L"";
        static const int order[7] = { 1, 2, 3, 4, 5, 6, 0 };
        for (int i = 0; i < 7; ++i) {
            if (p->weekdays & (1 << order[i])) {
                if (names[0]) wcscat_s(names, _countof(names), L", ");
                wcscat_s(names, _countof(names), Tr(kShortDays[order[i]]));
            }
        }
        swprintf_s(repeat, _countof(repeat), L"  \x00B7  every week on %s", names[0] ? names : L"?");
        break;
    }
    case REMINDER_MONTHLY: {
        WCHAR nth[16];
        Ordinal(p->day, nth, _countof(nth));
        swprintf_s(repeat, _countof(repeat), L"  \x00B7  every month on the %s", nth);
        break;
    }
    case REMINDER_YEARLY:
        swprintf_s(repeat, _countof(repeat), L"  \x00B7  every year on %d %s", p->day,
                   Tr(kShortMonths[p->month - 1]));
        break;
    default:
        break;
    }
    if (!CanSet(p)) {
        swprintf_s(out, cap, L"%s  \x00B7  that time has already passed", when);
    } else {
        swprintf_s(out, cap, L"%s%s", when, repeat);
    }
}

/* ---- Geometry --------------------------------------------------------------- */
static RECT Box(int x, int y, int w, int h)
{
    RECT r = { x, y, x + w, y + h };
    return r;
}

static RECT PrevRect(void) { return Box(CAL_X, CAL_HEAD_Y, 40, 34); }
static RECT NextRect(void) { return Box(CAL_X + CAL_W - 40, CAL_HEAD_Y, 40, 34); }
static RECT DayRect(int index)
{
    return Box(CAL_X + (index % 7) * CAL_CELL_W, CAL_GRID_Y + (index / 7) * CAL_CELL_H, CAL_CELL_W,
               CAL_CELL_H);
}
static RECT PresetRect(int i) { return Box(CAL_X + i * 86, PRESET_Y, 78, 32); }
static RECT HourBox(void) { return Box(RIGHT_X, 62, 84, 62); }
static RECT MinuteBox(void) { return Box(RIGHT_X + 104, 62, 84, 62); }
static RECT AmRect(void) { return Box(RIGHT_X + 208, 62, 96, 29); }
static RECT PmRect(void) { return Box(RIGHT_X + 208, 95, 96, 29); }
static RECT RepeatRect(int i) { return Box(RIGHT_X + (RIGHT_W * i) / 5, REPEAT_Y, (RIGHT_W * (i + 1)) / 5 - (RIGHT_W * i) / 5, 34); }
static RECT WeekdayRect(int i) { return Box(RIGHT_X + (RIGHT_W * i) / 7 + 4, WEEKDAY_Y, 34, 34); }
static RECT OkRect(void) { return Box(CLIENT_W - 24 - 150, BUTTON_Y, 150, 38); }
static RECT CancelRect(void) { return Box(CLIENT_W - 24 - 150 - 96, BUTTON_Y, 88, 38); }
static RECT ClearRect(void) { return Box(24, BUTTON_Y, 160, 38); }

/* The month grid starts on Monday. First cell = the Monday on or before the 1st. */
static void GridStart(const Picker *p, int *year, int *month, int *day)
{
    int dow = DayOfWeek(p->view_year, p->view_month, 1); /* 0 = Sunday */
    int back = (dow + 6) % 7;
    *year = p->view_year;
    *month = p->view_month;
    *day = 1;
    AddDays(year, month, day, -back);
}

static void ClockHandPoint(int value, int per_turn, int radius, int *x, int *y)
{
    double angle = (double)value / (double)per_turn * 6.283185307179586;
    *x = CLOCK_CX + (int)floor(sin(angle) * radius + 0.5);
    *y = CLOCK_CY - (int)floor(cos(angle) * radius + 0.5);
}

static int HitTest(const Picker *p, int x, int y)
{
    POINT pt = { x, y };
    RECT r;
    r = PrevRect();
    if (PtInRect(&r, pt)) return HIT_PREV;
    r = NextRect();
    if (PtInRect(&r, pt)) return HIT_NEXT;
    for (int i = 0; i < 42; ++i) {
        r = DayRect(i);
        if (PtInRect(&r, pt)) return HIT_DAY + i;
    }
    for (int i = 0; i < 4; ++i) {
        r = PresetRect(i);
        if (PtInRect(&r, pt)) return HIT_PRESET + i;
    }
    r = HourBox();
    if (PtInRect(&r, pt)) return HIT_HOUR;
    r = MinuteBox();
    if (PtInRect(&r, pt)) return HIT_MINUTE;
    r = AmRect();
    if (PtInRect(&r, pt)) return HIT_AM;
    r = PmRect();
    if (PtInRect(&r, pt)) return HIT_PM;
    int dx = x - CLOCK_CX, dy = y - CLOCK_CY;
    if (dx * dx + dy * dy <= (CLOCK_R + 8) * (CLOCK_R + 8)) return HIT_CLOCK;
    for (int i = 0; i < 5; ++i) {
        r = RepeatRect(i);
        if (PtInRect(&r, pt)) return HIT_REPEAT + i;
    }
    if (p->kind == REMINDER_WEEKLY) {
        for (int i = 0; i < 7; ++i) {
            r = WeekdayRect(i);
            if (PtInRect(&r, pt)) return HIT_WEEKDAY + i;
        }
    }
    r = OkRect();
    if (PtInRect(&r, pt)) return HIT_OK;
    r = CancelRect();
    if (PtInRect(&r, pt)) return HIT_CANCEL;
    if (p->allow_clear) {
        r = ClearRect();
        if (PtInRect(&r, pt)) return HIT_CLEAR;
    }
    return HIT_NONE;
}

/* ---- Drawing ---------------------------------------------------------------- */
static ARGB Argb(COLORREF c, int alpha)
{
    return ((ARGB)alpha << 24) | ((ARGB)GetRValue(c) << 16) | ((ARGB)GetGValue(c) << 8) |
           (ARGB)GetBValue(c);
}

static void FillCircle(GpGraphics *g, COLORREF color, int cx, int cy, int radius)
{
    GpSolidFill *fill = NULL;
    if (GdipCreateSolidFill(Argb(color, 255), &fill) == Ok && fill) {
        GdipFillEllipseI(g, (GpBrush *)fill, cx - radius, cy - radius, radius * 2, radius * 2);
        GdipDeleteBrush((GpBrush *)fill);
    }
}

static void RingCircle(GpGraphics *g, COLORREF color, int cx, int cy, int radius, float width)
{
    GpPen *pen = NULL;
    if (GdipCreatePen1(Argb(color, 255), width, UnitPixel, &pen) == Ok && pen) {
        GdipDrawEllipseI(g, pen, cx - radius, cy - radius, radius * 2, radius * 2);
        GdipDeletePen(pen);
    }
}

static void Line(GpGraphics *g, COLORREF color, float width, int x1, int y1, int x2, int y2)
{
    GpPen *pen = NULL;
    if (GdipCreatePen1(Argb(color, 255), width, UnitPixel, &pen) == Ok && pen) {
        GdipDrawLineI(g, pen, x1, y1, x2, y2);
        GdipDeletePen(pen);
    }
}

static void RoundBox(GpGraphics *g, COLORREF color, RECT r, int radius)
{
    POINT points[48];
    int count = 0;
    int w = r.right - r.left, h = r.bottom - r.top;
    if (radius * 2 > h) radius = h / 2;
    if (radius * 2 > w) radius = w / 2;
    const int steps = 8;
    const double pi = 3.14159265358979;
    const int centers[4][2] = { { r.right - radius, r.top + radius }, { r.right - radius, r.bottom - radius },
                                { r.left + radius, r.bottom - radius }, { r.left + radius, r.top + radius } };
    for (int corner = 0; corner < 4; ++corner) {
        for (int step = 0; step <= steps; ++step) {
            double angle = (-90.0 + 90.0 * corner + 90.0 * step / steps) * pi / 180.0;
            points[count].x = centers[corner][0] + (int)floor(radius * cos(angle) + 0.5);
            points[count].y = centers[corner][1] + (int)floor(radius * sin(angle) + 0.5);
            ++count;
        }
    }
    GpSolidFill *fill = NULL;
    if (GdipCreateSolidFill(Argb(color, 255), &fill) == Ok && fill) {
        GdipFillPolygonI(g, (GpBrush *)fill, points, count, FillModeAlternate);
        GdipDeleteBrush((GpBrush *)fill);
    }
}

static COLORREF Mix(COLORREF a, COLORREF b, int percent_b)
{
    int r = GetRValue(a) + (GetRValue(b) - GetRValue(a)) * percent_b / 100;
    int gr = GetGValue(a) + (GetGValue(b) - GetGValue(a)) * percent_b / 100;
    int bl = GetBValue(a) + (GetBValue(b) - GetBValue(a)) * percent_b / 100;
    return RGB(r, gr, bl);
}

static void Text(HDC dc, HFONT font, COLORREF color, const WCHAR *text, RECT r, UINT format)
{
    HGDIOBJ old = SelectObject(dc, font);
    SetTextColor(dc, color);
    I18nDrawText(dc, text, -1, &r, format | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old);
}

static void Paint(Picker *p, HDC dc)
{
    const ReminderColors *c = &p->c;
    HBRUSH background = CreateSolidBrush(c->window);
    RECT whole = { 0, 0, CLIENT_W, CLIENT_H };
    FillRect(dc, &whole, background);
    DeleteObject(background);
    SetBkMode(dc, TRANSPARENT);

    COLORREF field = c->panel;
    COLORREF hover = Mix(c->window, c->accent, 14);
    COLORREF faint = c->dark ? Mix(c->window, RGB(255, 255, 255), 10) : Mix(c->window, RGB(0, 0, 0), 6);

    int grid_y, grid_m, grid_d;
    GridStart(p, &grid_y, &grid_m, &grid_d);
    int dow_selected = DayOfWeek(p->year, p->month, p->day);
    (void)dow_selected;

    GpGraphics *g = NULL;
    if (GdipCreateFromHDC(dc, &g) == Ok && g) {
        GdipSetSmoothingMode(g, SmoothingModeAntiAlias);

        /* Calendar: selected day, today, hover. */
        SYSTEMTIME today;
        FileTimeToSystemTime(&p->now_local, &today);
        for (int i = 0; i < 42; ++i) {
            int y = grid_y, m = grid_m, d = grid_d;
            AddDays(&y, &m, &d, i);
            RECT cell = DayRect(i);
            int cx = (cell.left + cell.right) / 2, cy = (cell.top + cell.bottom) / 2;
            BOOL selected = y == p->year && m == p->month && d == p->day;
            BOOL is_today = y == today.wYear && m == today.wMonth && d == today.wDay;
            if (selected) FillCircle(g, c->accent, cx, cy, 17);
            else if (p->hot == HIT_DAY + i) FillCircle(g, hover, cx, cy, 17);
            if (is_today && !selected) RingCircle(g, c->accent, cx, cy, 16, 1.5f);
        }
        /* Month arrows and presets. */
        RECT r = PrevRect();
        if (p->hot == HIT_PREV) RoundBox(g, hover, r, 8);
        r = NextRect();
        if (p->hot == HIT_NEXT) RoundBox(g, hover, r, 8);
        for (int i = 0; i < 4; ++i) {
            r = PresetRect(i);
            RoundBox(g, p->hot == HIT_PRESET + i ? Mix(c->panel, c->accent, 22) : field, r, 16);
        }

        /* Digital time. */
        r = HourBox();
        RoundBox(g, p->mode == 0 ? Mix(c->panel, c->accent, 24) : field, r, 12);
        r = MinuteBox();
        RoundBox(g, p->mode == 1 ? Mix(c->panel, c->accent, 24) : field, r, 12);
        r = AmRect();
        RoundBox(g, !p->pm ? c->accent : (p->hot == HIT_AM ? hover : field), r, 10);
        r = PmRect();
        RoundBox(g, p->pm ? c->accent : (p->hot == HIT_PM ? hover : field), r, 10);

        /* Clock face. */
        FillCircle(g, field, CLOCK_CX, CLOCK_CY, CLOCK_R);
        int hand_value = p->mode == 0 ? p->hour12 % 12 : p->minute;
        int hand_turn = p->mode == 0 ? 12 : 60;
        int hx, hy;
        ClockHandPoint(hand_value, hand_turn, CLOCK_R - 22, &hx, &hy);
        Line(g, c->accent, 2.0f, CLOCK_CX, CLOCK_CY, hx, hy);
        FillCircle(g, c->accent, CLOCK_CX, CLOCK_CY, 4);
        FillCircle(g, c->accent, hx, hy, 18);
        if (p->mode == 1 && p->minute % 5 != 0) FillCircle(g, c->window, hx, hy, 3);

        /* Repeat segments and weekday chips. */
        RECT track = Box(RIGHT_X, REPEAT_Y, RIGHT_W, 34);
        RoundBox(g, field, track, 17);
        for (int i = 0; i < 5; ++i) {
            r = RepeatRect(i);
            RECT inner = { r.left + 3, r.top + 3, r.right - 3, r.bottom - 3 };
            if (p->kind == i) RoundBox(g, c->accent, inner, 14);
            else if (p->hot == HIT_REPEAT + i) RoundBox(g, hover, inner, 14);
        }
        if (p->kind == REMINDER_WEEKLY) {
            static const int order[7] = { 1, 2, 3, 4, 5, 6, 0 };
            for (int i = 0; i < 7; ++i) {
                r = WeekdayRect(i);
                int cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2;
                BOOL on = (p->weekdays & (1 << order[i])) != 0;
                if (on) FillCircle(g, c->accent, cx, cy, 16);
                else FillCircle(g, p->hot == HIT_WEEKDAY + i ? hover : field, cx, cy, 16);
            }
        }

        /* Buttons. */
        r = OkRect();
        RoundBox(g, CanSet(p) ? (p->hot == HIT_OK ? Mix(c->accent, RGB(255, 255, 255), 14) : c->accent) : faint, r, 10);
        r = CancelRect();
        RoundBox(g, p->hot == HIT_CANCEL ? hover : field, r, 10);
        if (p->allow_clear) {
            r = ClearRect();
            if (p->hot == HIT_CLEAR) RoundBox(g, hover, r, 10);
        }
        GdipDeleteGraphics(g);
    }

    /* ---- text ---- */
    RECT head = Box(CAL_X, 18, CLIENT_W - 2 * CAL_X, 30);
    WCHAR heading[220];
    swprintf_s(heading, _countof(heading), L"Reminder  \x00B7  %s", p->title);
    Text(dc, p->title_font, c->text, heading, head, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);

    WCHAR month_title[48];
    swprintf_s(month_title, _countof(month_title), L"%s %d", Tr(kMonths[p->view_month - 1]), p->view_year);
    RECT title_r = Box(CAL_X + 44, CAL_HEAD_Y, CAL_W - 88, 34);
    Text(dc, p->bold_font, c->text, month_title, title_r, DT_CENTER | DT_VCENTER);
    RECT arrow = PrevRect();
    Text(dc, p->bold_font, c->text, L"\x2039", arrow, DT_CENTER | DT_VCENTER);
    arrow = NextRect();
    Text(dc, p->bold_font, c->text, L"\x203A", arrow, DT_CENTER | DT_VCENTER);

    static const WCHAR *week[7] = { L"Mo", L"Tu", L"We", L"Th", L"Fr", L"Sa", L"Su" };
    for (int i = 0; i < 7; ++i) {
        RECT r = Box(CAL_X + i * CAL_CELL_W, CAL_DAYS_Y, CAL_CELL_W, 22);
        Text(dc, p->small_font, c->muted, week[i], r, DT_CENTER | DT_VCENTER);
    }
    SYSTEMTIME today;
    FileTimeToSystemTime(&p->now_local, &today);
    for (int i = 0; i < 42; ++i) {
        int y = grid_y, m = grid_m, d = grid_d;
        AddDays(&y, &m, &d, i);
        RECT cell = DayRect(i);
        WCHAR number[8];
        swprintf_s(number, _countof(number), L"%d", d);
        BOOL selected = y == p->year && m == p->month && d == p->day;
        COLORREF color = selected ? RGB(255, 255, 255) : (m != p->view_month ? Mix(c->window, c->muted, 55) : c->text);
        Text(dc, p->text_font, color, number, cell, DT_CENTER | DT_VCENTER);
    }
    static const WCHAR *presets[4] = { L"In 10 min", L"In 1 hour", L"Tomorrow", L"Next Monday" };
    for (int i = 0; i < 4; ++i) {
        RECT r = PresetRect(i);
        Text(dc, p->small_font, c->text, presets[i], r, DT_CENTER | DT_VCENTER);
    }

    WCHAR two[8];
    swprintf_s(two, _countof(two), L"%02d", p->hour12);
    RECT r = HourBox();
    Text(dc, p->big_font, p->mode == 0 ? c->accent : c->text, two, r, DT_CENTER | DT_VCENTER);
    r = Box(RIGHT_X + 84, 62, 20, 62);
    Text(dc, p->big_font, c->muted, L":", r, DT_CENTER | DT_VCENTER);
    swprintf_s(two, _countof(two), L"%02d", p->minute);
    r = MinuteBox();
    Text(dc, p->big_font, p->mode == 1 ? c->accent : c->text, two, r, DT_CENTER | DT_VCENTER);
    r = AmRect();
    Text(dc, p->bold_font, !p->pm ? RGB(255, 255, 255) : c->text, L"AM", r, DT_CENTER | DT_VCENTER);
    r = PmRect();
    Text(dc, p->bold_font, p->pm ? RGB(255, 255, 255) : c->text, L"PM", r, DT_CENTER | DT_VCENTER);

    /* Clock numbers. */
    for (int i = 0; i < 12; ++i) {
        int x, y;
        WCHAR label[8];
        BOOL on;
        if (p->mode == 0) {
            ClockHandPoint(i, 12, CLOCK_R - 22, &x, &y);
            swprintf_s(label, _countof(label), L"%d", i == 0 ? 12 : i);
            on = (p->hour12 % 12) == i;
        } else {
            ClockHandPoint(i * 5, 60, CLOCK_R - 22, &x, &y);
            swprintf_s(label, _countof(label), L"%02d", i * 5);
            on = p->minute == i * 5;
        }
        RECT lr = { x - 18, y - 12, x + 18, y + 12 };
        Text(dc, p->text_font, on ? RGB(255, 255, 255) : c->text, label, lr, DT_CENTER | DT_VCENTER);
    }
    RECT hint = Box(RIGHT_X, 322, RIGHT_W, 0);
    (void)hint;

    RECT label = Box(RIGHT_X, REPEAT_LABEL_Y, RIGHT_W, 20);
    Text(dc, p->small_font, c->muted, L"Repeat", label, DT_LEFT | DT_VCENTER);
    static const WCHAR *kinds[5] = { L"Once", L"Daily", L"Weekly", L"Monthly", L"Yearly" };
    for (int i = 0; i < 5; ++i) {
        RECT sr = RepeatRect(i);
        Text(dc, p->small_font, p->kind == i ? RGB(255, 255, 255) : c->text, kinds[i], sr,
             DT_CENTER | DT_VCENTER);
    }
    if (p->kind == REMINDER_WEEKLY) {
        static const WCHAR *letters[7] = { L"M", L"T", L"W", L"T", L"F", L"S", L"S" };
        static const int order[7] = { 1, 2, 3, 4, 5, 6, 0 };
        for (int i = 0; i < 7; ++i) {
            RECT wr = WeekdayRect(i);
            BOOL on = (p->weekdays & (1 << order[i])) != 0;
            Text(dc, p->small_font, on ? RGB(255, 255, 255) : c->text, letters[i], wr, DT_CENTER | DT_VCENTER);
        }
    }

    WCHAR summary[260];
    Summary(p, summary, _countof(summary));
    RECT sum = Box(CAL_X, SUMMARY_Y, CLIENT_W - 2 * CAL_X, 28);
    Text(dc, p->bold_font, CanSet(p) ? c->text : RGB(214, 70, 70), summary, sum,
         DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);

    r = OkRect();
    Text(dc, p->bold_font, CanSet(p) ? RGB(255, 255, 255) : c->muted, L"Set reminder", r, DT_CENTER | DT_VCENTER);
    r = CancelRect();
    Text(dc, p->text_font, c->text, L"Cancel", r, DT_CENTER | DT_VCENTER);
    if (p->allow_clear) {
        r = ClearRect();
        Text(dc, p->text_font, RGB(214, 70, 70), L"Remove reminder", r, DT_CENTER | DT_VCENTER);
    }
}

/* ---- Behaviour -------------------------------------------------------------- */
static void SelectDate(Picker *p, int year, int month, int day)
{
    p->year = year;
    p->month = month;
    p->day = day;
    p->view_year = year;
    p->view_month = month;
    /* A weekly reminder with one day ticked follows the date. */
    if (p->kind == REMINDER_WEEKLY) {
        int ticked = p->weekdays;
        if (ticked && (ticked & (ticked - 1)) == 0) p->weekdays = 1 << DayOfWeek(year, month, day);
    }
}

static void ChangeMonth(Picker *p, int delta)
{
    p->view_month += delta;
    while (p->view_month < 1) {
        p->view_month += 12;
        --p->view_year;
    }
    while (p->view_month > 12) {
        p->view_month -= 12;
        ++p->view_year;
    }
}

static void SetFromLocalTicks(Picker *p, ULONGLONG ticks)
{
    FILETIME ft = { (DWORD)(ticks & 0xFFFFFFFFu), (DWORD)(ticks >> 32) };
    SYSTEMTIME st;
    if (!FileTimeToSystemTime(&ft, &st)) return;
    SelectDate(p, st.wYear, st.wMonth, st.wDay);
    p->hour12 = st.wHour % 12 == 0 ? 12 : st.wHour % 12;
    p->pm = st.wHour >= 12;
    p->minute = st.wMinute;
}

static void UsePreset(Picker *p, int index)
{
    ULONGLONG now = Ticks(&p->now_local);
    const ULONGLONG minute = 60ULL * 10000000ULL;
    if (index == 0) {
        SetFromLocalTicks(p, now + 10 * minute);
    } else if (index == 1) {
        SetFromLocalTicks(p, now + 60 * minute);
    } else {
        SYSTEMTIME st;
        FileTimeToSystemTime(&p->now_local, &st);
        int y = st.wYear, m = st.wMonth, d = st.wDay;
        if (index == 2) {
            AddDays(&y, &m, &d, 1);
        } else {
            int dow = DayOfWeek(y, m, d);
            int ahead = (8 - dow) % 7; /* days to the next Monday */
            AddDays(&y, &m, &d, ahead == 0 ? 7 : ahead);
        }
        SelectDate(p, y, m, d);
        p->hour12 = 9;
        p->pm = 0;
        p->minute = 0;
    }
    p->mode = 0;
}

static void ClockPoint(Picker *p, int x, int y, BOOL finish)
{
    double dx = x - CLOCK_CX, dy = y - CLOCK_CY;
    if (dx == 0 && dy == 0) return;
    double angle = atan2(dx, -dy) * 180.0 / 3.14159265358979;
    if (angle < 0) angle += 360.0;
    if (p->mode == 0) {
        int h = (int)floor(angle / 30.0 + 0.5) % 12;
        p->hour12 = h == 0 ? 12 : h;
        if (finish) p->mode = 1;
    } else {
        p->minute = (int)floor(angle / 6.0 + 0.5) % 60;
    }
}

static void Finish(Picker *p, int result)
{
    p->result = result;
    p->done = TRUE;
    DestroyWindow(p->window);
}

static void Accept(Picker *p)
{
    if (CanSet(p)) Finish(p, REMINDER_SET);
}

static void Click(Picker *p, int hit)
{
    if (hit >= HIT_DAY && hit < HIT_DAY + 42) {
        int y, m, d;
        GridStart(p, &y, &m, &d);
        AddDays(&y, &m, &d, hit - HIT_DAY);
        SelectDate(p, y, m, d);
    } else if (hit >= HIT_PRESET && hit < HIT_PRESET + 4) {
        UsePreset(p, hit - HIT_PRESET);
    } else if (hit >= HIT_REPEAT && hit < HIT_REPEAT + 5) {
        p->kind = hit - HIT_REPEAT;
        if (p->kind == REMINDER_WEEKLY && p->weekdays == 0) p->weekdays = 1 << DayOfWeek(p->year, p->month, p->day);
    } else if (hit >= HIT_WEEKDAY && hit < HIT_WEEKDAY + 7) {
        static const int order[7] = { 1, 2, 3, 4, 5, 6, 0 };
        int bit = 1 << order[hit - HIT_WEEKDAY];
        int next = p->weekdays ^ bit;
        if (next != 0) p->weekdays = next; /* at least one day stays ticked */
    } else {
        switch (hit) {
        case HIT_PREV: ChangeMonth(p, -1); break;
        case HIT_NEXT: ChangeMonth(p, 1); break;
        case HIT_HOUR: p->mode = 0; break;
        case HIT_MINUTE: p->mode = 1; break;
        case HIT_AM: p->pm = 0; break;
        case HIT_PM: p->pm = 1; break;
        case HIT_OK: Accept(p); break;
        case HIT_CANCEL: Finish(p, REMINDER_CANCELLED); break;
        case HIT_CLEAR: Finish(p, REMINDER_CLEAR); break;
        default: break;
        }
    }
}

static LRESULT CALLBACK PickerProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    Picker *p = (Picker *)GetWindowLongPtrW(window, GWLP_USERDATA);
    switch (message) {
    case WM_CREATE:
        p = (Picker *)((CREATESTRUCTW *)lparam)->lpCreateParams;
        p->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)p);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(window, &ps);
        HDC memory = CreateCompatibleDC(dc);
        HBITMAP bitmap = CreateCompatibleBitmap(dc, CLIENT_W, CLIENT_H);
        HGDIOBJ old = SelectObject(memory, bitmap);
        Paint(p, memory);
        BitBlt(dc, 0, 0, CLIENT_W, CLIENT_H, memory, 0, 0, SRCCOPY);
        SelectObject(memory, old);
        DeleteObject(bitmap);
        DeleteDC(memory);
        EndPaint(window, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        int x = (short)LOWORD(lparam), y = (short)HIWORD(lparam);
        if (p->dragging) {
            ClockPoint(p, x, y, FALSE);
            InvalidateRect(window, NULL, FALSE);
            return 0;
        }
        int hit = HitTest(p, x, y);
        if (hit != p->hot) {
            p->hot = hit;
            InvalidateRect(window, NULL, FALSE);
            TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE, window, 0 };
            TrackMouseEvent(&track);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        p->hot = HIT_NONE;
        InvalidateRect(window, NULL, FALSE);
        return 0;
    case WM_LBUTTONDOWN: {
        int x = (short)LOWORD(lparam), y = (short)HIWORD(lparam);
        int hit = HitTest(p, x, y);
        if (hit == HIT_CLOCK) {
            p->dragging = TRUE;
            SetCapture(window);
            ClockPoint(p, x, y, FALSE);
        } else {
            Click(p, hit);
        }
        if (!p->done) InvalidateRect(window, NULL, FALSE);
        return 0;
    }
    case WM_LBUTTONUP:
        if (p->dragging) {
            p->dragging = FALSE;
            ReleaseCapture();
            ClockPoint(p, (short)LOWORD(lparam), (short)HIWORD(lparam), TRUE);
            InvalidateRect(window, NULL, FALSE);
        }
        return 0;
    case WM_MOUSEWHEEL: {
        POINT pt = { (short)LOWORD(lparam), (short)HIWORD(lparam) };
        ScreenToClient(window, &pt);
        int step = GET_WHEEL_DELTA_WPARAM(wparam) > 0 ? 1 : -1;
        int hit = HitTest(p, pt.x, pt.y);
        if (hit == HIT_CLOCK || hit == HIT_HOUR || hit == HIT_MINUTE) {
            BOOL hours = hit == HIT_HOUR || (hit == HIT_CLOCK && p->mode == 0);
            if (hours) p->hour12 = (p->hour12 - 1 + step + 12) % 12 + 1;
            else p->minute = (p->minute + step + 60) % 60;
        } else if ((hit >= HIT_DAY && hit < HIT_DAY + 42) || hit == HIT_PREV || hit == HIT_NEXT) {
            ChangeMonth(p, -step);
        }
        InvalidateRect(window, NULL, FALSE);
        return 0;
    }
    case WM_KEYDOWN: {
        int y = p->year, m = p->month, d = p->day;
        switch (wparam) {
        case VK_ESCAPE: Finish(p, REMINDER_CANCELLED); return 0;
        case VK_RETURN: Accept(p); return 0;
        case VK_LEFT: AddDays(&y, &m, &d, -1); break;
        case VK_RIGHT: AddDays(&y, &m, &d, 1); break;
        case VK_UP: AddDays(&y, &m, &d, -7); break;
        case VK_DOWN: AddDays(&y, &m, &d, 7); break;
        case VK_PRIOR: ChangeMonth(p, -1); InvalidateRect(window, NULL, FALSE); return 0;
        case VK_NEXT: ChangeMonth(p, 1); InvalidateRect(window, NULL, FALSE); return 0;
        default: return 0;
        }
        SelectDate(p, y, m, d);
        InvalidateRect(window, NULL, FALSE);
        return 0;
    }
    case WM_CLOSE:
        Finish(p, REMINDER_CANCELLED);
        return 0;
    case WM_DESTROY:
        p->done = TRUE;
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

static HFONT MakeFont(int pixels, int weight)
{
    return CreateFontW(-pixels, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
}

int ShowReminderPicker(HWND owner, const WCHAR *note_title, const ReminderColors *colors,
                       BOOL allow_clear, ReminderChoice *choice)
{
    static BOOL registered;
    if (!registered) {
        WNDCLASSEXW cls = { sizeof(cls) };
        cls.lpfnWndProc = PickerProc;
        cls.hInstance = GetModuleHandleW(NULL);
        cls.hCursor = LoadCursorW(NULL, IDC_ARROW);
        cls.lpszClassName = PICKER_CLASS;
        if (!RegisterClassExW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return REMINDER_CANCELLED;
        registered = TRUE;
    }
    Picker picker = { 0 };
    picker.c = *colors;
    picker.allow_clear = allow_clear;
    wcsncpy_s(picker.title, _countof(picker.title), note_title ? note_title : L"", _TRUNCATE);
    SYSTEMTIME now;
    GetLocalTime(&now);
    now.wSecond = 0;
    now.wMilliseconds = 0;
    SystemTimeToFileTime(&now, &picker.now_local);

    SYSTEMTIME start = choice->when;
    FILETIME ft;
    if (start.wYear < 2000 || !SystemTimeToFileTime(&start, &ft)) {
        start = now;
        ULONGLONG t = Ticks(&picker.now_local) + 60ULL * 60ULL * 10000000ULL;
        FILETIME later = { (DWORD)(t & 0xFFFFFFFFu), (DWORD)(t >> 32) };
        FileTimeToSystemTime(&later, &start);
        start.wMinute = 0; /* the next full hour */
    }
    picker.year = start.wYear;
    picker.month = start.wMonth;
    picker.day = start.wDay;
    picker.view_year = picker.year;
    picker.view_month = picker.month;
    picker.hour12 = start.wHour % 12 == 0 ? 12 : start.wHour % 12;
    picker.pm = start.wHour >= 12;
    picker.minute = start.wMinute;
    picker.kind = choice->kind >= 0 && choice->kind <= REMINDER_YEARLY ? choice->kind : REMINDER_ONCE;
    picker.weekdays = choice->weekdays & 0x7F;
    if (picker.kind == REMINDER_WEEKLY && picker.weekdays == 0) {
        picker.weekdays = 1 << DayOfWeek(picker.year, picker.month, picker.day);
    }

    picker.small_font = MakeFont(13, FW_NORMAL);
    picker.text_font = MakeFont(15, FW_NORMAL);
    picker.bold_font = MakeFont(15, FW_SEMIBOLD);
    picker.title_font = MakeFont(20, FW_SEMIBOLD);
    picker.big_font = MakeFont(46, FW_LIGHT);

    RECT frame = { 0, 0, CLIENT_W, CLIENT_H };
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    AdjustWindowRectEx(&frame, style, FALSE, WS_EX_DLGMODALFRAME);
    int width = frame.right - frame.left, height = frame.bottom - frame.top;
    RECT bounds;
    GetWindowRect(owner ? owner : GetDesktopWindow(), &bounds);
    int x = bounds.left + ((bounds.right - bounds.left) - width) / 2;
    int y = bounds.top + ((bounds.bottom - bounds.top) - height) / 2;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    HWND window = CreateWindowExW(WS_EX_DLGMODALFRAME, PICKER_CLASS, L"Set a reminder", style, x, y, width,
                                  height, owner, NULL, GetModuleHandleW(NULL), &picker);
    if (!window) return REMINDER_CANCELLED;
    BOOL dark = colors->dark;
    DwmSetWindowAttribute(window, 20, &dark, sizeof(dark));
    COLORREF caption = colors->window;
    DwmSetWindowAttribute(window, 35, &caption, sizeof(caption));
    COLORREF caption_text = colors->text;
    DwmSetWindowAttribute(window, 36, &caption_text, sizeof(caption_text));
    ShowWindow(window, SW_SHOW);
    if (owner) EnableWindow(owner, FALSE);
    SetFocus(window);

    MSG message;
    while (!picker.done && GetMessageW(&message, NULL, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (owner) {
        EnableWindow(owner, TRUE);
        SetForegroundWindow(owner);
    }
    DeleteObject(picker.small_font);
    DeleteObject(picker.text_font);
    DeleteObject(picker.bold_font);
    DeleteObject(picker.title_font);
    DeleteObject(picker.big_font);

    if (picker.result == REMINDER_SET) {
        int fy, fm, fd;
        FirstDate(&picker, &fy, &fm, &fd);
        SYSTEMTIME out = { 0 };
        out.wYear = (WORD)fy;
        out.wMonth = (WORD)fm;
        out.wDay = (WORD)fd;
        out.wHour = (WORD)Hour24(&picker);
        out.wMinute = (WORD)picker.minute;
        choice->when = out;
        choice->kind = picker.kind;
        choice->weekdays = picker.weekdays;
        /* the original day is kept for monthly and yearly reminders */
        if (picker.kind == REMINDER_MONTHLY || picker.kind == REMINDER_YEARLY) {
            choice->when.wYear = (WORD)picker.year;
            choice->when.wMonth = (WORD)picker.month;
            choice->when.wDay = (WORD)picker.day;
        }
    }
    return picker.result;
}

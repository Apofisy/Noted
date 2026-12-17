/* The code window and the code highlighter.
 *
 * The highlighter is a small hand-made scanner driven by a table of languages:
 * keywords, types, comment marks, string marks and a few flags. It is not a full
 * parser, but it colours what people expect: keywords, types, strings, comments,
 * numbers, function calls and a few special things (preprocessor lines, tags,
 * $variables, @decorators). */
#include "code_dialog.h"

#include <richedit.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>
#include "i18n.h"

#define LF_NOCASE 1
#define LF_TRIPLE 2   /* """ and ''' strings */
#define LF_DOLLAR 4   /* $variables */
#define LF_AT 8       /* @decorators and @annotations */
#define LF_PREPROC 16 /* # lines at the start of a line */
#define LF_TAGS 32    /* <tags attr="..."> */
#define LF_CSS 64
#define LF_JSON 128   /* "key": colouring */
#define LF_CMDLET 256 /* Verb-Noun names and -operators */
#define LF_NOESC 512  /* a backslash does not escape inside strings */

typedef struct {
    const WCHAR *name;
    const WCHAR *keywords;
    const WCHAR *types;
    const WCHAR *line_comment;
    const WCHAR *line_comment2;
    const WCHAR *block_start;
    const WCHAR *block_end;
    const WCHAR *quotes;
    unsigned flags;
} Language;

#define CLIKE_COMMENTS L"//", NULL, L"/*", L"*/"

static const Language kLanguages[] = {
    { L"Plain text", L"", L"", NULL, NULL, NULL, NULL, L"", 0 },
    { L"C",
      L"break case const continue default do else enum extern for goto if inline register restrict return sizeof "
      L"static struct switch typedef union volatile while true false NULL",
      L"char int long short float double void unsigned signed bool size_t ssize_t int8_t uint8_t int16_t uint16_t "
      L"int32_t uint32_t int64_t uint64_t intptr_t uintptr_t FILE wchar_t",
      CLIKE_COMMENTS, L"\"'", LF_PREPROC },
    { L"C++",
      L"alignas and asm auto break case catch class concept const consteval constexpr const_cast continue decltype "
      L"default delete do dynamic_cast else enum explicit export extern false for friend goto if inline mutable "
      L"namespace new noexcept not nullptr operator or override private protected public register reinterpret_cast "
      L"requires return sizeof static static_assert static_cast struct switch template this throw true try typedef "
      L"typeid typename union using virtual volatile while final",
      L"bool char char8_t char16_t char32_t double float int long short signed unsigned void wchar_t size_t string "
      L"vector map set unordered_map array unique_ptr shared_ptr std optional variant int8_t uint8_t int16_t "
      L"uint16_t int32_t uint32_t int64_t uint64_t",
      CLIKE_COMMENTS, L"\"'", LF_PREPROC },
    { L"C#",
      L"abstract as base break case catch checked class const continue default delegate do else enum event explicit "
      L"extern false finally fixed for foreach goto if implicit in interface internal is lock namespace new null "
      L"operator out override params private protected public readonly ref return sealed sizeof stackalloc static "
      L"struct switch this throw true try typeof unchecked unsafe using virtual volatile while var async await yield "
      L"record get set",
      L"bool byte char decimal double float int long object sbyte short string uint ulong ushort void dynamic "
      L"String List Dictionary Task Console Math",
      CLIKE_COMMENTS, L"\"'", LF_PREPROC },
    { L"Java",
      L"abstract assert break case catch class const continue default do else enum extends final finally for goto "
      L"if implements import instanceof interface native new package private protected public return static "
      L"strictfp super switch synchronized this throw throws transient try volatile while true false null var record",
      L"boolean byte char double float int long short void String Integer Long Double List Map Set Object System "
      L"ArrayList HashMap",
      CLIKE_COMMENTS, L"\"'", LF_AT },
    { L"JavaScript",
      L"async await break case catch class const continue debugger default delete do else export extends finally "
      L"for from function if import in instanceof let new of return static super switch this throw try typeof var "
      L"void while with yield true false null undefined",
      L"Array Object String Number Boolean Promise Map Set Date JSON Math console window document NaN Infinity "
      L"Symbol RegExp Error",
      CLIKE_COMMENTS, L"\"'`", 0 },
    { L"TypeScript",
      L"abstract as async await break case catch class const continue declare default delete do else enum export "
      L"extends finally for from function if implements import in infer instanceof interface is keyof let namespace "
      L"new of private protected public readonly return static super switch this throw try type typeof var void "
      L"while yield true false null undefined",
      L"string number boolean any unknown never void object symbol bigint Array Record Partial Promise Map Set Date "
      L"JSON Math console",
      CLIKE_COMMENTS, L"\"'`", LF_AT },
    { L"Python",
      L"and as assert async await break class continue def del elif else except finally for from global if import in "
      L"is lambda nonlocal not or pass raise return try while with yield True False None match case",
      L"int float str bool list dict set tuple bytes object print len range self cls type super open enumerate zip "
      L"map filter sorted sum min max abs isinstance",
      L"#", NULL, NULL, NULL, L"\"'", LF_TRIPLE | LF_AT },
    { L"GDScript",
      L"and as assert await break breakpoint class class_name const continue elif else enum extends for func if in "
      L"is match not or pass preload return self signal static super var void while yield true false null",
      L"int float bool String Array Dictionary Vector2 Vector2i Vector3 Vector3i Rect2 Color Callable Signal "
      L"StringName NodePath Object Resource PackedScene Node Node2D Node3D Control Sprite2D Timer Camera2D Area2D "
      L"CharacterBody2D CharacterBody3D RigidBody2D RigidBody3D print",
      L"#", NULL, NULL, NULL, L"\"'", LF_TRIPLE | LF_AT },
    { L"Lua",
      L"and break do else elseif end false for function goto if in local nil not or repeat return then true until "
      L"while",
      L"print pairs ipairs table string math os io require self type tostring tonumber setmetatable getmetatable "
      L"pcall error assert select next",
      L"--", NULL, L"--[[", L"]]", L"\"'", 0 },
    { L"Rust",
      L"as async await break const continue crate dyn else enum extern false fn for if impl in let loop match mod "
      L"move mut pub ref return self Self static struct super trait true type unsafe use where while",
      L"i8 i16 i32 i64 i128 isize u8 u16 u32 u64 u128 usize f32 f64 bool char str String Vec Option Result Box Some "
      L"None Ok Err HashMap Rc Arc println format vec",
      CLIKE_COMMENTS, L"\"", 0 },
    { L"Go",
      L"break case chan const continue default defer else fallthrough for func go goto if import interface map "
      L"package range return select struct switch type var true false nil iota",
      L"bool byte complex64 complex128 error float32 float64 int int8 int16 int32 int64 rune string uint uint8 "
      L"uint16 uint32 uint64 uintptr any make len cap append new panic print println",
      CLIKE_COMMENTS, L"\"'`", 0 },
    { L"SQL",
      L"select from where insert into values update set delete create alter drop table index view database join "
      L"inner left right outer full cross on as and or not null is in like between exists group by order having "
      L"limit offset union all distinct case when then else end primary key foreign references default unique "
      L"check constraint begin commit rollback with asc desc add column",
      L"int integer bigint smallint decimal numeric float real double varchar char text date datetime timestamp "
      L"boolean blob serial count sum avg min max coalesce now",
      L"--", NULL, L"/*", L"*/", L"'\"`", LF_NOCASE | LF_NOESC },
    { L"HTML / XML", L"", L"", NULL, NULL, L"<!--", L"-->", L"\"'", LF_TAGS },
    { L"CSS", L"important inherit initial none auto", L"", NULL, NULL, L"/*", L"*/", L"\"'", LF_CSS },
    { L"JSON", L"true false null", L"", NULL, NULL, NULL, NULL, L"\"", LF_JSON },
    { L"Shell (bash)",
      L"if then else elif fi for while until do done case esac in function select time return exit break continue "
      L"local export readonly declare unset shift source alias",
      L"echo cd ls grep sed awk cat cp mv rm mkdir chmod chown sudo git curl wget tar ssh make test read printf",
      L"#", NULL, NULL, NULL, L"\"'`", LF_DOLLAR },
    { L"PowerShell",
      L"if elseif else switch foreach for while do until break continue return function param begin process end try "
      L"catch finally throw trap in filter class enum using exit",
      L"true false null",
      L"#", NULL, L"<#", L"#>", L"\"'", LF_DOLLAR | LF_NOCASE | LF_CMDLET | LF_NOESC },
};

int CodeLanguageCount(void) { return (int)_countof(kLanguages); }

const WCHAR *CodeLanguageName(int index)
{
    return (index >= 0 && index < (int)_countof(kLanguages)) ? kLanguages[index].name : L"";
}

/* ---- the scanner ---- */

enum { K_BASE, K_KEYWORD, K_TYPE, K_STRING, K_COMMENT, K_NUMBER, K_FUNC, K_SPECIAL, K_COUNT };

typedef void (*EmitFn)(void *context, int kind, int from, int to);

static BOOL InList(const WCHAR *list, const WCHAR *word, int length, BOOL nocase)
{
    if (!list) return FALSE;
    while (*list) {
        while (*list == L' ') ++list;
        const WCHAR *end = list;
        while (*end && *end != L' ') ++end;
        int n = (int)(end - list);
        if (n == length && (nocase ? _wcsnicmp(list, word, n) : wcsncmp(list, word, n)) == 0) return TRUE;
        list = end;
    }
    return FALSE;
}

static BOOL StartsWith(const WCHAR *s, int i, int n, const WCHAR *prefix)
{
    int length = (int)wcslen(prefix);
    return length > 0 && i + length <= n && wcsncmp(s + i, prefix, length) == 0;
}

static BOOL IsIdStart(WCHAR c) { return c == L'_' || iswalpha(c); }
static BOOL IsIdChar(WCHAR c) { return c == L'_' || iswalnum(c); }
static BOOL IsEol(WCHAR c) { return c == L'\r' || c == L'\n'; }

static int EndOfLine(const WCHAR *s, int i, int n)
{
    while (i < n && !IsEol(s[i])) ++i;
    return i;
}

/* Finds the end of a string that starts at s[i] with quote q. */
static int StringEnd(const WCHAR *s, int i, int n, const Language *lang)
{
    WCHAR q = s[i];
    BOOL multi = q == L'`';
    int j = i + 1;
    while (j < n) {
        if (!(lang->flags & LF_NOESC) && s[j] == L'\\' && j + 1 < n && !IsEol(s[j + 1])) { j += 2; continue; }
        if (s[j] == q) {
            /* SQL and PowerShell double the quote to put one in a string */
            if ((lang->flags & LF_NOESC) && j + 1 < n && s[j + 1] == q) { j += 2; continue; }
            return j + 1;
        }
        if (IsEol(s[j]) && !multi) return j;
        ++j;
    }
    return n;
}

static void ScanTag(const WCHAR *s, int *pos, int n, const Language *lang, EmitFn emit, void *context)
{
    int i = *pos;
    int j = i + 1;
    if (j < n && (s[j] == L'/' || s[j] == L'!' || s[j] == L'?')) ++j;
    while (j < n && (IsIdChar(s[j]) || s[j] == L'-' || s[j] == L':')) ++j;
    emit(context, K_SPECIAL, i, j);
    while (j < n) {
        WCHAR c = s[j];
        if (c == L'>' ) { emit(context, K_SPECIAL, j, j + 1); ++j; break; }
        if ((c == L'/' || c == L'?') && j + 1 < n && s[j + 1] == L'>') { emit(context, K_SPECIAL, j, j + 2); j += 2; break; }
        if (c == L'"' || c == L'\'') {
            int end = StringEnd(s, j, n, lang);
            emit(context, K_STRING, j, end);
            j = end;
            continue;
        }
        if (IsIdStart(c)) {
            int k = j + 1;
            while (k < n && (IsIdChar(s[k]) || s[k] == L'-' || s[k] == L':')) ++k;
            emit(context, K_TYPE, j, k);
            j = k;
            continue;
        }
        ++j;
    }
    *pos = j;
}

static void Scan(const WCHAR *s, int n, const Language *lang, EmitFn emit, void *context)
{
    BOOL nocase = (lang->flags & LF_NOCASE) != 0;
    BOOL line_start = TRUE;
    int i = 0;
    while (i < n) {
        WCHAR c = s[i];
        if (IsEol(c)) { line_start = TRUE; ++i; continue; }
        if (c == L' ' || c == L'\t') { ++i; continue; }
        BOOL at_line_start = line_start;
        line_start = FALSE;

        if (lang->block_start && StartsWith(s, i, n, lang->block_start)) {
            int j = i + (int)wcslen(lang->block_start);
            int end_length = (int)wcslen(lang->block_end);
            while (j < n && !StartsWith(s, j, n, lang->block_end)) ++j;
            j = (j < n) ? j + end_length : n;
            emit(context, K_COMMENT, i, j);
            i = j;
            continue;
        }
        const WCHAR *marks[2] = { lang->line_comment, lang->line_comment2 };
        BOOL commented = FALSE;
        for (int m = 0; m < 2 && !commented; ++m) {
            if (!marks[m] || !StartsWith(s, i, n, marks[m])) continue;
            /* a # only starts a comment at the start of a word ($# and C# are not comments) */
            if (marks[m][0] == L'#' && i > 0 && s[i - 1] != L' ' && s[i - 1] != L'\t' && !IsEol(s[i - 1])) continue;
            int j = EndOfLine(s, i, n);
            emit(context, K_COMMENT, i, j);
            i = j;
            commented = TRUE;
        }
        if (commented) continue;

        if ((lang->flags & LF_PREPROC) && c == L'#' && at_line_start) {
            int j = EndOfLine(s, i, n);
            emit(context, K_SPECIAL, i, j);
            i = j;
            continue;
        }
        if ((lang->flags & LF_TAGS) && c == L'<' && i + 1 < n &&
            (iswalpha(s[i + 1]) || s[i + 1] == L'/' || s[i + 1] == L'!' || s[i + 1] == L'?')) {
            ScanTag(s, &i, n, lang, emit, context);
            continue;
        }
        if (lang->quotes && wcschr(lang->quotes, c)) {
            int j;
            if ((lang->flags & LF_TRIPLE) && i + 2 < n && s[i + 1] == c && s[i + 2] == c) {
                j = i + 3;
                BOOL closed = FALSE;
                for (; j + 2 < n; ++j) {
                    if (s[j] == c && s[j + 1] == c && s[j + 2] == c) { j += 3; closed = TRUE; break; }
                }
                if (!closed) j = n;
            } else {
                j = StringEnd(s, i, n, lang);
            }
            int kind = K_STRING;
            if (lang->flags & LF_JSON) {
                int k = j;
                while (k < n && (s[k] == L' ' || s[k] == L'\t')) ++k;
                if (k < n && s[k] == L':') kind = K_TYPE;
            }
            emit(context, kind, i, j);
            i = j;
            continue;
        }
        if ((lang->flags & LF_DOLLAR) && c == L'$') {
            int j = i + 1;
            if (j < n && s[j] == L'{') {
                while (j < n && s[j] != L'}' && !IsEol(s[j])) ++j;
                if (j < n && s[j] == L'}') ++j;
            } else {
                while (j < n && (IsIdChar(s[j]) || wcschr(L"?@#*!$:", s[j]))) ++j;
            }
            if (j > i + 1) { emit(context, K_SPECIAL, i, j); i = j; continue; }
        }
        if ((lang->flags & (LF_AT | LF_CSS)) && c == L'@' && i + 1 < n && IsIdStart(s[i + 1])) {
            int j = i + 1;
            while (j < n && (IsIdChar(s[j]) || s[j] == L'-' || s[j] == L'.')) ++j;
            emit(context, K_SPECIAL, i, j);
            i = j;
            continue;
        }
        if ((lang->flags & LF_CSS) && c == L'#') {
            int j = i + 1;
            while (j < n && iswxdigit(s[j])) ++j;
            if (j - i - 1 == 3 || j - i - 1 == 4 || j - i - 1 == 6 || j - i - 1 == 8) {
                emit(context, K_NUMBER, i, j);
                i = j;
                continue;
            }
        }
        if ((lang->flags & LF_CMDLET) && c == L'-' && i + 1 < n && iswalpha(s[i + 1]) &&
            (i == 0 || s[i - 1] == L' ' || s[i - 1] == L'\t')) {
            int j = i + 1;
            while (j < n && IsIdChar(s[j])) ++j;
            emit(context, K_KEYWORD, i, j);
            i = j;
            continue;
        }
        if (iswdigit(c) || (c == L'.' && i + 1 < n && iswdigit(s[i + 1]))) {
            int j = i;
            while (j < n && (iswalnum(s[j]) || s[j] == L'_' || (s[j] == L'.' && j + 1 < n && s[j + 1] != L'.'))) ++j;
            if (lang->flags & LF_CSS) { /* 12px, 50%, 1.5em */
                while (j < n && s[j] == L'%') ++j;
            }
            emit(context, K_NUMBER, i, j);
            i = j;
            continue;
        }
        if (IsIdStart(c)) {
            int j = i + 1;
            BOOL dash = FALSE;
            while (j < n) {
                if (IsIdChar(s[j])) { ++j; continue; }
                if (s[j] == L'-' && j + 1 < n && iswalpha(s[j + 1]) &&
                    (lang->flags & (LF_CMDLET | LF_CSS))) { dash = TRUE; ++j; continue; }
                break;
            }
            int length = j - i;
            int kind = K_BASE;
            if (InList(lang->keywords, s + i, length, nocase)) kind = K_KEYWORD;
            else if (InList(lang->types, s + i, length, nocase)) kind = K_TYPE;
            else if (j < n && s[j] == L'(') kind = K_FUNC;
            else if ((lang->flags & LF_CMDLET) && dash) kind = K_FUNC;
            else if (lang->flags & LF_CSS) {
                int k = j;
                while (k < n && (s[k] == L' ' || s[k] == L'\t')) ++k;
                if (k < n && s[k] == L':' && (k + 1 >= n || s[k + 1] != L':')) kind = K_TYPE; /* a property */
            }
            if (kind != K_BASE) emit(context, kind, i, j);
            i = j;
            continue;
        }
        ++i;
    }
}

/* ---- colouring an editor ---- */

typedef struct {
    HWND editor;
    LONG start;
    COLORREF colors[K_COUNT];
} PaintContext;

static void PaintToken(void *context, int kind, int from, int to)
{
    PaintContext *p = (PaintContext *)context;
    if (kind <= K_BASE || to <= from) return;
    CHARRANGE range = { p->start + from, p->start + to };
    SendMessageW(p->editor, EM_EXSETSEL, 0, (LPARAM)&range);
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    format.dwMask = CFM_COLOR;
    format.crTextColor = p->colors[kind];
    SendMessageW(p->editor, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&format);
}

static void Palette(BOOL dark, COLORREF *colors, COLORREF *back)
{
    if (dark) {
        colors[K_BASE] = RGB(212, 212, 212);
        colors[K_KEYWORD] = RGB(86, 156, 214);
        colors[K_TYPE] = RGB(78, 201, 176);
        colors[K_STRING] = RGB(206, 145, 120);
        colors[K_COMMENT] = RGB(106, 153, 85);
        colors[K_NUMBER] = RGB(181, 206, 168);
        colors[K_FUNC] = RGB(220, 220, 170);
        colors[K_SPECIAL] = RGB(197, 134, 192);
        *back = RGB(30, 30, 30);
    } else {
        colors[K_BASE] = RGB(36, 36, 36);
        colors[K_KEYWORD] = RGB(0, 0, 205);
        colors[K_TYPE] = RGB(32, 118, 142);
        colors[K_STRING] = RGB(163, 21, 21);
        colors[K_COMMENT] = RGB(0, 128, 0);
        colors[K_NUMBER] = RGB(9, 134, 88);
        colors[K_FUNC] = RGB(121, 94, 38);
        colors[K_SPECIAL] = RGB(150, 40, 160);
        *back = RGB(244, 244, 244);
    }
}

void HighlightCode(HWND editor, LONG start, LONG end, int language, BOOL dark)
{
    if (!editor || end <= start) return;
    if (language < 0 || language >= (int)_countof(kLanguages)) language = 0;
    LONG length = end - start;
    WCHAR *text = (WCHAR *)calloc((size_t)length + 1, sizeof(WCHAR));
    if (!text) return;
    TEXTRANGEW range = { { start, end }, text };
    LONG got = (LONG)SendMessageW(editor, EM_GETTEXTRANGE, 0, (LPARAM)&range);
    if (got > length) got = length;

    PaintContext paint = { editor, start };
    COLORREF back;
    Palette(dark, paint.colors, &back);

    CHARRANGE whole = { start, end };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&whole);
    CHARFORMAT2W base = { 0 };
    base.cbSize = sizeof(base);
    base.dwMask = CFM_FACE | CFM_COLOR | CFM_BACKCOLOR | CFM_BOLD | CFM_ITALIC | CFM_UNDERLINE | CFM_STRIKEOUT;
    wcscpy_s(base.szFaceName, _countof(base.szFaceName), L"Consolas");
    base.crTextColor = paint.colors[K_BASE];
    base.crBackColor = back;
    SendMessageW(editor, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&base);
    /* code reads left to right whatever the text around it does (centred, bulleted...) */
    PARAFORMAT2 flat = { 0 };
    flat.cbSize = sizeof(flat);
    flat.dwMask = PFM_ALIGNMENT | PFM_NUMBERING;
    flat.wAlignment = PFA_LEFT;
    flat.wNumbering = 0;
    SendMessageW(editor, EM_SETPARAFORMAT, 0, (LPARAM)&flat);

    if (language > 0 && got > 0) Scan(text, (int)got, &kLanguages[language], PaintToken, &paint);
    free(text);
}

/* ---- the window ---- */

#define CODE_CLASS L"NotedCodeDialog"
#define ID_LANGUAGE 101
#define ID_CODE 102
#define ID_OK 1
#define ID_CANCEL 2
#define ID_TIMER_HIGHLIGHT 1

typedef struct {
    HWND window, label, combo, edit, ok, cancel, hint;
    ReminderColors colors;
    BOOL dark_code;
    int language;
    int scale_pct;
    BOOL done, accepted, busy;
    HFONT font;
    HBRUSH back;
    HBRUSH code_back;
} Dialog;

static int Sc(const Dialog *d, int v) { return v * d->scale_pct / 100; }

static void Rehighlight(Dialog *d)
{
    if (d->busy) return;
    d->busy = TRUE;
    HWND edit = d->edit;
    GETTEXTLENGTHEX query = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    LONG length = (LONG)SendMessageW(edit, EM_GETTEXTLENGTHEX, (WPARAM)&query, 0);
    DWORD mask = (DWORD)SendMessageW(edit, EM_SETEVENTMASK, 0, 0);
    SendMessageW(edit, WM_SETREDRAW, FALSE, 0);
    CHARRANGE selection;
    SendMessageW(edit, EM_EXGETSEL, 0, (LPARAM)&selection);
    POINT scroll = { 0, 0 };
    SendMessageW(edit, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
    HighlightCode(edit, 0, length, d->language, d->dark_code);
    SendMessageW(edit, EM_EXSETSEL, 0, (LPARAM)&selection);
    SendMessageW(edit, EM_SETSCROLLPOS, 0, (LPARAM)&scroll);
    SendMessageW(edit, WM_SETREDRAW, TRUE, 0);
    SendMessageW(edit, EM_SETEVENTMASK, 0, (LPARAM)mask);
    InvalidateRect(edit, NULL, TRUE);
    d->busy = FALSE;
}

static void Layout(Dialog *d)
{
    RECT client;
    GetClientRect(d->window, &client);
    int m = Sc(d, 12), row = Sc(d, 28), button_w = Sc(d, 92), button_h = Sc(d, 30);
    SetWindowPos(d->label, NULL, m, m + Sc(d, 4), Sc(d, 70), row, SWP_NOZORDER);
    SetWindowPos(d->combo, NULL, m + Sc(d, 74), m, Sc(d, 190), Sc(d, 320), SWP_NOZORDER);
    int edit_top = m + row + Sc(d, 8);
    int bottom = client.bottom - m - button_h;
    SetWindowPos(d->edit, NULL, m, edit_top, client.right - 2 * m, bottom - edit_top - Sc(d, 8), SWP_NOZORDER);
    SetWindowPos(d->ok, NULL, client.right - m - 2 * button_w - Sc(d, 8), bottom, button_w, button_h, SWP_NOZORDER);
    SetWindowPos(d->cancel, NULL, client.right - m - button_w, bottom, button_w, button_h, SWP_NOZORDER);
    SetWindowPos(d->hint, NULL, m, bottom + Sc(d, 6), client.right - 2 * m - 2 * button_w - Sc(d, 20), row,
                 SWP_NOZORDER);
}

static LRESULT CALLBACK DialogProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    Dialog *d = (Dialog *)GetWindowLongPtrW(window, GWLP_USERDATA);
    switch (message) {
    case WM_NCCREATE:
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW *)lparam)->lpCreateParams);
        return DefWindowProcW(window, message, wparam, lparam);
    case WM_ERASEBKGND:
        if (d) {
            RECT r;
            GetClientRect(window, &r);
            FillRect((HDC)wparam, &r, d->back);
            return 1;
        }
        break;
    case WM_CTLCOLORSTATIC:
        if (d) {
            HDC dc = (HDC)wparam;
            SetTextColor(dc, (HWND)lparam == d->hint ? d->colors.muted : d->colors.text);
            SetBkColor(dc, d->colors.window);
            return (LRESULT)d->back;
        }
        break;
    case WM_GETMINMAXINFO:
        if (d) {
            MINMAXINFO *info = (MINMAXINFO *)lparam;
            info->ptMinTrackSize.x = Sc(d, 420);
            info->ptMinTrackSize.y = Sc(d, 300);
        }
        return 0;
    case WM_SIZE:
        if (d && d->edit) Layout(d);
        return 0;
    case WM_TIMER:
        if (d && wparam == ID_TIMER_HIGHLIGHT) {
            KillTimer(window, ID_TIMER_HIGHLIGHT);
            Rehighlight(d);
        }
        return 0;
    case WM_COMMAND:
        if (!d) break;
        if (LOWORD(wparam) == ID_OK) { d->accepted = TRUE; d->done = TRUE; return 0; }
        if (LOWORD(wparam) == ID_CANCEL) { d->done = TRUE; return 0; }
        if (LOWORD(wparam) == ID_LANGUAGE && HIWORD(wparam) == CBN_SELCHANGE) {
            int pick = (int)SendMessageW(d->combo, CB_GETCURSEL, 0, 0);
            if (pick >= 0) { d->language = pick; Rehighlight(d); }
            SetFocus(d->edit);
            return 0;
        }
        if (LOWORD(wparam) == ID_CODE && HIWORD(wparam) == EN_CHANGE && !d->busy) {
            SetTimer(window, ID_TIMER_HIGHLIGHT, 250, NULL);
            return 0;
        }
        break;
    case WM_CLOSE:
        if (d) d->done = TRUE;
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

static WCHAR *ReadCode(HWND edit)
{
    GETTEXTLENGTHEX query = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    LONG length = (LONG)SendMessageW(edit, EM_GETTEXTLENGTHEX, (WPARAM)&query, 0);
    if (length <= 0) return NULL;
    WCHAR *raw = (WCHAR *)calloc((size_t)length + 2, sizeof(WCHAR));
    WCHAR *out = (WCHAR *)calloc((size_t)length * 4 + 4, sizeof(WCHAR)); /* room for tabs turned into spaces */
    if (!raw || !out) { free(raw); free(out); return NULL; }
    GETTEXTEX request = { (DWORD)(length + 1) * sizeof(WCHAR), GT_DEFAULT, 1200, NULL, NULL };
    SendMessageW(edit, EM_GETTEXTEX, (WPARAM)&request, (LPARAM)raw);
    int column = 0;
    size_t used = 0;
    for (const WCHAR *p = raw; *p; ++p) {
        if (*p == L'\r' || *p == L'\n') {
            if (*p == L'\n' && p > raw && p[-1] == L'\r') continue;
            out[used++] = L'\r';
            column = 0;
        } else if (*p == L'\t') {
            int spaces = 4 - (column % 4);
            while (spaces-- > 0) { out[used++] = L' '; ++column; }
        } else {
            out[used++] = *p;
            ++column;
        }
    }
    free(raw);
    while (used > 0 && (out[used - 1] == L'\r' || out[used - 1] == L' ')) --used; /* no trailing blank lines */
    out[used] = L'\0';
    size_t start = 0;
    while (out[start] == L'\r') ++start; /* nor leading ones */
    if (used == start) { free(out); return NULL; }
    if (start) memmove(out, out + start, (used - start + 1) * sizeof(WCHAR));
    return out;
}

WCHAR *ShowCodeDialog(HWND owner, const ReminderColors *colors, BOOL dark_code,
                      const WCHAR *initial, int *language)
{
    static BOOL registered;
    if (!registered) {
        WNDCLASSW wc = { 0 };
        wc.lpfnWndProc = DialogProc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.lpszClassName = CODE_CLASS;
        if (!RegisterClassW(&wc)) return NULL;
        registered = TRUE;
    }
    Dialog d = { 0 };
    d.colors = *colors;
    d.dark_code = dark_code;
    d.language = (language && *language >= 0 && *language < (int)_countof(kLanguages)) ? *language : 0;
    HDC screen = GetDC(NULL);
    int dpi = screen ? GetDeviceCaps(screen, LOGPIXELSX) : 96;
    if (screen) ReleaseDC(NULL, screen);
    d.scale_pct = dpi > 0 ? dpi * 100 / 96 : 100;
    d.back = CreateSolidBrush(colors->window);
    d.font = CreateFontW(-Sc(&d, 13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                         DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");

    int width = Sc(&d, 640), height = Sc(&d, 470);
    RECT around = { 0, 0, 0, 0 };
    if (owner) GetWindowRect(owner, &around);
    else SystemParametersInfoW(SPI_GETWORKAREA, 0, &around, 0);
    int x = around.left + ((around.right - around.left) - width) / 2;
    int y = around.top + ((around.bottom - around.top) - height) / 2;
    if (x < 0) x = 0;
    if (y < 0) y = 0;

    d.window = CreateWindowExW(WS_EX_DLGMODALFRAME, CODE_CLASS, L"Code", WS_POPUP | WS_CAPTION | WS_SYSMENU |
                               WS_THICKFRAME | WS_CLIPCHILDREN, x, y, width, height, owner, NULL,
                               GetModuleHandleW(NULL), &d);
    if (!d.window) {
        DeleteObject(d.back);
        DeleteObject(d.font);
        return NULL;
    }
    if (colors->dark) {
        BOOL on = TRUE;
        DwmSetWindowAttribute(d.window, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &on, sizeof(on));
    }
    HINSTANCE instance = GetModuleHandleW(NULL);
    d.label = CreateWindowExW(0, L"STATIC", L"Language", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, d.window, NULL, instance, NULL);
    d.combo = CreateWindowExW(0, L"COMBOBOX", NULL, WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
                              0, 0, 10, 10, d.window, (HMENU)(UINT_PTR)ID_LANGUAGE, instance, NULL);
    d.edit = CreateWindowExW(0, L"RICHEDIT50W", NULL,
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE |
                             ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_WANTRETURN | ES_NOHIDESEL,
                             0, 0, 10, 10, d.window, (HMENU)(UINT_PTR)ID_CODE, instance, NULL);
    d.ok = CreateWindowExW(0, L"BUTTON", L"Insert", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                           0, 0, 10, 10, d.window, (HMENU)(UINT_PTR)ID_OK, instance, NULL);
    d.cancel = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                               0, 0, 10, 10, d.window, (HMENU)(UINT_PTR)ID_CANCEL, instance, NULL);
    d.hint = CreateWindowExW(0, L"STATIC", L"Ctrl+Enter inserts   Esc cancels", WS_CHILD | WS_VISIBLE,
                             0, 0, 10, 10, d.window, NULL, instance, NULL);
    HWND parts[] = { d.label, d.combo, d.ok, d.cancel, d.hint };
    for (size_t i = 0; i < _countof(parts); ++i) SendMessageW(parts[i], WM_SETFONT, (WPARAM)d.font, TRUE);
    if (colors->dark) {
        SetWindowTheme(d.combo, L"DarkMode_CFD", NULL);
        SetWindowTheme(d.ok, L"DarkMode_Explorer", NULL);
        SetWindowTheme(d.cancel, L"DarkMode_Explorer", NULL);
    }
    for (int i = 0; i < (int)_countof(kLanguages); ++i) {
        SendMessageW(d.combo, CB_ADDSTRING, 0, (LPARAM)Tr(kLanguages[i].name));
    }
    SendMessageW(d.combo, CB_SETCURSEL, (WPARAM)d.language, 0);

    /* the code box: monospace, 10 pt, the code palette, tabs every 4 characters */
    COLORREF palette[K_COUNT], code_back;
    Palette(dark_code, palette, &code_back);
    SendMessageW(d.edit, EM_SETBKGNDCOLOR, 0, (LPARAM)code_back);
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    format.dwMask = CFM_FACE | CFM_SIZE | CFM_COLOR | CFM_BACKCOLOR;
    wcscpy_s(format.szFaceName, _countof(format.szFaceName), L"Consolas");
    format.yHeight = 200;
    format.crTextColor = palette[K_BASE];
    format.crBackColor = code_back;
    SendMessageW(d.edit, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&format);
    PARAFORMAT2 para = { 0 };
    para.cbSize = sizeof(para);
    para.dwMask = PFM_TABSTOPS;
    para.cTabCount = 32;
    for (int i = 0; i < 32; ++i) para.rgxTabs[i] = (i + 1) * 440; /* 4 characters of 10 pt Consolas, in twips */
    SendMessageW(d.edit, EM_SETPARAFORMAT, 0, (LPARAM)&para);
    SendMessageW(d.edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELONG(Sc(&d, 6), Sc(&d, 6)));
    SendMessageW(d.edit, EM_SETEVENTMASK, 0, ENM_CHANGE);
    if (initial && *initial) {
        SETTEXTEX set = { ST_DEFAULT, 1200 };
        SendMessageW(d.edit, EM_SETTEXTEX, (WPARAM)&set, (LPARAM)initial);
    }
    Layout(&d);
    Rehighlight(&d);

    if (owner) EnableWindow(owner, FALSE);
    ShowWindow(d.window, SW_SHOW);
    SetForegroundWindow(d.window);
    SetFocus(d.edit);
    SendMessageW(d.edit, EM_SETSEL, 0, 0);

    MSG msg;
    BOOL quit = FALSE;
    while (!d.done) {
        BOOL got = GetMessageW(&msg, NULL, 0, 0);
        if (got <= 0) { quit = (got == 0); d.done = TRUE; break; }
        if (msg.message == WM_KEYDOWN && (msg.hwnd == d.window || IsChild(d.window, msg.hwnd))) {
            if (msg.wParam == VK_ESCAPE && !SendMessageW(d.combo, CB_GETDROPPEDSTATE, 0, 0)) {
                d.done = TRUE;
                break;
            }
            if (msg.wParam == VK_RETURN && (GetKeyState(VK_CONTROL) & 0x8000)) {
                d.accepted = TRUE;
                d.done = TRUE;
                break;
            }
            if (msg.wParam == VK_TAB && msg.hwnd != d.edit) {
                /* Tab moves between the controls; inside the code box it types a tab. */
                HWND next = GetNextDlgTabItem(d.window, msg.hwnd, (GetKeyState(VK_SHIFT) & 0x8000) != 0);
                if (next) SetFocus(next);
                continue;
            }
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    WCHAR *result = NULL;
    if (d.accepted) {
        result = ReadCode(d.edit);
        if (language) *language = d.language;
    }
    if (owner) EnableWindow(owner, TRUE);
    DestroyWindow(d.window);
    if (owner) SetForegroundWindow(owner);
    DeleteObject(d.back);
    DeleteObject(d.font);
    if (quit) PostQuitMessage(0);
    return result;
}

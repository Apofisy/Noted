#define NOTED_I18N_IMPLEMENTATION
#include "i18n.h"
#include "noted_resources.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static const wchar_t *const kCodes[LANG_COUNT] = { L"en", L"de", L"es", L"fr", L"it", L"pt", L"zh", L"hi", L"pl" };
static const wchar_t *const kNames[LANG_COUNT] = {
    L"English", L"Deutsch", L"Espa\x00F1ol", L"Fran\x00E7" L"ais", L"Italiano", L"Portugu\x00EAs",
    L"\x7B80\x4F53\x4E2D\x6587", L"\x0939\x093F\x0928\x094D\x0926\x0940", L"Polski"
};

typedef struct {
    const wchar_t *english, *translated;
} Entry;

static Entry *g_table;
static size_t g_slots; /* a power of two */
static int g_language = LANG_EN;

static unsigned Hash(const wchar_t *s)
{
    unsigned h = 2166136261u;
    for (; *s; ++s) h = (h ^ (unsigned)*s) * 16777619u;
    return h;
}

/* The file writes \n, \t, \0, \" , \\, \xNNNN, \uNNNN and \UNNNNNNNN the way the C source does. */
static wchar_t *Unescape(const wchar_t *s, size_t length)
{
    wchar_t *out = (wchar_t *)malloc((length + 2) * sizeof(wchar_t));
    if (!out) return NULL;
    size_t o = 0;
    for (size_t i = 0; i < length; ++i) {
        if (s[i] != L'\\' || i + 1 >= length) {
            out[o++] = s[i];
            continue;
        }
        wchar_t c = s[++i];
        int digits = c == L'x' || c == L'u' ? 4 : c == L'U' ? 8 : 0;
        if (digits) {
            unsigned long value = 0;
            int n = 0;
            while (n < digits && i + 1 < length) {
                wchar_t d = s[i + 1];
                int v = d >= L'0' && d <= L'9' ? d - L'0' : d >= L'a' && d <= L'f' ? d - L'a' + 10
                        : d >= L'A' && d <= L'F' ? d - L'A' + 10 : -1;
                if (v < 0) break;
                value = value * 16 + (unsigned long)v;
                ++i;
                ++n;
            }
            if (value > 0xFFFF) {
                value -= 0x10000;
                out[o++] = (wchar_t)(0xD800 + (value >> 10));
                out[o++] = (wchar_t)(0xDC00 + (value & 0x3FF));
            } else {
                out[o++] = (wchar_t)value;
            }
        } else {
            out[o++] = c == L'n' ? L'\n' : c == L't' ? L'\t' : c == L'r' ? L'\r' : c;
        }
    }
    out[o] = 0;
    return out;
}

/* The kinds of value a format string takes, in order ("ds" for "%d note%s"). A translation must
 * take exactly the same, or showing it could crash. */
static void Arguments(const wchar_t *format, char *out, size_t capacity)
{
    size_t o = 0;
    for (const wchar_t *p = format; *p; ++p) {
        if (*p != L'%') continue;
        ++p;
        if (*p == L'%') continue;
        while (*p && wcschr(L"-+#0123456789.*", *p)) {
            if (*p == L'*' && o + 1 < capacity) out[o++] = '*';
            ++p;
        }
        while (*p && wcschr(L"lhz", *p)) {
            if (o + 1 < capacity) out[o++] = (char)*p;
            ++p;
        }
        if (!*p) break;
        if (wcschr(L"diuxXcsfg", *p)) {
            if (o + 1 < capacity) out[o++] = (char)*p;
        }
    }
    out[o] = 0;
}

int I18nLoadTable(const char *utf8, size_t bytes, int language)
{
    free(g_table); /* the strings themselves live until the program ends */
    g_table = NULL;
    g_slots = 0;
    g_language = language;
    if (language <= LANG_EN || language >= LANG_COUNT || !utf8 || !bytes) return 0;
    int chars = MultiByteToWideChar(CP_UTF8, 0, utf8, (int)bytes, NULL, 0);
    wchar_t *text = (wchar_t *)malloc(((size_t)chars + 1) * sizeof(wchar_t));
    if (!text) return 0;
    MultiByteToWideChar(CP_UTF8, 0, utf8, (int)bytes, text, chars);
    text[chars] = 0;
    g_slots = 8192;
    g_table = (Entry *)calloc(g_slots, sizeof(Entry));
    if (!g_table) {
        free(text);
        g_slots = 0;
        return 0;
    }
    int count = 0;
    for (wchar_t *line = text; *line;) {
        wchar_t *end = line;
        while (*end && *end != L'\n' && *end != L'\r') ++end;
        wchar_t *field[LANG_COUNT];
        size_t size[LANG_COUNT];
        int fields = 0;
        for (wchar_t *p = line; fields < LANG_COUNT;) {
            wchar_t *stop = p;
            while (stop < end && *stop != L'\t') ++stop;
            field[fields] = p;
            size[fields++] = (size_t)(stop - p);
            if (stop >= end) break;
            p = stop + 1;
        }
        if (fields > language && size[0] && size[language] && (size_t)count < g_slots / 2) {
            wchar_t *english = Unescape(field[0], size[0]);
            wchar_t *translated = Unescape(field[language], size[language]);
            char want[48] = "", have[48] = "";
            if (english && translated) {
                Arguments(english, want, sizeof(want));
                Arguments(translated, have, sizeof(have));
            }
            if (english && translated && strcmp(want, have) == 0) {
                size_t at = Hash(english) & (g_slots - 1);
                while (g_table[at].english && wcscmp(g_table[at].english, english) != 0) at = (at + 1) & (g_slots - 1);
                if (!g_table[at].english) {
                    g_table[at].english = english;
                    g_table[at].translated = translated;
                    ++count;
                }
            } else {
                free(english);
                free(translated);
            }
        }
        line = end;
        while (*line == L'\n' || *line == L'\r') ++line;
    }
    free(text);
    return count;
}

const wchar_t *Tr(const wchar_t *english)
{
    if (!g_table || !english || IS_INTRESOURCE(english) || !*english) return english;
    size_t at = Hash(english) & (g_slots - 1);
    while (g_table[at].english) {
        if (wcscmp(g_table[at].english, english) == 0) return g_table[at].translated;
        at = (at + 1) & (g_slots - 1);
    }
    return english;
}

int I18nLanguage(void)
{
    return g_language;
}

const wchar_t *I18nLanguageName(int language)
{
    return language >= 0 && language < LANG_COUNT ? kNames[language] : L"";
}

static int WindowsLanguage(void)
{
    switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
    case LANG_GERMAN: return LANG_DE;
    case LANG_SPANISH: return LANG_ES;
    case LANG_FRENCH: return LANG_FR;
    case LANG_ITALIAN: return LANG_IT;
    case LANG_PORTUGUESE: return LANG_PT;
    case LANG_CHINESE: return LANG_ZH;
    case LANG_HINDI: return LANG_HI;
    case LANG_POLISH: return LANG_PL;
    default: return LANG_EN;
    }
}

void I18nInit(const wchar_t *settings_path)
{
    int language = WindowsLanguage();
    wchar_t code[8] = L"";
    if (settings_path) GetPrivateProfileStringW(L"Noted", L"AppLanguage", L"", code, 8, settings_path);
    for (int i = 0; i < LANG_COUNT; ++i) {
        if (_wcsicmp(code, kCodes[i]) == 0) language = i;
    }
    I18nUseLanguage(language);
}

void I18nUseLanguage(int language)
{
    HRSRC found = FindResourceW(NULL, MAKEINTRESOURCEW(IDR_TRANSLATIONS), (LPCWSTR)RT_RCDATA);
    HGLOBAL loaded = found ? LoadResource(NULL, found) : NULL;
    const char *bytes = loaded ? (const char *)LockResource(loaded) : NULL;
    I18nLoadTable(bytes, bytes ? SizeofResource(NULL, found) : 0, language);
}

BOOL I18nSaveLanguage(const wchar_t *settings_path, int language)
{
    if (language < 0 || language >= LANG_COUNT) return FALSE;
    return WritePrivateProfileStringW(L"Noted", L"AppLanguage", kCodes[language], settings_path);
}

BOOL I18nAppendMenu(HMENU menu, UINT flags, UINT_PTR id, const wchar_t *text)
{
    if (!(flags & (MF_SEPARATOR | MF_BITMAP | MF_OWNERDRAW))) text = Tr(text);
    return AppendMenuW(menu, flags, id, text);
}

BOOL I18nInsertMenu(HMENU menu, UINT position, UINT flags, UINT_PTR id, const wchar_t *text)
{
    if (!(flags & (MF_SEPARATOR | MF_BITMAP | MF_OWNERDRAW))) text = Tr(text);
    return InsertMenuW(menu, position, flags, id, text);
}

int I18nMessageBox(HWND owner, const wchar_t *text, const wchar_t *caption, UINT flags)
{
    return MessageBoxW(owner, Tr(text), Tr(caption), flags);
}

static BOOL HoldsInterfaceText(const wchar_t *class_name)
{
    if (IS_INTRESOURCE(class_name)) return FALSE;
    return _wcsicmp(class_name, L"BUTTON") == 0 || _wcsicmp(class_name, L"STATIC") == 0 ||
           _wcsicmp(class_name, L"#32770") == 0 || _wcsnicmp(class_name, L"Noted", 5) == 0;
}

HWND I18nCreateWindowEx(DWORD ex, const wchar_t *class_name, const wchar_t *name, DWORD style, int x, int y,
                        int width, int height, HWND parent, HMENU menu, HINSTANCE instance, void *param)
{
    /* The manager is found by its English title (by the installer, for one), so it keeps it. */
    if (name && HoldsInterfaceText(class_name) && wcscmp(name, L"Noted - Notes") != 0) name = Tr(name);
    return CreateWindowExW(ex, class_name, name, style, x, y, width, height, parent, menu, instance, param);
}

BOOL I18nSetWindowText(HWND window, const wchar_t *text)
{
    wchar_t name[64];
    if (text && GetClassNameW(window, name, 64) > 0 && HoldsInterfaceText(name) &&
        wcscmp(name, L"NotedStickyWindow") != 0) {
        text = Tr(text);
    }
    return SetWindowTextW(window, text);
}

int I18nDrawText(HDC dc, const wchar_t *text, int length, RECT *rect, UINT format)
{
    return DrawTextW(dc, length == -1 ? Tr(text) : text, length, rect, format);
}

/* A file type list is "name\0pattern\0name\0pattern\0\0": the names are translated, the patterns kept. */
static void TranslateFilter(const wchar_t *filter, wchar_t *out, size_t capacity)
{
    size_t used = 0;
    for (int part = 0; *filter; ++part, filter += wcslen(filter) + 1) {
        const wchar_t *text = part % 2 ? filter : Tr(filter);
        const size_t length = wcslen(text) + 1;
        if (used + length + 1 > capacity) break;
        wmemcpy(out + used, text, length);
        used += length;
    }
    out[used] = 0;
}

static BOOL FileDialog(OPENFILENAMEW *dialog, BOOL save)
{
    const wchar_t *filter = dialog->lpstrFilter, *title = dialog->lpstrTitle;
    wchar_t translated[1024];
    if (filter) {
        TranslateFilter(filter, translated, _countof(translated));
        dialog->lpstrFilter = translated;
    }
    if (title) dialog->lpstrTitle = Tr(title);
    const BOOL ok = save ? GetSaveFileNameW(dialog) : GetOpenFileNameW(dialog);
    dialog->lpstrFilter = filter;
    dialog->lpstrTitle = title;
    return ok;
}

BOOL I18nGetOpenFileName(OPENFILENAMEW *dialog) { return FileDialog(dialog, FALSE); }
BOOL I18nGetSaveFileName(OPENFILENAMEW *dialog) { return FileDialog(dialog, TRUE); }

int I18nPrintf(wchar_t *buffer, size_t capacity, const wchar_t *format, ...)
{
    va_list values;
    va_start(values, format);
    /* a translation can be longer than the English the buffer was sized for: cut it rather than fail */
    int written = _vsnwprintf_s(buffer, capacity, _TRUNCATE, Tr(format), values);
    va_end(values);
    return written < 0 ? (int)wcslen(buffer) : written;
}

#include "links.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>

#define HREF_BYTES (PASTED_TARGET_MAX * 3)
#define LABEL_BYTES (PASTED_LABEL_MAX * 3)

typedef struct {
    char href[HREF_BYTES];
    char label[LABEL_BYTES];
    size_t label_length;
    BOOL open;
} Anchor;

static BOOL IsSpaceLike(WCHAR c)
{
    return iswspace(c) || c == 0x00A0 || c == 0x000B;
}

/* "&amp;" and friends, in place. */
static void DecodeEntities(WCHAR *text)
{
    static const struct {
        const WCHAR *name;
        WCHAR value;
    } named[] = { { L"amp;", L'&' },     { L"lt;", L'<' },      { L"gt;", L'>' },      { L"quot;", L'"' },
                  { L"apos;", L'\'' },   { L"nbsp;", 0x00A0 },  { L"ndash;", 0x2013 }, { L"mdash;", 0x2014 },
                  { L"rsquo;", 0x2019 }, { L"lsquo;", 0x2018 }, { L"hellip;", 0x2026 } };
    WCHAR *out = text;
    const WCHAR *in = text;
    while (*in) {
        if (*in != L'&') {
            *out++ = *in++;
            continue;
        }
        if (in[1] == L'#') {
            WCHAR *end = NULL;
            BOOL hex = in[2] == L'x' || in[2] == L'X';
            unsigned long code = wcstoul(in + (hex ? 3 : 2), &end, hex ? 16 : 10);
            if (end && *end == L';' && code > 0 && code <= 0x10FFFF) {
                if (code > 0xFFFF) {
                    code -= 0x10000;
                    *out++ = (WCHAR)(0xD800 + (code >> 10));
                    *out++ = (WCHAR)(0xDC00 + (code & 0x3FF));
                } else {
                    *out++ = (WCHAR)code;
                }
                in = end + 1;
                continue;
            }
        } else {
            size_t i = 0;
            for (; i < _countof(named); ++i) {
                size_t length = wcslen(named[i].name);
                if (wcsncmp(in + 1, named[i].name, length) == 0) {
                    *out++ = named[i].value;
                    in += length + 1;
                    break;
                }
            }
            if (i < _countof(named)) continue;
        }
        *out++ = *in++;
    }
    *out = L'\0';
}

static WCHAR *FromUtf8(const char *bytes, size_t length)
{
    int needed = length ? MultiByteToWideChar(CP_UTF8, 0, bytes, (int)length, NULL, 0) : 0;
    if (needed < 0) return NULL;
    WCHAR *text = (WCHAR *)calloc((size_t)needed + 1, sizeof(WCHAR));
    if (text && needed) MultiByteToWideChar(CP_UTF8, 0, bytes, (int)length, text, needed);
    return text;
}

static void FinishAnchor(Anchor *anchor, PastedLink *links, int capacity, int *count)
{
    if (!anchor->open) return;
    WCHAR *label = FromUtf8(anchor->label, anchor->label_length);
    WCHAR *target = FromUtf8(anchor->href, strlen(anchor->href));
    anchor->label_length = 0;
    if (label && target && *count < capacity) {
        DecodeEntities(label);
        DecodeEntities(target);
        /* one space between words, none around them */
        WCHAR *out = label;
        for (const WCHAR *in = label; *in; ++in) {
            if (!IsSpaceLike(*in)) {
                *out++ = *in;
            } else if (out > label && out[-1] != L' ') {
                *out++ = L' ';
            }
        }
        if (out > label && out[-1] == L' ') --out;
        *out = L'\0';
        BOOL good = _wcsnicmp(target, L"https://", 8) == 0 || _wcsnicmp(target, L"http://", 7) == 0 ||
                    _wcsnicmp(target, L"mailto:", 7) == 0;
        for (const WCHAR *c = target; good && *c; ++c) good = !iswspace(*c) && *c >= 32;
        if (good && label[0] && wcslen(label) <= PASTED_LABEL_MAX && wcslen(target) < PASTED_TARGET_MAX) {
            links[*count].text = label;
            links[*count].target = target;
            ++*count;
            return;
        }
    }
    free(label);
    free(target);
}

/* The value of href="..." inside a tag. */
static BOOL ReadHref(const char *tag, const char *end, char *out, size_t capacity)
{
    for (const char *p = tag; p + 5 < end; ++p) {
        if (_strnicmp(p, "href", 4) != 0 || (unsigned char)p[-1] > ' ') continue;
        const char *v = p + 4;
        while (v < end && (unsigned char)*v <= ' ') ++v;
        if (v >= end || *v != '=') continue;
        ++v;
        while (v < end && (unsigned char)*v <= ' ') ++v;
        char quote = v < end && (*v == '"' || *v == '\'') ? *v++ : 0;
        size_t length = 0;
        while (v < end && (quote ? *v != quote : (unsigned char)*v > ' ')) {
            if (length + 1 >= capacity) return FALSE;
            out[length++] = *v++;
        }
        out[length] = '\0';
        return length > 0;
    }
    return FALSE;
}

static BOOL TagIs(const char *name, size_t length, const char *wanted)
{
    return strlen(wanted) == length && _strnicmp(name, wanted, length) == 0;
}

int LinksFromHtml(const char *data, size_t bytes, PastedLink *links, int capacity)
{
    if (!data || capacity <= 0) return 0;
    size_t length = 0;
    while (length < bytes && data[length]) ++length;
    const char *end = data + length;
    const char *p = (const char *)memchr(data, '<', length);
    if (!p) return 0;
    char *copy_check = (char *)malloc(length + 1);
    if (!copy_check) return 0;
    memcpy(copy_check, data, length);
    copy_check[length] = '\0';
    BOOL in_fragment = strstr(copy_check, "<!--StartFragment") == NULL;
    free(copy_check);

    Anchor *anchor = (Anchor *)calloc(1, sizeof(*anchor));
    if (!anchor) return 0;
    int count = 0;
    while (p < end) {
        if (*p != '<') {
            if (anchor->open && in_fragment && anchor->label_length + 1 < LABEL_BYTES) {
                anchor->label[anchor->label_length++] = *p;
            }
            ++p;
            continue;
        }
        if (end - p >= 4 && memcmp(p, "<!--", 4) == 0) {
            const char *close = p + 4;
            while (close + 3 <= end && memcmp(close, "-->", 3) != 0) ++close;
            if (end - p >= 17 && memcmp(p + 4, "StartFragment", 13) == 0) {
                in_fragment = TRUE;
            } else if (end - p >= 15 && memcmp(p + 4, "EndFragment", 11) == 0) {
                if (in_fragment) FinishAnchor(anchor, links, capacity, &count);
                in_fragment = FALSE;
            }
            p = close + 3 <= end ? close + 3 : end;
            continue;
        }
        const char *close = p + 1;
        char quote = 0;
        for (; close < end; ++close) {
            if (quote) {
                if (*close == quote) quote = 0;
            } else if ((*close == '"' || *close == '\'') && close[-1] == '=') {
                quote = *close;
            } else if (*close == '>') {
                break;
            }
        }
        const char *name = p + 1;
        BOOL closing = name < close && *name == '/';
        if (closing) ++name;
        size_t name_length = 0;
        while (name + name_length < close && (unsigned char)name[name_length] > ' ' && name[name_length] != '/') {
            ++name_length;
        }
        if (TagIs(name, name_length, "a")) {
            if (in_fragment) FinishAnchor(anchor, links, capacity, &count);
            anchor->open = !closing && ReadHref(name + name_length, close, anchor->href, sizeof(anchor->href));
            anchor->label_length = 0;
        } else if (!closing && (TagIs(name, name_length, "style") || TagIs(name, name_length, "script"))) {
            const char *q = close;
            while (q + 2 < end && !(q[0] == '<' && q[1] == '/')) ++q;
            p = q + 2 < end ? q : end;
            continue;
        } else if (anchor->open && in_fragment &&
                   (TagIs(name, name_length, "br") || TagIs(name, name_length, "p") ||
                    TagIs(name, name_length, "div") || TagIs(name, name_length, "li"))) {
            if (anchor->label_length + 1 < LABEL_BYTES) anchor->label[anchor->label_length++] = ' ';
        }
        p = close < end ? close + 1 : end;
    }
    if (in_fragment) FinishAnchor(anchor, links, capacity, &count);
    free(anchor);
    return count;
}

int LinksFromClipboard(HWND owner, PastedLink *links, int capacity)
{
    UINT format = RegisterClipboardFormatW(L"HTML Format");
    if (!format || !IsClipboardFormatAvailable(format) || !OpenClipboard(owner)) return 0;
    int count = 0;
    HANDLE handle = GetClipboardData(format);
    if (handle) {
        SIZE_T bytes = GlobalSize(handle);
        const char *data = (const char *)GlobalLock(handle);
        if (data) {
            if (bytes <= 8u * 1024u * 1024u) count = LinksFromHtml(data, bytes, links, capacity);
            GlobalUnlock(handle);
        }
    }
    CloseClipboard();
    return count;
}

void LinksFree(PastedLink *links, int count)
{
    for (int i = 0; i < count; ++i) {
        free(links[i].text);
        free(links[i].target);
        links[i].text = NULL;
        links[i].target = NULL;
    }
}

BOOL LinkFindLabel(const WCHAR *text, LONG length, LONG from, const WCHAR *label, LONG *start, LONG *end)
{
    if (!label || !label[0] || from < 0) return FALSE;
    for (LONG i = from; i < length; ++i) {
        LONG j = i;
        const WCHAR *k = label;
        while (*k && j < length) {
            if (*k == L' ') {
                if (!IsSpaceLike(text[j])) break;
                while (j < length && IsSpaceLike(text[j])) ++j;
                ++k;
            } else if (text[j] == *k) {
                ++j;
                ++k;
            } else {
                break;
            }
        }
        if (!*k) {
            *start = i;
            *end = j;
            return TRUE;
        }
    }
    return FALSE;
}

static BOOL InList(const WCHAR *word, size_t length, const WCHAR *list)
{
    for (const WCHAR *p = list; *p;) {
        size_t n = wcscspn(p, L" ");
        if (n == length && wcsncmp(p, word, n) == 0) return TRUE;
        p += n;
        while (*p == L' ') ++p;
    }
    return FALSE;
}

static BOOL IsHostChar(WCHAR c)
{
    return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'-';
}

BOOL LinkIsBare(const WCHAR *text, LONG length, WCHAR *target, size_t capacity)
{
    if (length < 4 || (size_t)length + 9 > capacity) return FALSE;
    if (_wcsnicmp(text, L"www.", 4) == 0) return FALSE; /* the editor links these itself */
    for (LONG i = 0; i < length; ++i) {
        if (IsSpaceLike(text[i]) || text[i] == L'@' || text[i] == L'\\' || text[i] < 32) return FALSE;
        if (text[i] == L':' && i + 2 < length && text[i + 1] == L'/' && text[i + 2] == L'/') return FALSE;
    }
    LONG host = 0;
    while (host < length && text[host] != L'/' && text[host] != L'?' && text[host] != L'#' && text[host] != L':') {
        ++host;
    }
    int labels = 0;
    LONG label = 0, last = 0, previous_length = 0;
    for (LONG i = 0; i <= host; ++i) {
        if (i < host && text[i] != L'.') {
            if (!IsHostChar(text[i])) return FALSE;
            continue;
        }
        if (i == label || text[label] == L'-' || text[i - 1] == L'-') return FALSE;
        ++labels;
        if (i < host) previous_length = i - label;
        last = label;
        label = i + 1;
    }
    if (labels < 2) return FALSE;
    if (host < length && text[host] == L':' && !(host + 1 < length && iswdigit(text[host + 1]))) return FALSE;
    BOOL path = host < length;
    if (!path && labels == 2 && previous_length < 2) return FALSE;
    /* endings that are rarely anything but an address; file name endings (.txt, .zip, .py) stay out */
    static const WCHAR strong[] = L"com org net edu gov io co uk ie it de fr es nl ch se dk fi pt eu ca au nz "
                                  L"jp br pl info biz app dev ai tv online";
    /* these double as ordinary words ("log.in", "sign.me"), so a path has to follow */
    static const WCHAR weak[] = L"me in no be at us ru cn gr ua xyz site shop tech cloud store";
    size_t ending = (size_t)(host - last);
    if (!InList(text + last, ending, strong) && !(path && InList(text + last, ending, weak))) return FALSE;
    swprintf_s(target, capacity, L"https://%.*s", (int)length, text);
    return TRUE;
}

BOOL LinkNextBare(const WCHAR *text, LONG length, LONG from, LONG *start, LONG *end, WCHAR *target,
                  size_t capacity)
{
    LONG i = from < 0 ? 0 : from;
    while (i < length) {
        while (i < length && (IsSpaceLike(text[i]) || text[i] == 0xFFFC)) ++i;
        LONG a = i;
        while (i < length && !IsSpaceLike(text[i]) && text[i] != 0xFFFC) ++i;
        LONG b = i;
        while (a < b && wcschr(L"([{<\"'\x201C\x2018", text[a])) ++a;
        while (b > a && wcschr(L".,;:!?)]}>\"'\x201D\x2019", text[b - 1])) --b;
        if (b > a && LinkIsBare(text + a, b - a, target, capacity)) {
            *start = a;
            *end = b;
            return TRUE;
        }
    }
    return FALSE;
}

void LinkCompleteAddress(const WCHAR *written, WCHAR *out, size_t capacity)
{
    if (!capacity) return;
    while (*written == L' ') ++written;
    if (wcsncmp(written, L"HYPERLINK ", 10) == 0) {
        const WCHAR *from = written + 10;
        while (*from == L' ') ++from;
        WCHAR stop = L' ';
        if (*from == L'"') {
            stop = L'"';
            ++from;
        }
        size_t n = 0;
        while (from[n] && from[n] != stop) ++n;
        WCHAR address[PASTED_TARGET_MAX];
        wcsncpy_s(address, _countof(address), from, n < _countof(address) ? n : _countof(address) - 1);
        wcsncpy_s(out, capacity, address, _TRUNCATE);
        return;
    }
    const WCHAR *at = wcschr(written, L'@');
    if (_wcsnicmp(written, L"www.", 4) == 0) {
        _snwprintf_s(out, capacity, _TRUNCATE, L"https://%s", written);
    } else if (at && at != written && wcschr(at, L'.') && !wcschr(written, L':') && !wcschr(written, L'/') &&
               !wcschr(written, L'\\') && !wcschr(written, L' ')) {
        _snwprintf_s(out, capacity, _TRUNCATE, L"mailto:%s", written);
    } else if (!LinkIsBare(written, (LONG)wcslen(written), out, capacity)) {
        wcsncpy_s(out, capacity, written, _TRUNCATE);
    }
}

/* Does the name end as a program or script does? Changes `name`. */
BOOL LinkEndsAsProgram(WCHAR *name)
{
    static const WCHAR *risky[] = {
        L".xlam", L".xlsb", L".rdp", L".website",
        L".exe", L".com", L".bat", L".cmd", L".scr", L".pif", L".lnk", L".msi", L".msp",
        L".mst", L".js", L".jse", L".vbs", L".vbe", L".wsf", L".wsh", L".ps1", L".psm1",
        L".psd1", L".hta", L".cpl", L".jar", L".reg", L".dll", L".chm", L".url", L".inf",
        L".scf", L".gadget", L".application", L".appref-ms", L".library-ms", L".search-ms",
        L".settingcontent-ms", L".msc", L".xll", L".wll", L".docm", L".xlsm", L".pptm",
        L".iso", L".img", L".vhd", L".vhdx", L".appx", L".msix", L".py", L".pyw", L".sh",
        L".ade", L".adp", L".mde", L".mdb", L".diagcab", L".diagcfg", L".diagpkg", L".grp",
        L".appinstaller", L".msixbundle", L".appxbundle", L".xla", L".xlm", L".ppam", L".dotm", L".xltm", L".wsc",
        L".sct", L".xbap", L".msu", L".ppkg", L".theme", L".themepack"
    };
    /* Windows ignores trailing dots and spaces. */
    WCHAR *end = name + wcslen(name);
    while (end > name && (end[-1] == L'.' || end[-1] == L' ')) *--end = L'\0';
    WCHAR *slash = name;
    for (WCHAR *c = name; *c; ++c) {
        if (*c == L'/' || *c == L'\\') slash = c;
    }
    WCHAR *colon = wcschr(slash, L':');
    if (colon && colon != name + 1) *colon = L'\0'; /* an alternate data stream */
    WCHAR *dot = wcsrchr(slash, L'.');
    if (!dot) return FALSE;
    for (size_t i = 0; i < _countof(risky); ++i) {
        if (_wcsicmp(dot, risky[i]) == 0) return TRUE;
    }
    return FALSE;
}

BOOL LinkOpensAsData(const WCHAR *name)
{
    static const WCHAR *plain[] = {
        L".png", L".jpg", L".jpeg", L".gif", L".bmp", L".tif", L".tiff", L".webp", L".heic",
        L".pdf", L".txt", L".md", L".log", L".csv", L".docx", L".xlsx", L".pptx",
        L".mp3", L".wav", L".m4a", L".ogg", L".flac", L".mp4", L".m4v", L".mov", L".avi", L".mkv", L".webm"
    };
    WCHAR kept[MAX_PATH];
    if (wcslen(name) >= _countof(kept)) return FALSE;
    wcscpy_s(kept, _countof(kept), name);
    /* Windows ignores trailing dots and spaces. */
    WCHAR *end = kept + wcslen(kept);
    while (end > kept && (end[-1] == L'.' || end[-1] == L' ')) *--end = L'\0';
    WCHAR *dot = wcsrchr(kept, L'.');
    if (!dot) return FALSE;
    for (size_t i = 0; i < _countof(plain); ++i) {
        if (_wcsicmp(dot, plain[i]) == 0) return TRUE;
    }
    return FALSE;
}

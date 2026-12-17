/* Spelling review for Noted, on the Windows Spell Checking API. */
#include "spell_review.h"

#include <windows.h>
#include <objidl.h>
#include <richedit.h>
#include <spellcheck.h>

#include <string>
#include <utility>
#include <vector>
#include "i18n.h"

namespace {

ISpellCheckerFactory *g_factory;
ISpellChecker *g_checker;
std::wstring g_checker_language;

ISpellCheckerFactory *Factory()
{
    static bool tried = false;
    if (!g_factory && !tried) {
        tried = true;
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (FAILED(CoCreateInstance(__uuidof(SpellCheckerFactory), nullptr,
                                    CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&g_factory)))) {
            g_factory = nullptr;
        }
    }
    return g_factory;
}

ISpellChecker *Checker(const WCHAR *language)
{
    if (!language || !language[0]) return nullptr;
    if (g_checker && g_checker_language == language) return g_checker;
    ISpellCheckerFactory *factory = Factory();
    if (!factory) return nullptr;
    BOOL supported = FALSE;
    if (FAILED(factory->IsSupported(language, &supported)) || !supported) return nullptr;
    ISpellChecker *checker = nullptr;
    if (FAILED(factory->CreateSpellChecker(language, &checker)) || !checker) {
        return nullptr;
    }
    if (g_checker) g_checker->Release();
    g_checker = checker;
    g_checker_language = language;
    return g_checker;
}

std::wstring EditorText(HWND editor, LONG from)
{
    GETTEXTLENGTHEX query = { GTL_NUMCHARS | GTL_PRECISE, 1200 };
    LONG total = (LONG)SendMessageW(editor, EM_GETTEXTLENGTHEX, (WPARAM)&query, 0);
    if (total <= from) return std::wstring();
    std::wstring text((size_t)(total - from) + 1, L'\0');
    TEXTRANGEW range = { { from, total }, &text[0] };
    LONG copied = (LONG)SendMessageW(editor, EM_GETTEXTRANGE, 0, (LPARAM)&range);
    if (copied < 0) copied = 0;
    text.resize((size_t)copied);
    return text;
}

/* ---- Review dialog ------------------------------------------------------- */
const wchar_t REVIEW_CLASS[] = L"NotedSpellReview";
enum {
    ID_WORD = 201, ID_CONTEXT, ID_LIST, ID_CHANGE, ID_CHANGE_ALL, ID_IGNORE,
    ID_IGNORE_ALL, ID_ADD, ID_LANGUAGE
};

struct Review {
    HWND window = nullptr;
    HWND editor = nullptr;
    ISpellChecker *checker = nullptr;
    std::wstring language_name;
    LONG cursor = 0;
    LONG start = 0;
    LONG length = 0;
    std::wstring word;
    CORRECTIVE_ACTION action = CORRECTIVE_ACTION_NONE;
    std::vector<std::pair<std::wstring, std::wstring>> change_all;
    int changes = 0;
    bool finished = false;
    bool done = false;
    HFONT font = nullptr;
    HFONT big = nullptr;
};

void Replace(Review &r, LONG start, LONG length, const std::wstring &with)
{
    CHARRANGE range = { start, start + length };
    if (with.empty() && start > 0) {
        /* Deleting a repeated word: take the space before it too. */
        WCHAR before[2] = {};
        TEXTRANGEW probe = { { start - 1, start }, before };
        SendMessageW(r.editor, EM_GETTEXTRANGE, 0, (LPARAM)&probe);
        if (before[0] == L' ') range.cpMin -= 1;
    }
    SendMessageW(r.editor, EM_EXSETSEL, 0, (LPARAM)&range);
    SendMessageW(r.editor, EM_REPLACESEL, TRUE, (LPARAM)with.c_str());
    r.cursor = range.cpMin + (LONG)with.size();
    ++r.changes;
}

void EnableButtons(Review &r, bool enabled)
{
    const int ids[] = { ID_CHANGE, ID_CHANGE_ALL, ID_IGNORE, ID_IGNORE_ALL, ID_ADD,
                        ID_LIST };
    for (int id : ids) EnableWindow(GetDlgItem(r.window, id), enabled);
}

void ShowContext(Review &r)
{
    LONG line = (LONG)SendMessageW(r.editor, EM_EXLINEFROMCHAR, 0, r.start);
    LONG line_start = (LONG)SendMessageW(r.editor, EM_LINEINDEX, line, 0);
    LONG line_length = (LONG)SendMessageW(r.editor, EM_LINELENGTH, line_start, 0);
    LONG from = max(line_start, r.start - 70);
    LONG to = min(line_start + line_length, r.start + r.length + 70);
    std::wstring text((size_t)max(0L, to - from) + 1, L'\0');
    TEXTRANGEW range = { { from, to }, &text[0] };
    LONG copied = (LONG)SendMessageW(r.editor, EM_GETTEXTRANGE, 0, (LPARAM)&range);
    text.resize((size_t)max(0L, copied));
    if (from > line_start) text = L"\x2026" + text;
    if (to < line_start + line_length) text += L"\x2026";
    SetDlgItemTextW(r.window, ID_CONTEXT, text.c_str());
}

void FindNext(Review &r)
{
    HWND list = GetDlgItem(r.window, ID_LIST);
    for (int guard = 0; guard < 10000; ++guard) {
        std::wstring text = EditorText(r.editor, r.cursor);
        IEnumSpellingError *errors = nullptr;
        ISpellingError *error = nullptr;
        if (text.empty() || FAILED(r.checker->Check(text.c_str(), &errors)) ||
            !errors || errors->Next(&error) != S_OK || !error) {
            if (errors) errors->Release();
            r.finished = true;
            SetDlgItemTextW(r.window, ID_WORD, L"\u2705  No more spelling mistakes.");
            SetDlgItemTextW(r.window, ID_CONTEXT,
                            r.changes ? L"Your changes are in the note." : L"");
            SendMessageW(list, LB_RESETCONTENT, 0, 0);
            EnableButtons(r, false);
            SetDlgItemTextW(r.window, IDCANCEL, L"Done");
            SetFocus(GetDlgItem(r.window, IDCANCEL));
            return;
        }
        ULONG index = 0, length = 0;
        error->get_StartIndex(&index);
        error->get_Length(&length);
        error->get_CorrectiveAction(&r.action);
        LPWSTR replacement = nullptr;
        if (r.action == CORRECTIVE_ACTION_REPLACE) error->get_Replacement(&replacement);
        error->Release();
        errors->Release();
        r.start = r.cursor + (LONG)index;
        r.length = (LONG)length;
        r.word = text.substr(index, length);

        bool replaced = false;
        for (const auto &pair : r.change_all) {
            if (pair.first == r.word) {
                Replace(r, r.start, r.length, pair.second);
                replaced = true;
                break;
            }
        }
        if (replaced) {
            if (replacement) CoTaskMemFree(replacement);
            continue;
        }

        CHARRANGE select = { r.start, r.start + r.length };
        SendMessageW(r.editor, EM_EXSETSEL, 0, (LPARAM)&select);
        SendMessageW(r.editor, EM_SCROLLCARET, 0, 0);
        std::wstring heading = r.action == CORRECTIVE_ACTION_DELETE
                                   ? std::wstring(Tr(L"Repeated word:  ")) + r.word
                                   : r.word;
        SetDlgItemTextW(r.window, ID_WORD, heading.c_str());
        ShowContext(r);
        SendMessageW(list, LB_RESETCONTENT, 0, 0);
        if (r.action == CORRECTIVE_ACTION_DELETE) {
            SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)Tr(L"(delete the repeated word)"));
        } else if (replacement) {
            SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)replacement);
        } else {
            IEnumString *suggestions = nullptr;
            if (SUCCEEDED(r.checker->Suggest(r.word.c_str(), &suggestions)) &&
                suggestions) {
                LPOLESTR item = nullptr;
                ULONG fetched = 0;
                int count = 0;
                while (count < 12 && suggestions->Next(1, &item, &fetched) == S_OK) {
                    SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)item);
                    CoTaskMemFree(item);
                    ++count;
                }
                suggestions->Release();
            }
        }
        if (replacement) CoTaskMemFree(replacement);
        bool any = SendMessageW(list, LB_GETCOUNT, 0, 0) > 0;
        if (any) SendMessageW(list, LB_SETCURSEL, 0, 0);
        else SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)Tr(L"(no suggestions)"));
        EnableButtons(r, true);
        EnableWindow(GetDlgItem(r.window, ID_CHANGE), any);
        EnableWindow(GetDlgItem(r.window, ID_CHANGE_ALL),
                     any && r.action != CORRECTIVE_ACTION_DELETE);
        SetDlgItemTextW(r.window, ID_CHANGE,
                        r.action == CORRECTIVE_ACTION_DELETE ? L"Delete" : L"Change");
        SetFocus(GetDlgItem(r.window, any ? ID_CHANGE : ID_IGNORE));
        return;
    }
}

std::wstring Chosen(Review &r)
{
    if (r.action == CORRECTIVE_ACTION_DELETE) return std::wstring();
    HWND list = GetDlgItem(r.window, ID_LIST);
    LRESULT index = SendMessageW(list, LB_GETCURSEL, 0, 0);
    if (index == LB_ERR) index = 0;
    LRESULT length = SendMessageW(list, LB_GETTEXTLEN, (WPARAM)index, 0);
    if (length == LB_ERR) return r.word;
    std::wstring text((size_t)length + 1, L'\0');
    SendMessageW(list, LB_GETTEXT, (WPARAM)index, (LPARAM)&text[0]);
    text.resize((size_t)length);
    return text;
}

HWND Add(HWND parent, const wchar_t *klass, const wchar_t *text, DWORD style, int x,
         int y, int w, int h, int id, HFONT font, DWORD ex = 0)
{
    HWND control = CreateWindowExW(ex, klass, text, WS_CHILD | WS_VISIBLE | style, x, y,
                                   w, h, parent, (HMENU)(INT_PTR)id,
                                   GetModuleHandleW(nullptr), nullptr);
    if (control) SendMessageW(control, WM_SETFONT, (WPARAM)font, TRUE);
    return control;
}

LRESULT CALLBACK ReviewProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    Review *r = reinterpret_cast<Review *>(GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message) {
    case WM_NCCREATE:
        r = reinterpret_cast<Review *>(((CREATESTRUCTW *)lparam)->lpCreateParams);
        r->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)r);
        break;
    case WM_CREATE: {
        HFONT f = r->font;
        Add(window, L"STATIC", L"Not in the dictionary:", 0, 16, 12, 300, 20, 0, f);
        Add(window, L"STATIC", L"", SS_NOPREFIX | SS_ENDELLIPSIS, 16, 32, 420, 30,
            ID_WORD, r->big);
        Add(window, L"STATIC", L"", SS_NOPREFIX, 16, 64, 420, 40, ID_CONTEXT, f);
        Add(window, L"STATIC", L"Suggestions:", 0, 16, 110, 200, 20, 0, f);
        Add(window, L"LISTBOX", L"", WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY, 16, 130, 272,
            150, ID_LIST, f, WS_EX_CLIENTEDGE);
        const struct { int id; const wchar_t *text; } buttons[] = {
            { ID_CHANGE, L"Change" },        { ID_CHANGE_ALL, L"Change all" },
            { ID_IGNORE, L"Ignore once" },   { ID_IGNORE_ALL, L"Ignore all" },
            { ID_ADD, L"Add to dictionary" },
        };
        int y = 130;
        for (const auto &b : buttons) {
            Add(window, L"BUTTON", b.text, WS_TABSTOP, 300, y, 136, 28, b.id, f);
            y += 32;
        }
        std::wstring language = std::wstring(Tr(L"Language: ")) + r->language_name;
        Add(window, L"STATIC", language.c_str(), SS_NOPREFIX, 16, 298, 280, 20,
            ID_LANGUAGE, f);
        Add(window, L"BUTTON", L"Close", WS_TABSTOP, 344, 292, 92, 28, IDCANCEL, f);
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wparam;
        SetBkMode(dc, TRANSPARENT);
        int id = GetDlgCtrlID((HWND)lparam);
        if (id == ID_WORD) SetTextColor(dc, r->finished ? RGB(24, 120, 60) : RGB(196, 30, 30));
        else if (id == ID_CONTEXT || id == ID_LANGUAGE) SetTextColor(dc, RGB(96, 96, 104));
        return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    }
    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case IDCANCEL:
            DestroyWindow(window);
            return 0;
        case ID_LIST:
            if (HIWORD(wparam) != LBN_DBLCLK) return 0;
            /* fall through: double-click a suggestion to use it */
        case ID_CHANGE:
            if (!r->finished) {
                Replace(*r, r->start, r->length, Chosen(*r));
                FindNext(*r);
            }
            return 0;
        case ID_CHANGE_ALL:
            if (!r->finished) {
                std::wstring with = Chosen(*r);
                r->change_all.emplace_back(r->word, with);
                Replace(*r, r->start, r->length, with);
                FindNext(*r);
            }
            return 0;
        case ID_IGNORE:
            if (!r->finished) {
                r->cursor = r->start + r->length;
                FindNext(*r);
            }
            return 0;
        case ID_IGNORE_ALL:
            if (!r->finished) {
                r->checker->Ignore(r->word.c_str());
                FindNext(*r);
            }
            return 0;
        case ID_ADD:
            if (!r->finished) {
                r->checker->Add(r->word.c_str());
                FindNext(*r);
            }
            return 0;
        }
        break;
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        r->done = true;
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

} // namespace

extern "C" int SpellListLanguages(WCHAR (*tags)[SPELL_LANGUAGE_CHARS], int capacity)
{
    ISpellCheckerFactory *factory = Factory();
    if (!factory) return 0;
    IEnumString *languages = nullptr;
    if (FAILED(factory->get_SupportedLanguages(&languages)) || !languages) return 0;
    int count = 0;
    LPOLESTR item = nullptr;
    ULONG fetched = 0;
    while (count < capacity && languages->Next(1, &item, &fetched) == S_OK) {
        wcsncpy_s(tags[count], SPELL_LANGUAGE_CHARS, item, _TRUNCATE);
        CoTaskMemFree(item);
        ++count;
    }
    languages->Release();
    return count;
}

extern "C" BOOL SpellIsSupported(const WCHAR *language)
{
    ISpellCheckerFactory *factory = Factory();
    BOOL supported = FALSE;
    if (factory && language && language[0]) factory->IsSupported(language, &supported);
    return supported;
}

extern "C" void SpellDefaultLanguage(const WCHAR *wanted, WCHAR *language,
                                     size_t capacity)
{
    if (wanted && wanted[0] && SpellIsSupported(wanted)) {
        wcscpy_s(language, capacity, wanted);
        return;
    }
    WCHAR user[SPELL_LANGUAGE_CHARS] = L"";
    if (GetUserDefaultLocaleName(user, SPELL_LANGUAGE_CHARS) && SpellIsSupported(user)) {
        wcscpy_s(language, capacity, user);
        return;
    }
    if (SpellIsSupported(L"en-US")) {
        wcscpy_s(language, capacity, L"en-US");
        return;
    }
    WCHAR first[1][SPELL_LANGUAGE_CHARS];
    if (SpellListLanguages(first, 1) == 1) {
        wcscpy_s(language, capacity, first[0]);
        return;
    }
    wcscpy_s(language, capacity, L"en-US");
}

extern "C" void SpellLanguageName(const WCHAR *language, WCHAR *name, size_t capacity)
{
    if (!GetLocaleInfoEx(language, LOCALE_SLOCALIZEDDISPLAYNAME, name, (int)capacity)) {
        wcscpy_s(name, capacity, language);
    }
}

extern "C" int SpellReview(HWND owner, HWND editor, const WCHAR *language)
{
    ISpellChecker *checker = Checker(language);
    if (!checker || !editor) return -1;
    HINSTANCE instance = GetModuleHandleW(nullptr);
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc = { sizeof(wc) };
        wc.lpfnWndProc = ReviewProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        wc.lpszClassName = REVIEW_CLASS;
        if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            return -1;
        }
        registered = true;
    }
    Review r;
    r.editor = editor;
    r.checker = checker;
    WCHAR name[128];
    SpellLanguageName(language, name, 128);
    r.language_name = name;
    r.font = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                         DEFAULT_PITCH, L"Segoe UI");
    r.big = CreateFontW(-20, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                        DEFAULT_PITCH, L"Segoe UI");

    /* Start from the cursor's paragraph? No: review the whole note. */
    CHARRANGE saved;
    SendMessageW(editor, EM_EXGETSEL, 0, (LPARAM)&saved);
    LRESULT options = SendMessageW(editor, EM_GETOPTIONS, 0, 0);
    SendMessageW(editor, EM_SETOPTIONS, ECOOP_OR, ECO_NOHIDESEL);

    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    RECT bounds = { 0, 0, 452, 334 };
    AdjustWindowRectEx(&bounds, style, FALSE, WS_EX_DLGMODALFRAME);
    int w = bounds.right - bounds.left, h = bounds.bottom - bounds.top;
    RECT owner_rect;
    GetWindowRect(owner, &owner_rect);
    int x = owner_rect.right - w - 28;
    int y = owner_rect.top + 170;
    HWND window = CreateWindowExW(WS_EX_DLGMODALFRAME, REVIEW_CLASS, L"Noted - Spelling",
                                  style, x, y, w, h, owner, nullptr, instance, &r);
    if (!window) {
        DeleteObject(r.font);
        DeleteObject(r.big);
        return -1;
    }
    FindNext(r);
    EnableWindow(owner, FALSE);
    ShowWindow(window, SW_SHOW);
    MSG msg = { 0 };
    int status = 1;
    while (!r.done && (status = GetMessageW(&msg, nullptr, 0, 0)) > 0) {
        if (!IsDialogMessageW(window, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (status == 0) PostQuitMessage((int)msg.wParam);
    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
    if (!(options & ECO_NOHIDESEL)) {
        SendMessageW(editor, EM_SETOPTIONS, ECOOP_AND, ~(LPARAM)ECO_NOHIDESEL);
    }
    if (r.changes == 0) SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&saved);
    DeleteObject(r.font);
    DeleteObject(r.big);
    return r.changes;
}

extern "C" int SpellSuggest(const WCHAR *language, const WCHAR *word,
                            WCHAR (*suggestions)[64], int capacity)
{
    ISpellChecker *checker = Checker(language);
    if (!checker || !word || !word[0] || capacity <= 0) return 0;
    IEnumSpellingError *errors = nullptr;
    ISpellingError *error = nullptr;
    if (FAILED(checker->Check(word, &errors)) || !errors) return 0;
    HRESULT found = errors->Next(&error);
    errors->Release();
    if (found != S_OK || !error) return 0;
    CORRECTIVE_ACTION action = CORRECTIVE_ACTION_NONE;
    error->get_CorrectiveAction(&action);
    int count = 0;
    if (action == CORRECTIVE_ACTION_REPLACE) {
        LPWSTR replacement = nullptr;
        if (SUCCEEDED(error->get_Replacement(&replacement)) && replacement) {
            wcsncpy_s(suggestions[count++], 64, replacement, _TRUNCATE);
            CoTaskMemFree(replacement);
        }
    }
    error->Release();
    IEnumString *list = nullptr;
    if (count == 0 && SUCCEEDED(checker->Suggest(word, &list)) && list) {
        LPOLESTR item = nullptr;
        ULONG fetched = 0;
        while (count < capacity && list->Next(1, &item, &fetched) == S_OK) {
            wcsncpy_s(suggestions[count++], 64, item, _TRUNCATE);
            CoTaskMemFree(item);
        }
        list->Release();
    }
    if (count == 0) {
        suggestions[0][0] = L'\0';
        count = 1;
    }
    return count;
}

extern "C" void SpellIgnoreWord(const WCHAR *language, const WCHAR *word)
{
    ISpellChecker *checker = Checker(language);
    if (checker && word) checker->Ignore(word);
}

extern "C" void SpellAddWord(const WCHAR *language, const WCHAR *word)
{
    ISpellChecker *checker = Checker(language);
    if (checker && word) checker->Add(word);
}

/* The squiggles themselves are drawn by the editor's owner after each paint
 * (see SpellFindErrors); RichEdit's own proofing is not reliable on every
 * Windows setup, so it is not used. This just repaints. */
extern "C" void SpellSetLiveChecking(HWND editor, BOOL enabled, const WCHAR *language)
{
    (void)enabled;
    if (language) Checker(language); /* load the dictionary up front */
    if (editor) InvalidateRect(editor, nullptr, FALSE);
}

extern "C" int SpellFindErrors(const WCHAR *language, const WCHAR *text, LONG *starts,
                               LONG *lengths, int capacity)
{
    ISpellChecker *checker = Checker(language);
    if (!checker || !text || !text[0] || capacity <= 0) return 0;
    IEnumSpellingError *errors = nullptr;
    if (FAILED(checker->Check(text, &errors)) || !errors) return 0;
    int count = 0;
    ISpellingError *error = nullptr;
    while (count < capacity && errors->Next(&error) == S_OK && error) {
        ULONG start = 0, length = 0;
        error->get_StartIndex(&start);
        error->get_Length(&length);
        error->Release();
        starts[count] = (LONG)start;
        lengths[count] = (LONG)length;
        ++count;
    }
    errors->Release();
    return count;
}

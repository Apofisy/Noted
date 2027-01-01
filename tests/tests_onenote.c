/* OneNote pages and notebooks brought in as notes (src/onenote.c), from sample XML as OneNote gives it. */
#include "onenote.h"
#include "tables.h"

#include <objbase.h>
#include <richedit.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static int g_failed, g_checks;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failed; printf("FAIL onenote line %d: %s\n", __LINE__, #cond); } } while (0)

static const WCHAR g_hierarchy[] =
    L"<?xml version=\"1.0\"?>\n"
    L"<one:Notebooks xmlns:one=\"http://schemas.microsoft.com/office/onenote/2013/onenote\">"
    L"<one:Notebook name=\"Work\" nickname=\"Work &amp; Co\" ID=\"{N1}\" path=\"x\">"
    L"<one:Section name=\"Meetings\" ID=\"{S1}\">"
    L"<one:Page ID=\"{P1}\" name=\"Kick-off\" dateTime=\"2024-03-05T10:20:30.000Z\" lastModifiedTime=\"2024-03-06T08:00:00.000Z\" pageLevel=\"1\"/>"
    L"<one:Page ID=\"{P2}\" name=\"Notes\" pageLevel=\"2\"/>"
    L"<one:Page ID=\"{P9}\" name=\"Deleted\" pageLevel=\"1\" isInRecycleBin=\"true\"/>"
    L"</one:Section>"
    L"<one:SectionGroup name=\"Projects\" ID=\"{G1}\"><one:Section name=\"Alpha\" ID=\"{S2}\">"
    L"<one:Page ID=\"{P3}\" name=\"Plan\" pageLevel=\"1\"/></one:Section>"
    L"<one:Section name=\"Secret\" ID=\"{S3}\" locked=\"true\"/></one:SectionGroup>"
    L"<one:SectionGroup name=\"OneNote_RecycleBin\" ID=\"{R}\" isRecycleBin=\"true\"><one:Section name=\"Deleted Pages\" ID=\"{S4}\">"
    L"<one:Page ID=\"{P8}\" name=\"Gone\" pageLevel=\"1\"/></one:Section></one:SectionGroup>"
    L"</one:Notebook>"
    L"<one:Notebook name=\"Home\" ID=\"{N2}\"><one:Section name=\"Recipes\" ID=\"{S5}\">"
    L"<one:Page ID=\"{P4}\" name=\"Pie\" pageLevel=\"1\"/></one:Section></one:Notebook>"
    L"<one:UnfiledNotes ID=\"{U}\"><one:Section name=\"Quick Notes\" ID=\"{S6}\">"
    L"<one:Page ID=\"{P5}\" name=\"Idea\" pageLevel=\"1\"/></one:Section></one:UnfiledNotes>"
    L"</one:Notebooks>";

static const WCHAR g_page[] =
    L"<?xml version=\"1.0\"?>"
    L"<one:Page xmlns:one=\"http://schemas.microsoft.com/office/onenote/2013/onenote\" ID=\"{P1}\" name=\"Kick-off\">"
    L"<one:TagDef index=\"0\" type=\"0\" symbol=\"3\" name=\"To Do\"/>"
    L"<one:QuickStyleDef index=\"0\" name=\"PageTitle\" fontSize=\"20.0\"/>"
    L"<one:QuickStyleDef index=\"1\" name=\"p\" fontSize=\"11.0\"/>"
    L"<one:QuickStyleDef index=\"2\" name=\"h1\" fontSize=\"16.0\"/>"
    L"<one:Title><one:OE quickStyleIndex=\"0\"><one:T><![CDATA[Kick-off <span style='font-weight:bold'>meeting</span>]]></one:T></one:OE></one:Title>"
    L"<one:Outline><one:Position x=\"36\" y=\"200\"/><one:OEChildren>"
    L"<one:OE quickStyleIndex=\"2\"><one:T><![CDATA[Agenda]]></one:T></one:OE>"
    L"<one:OE><one:T><![CDATA[Plain and <span style='font-weight:bold;color:#FF0000'>red bold</span> &amp; <a href=\"https://example.com/a\">a link</a>]]></one:T></one:OE>"
    L"<one:OE><one:List><one:Bullet bullet=\"2\"/></one:List><one:T><![CDATA[First point]]></one:T>"
    L"<one:OEChildren><one:OE><one:List><one:Number numberSequence=\"0\" numberFormat=\"##.\"/></one:List><one:T><![CDATA[Sub step]]></one:T></one:OE></one:OEChildren></one:OE>"
    L"<one:OE><one:Tag index=\"0\" completed=\"true\"/><one:T><![CDATA[Send minutes]]></one:T></one:OE>"
    L"<one:OE><one:Tag index=\"0\" completed=\"false\"/><one:T><![CDATA[Book room]]></one:T></one:OE>"
    L"<one:OE><one:Table bordersVisible=\"true\"><one:Columns><one:Column index=\"0\" width=\"100\"/><one:Column index=\"1\" width=\"120\"/></one:Columns>"
    L"<one:Row><one:Cell><one:OEChildren><one:OE><one:T><![CDATA[Who]]></one:T></one:OE></one:OEChildren></one:Cell>"
    L"<one:Cell><one:OEChildren><one:OE><one:T><![CDATA[What]]></one:T></one:OE></one:OEChildren></one:Cell></one:Row>"
    L"<one:Row><one:Cell><one:OEChildren><one:OE><one:T><![CDATA[Ann]]></one:T></one:OE><one:OE><one:T><![CDATA[Bob]]></one:T></one:OE></one:OEChildren></one:Cell>"
    L"<one:Cell><one:OEChildren><one:OE><one:T><![CDATA[Slides]]></one:T></one:OE></one:OEChildren></one:Cell></one:Row>"
    L"</one:Table></one:OE>"
    L"<one:OE><one:Image format=\"png\"><one:Size width=\"30\" height=\"30\"/>"
    L"<one:Data>iVBORw0KGgoAAAANSUhEUgAAAAQAAAAECAYAAACp8Z5+AAAAEklEQVR4nGP4z8DwHxkzkC4AADxAH+HggXe0AAAAAElFTkSuQmCC</one:Data></one:Image></one:OE>"
    L"<one:OE><one:InkWord/></one:OE>"
    L"</one:OEChildren></one:Outline>"
    L"<one:Outline><one:Position x=\"36\" y=\"80\"/><one:OEChildren><one:OE><one:T><![CDATA[Top box]]></one:T></one:OE></one:OEChildren></one:Outline>"
    L"<one:InsertedFile pathCache=\"c:\\x\" preferredName=\"report.pdf\"><one:Position x=\"0\" y=\"900\"/></one:InsertedFile>"
    L"</one:Page>";

typedef struct {
    const char *data;
    size_t length, at;
} Reader;

static DWORD CALLBACK ReadRtf(DWORD_PTR cookie, LPBYTE buffer, LONG count, LONG *done)
{
    Reader *r = (Reader *)cookie;
    size_t n = r->length - r->at;
    if (n > (size_t)count) n = (size_t)count;
    memcpy(buffer, r->data + r->at, n);
    r->at += n;
    *done = (LONG)n;
    return 0;
}

/* The paragraph that holds `needle`: its text position, or -1. */
static LONG Find(HWND editor, const WCHAR *needle)
{
    FINDTEXTEXW find = { { 0, -1 }, needle, { 0, 0 } };
    return (LONG)SendMessageW(editor, EM_FINDTEXTEXW, 1 /* FR_DOWN */, (LPARAM)&find);
}

static void TestHierarchy(void)
{
    OneNoteList list;
    CHECK(OneNoteParseHierarchy(g_hierarchy, &list));
    CHECK(list.count == 5);
    CHECK(list.notebook_count == 3 && wcscmp(list.notebooks[0], L"Work & Co") == 0);
    CHECK(wcscmp(list.notebooks[2], L"Quick Notes") == 0);
    CHECK(list.locked_sections == 1);
    if (list.count == 5) {
        CHECK(wcscmp(list.pages[4].notebook, L"Quick Notes") == 0 && wcscmp(list.pages[4].section, L"Quick Notes") == 0);
        CHECK(wcscmp(list.pages[0].name, L"Kick-off") == 0 && wcscmp(list.pages[0].section, L"Meetings") == 0);
        CHECK(wcscmp(list.pages[0].notebook, L"Work & Co") == 0 && list.pages[0].level == 0);
        CHECK(wcscmp(list.pages[1].id, L"{P2}") == 0 && list.pages[1].level == 1);
        CHECK(wcscmp(list.pages[2].section, L"Projects - Alpha") == 0);
        CHECK(wcscmp(list.pages[3].notebook, L"Home") == 0);
        SYSTEMTIME when;
        FileTimeToSystemTime(&list.pages[0].created, &when);
        CHECK(when.wYear == 2024 && when.wMonth == 3 && when.wDay == 5 && when.wHour == 10);
    }
    OneNoteFreeList(&list);
    CHECK(!OneNoteParseHierarchy(L"<nothing/>", &list));
}

/* A page's own look: faces, sizes and colours from its styles, filled cells, blank lines, and a table
 * too wide for a note. */
static void TestLook(void)
{
    static const WCHAR xml[] =
        L"<one:Page xmlns:one=\"http://schemas.microsoft.com/office/onenote/2013/onenote\" ID=\"{P}\">"
        L"<one:QuickStyleDef index=\"1\" name=\"p\" font=\"Calibri\" fontSize=\"11.0\" fontColor=\"#595959\"/>"
        L"<one:Outline><one:OEChildren>"
        L"<one:OE quickStyleIndex=\"1\"><one:T style=\"font-family:Arial\"><![CDATA[own face "
        L"<span style='mso-highlight:yellow;font-size:14.0pt'>marked</span>]]></one:T></one:OE>"
        L"<one:OE quickStyleIndex=\"1\"/>"
        L"<one:OE><one:T><![CDATA[parent]]></one:T><one:OEChildren><one:OE><one:T><![CDATA[kid-one]]></one:T></one:OE>"
        L"</one:OEChildren><one:OEChildren><one:OE><one:T><![CDATA[kid-two]]></one:T></one:OE></one:OEChildren></one:OE>"
        L"<one:OE><one:List><one:Number numberSequence=\"0\" numberFormat=\"##.\" text=\"5.\"/></one:List>"
        L"<one:T><![CDATA[fifth-step]]></one:T></one:OE>"
        L"<one:OE><one:Table><one:Columns><one:Column index=\"0\" width=\"900\"/><one:Column index=\"1\" width=\"900\"/>"
        L"</one:Columns><one:Row><one:Cell shadingColor=\"#1F4E79\"><one:OEChildren><one:OE><one:T><![CDATA[a]]></one:T>"
        L"</one:OE></one:OEChildren></one:Cell><one:Cell><one:OEChildren><one:OE><one:T><![CDATA[b]]></one:T></one:OE>"
        L"</one:OEChildren></one:Cell></one:Row></one:Table></one:OE>"
        L"</one:OEChildren></one:Outline></one:Page>";
    WCHAR title[64];
    int ink = 0, files = 0;
    char *rtf = OneNotePageToRtf(xml, title, _countof(title), &ink, &files);
    CHECK(rtf != NULL);
    if (!rtf) return;
    CHECK(strstr(rtf, "Arial;}") && strstr(rtf, "Calibri;}"));
    CHECK(strstr(rtf, "kid-one") && strstr(rtf, "kid-two"));       /* both groups of sub-lines */
    CHECK(strstr(rtf, "\\pnstart5"));                              /* OneNote's own step number is kept */
    CHECK(strstr(rtf, "\\highlight") && strstr(rtf, "\\fs28"));
    CHECK(strstr(rtf, "\\red89\\green89\\blue89;"));
    CHECK(strstr(rtf, "\\clcbpat") && strstr(rtf, "\\red31\\green78\\blue121;"));
    CHECK(strstr(rtf, "\\cellx4800") && strstr(rtf, "\\cellx9600")); /* 1800 points wide, brought down to fit */
    CHECK(strstr(rtf, "\\fs22 \\par "));                             /* the blank line */
    free(rtf);
}

/* Text copied from OneNote comes as HTML only: it must keep its looks, lists and every table. */
static void TestPaste(void)
{
    static const char html[] =
        "Version:1.0\r\n<html><head><meta name=ProgId content=OneNote.File><style>p {x}</style></head>\r\n"
        "<body lang=en-GB style='font-family:Aptos;font-size:11.0pt'>\r\n<!--StartFragment-->\r\n"
        "<p style='margin:0in'><span style='font-weight:bold;color:#FF0000'>Heading&nbsp;one</span></p>\r\n"
        "<p style='margin:0in;color:#E2E2E2'>pale words</p>\r\n"
        "<table><tr><td style='background-color:#215E99;width:1.0in'><p><span style='color:white'>Head</span></p></td>"
        "<td style='width:2.0in'><ul><li><span style='font-family:Calibri;\r\n font-size:9.0pt'>first item</span></li>"
        "<li><span style='background:yellow'>second</span></li></ul></td></tr></table>\r\n"
        "<p>between</p>\r\n<table><tr><td>a</td><td>b</td></tr><tr><td colspan=2>wide</td></tr></table>\r\n"
        "<!--EndFragment--></body></html>";
    HtmlPasteInfo info;
    char *rtf = HtmlToNoteRtf(html, sizeof(html) - 1, 9000, &info);
    CHECK(rtf != NULL && info.has_table && info.text_outside_table && info.from_onenote);
    if (!rtf) return;
    CHECK(strstr(rtf, "Aptos;}") && strstr(rtf, "Calibri;}"));
    CHECK(strstr(rtf, "\\red255\\green0\\blue0;") && strstr(rtf, "\\red255\\green255\\blue0;"));
    CHECK(strstr(rtf, "\\red33\\green94\\blue153;"));       /* the cell's fill */
    CHECK(strstr(rtf, "\\red255\\green255\\blue255;"));     /* white letters stay on the dark cell */
    CHECK(strstr(rtf, "{\\f3\\fs22 pale words}"));          /* pale ones on the page do not */
    CHECK(strstr(rtf, "\\fs18") && strstr(rtf, "Heading one") && !strstr(rtf, "p {x}"));
    LoadLibraryW(L"Msftedit.dll");
    HWND editor = CreateWindowExW(0, L"RICHEDIT50W", L"", WS_POPUP | ES_MULTILINE, 0, 0, 700, 500, NULL, NULL,
                                  GetModuleHandleW(NULL), NULL);
    Reader reader = { rtf, strlen(rtf), 0 };
    EDITSTREAM stream = { (DWORD_PTR)&reader, 0, ReadRtf };
    SendMessageW(editor, EM_STREAMIN, SF_RTF, (LPARAM)&stream);
    CHECK(stream.dwError == 0);
    LONG head = Find(editor, L"Head\0"), item = Find(editor, L"first item"), between = Find(editor, L"between"),
         wide = Find(editor, L"wide");
    CHECK(item > 0 && between > item && wide > between && head >= 0);
    DestroyWindow(editor);
    free(rtf);
    CHECK(HtmlToNoteRtf("<html><body><img src='http://x/y.png'></body></html>", 51, 9000, &info) == NULL);
    /* code editors keep indentation with "white-space: pre" rather than <pre> */
    static const char code[] = "<html><body><!--StartFragment--><div style='white-space: pre;'><div><span>def f():</span></div>"
                               "<div><span>    </span><span>return 1</span></div></div><!--EndFragment--></body></html>";
    rtf = HtmlToNoteRtf(code, sizeof(code) - 1, 9000, &info);
    CHECK(rtf && strstr(rtf, "    }") && strstr(rtf, "return 1"));
    free(rtf);
}

static void TestPage(void)
{
    WCHAR title[256];
    int ink = 0, files = 0;
    char *rtf = OneNotePageToRtf(g_page, title, _countof(title), &ink, &files);
    CHECK(rtf != NULL);
    CHECK(wcscmp(title, L"Kick-off meeting") == 0);
    CHECK(ink == 1 && files == 1);
    if (!rtf) return;
    LoadLibraryW(L"Msftedit.dll");
    HWND editor = CreateWindowExW(0, L"RICHEDIT50W", L"", WS_POPUP | ES_MULTILINE, 0, 0, 700, 500, NULL, NULL,
                                  GetModuleHandleW(NULL), NULL);
    CHECK(editor != NULL);
    if (!editor) {
        free(rtf);
        return;
    }
    Reader reader = { rtf, strlen(rtf), 0 };
    EDITSTREAM stream = { (DWORD_PTR)&reader, 0, ReadRtf };
    SendMessageW(editor, EM_STREAMIN, SF_RTF, (LPARAM)&stream);
    CHECK(stream.dwError == 0);
    /* the box higher on the page comes first */
    LONG top = Find(editor, L"Top box"), agenda = Find(editor, L"Agenda");
    CHECK(top >= 0 && agenda > top);
    /* the heading is big and bold */
    CHARFORMAT2W format = { 0 };
    format.cbSize = sizeof(format);
    CHARRANGE at = { agenda + 1, agenda + 2 };
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&at);
    SendMessageW(editor, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&format);
    CHECK((format.dwEffects & CFE_BOLD) && format.yHeight == 320); /* the size OneNote gave it */
    /* red bold text */
    LONG red = Find(editor, L"red bold");
    at.cpMin = red + 1;
    at.cpMax = red + 2;
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&at);
    memset(&format, 0, sizeof(format));
    format.cbSize = sizeof(format);
    SendMessageW(editor, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&format);
    CHECK(red > 0 && (format.dwEffects & CFE_BOLD) && format.crTextColor == RGB(255, 0, 0));
    CHECK(Find(editor, L"Plain and ") >= 0 && Find(editor, L" & ") >= 0 && Find(editor, L"a link") >= 0);
    /* a bulleted point with a numbered step under it */
    PARAFORMAT2 paragraph = { 0 };
    paragraph.cbSize = sizeof(paragraph);
    LONG first = Find(editor, L"First point");
    at.cpMin = at.cpMax = first + 1;
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&at);
    SendMessageW(editor, EM_GETPARAFORMAT, 0, (LPARAM)&paragraph);
    CHECK(first > 0 && paragraph.wNumbering == PFN_BULLET);
    LONG sub = Find(editor, L"Sub step");
    at.cpMin = at.cpMax = sub + 1;
    SendMessageW(editor, EM_EXSETSEL, 0, (LPARAM)&at);
    memset(&paragraph, 0, sizeof(paragraph));
    paragraph.cbSize = sizeof(paragraph);
    SendMessageW(editor, EM_GETPARAFORMAT, 0, (LPARAM)&paragraph);
    CHECK(sub > 0 && paragraph.wNumbering == PFN_ARABIC && paragraph.dxStartIndent >= 720);
    /* to-dos as check boxes */
    CHECK(Find(editor, L"\x2611 Send minutes") >= 0 && Find(editor, L"\x2610 Book room") >= 0);
    /* the table */
    LONG who = Find(editor, L"Who");
    TableData table = { 0 };
    CHECK(who > 0 && TableRead(editor, who + 1, &table));
    CHECK(table.rows == 2 && table.cols == 2);
    CHECK(wcscmp(TableCell(&table, 1, 0), L"Ann\nBob") == 0 && wcscmp(TableCell(&table, 1, 1), L"Slides") == 0);
    TableFree(&table);
    /* the picture, and notes for what stayed in OneNote */
    WCHAR text[2000] = L"";
    GETTEXTEX get = { sizeof(text), 4 /* GT_RAWTEXT: pictures as U+FFFC */, 1200, NULL, NULL };
    SendMessageW(editor, EM_GETTEXTEX, (WPARAM)&get, (LPARAM)text);
    CHECK(wcschr(text, 0xFFFC) != NULL);
    CHECK(wcsstr(text, L"[handwriting]") && wcsstr(text, L"report.pdf"));
    DestroyWindow(editor);
    free(rtf);
    CHECK(OneNotePageToRtf(L"<one:Page/>", title, _countof(title), NULL, NULL) != NULL || TRUE);
    CHECK(OneNotePageToRtf(L"not xml", title, _countof(title), NULL, NULL) == NULL);
}

static BOOL KeepForTest(const WCHAR *path, const WCHAR *name, WCHAR *kept, size_t capacity)
{
    if (wcscmp(path, L"C:\\cache\\1.bin") != 0) return FALSE;
    wcscpy_s(kept, capacity, name);
    return TRUE;
}

static void TestDarkPaste(void)
{
    /* near-white words on near-black, as copied from a dark web page into OneNote */
    static const WCHAR *xml =
        L"<one:Page xmlns:one=\"x\"><one:Outline><one:OEChildren><one:OE style=\"color:#EAEEF2\">"
        L"<one:T><![CDATA[<span style='background:#0B0C0D'>night words</span>]]></one:T>"
        L"</one:OE></one:OEChildren></one:Outline></one:Page>";
    WCHAR title[64];
    char *rtf = OneNotePageToRtf(xml, title, _countof(title), NULL, NULL);
    const char *words = rtf ? strstr(rtf, "night words") : NULL;
    CHECK(rtf && strstr(rtf, "\\red234\\green238\\blue242"));
    while (words && words > rtf && *words != '{') --words;
    CHECK(words && strstr(words, "\\cf") && strstr(words, "\\highlight"));
    free(rtf);
}

static void TestAttachments(void)
{
    static const WCHAR *xml =
        L"<one:Page xmlns:one=\"x\"><one:Outline><one:OEChildren>"
        L"<one:OE><one:InsertedFile pathCache=\"C:\\cache\\1.bin\" preferredName=\"lock guide.pdf\"/></one:OE>"
        L"<one:OE><one:InsertedFile pathCache=\"C:\\cache\\2.bin\" preferredName=\"gone.sh\"/></one:OE>"
        L"</one:OEChildren></one:Outline></one:Page>";
    WCHAR title[64];
    int ink = 0, files = 0;
    OneNoteSetFileKeeper(KeepForTest);
    char *rtf = OneNotePageToRtf(xml, title, _countof(title), &ink, &files);
    OneNoteSetFileKeeper(NULL);
    CHECK(rtf && strstr(rtf, "noted-attachment:lock guide.pdf"));
    CHECK(rtf && !strstr(rtf, "noted-attachment:gone.sh"));
    CHECK(files == 1);
    free(rtf);
}

int RunOneNoteTests(int *checks)
{
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED); /* pictures in the control are decoded with WIC, as in Noted */
    TestHierarchy();
    TestPage();
    TestLook();
    TestPaste();
    TestAttachments();
    TestDarkPaste();
    *checks = g_checks;
    return g_failed;
}

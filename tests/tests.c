/* Automated tests for the parts of Noted that can run without a window: the password lock
 * (keys, recovery codes, encryption) and the shapes text format. Run: ctest -C Release  (or
 * build\Release\NotedTests.exe). Exit code 0 = everything passed. */
#include <windows.h>
#include <bcrypt.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "crash_report.h"
#include "note_lock.h"
#include "shapes.h"
#include "links.h"
#include "notes_file.h"

/* shapes.c opens a picture in the Drawing board, which the tests do not build */
BOOL SketchEditOverlay(HWND owner, const WCHAR *gif, int quarter_turns, const WCHAR *overlay, const WCHAR *destination,
                       BOOL *empty)
{
    (void)owner; (void)gif; (void)quarter_turns; (void)overlay; (void)destination; (void)empty;
    return FALSE;
}
BOOL SketchEditFrames(HWND owner, const WCHAR *source, int quarter_turns, const WCHAR *gif_out,
                      const WCHAR *project_out, BOOL *no_drawings)
{
    (void)owner; (void)source; (void)quarter_turns; (void)gif_out; (void)project_out; (void)no_drawings;
    return FALSE;
}
BOOL SketchEditFile(HWND owner, const WCHAR *source, int quarter_turns, const WCHAR *destination, int *old_w,
                    int *old_h, int *new_w, int *new_h)
{
    (void)owner; (void)source; (void)quarter_turns; (void)destination;
    (void)old_w; (void)old_h; (void)new_w; (void)new_h;
    return FALSE;
}

static int g_failed, g_checks;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failed; printf("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

static void TestPasswordAndRecovery(void)
{
    WCHAR path[MAX_PATH], code[64], code2[64], first[64];
    GetTempPathW(MAX_PATH, path);
    wcscat_s(path, MAX_PATH, L"noted_test_settings.ini");
    DeleteFileW(path);

    CHECK(!NoteLockHasPassword(path));
    CHECK(NoteLockSetPassword(path, L"MyPassword123", code, _countof(code)));
    CHECK(NoteLockHasPassword(path) && NoteLockHasRecoveryCode(path));
    CHECK(wcslen(code) == 29); /* 6 groups of 4 and 5 dashes */

    BYTE *sealed = NULL, *plain = NULL;
    size_t sealed_len = 0, plain_len = 0;
    CHECK(NoteLockSeal((const BYTE *)"top secret", 10, &sealed, &sealed_len));
    CHECK(NoteLockIsSealed(sealed, sealed_len));
    CHECK(sealed_len > 10);
    CHECK(sealed_len < 10 || memcmp(sealed + sealed_len - 10, "top secret", 10) != 0); /* not stored as it is */

    NoteLockForget();
    CHECK(!NoteLockIsOpen());
    CHECK(!NoteLockOpen(sealed, sealed_len, &plain, &plain_len)); /* no key, no text */
    CHECK(!NoteLockTryPassword(path, L"wrong"));
    CHECK(NoteLockTryPassword(path, L"MyPassword123"));
    CHECK(NoteLockOpen(sealed, sealed_len, &plain, &plain_len) && plain_len == 10 &&
          memcmp(plain, "top secret", 10) == 0);
    free(plain);

    BYTE *tampered = (BYTE *)malloc(sealed_len);
    memcpy(tampered, sealed, sealed_len);
    tampered[sealed_len - 1] ^= 1;
    plain = NULL;
    CHECK(!NoteLockOpen(tampered, sealed_len, &plain, &plain_len)); /* changed bytes are detected */
    free(tampered);

    NoteLockForget();
    CHECK(!NoteLockTryRecovery(path, L"2222-2222-2222-2222-2222-2222"));
    CHECK(NoteLockTryRecovery(path, code));
    CHECK(NoteLockOpen(sealed, sealed_len, &plain, &plain_len)); /* the code opens the same notes */
    free(plain);
    NoteLockForget();
    WCHAR messy[64];
    wcscpy_s(messy, _countof(messy), code);
    for (WCHAR *p = messy; *p; ++p) *p = (WCHAR)towlower(*p);
    CHECK(NoteLockTryRecovery(path, messy)); /* lower case is fine */

    /* a password set before codes existed: password only, then a code is added without changing it */
    WritePrivateProfileStringW(L"Lock", L"RecoverySalt", NULL, path);
    WritePrivateProfileStringW(L"Lock", L"RecoveryVerifier", NULL, path);
    WritePrivateProfileStringW(L"Lock", L"RecoveryKey", NULL, path);
    CHECK(!NoteLockHasRecoveryCode(path));
    NoteLockForget();
    CHECK(!NoteLockCreateRecoveryCode(path, code2, _countof(code2))); /* needs the key */
    CHECK(NoteLockTryPassword(path, L"MyPassword123"));
    CHECK(NoteLockCreateRecoveryCode(path, code, _countof(code)));
    NoteLockForget();
    CHECK(NoteLockTryRecovery(path, code));
    NoteLockForget();
    CHECK(NoteLockTryPassword(path, L"MyPassword123")); /* the password still works */
    CHECK(NoteLockCreateRecoveryCode(path, code2, _countof(code2)));
    NoteLockForget();
    CHECK(!NoteLockTryRecovery(path, code)); /* a new code replaces the old one */
    CHECK(NoteLockTryRecovery(path, code2));

    /* changing the password makes a new code too */
    NoteLockForget();
    CHECK(NoteLockSetPassword(path, L"NewPassword456", first, _countof(first)));
    NoteLockForget();
    CHECK(!NoteLockTryPassword(path, L"MyPassword123"));
    CHECK(NoteLockTryPassword(path, L"NewPassword456"));
    NoteLockForget();
    CHECK(!NoteLockTryRecovery(path, code2));
    CHECK(NoteLockTryRecovery(path, first));
    NoteLockForget();
    free(sealed);
    DeleteFileW(path);
}

/* "Start over" keeps the old password's check data in [LockOld1]: notes sealed under it stay sealed and
 * open again with the old password (or its recovery code), while the new password cannot open them. */
static void TestOlderPassword(void)
{
    WCHAR path[MAX_PATH], old_code[64], new_code[64];
    GetTempPathW(MAX_PATH, path);
    wcscat_s(path, MAX_PATH, L"noted_test_older.ini");
    DeleteFileW(path);
    CHECK(NoteLockSetPassword(path, L"OldSecret77", old_code, _countof(old_code)));
    BYTE *sealed = NULL, *plain = NULL;
    size_t sealed_len = 0, plain_len = 0;
    CHECK(NoteLockSeal((const BYTE *)"the old note", 12, &sealed, &sealed_len));

    /* what the help tool does: move the Lock section to LockOld1, then a new password is set */
    const WCHAR *keys[] = { L"Iter", L"Salt", L"Verifier", L"RecoveryIter", L"RecoverySalt", L"RecoveryVerifier",
                            L"RecoveryKey" };
    for (int i = 0; i < 7; ++i) {
        WCHAR value[400] = L"";
        GetPrivateProfileStringW(L"Lock", keys[i], L"", value, _countof(value), path);
        WritePrivateProfileStringW(L"LockOld1", keys[i], value, path);
        WritePrivateProfileStringW(L"Lock", keys[i], NULL, path);
    }
    NoteLockForget();
    CHECK(!NoteLockHasPassword(path));
    CHECK(NoteLockHasOld(path));
    CHECK(NoteLockSetPassword(path, L"BrandNew88", new_code, _countof(new_code)));
    NoteLockForget();
    CHECK(NoteLockTryPassword(path, L"BrandNew88"));
    CHECK(!NoteLockOpen(sealed, sealed_len, &plain, &plain_len)); /* the new key cannot open it */

    CHECK(!NoteLockOpenWithOld(path, L"BrandNew88", sealed, sealed_len, &plain, &plain_len));
    CHECK(!NoteLockOpenWithOld(path, L"wrong", sealed, sealed_len, &plain, &plain_len));
    CHECK(NoteLockOpenWithOld(path, L"OldSecret77", sealed, sealed_len, &plain, &plain_len) &&
          plain_len == 12 && memcmp(plain, "the old note", 12) == 0);
    free(plain);
    plain = NULL;
    CHECK(NoteLockOpenWithOld(path, old_code, sealed, sealed_len, &plain, &plain_len) && plain_len == 12);
    free(plain);
    NoteLockForget();
    free(sealed);
    DeleteFileW(path);
}

/* An account made before the round count was stored (200000 rounds, no Iter key) must keep working, and
 * a new one is made with the larger count and says so. */
static void TestIterations(void)
{
    WCHAR path[MAX_PATH];
    GetTempPathW(MAX_PATH, path);
    wcscat_s(path, MAX_PATH, L"noted_test_iter.ini");
    DeleteFileW(path);

    BYTE salt[16] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 }, derived[64];
    BCRYPT_ALG_HANDLE algorithm = NULL;
    CHECK(BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, NULL,
                                                     BCRYPT_ALG_HANDLE_HMAC_FLAG)));
    const char *password = "LegacyPass1";
    CHECK(BCRYPT_SUCCESS(BCryptDeriveKeyPBKDF2(algorithm, (PUCHAR)password, (ULONG)strlen(password), salt,
                                               sizeof(salt), 200000, derived, sizeof(derived), 0)));
    BCryptCloseAlgorithmProvider(algorithm, 0);
    WCHAR salt_text[40], verify_text[80];
    for (int i = 0; i < 16; ++i) swprintf_s(salt_text + 2 * i, 3, L"%02x", salt[i]);
    for (int i = 0; i < 32; ++i) swprintf_s(verify_text + 2 * i, 3, L"%02x", derived[32 + i]);
    WritePrivateProfileStringW(L"Lock", L"Salt", salt_text, path);
    WritePrivateProfileStringW(L"Lock", L"Verifier", verify_text, path);
    CHECK(NoteLockTryPassword(path, L"LegacyPass1")); /* the old 200000-round account still opens */
    CHECK(!NoteLockTryPassword(path, L"LegacyPass2"));
    NoteLockForget();

    WCHAR code[64];
    DeleteFileW(path);
    CHECK(NoteLockSetPassword(path, L"FreshPass99", code, _countof(code)));
    CHECK(GetPrivateProfileIntW(L"Lock", L"Iter", 0, path) >= 600000); /* at least the current OWASP minimum */
    CHECK(GetPrivateProfileIntW(L"Lock", L"RecoveryIter", 0, path) >= 600000);
    NoteLockForget();
    CHECK(NoteLockTryPassword(path, L"FreshPass99"));
    NoteLockForget();
    CHECK(NoteLockTryRecovery(path, code));
    NoteLockForget();
    DeleteFileW(path);
}

static void TestShapesText(void)
{
    ShapeSet *set = NULL;
    const char *text = "S|01DD760F6A99BD9D|6|2500321|3|0|2|24,24|340,276|n:0,24|pic1A30565D1.png\n";
    ShapesLoadText(&set, text);
    CHECK(ShapesAny(set));
    WCHAR names[4][40];
    CHECK(ShapesPictureNames(set, names, 4) == 1 && wcscmp(names[0], L"pic1A30565D1.png") == 0);
    char *again = ShapesSerialize(set);
    CHECK(again != NULL);
    if (again) {
        ShapeSet *copy = NULL;
        ShapesLoadText(&copy, again);
        char *third = ShapesSerialize(copy);
        CHECK(third && strcmp(again, third) == 0); /* saving and loading again changes nothing */
        free(third);
        ShapesLoadText(&copy, "");
        CHECK(!ShapesAny(copy));
        free(again);
    }
    ShapesLoadText(&set, "");
    CHECK(!ShapesAny(set));
    CHECK(ShapesPictureNames(NULL, names, 4) == 0);
    {
        /* a GIF with a drawing on it needs both files */
        ShapeSet *drawn = NULL;
        ShapesParse(&drawn, "6|0|1|0|2|10,10|110,90|cat.gif|pic12AB1e.png");
        CHECK(ShapesPictureNames(drawn, names, 4) == 2 && wcscmp(names[0], L"cat.gif") == 0 &&
              wcscmp(names[1], L"pic12AB1e.png") == 0);
        ShapeSet *framed = NULL;
        ShapesParse(&framed, "6|0|1|0|2|10,10|110,90|pic12AB1f.gif|pic12AB1f.nfr");
        CHECK(ShapesPictureNames(framed, names, 4) == 2 && wcscmp(names[1], L"pic12AB1f.nfr") == 0);
    } /* no shapes at all is fine */
    ShapesLoadText(&set, "garbage\n|||\nS|x\n"); /* damaged lines are skipped, not a crash */
    CHECK(1);
}

static void TestLinks(void)
{
    /* what a browser puts on the clipboard: the selection starts inside one link and holds two more */
    const char *html =
        "Version:0.9\r\nStartHTML:0000000105\r\nSourceURL:https://news.example/page\r\n"
        "<html><body><a href=\"https://one.example/a?x=1&amp;y=2\"><!--StartFragment--><span>First\r\n  story</span></a>"
        " and <A class='k' HREF='http://two.example/'>second&#32;<b>one</b></A>, <a href=\"/relative\">no</a>"
        " <a href=\"javascript:alert(1)\">never</a> <a href=\"https://img.example/\"><img src=x></a>"
        " <a href=\"mailto:me@example.com\">write</a><!--EndFragment--> <a href=\"https://outside.example/\">after</a>"
        "</body></html>";
    PastedLink links[10];
    int count = LinksFromHtml(html, strlen(html) + 1, links, 10);
    CHECK(count == 3);
    if (count == 3) {
        CHECK(wcscmp(links[0].text, L"First story") == 0 &&
              wcscmp(links[0].target, L"https://one.example/a?x=1&y=2") == 0);
        CHECK(wcscmp(links[1].text, L"second one") == 0 && wcscmp(links[1].target, L"http://two.example/") == 0);
        CHECK(wcscmp(links[2].target, L"mailto:me@example.com") == 0);
        const WCHAR *pasted = L"First\r story and second one, no";
        LONG from = 0, to = 0;
        CHECK(LinkFindLabel(pasted, (LONG)wcslen(pasted), 0, links[0].text, &from, &to) && from == 0 && to == 12);
        CHECK(LinkFindLabel(pasted, (LONG)wcslen(pasted), to, links[1].text, &from, &to) && from == 17 && to == 27);
        CHECK(!LinkFindLabel(pasted, (LONG)wcslen(pasted), to, links[2].text, &from, &to));
    }
    LinksFree(links, count);
    CHECK(LinksFromHtml("no markup here", 15, links, 10) == 0);
    const char *broken = "<a href=\"https://x.example/\">never closed";
    count = LinksFromHtml(broken, strlen(broken), links, 10);
    CHECK(count == 1);
    LinksFree(links, count);

    WCHAR target[PASTED_TARGET_MAX];
    const WCHAR *yes[] = { L"example.com", L"docs.python.org/3/", L"google.it", L"my-site.co.uk/a?b=1",
                           L"youtu.be/abc", L"EXAMPLE.com:8080/x" };
    const WCHAR *no[] = { L"file.txt", L"main.py", L"notes.zip", L"end.Then", L"ASP.NET", L"log.in", L"3.14",
                          L"e.g", L"a..com", L"-x.com", L"me@example.com", L"www.example.com",
                          L"https://example.com", L"C:/dir/x.com", L"example.com:abc", L"word" };
    for (int i = 0; i < (int)_countof(yes); ++i) {
        CHECK(LinkIsBare(yes[i], (LONG)wcslen(yes[i]), target, _countof(target)));
    }
    for (int i = 0; i < (int)_countof(no); ++i) {
        if (LinkIsBare(no[i], (LONG)wcslen(no[i]), target, _countof(target))) wprintf(L"linked: %s\n", no[i]);
        CHECK(!LinkIsBare(no[i], (LONG)wcslen(no[i]), target, _countof(target)));
    }
    const WCHAR *line = L"see (example.com/a), then stop.";
    LONG from = 0, to = 0;
    CHECK(LinkNextBare(line, (LONG)wcslen(line), 0, &from, &to, target, _countof(target)) && from == 5 && to == 18 &&
          wcscmp(target, L"https://example.com/a") == 0);
    CHECK(!LinkNextBare(line, (LONG)wcslen(line), to, &from, &to, target, _countof(target)));

    WCHAR out[256];
    LinkCompleteAddress(L"www.example.com", out, _countof(out));
    CHECK(wcscmp(out, L"https://www.example.com") == 0);
    LinkCompleteAddress(L"me@example.com", out, _countof(out));
    CHECK(wcscmp(out, L"mailto:me@example.com") == 0);
    LinkCompleteAddress(L"HYPERLINK \"https://example.com/page\" my site", out, _countof(out));
    CHECK(wcscmp(out, L"https://example.com/page") == 0);
    LinkCompleteAddress(L"C:\\folder\\a b.txt", out, _countof(out));
    CHECK(wcscmp(out, L"C:\\folder\\a b.txt") == 0);
    LinkCompleteAddress(L"https://example.com", out, _countof(out));
    CHECK(wcscmp(out, L"https://example.com") == 0);
}

/* ---- The notes file --------------------------------------------------------- */
static void TestFile(const WCHAR *path, DWORD version, DWORD count, DWORD content, DWORD cut)
{
    FILE *file = _wfopen(path, L"wb");
    if (!file) return;
    FileHeader header = { FILE_MAGIC, version, count };
    fwrite(&header, sizeof(header), 1, file);
    BYTE *text = (BYTE *)calloc(content ? content : 1, 1);
    for (DWORD i = 0; text && i < count; ++i) {
        FileNoteV4 record;
        FileNoteExtV5 extension;
        memset(&record, 0, sizeof(record));
        memset(&extension, 0, sizeof(extension));
        record.note.note.width = 300;
        record.note.note.height = 200;
        record.note.note.content_length = content;
        fwrite(&record, sizeof(record), 1, file);
        fwrite(&extension, sizeof(extension), 1, file);
        fwrite(text, 1, content - (i + 1 == count ? cut : 0), file);
    }
    free(text);
    fclose(file);
}

static long SizeOf(const WCHAR *path)
{
    WIN32_FILE_ATTRIBUTE_DATA info;
    return GetFileAttributesExW(path, GetFileExInfoStandard, &info) ? (long)info.nFileSizeLow : -1;
}

static void TestNotesFile(void)
{
    WCHAR folder[MAX_PATH], path[MAX_PATH], other[MAX_PATH], found[MAX_PATH];
    GetTempPathW(MAX_PATH, folder);
    wcscat_s(folder, MAX_PATH, L"noted_test_data");
    CreateDirectoryW(folder, NULL);
    swprintf_s(path, MAX_PATH, L"%s\\notes.dat", folder);
    swprintf_s(other, MAX_PATH, L"%s\\notes.dat.tmp", folder);
    DeleteFileW(path);
    DeleteFileW(other);

    int count = -1, locked = -1;
    CHECK(NotesFileCheck(path, &count, &locked) == NOTES_MISSING);
    TestFile(path, 5, 3, 100, 0);
    CHECK(NotesFileCheck(path, &count, &locked) == NOTES_OK && count == 3 && locked == 0);
    TestFile(path, 5, 3, 100, 1);
    CHECK(NotesFileCheck(path, NULL, NULL) == NOTES_DAMAGED);
    TestFile(path, FILE_VERSION + 1, 1, 100, 0);
    CHECK(NotesFileCheck(path, NULL, NULL) == NOTES_NEWER);
    TestFile(path, 5, 1, 20u * 1024u * 1024u, 0); /* a note with large pictures */
    CHECK(NotesFileCheck(path, NULL, NULL) == NOTES_OK);
    TestFile(path, 5, 1, MAX_RTF_BYTES + 1, 0);
    CHECK(NotesFileCheck(path, NULL, NULL) == NOTES_DAMAGED);

    /* a copy left by an interrupted save is found when notes.dat is damaged */
    TestFile(path, 5, 2, 100, 5);
    TestFile(other, 5, 2, 100, 0);
    CHECK(NotesFindGoodCopy(folder, found, MAX_PATH) && _wcsicmp(found, other) == 0);
    CHECK(NotesReplaceFile(other, path) && NotesFileCheck(path, &count, NULL) == NOTES_OK && count == 2);
    CHECK(!NotesFindGoodCopy(folder, found, MAX_PATH));
    DeleteFileW(path);

    /* a half written history record is cut off, whole ones stay */
    swprintf_s(path, MAX_PATH, L"%s\\a.hist", folder);
    FILE *file = _wfopen(path, L"wb");
    DWORD magic = 0x31534948u, record[4] = { 1, 2, 10, 0 };
    fwrite(&magic, 4, 1, file);
    fwrite(record, sizeof(record), 1, file);
    fwrite("0123456789", 1, 10, file);
    fwrite(record, sizeof(record), 1, file);
    fwrite("0123", 1, 4, file); /* the power went */
    fclose(file);
    NotesRepairHistory(path, magic, 1000);
    CHECK(SizeOf(path) == 4 + 16 + 10);
    NotesRepairHistory(path, magic, 1000);
    CHECK(SizeOf(path) == 4 + 16 + 10);
    NotesRepairHistory(path, magic + 1, 1000); /* not that kind of file: left alone */
    CHECK(SizeOf(path) == 4 + 16 + 10);
    file = _wfopen(path, L"wb");
    fwrite("ab", 1, 2, file);
    fclose(file);
    NotesRepairHistory(path, magic, 1000);
    CHECK(SizeOf(path) == -1);

    /* lock settings kept beside backups come back after settings.ini is lost */
    WCHAR settings[MAX_PATH], kept[MAX_PATH], code[64];
    swprintf_s(settings, MAX_PATH, L"%s\\settings.ini", folder);
    swprintf_s(kept, MAX_PATH, L"%s\\lock.ini", folder);
    DeleteFileW(settings);
    DeleteFileW(kept);
    CHECK(!NotesKeepLockSettings(settings, kept));
    CHECK(NoteLockSetPassword(settings, L"KeptPassword1", code, _countof(code)));
    BYTE *sealed = NULL, *plain = NULL;
    size_t sealed_len = 0, plain_len = 0;
    CHECK(NoteLockSeal((const BYTE *)"kept", 4, &sealed, &sealed_len));
    CHECK(NotesKeepLockSettings(settings, kept));
    NoteLockForget();
    DeleteFileW(settings);
    CHECK(NotesBringBackLockSettings(kept, settings));
    CHECK(NoteLockTryPassword(settings, L"KeptPassword1"));
    CHECK(NoteLockOpen(sealed, sealed_len, &plain, &plain_len) && plain_len == 4);
    CHECK(!NotesBringBackLockSettings(kept, settings)); /* already there */
    NoteLockForget();
    free(plain);
    free(sealed);
    DeleteFileW(settings);
    DeleteFileW(kept);
    DeleteFileW(path);
    RemoveDirectoryW(folder);
}

/* Reports of a problem: what goes into the link to GitHub */
static void TestProblemReport(void)
{
    wchar_t folder[MAX_PATH], file[MAX_PATH], url[8000], text[3300];
    char encoded[64];
    GetTempPathW(MAX_PATH, folder);
    wcscat_s(folder, MAX_PATH, L"noted-report-test");
    CreateDirectoryW(folder, NULL);
    swprintf_s(file, MAX_PATH, L"%s\\crash-report.txt", folder);
    DeleteFileW(file);
    CrashReportInstall(folder, FALSE);
    CHECK(!CrashReportPending());
    CrashReportText(text, _countof(text), TRUE);
    CHECK(wcsstr(text, L"Noted version: " NOTED_VERSION_TEXT) != NULL);
    CHECK(wcsstr(text, L"Installed") != NULL && wcsstr(text, L"Windows") != NULL);
    CHECK(CrashReportBugUrl(url, _countof(url), TRUE));
    CHECK(wcsstr(url, L"https://github.com/Apofisy/Noted/issues/new?template=bug_report.yml") == url);
    CHECK(wcsstr(url, L"&version=1.1.0") != NULL && wcsstr(url, L"&extra=") == NULL); /* nothing saved yet */

    CrashReportWrite(0xC0000005, (const void *)CrashReportWrite);
    CHECK(CrashReportPending());
    CrashReportText(text, _countof(text), TRUE);
    CHECK(wcsstr(text, L"0xC0000005") != NULL && wcsstr(text, L"access violation") != NULL);
    CHECK(wcsstr(text, L"Where: Noted") != NULL || wcsstr(text, L"Where: NotedTests") != NULL);
    CHECK(wcsstr(text, folder) == NULL && wcsstr(text, L"Users") == NULL); /* no folder or user names */
    CHECK(CrashReportBugUrl(url, _countof(url), TRUE));
    CHECK(wcsstr(url, L"&extra=") != NULL && wcslen(url) < 7000);
    CHECK(wcsstr(url, L" ") == NULL && wcsstr(url, L"\n") == NULL); /* all of it is encoded */
    CrashReportDiscard();
    CHECK(!CrashReportPending());

    CHECK(CrashReportEncode(L"a b&c\n\u00e9", encoded, sizeof(encoded)) > 0);
    CHECK(strcmp(encoded, "a%20b%26c%0A%C3%A9") == 0);
    CHECK(CrashReportEncode(L"abcdef", encoded, 4) == 3); /* never writes past the end */
    RemoveDirectoryW(folder);
}

/* tests_pixels.cpp: the pixel tools of the picture editor and the Drawing board */
int RunPixelTests(int *checks);
/* tests_tables.c: tables in a note, CSV and Excel files */
int RunTableTests(int *checks);
/* tests_onenote.c: OneNote pages and notebooks brought in as notes */
int RunOneNoteTests(int *checks);
/* tests_update.c: versions, update.txt and signatures */
int RunUpdateTests(int *checks);

int wmain(void)
{
    TestPasswordAndRecovery();
    TestOlderPassword();
    TestIterations();
    TestShapesText();
    TestLinks();
    TestNotesFile();
    TestProblemReport();
    {
        int pixel_checks = 0;
        int pixel_failed = RunPixelTests(&pixel_checks);
        g_checks += pixel_checks;
        g_failed += pixel_failed;
    }
    {
        int table_checks = 0;
        int table_failed = RunTableTests(&table_checks);
        g_checks += table_checks;
        g_failed += table_failed;
    }
    {
        int onenote_checks = 0;
        int onenote_failed = RunOneNoteTests(&onenote_checks);
        g_checks += onenote_checks;
        g_failed += onenote_failed;
    }
    {
        int update_checks = 0;
        int update_failed = RunUpdateTests(&update_checks);
        g_checks += update_checks;
        g_failed += update_failed;
    }
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}

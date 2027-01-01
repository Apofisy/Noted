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
#include "sealed_files.h"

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

/* A backup that holds a locked note gets what opens it, without losing what it had. */
static void TestBackupLockSettings(void)
{
    WCHAR folder[MAX_PATH], settings[MAX_PATH], kept[MAX_PATH], other[MAX_PATH], code[64];
    GetTempPathW(MAX_PATH, folder);
    swprintf_s(settings, MAX_PATH, L"%snoted_test_now.ini", folder);
    swprintf_s(kept, MAX_PATH, L"%snoted_test_kept.ini", folder);
    swprintf_s(other, MAX_PATH, L"%snoted_test_other.ini", folder);
    DeleteFileW(settings);
    DeleteFileW(kept);
    DeleteFileW(other);
    CHECK(!NotesAddLockSettings(settings, kept)); /* no password: nothing to put */

    BYTE *was = NULL, *now = NULL, *plain = NULL;
    size_t was_len = 0, now_len = 0, plain_len = 0;
    CHECK(NoteLockSetPassword(settings, L"FirstPass1!", code, _countof(code)));
    CHECK(NoteLockSeal((const BYTE *)"before", 6, &was, &was_len));
    CHECK(NotesAddLockSettings(settings, kept)); /* a backup from before, with no file: it gets one */

    CHECK(NoteLockSetPassword(settings, L"SecondPass2!", code, _countof(code)));
    CHECK(NoteLockSeal((const BYTE *)"after", 5, &now, &now_len));
    CHECK(NotesAddLockSettings(settings, kept));
    CHECK(NotesAddLockSettings(settings, kept)); /* twice changes nothing */

    /* on a PC without these settings, the file beside the backup opens both */
    NoteLockForget();
    CHECK(NotesBringBackLockSettings(kept, other));
    CHECK(NoteLockTryPassword(other, L"SecondPass2!"));
    CHECK(NoteLockOpen(now, now_len, &plain, &plain_len) && plain_len == 5);
    free(plain);
    plain = NULL;
    CHECK(NoteLockOpenWithOld(other, L"FirstPass1!", was, was_len, &plain, &plain_len) && plain_len == 6);
    free(plain);
    free(was);
    free(now);
    NoteLockForget();
    CHECK(GetPrivateProfileIntW(L"LockOld2", L"Iter", 0, kept) == 0); /* the old one is kept once */
    DeleteFileW(settings);
    DeleteFileW(kept);
    DeleteFileW(other);
}

/* Drawings that could not all be written out are not passed off as a shorter list. */
static void TestShapesTextLost(void)
{
    WCHAR folder[MAX_PATH], path[MAX_PATH];
    GetTempPathW(MAX_PATH, folder);
    swprintf_s(path, MAX_PATH, L"%snoted_test_lost.txt", folder);
    FILE *file = _wfopen(path, L"w+b");
    CHECK(file != NULL);
    if (!file) return;
    fputs("S|line\n", file);
    char *text = ShapesTextFrom(file);
    CHECK(text && strcmp(text, "S|line\n") == 0);
    free(text);
    fclose(file);
    file = _wfopen(path, L"rb"); /* writing to it fails, as on a full disk */
    CHECK(file != NULL);
    if (!file) return;
    fputs("S|more\n", file);
    CHECK(ShapesTextFrom(file) == NULL);
    fclose(file);
    DeleteFileW(path);
}

/* Reports of a problem: what goes into the link to GitHub */
static void PutBytes(const WCHAR *path, const BYTE *data, size_t length)
{
    FILE *file = _wfopen(path, L"wb");
    if (!file) return;
    fwrite(data, 1, length, file);
    fclose(file);
}

static BOOL SameBytes(const WCHAR *path, const BYTE *data, size_t length)
{
    FILE *file = _wfopen(path, L"rb");
    if (!file) return FALSE;
    BYTE *got = (BYTE *)malloc(length + 1);
    BOOL same = got && fread(got, 1, length + 1, file) == length && memcmp(got, data, length) == 0;
    fclose(file);
    free(got);
    return same;
}

/* A backup's drawings hold several notes' lines: a rewrite that fails must leave them all. */
static void TestEraseAndRewrite(void)
{
    WCHAR folder[MAX_PATH], path[MAX_PATH], waiting[MAX_PATH], old[MAX_PATH];
    GetTempPathW(MAX_PATH, folder);
    swprintf_s(path, MAX_PATH, L"%snoted_test_rewrite.shp", folder);
    swprintf_s(waiting, MAX_PATH, L"%s.new", path);
    swprintf_s(old, MAX_PATH, L"%s.old", path);
    const BYTE *before = (const BYTE *)"S|kept\nS|gone\n", *after = (const BYTE *)"S|kept\n";
    PutBytes(path, before, 14);
    CHECK(EraseAndRewrite(path, after, 7));
    CHECK(SameBytes(path, after, 7));
    CHECK(GetFileAttributesW(waiting) == INVALID_FILE_ATTRIBUTES);
    CHECK(GetFileAttributesW(old) == INVALID_FILE_ATTRIBUTES);

    PutBytes(path, before, 14);
    HANDLE held = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(!EraseAndRewrite(path, after, 7)); /* another program has it open */
    CloseHandle(held);
    CHECK(SameBytes(path, before, 14));
    CHECK(GetFileAttributesW(waiting) == INVALID_FILE_ATTRIBUTES);

    CHECK(CreateDirectoryW(waiting, NULL)); /* the new copy cannot be written */
    CHECK(!EraseAndRewrite(path, after, 7));
    CHECK(SameBytes(path, before, 14));
    RemoveDirectoryW(waiting);

    CHECK(EraseAndRewrite(path, "", 0)); /* nothing left: no file */
    CHECK(GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES);
}

static void TestRemovePassword(void)
{
    WCHAR path[MAX_PATH], code[64];
    GetTempPathW(MAX_PATH, path);
    wcscat_s(path, MAX_PATH, L"noted_test_remove.ini");
    DeleteFileW(path);
    CHECK(!NoteLockRemovePassword(path));
    CHECK(NoteLockSetPassword(path, L"GoingAway44", code, _countof(code)));
    BYTE *sealed = NULL, *plain = NULL;
    size_t sealed_len = 0, plain_len = 0;
    CHECK(NoteLockSeal((const BYTE *)"backed up", 9, &sealed, &sealed_len));
    CHECK(NoteLockRemovePassword(path));
    CHECK(!NoteLockHasPassword(path) && !NoteLockHasRecoveryCode(path) && !NoteLockIsOpen());
    CHECK(!NoteLockTryPassword(path, L"GoingAway44"));
    CHECK(NoteLockHasOld(path));
    CHECK(NoteLockOpenWithOld(path, L"GoingAway44", sealed, sealed_len, &plain, &plain_len) && plain_len == 9);
    free(plain);
    free(sealed);
    DeleteFileW(path);
}

/* A note left sealed through a password change still opens with the password it had. */
static void TestKeepAsOld(void)
{
    WCHAR path[MAX_PATH], code[64], old_code[64], added[16], again[16];
    GetTempPathW(MAX_PATH, path);
    wcscat_s(path, MAX_PATH, L"noted_test_keepold.ini");
    DeleteFileW(path);
    CHECK(!NoteLockCanKeepAsOld(path) && !NoteLockKeepAsOld(path, added, _countof(added)));
    CHECK(NoteLockSetPassword(path, L"BeforeIt#11", old_code, _countof(old_code)));
    BYTE *sealed = NULL, *plain = NULL;
    size_t sealed_len = 0, plain_len = 0;
    CHECK(NoteLockSeal((const BYTE *)"left behind", 11, &sealed, &sealed_len));
    CHECK(NoteLockCanKeepAsOld(path) && NoteLockKeepAsOld(path, added, _countof(added)));
    CHECK(wcscmp(added, L"LockOld1") == 0);
    /* the same password is not kept twice */
    CHECK(NoteLockCanKeepAsOld(path) && NoteLockKeepAsOld(path, again, _countof(again)) && !again[0]);
    CHECK(NoteLockSetPassword(path, L"AfterIt#22", code, _countof(code)));
    CHECK(!NoteLockOpen(sealed, sealed_len, &plain, &plain_len));
    CHECK(NoteLockOpenWithOld(path, L"BeforeIt#11", sealed, sealed_len, &plain, &plain_len) && plain_len == 11);
    free(plain);
    CHECK(NoteLockOpenWithOld(path, old_code, sealed, sealed_len, &plain, &plain_len) && plain_len == 11);
    free(plain);
    /* with every place taken, nothing is written over */
    for (int i = 2; i <= 9; ++i) {
        WCHAR password[32];
        swprintf(password, _countof(password), L"Filling#%d00", i);
        CHECK(NoteLockKeepAsOld(path, added, _countof(added)) && added[0]);
        CHECK(NoteLockSetPassword(path, password, code, _countof(code)));
    }
    CHECK(!NoteLockCanKeepAsOld(path) && !NoteLockKeepAsOld(path, added, _countof(added)) && !added[0]);
    CHECK(NoteLockOpenWithOld(path, L"BeforeIt#11", sealed, sealed_len, &plain, &plain_len));
    free(plain);
    free(sealed);
    NoteLockForget();
    DeleteFileW(path);
}

static void TestAttachmentNames(void)
{
    static const WCHAR *data[] = { L"photo.JPG", L"report.pdf", L"notes.txt", L"letter.docx", L"sum.xlsx",
                                   L"talk.pptx", L"list.csv", L"song.mp3", L"film.mp4", L"two.dots.png", L"x.pdf. . " };
    static const WCHAR *program[] = { L"setup.exe", L"a.pdf.exe", L"run.bat", L"pkg.appinstaller", L"mac.xla",
                                      L"m.xlm", L"add.ppam", L"t.dotm", L"t.xltm", L"s.wsc", L"s.sct", L"a.xbap",
                                      L"u.msu", L"p.ppkg", L"look.theme", L"tool.exe. . ", L"tool.EXE" };
    static const WCHAR *ask[] = { L"page.html", L"old.doc", L"old.xls", L"bundle.zip", L"data.7z", L"noending",
                                  L"pic.svg", L"odd.xyz", L"setup.exe.", L"" };
    for (int i = 0; i < (int)_countof(data); ++i) {
        CHECK(LinkOpensAsData(data[i]));
        WCHAR name[64];
        wcscpy_s(name, _countof(name), data[i]);
        CHECK(!LinkEndsAsProgram(name));
    }
    for (int i = 0; i < (int)_countof(program); ++i) {
        CHECK(!LinkOpensAsData(program[i]));
        WCHAR name[64];
        wcscpy_s(name, _countof(name), program[i]);
        CHECK(LinkEndsAsProgram(name));
    }
    for (int i = 0; i < (int)_countof(ask); ++i) CHECK(!LinkOpensAsData(ask[i]));
}

static void TestSealedFiles(void)
{
    WCHAR folder[MAX_PATH], plain[MAX_PATH], sealed[MAX_PATH], back[MAX_PATH], notes[MAX_PATH];
    GetTempPathW(MAX_PATH, folder);
    swprintf(plain, MAX_PATH, L"%lsnoted-test-plain", folder);
    swprintf(sealed, MAX_PATH, L"%lsnoted-test-sealed", folder);
    swprintf(back, MAX_PATH, L"%lsnoted-test-back", folder);
    swprintf(notes, MAX_PATH, L"%lsnoted-test-notes.dat", folder);
    BYTE key[SEALED_KEY_BYTES], other[SEALED_KEY_BYTES];
    CHECK(SealedNewKey(key) && SealedNewKey(other));
    size_t sizes[] = { 0, 17, (1u << 20), (3u << 20) + 5 };
    for (int i = 0; i < 4; ++i) {
        BYTE *data = (BYTE *)malloc(sizes[i] + 1);
        for (size_t k = 0; k < sizes[i]; ++k) data[k] = (BYTE)(k * 31 + 7);
        PutBytes(plain, data, sizes[i]);
        CHECK(SealFile(plain, sealed, key));
        DeleteFileW(back);
        CHECK(UnsealFile(sealed, back, key));
        CHECK(SameBytes(back, data, sizes[i]));
        DeleteFileW(back);
        CHECK(!UnsealFile(sealed, back, other));
        CHECK(GetFileAttributesW(back) == INVALID_FILE_ATTRIBUTES);
        free(data);
    }
    /* cut off after the first chunk: refused, not handed back short */
    HANDLE cut = CreateFileW(sealed, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    SetFilePointer(cut, 4 + 4 + 12 + 16 + (1 << 20), NULL, FILE_BEGIN);
    SetEndOfFile(cut);
    CloseHandle(cut);
    CHECK(!UnsealFile(sealed, back, key));
    CHECK(EraseFile(plain) && GetFileAttributesW(plain) == INVALID_FILE_ATTRIBUTES);
    CHECK(EraseFile(plain)); /* already gone */
    EraseFile(sealed);

    /* three notes, one with a link; the middle one is removed */
    FILE *file = _wfopen(notes, L"wb");
    FileHeader header = { FILE_MAGIC, FILE_VERSION, 3 };
    fwrite(&header, sizeof(header), 1, file);
    for (int i = 0; i < 3; ++i) {
        FileNoteV4 record;
        FileNoteExtV5 five;
        FileNoteExtV7 seven;
        FileNoteExtV8 eight;
        memset(&record, 0, sizeof(record));
        memset(&five, 0, sizeof(five));
        memset(&seven, 0, sizeof(seven));
        memset(&eight, 0, sizeof(eight));
        record.note.created.dwLowDateTime = 1000 * (i + 1);
        record.note.note.content_length = 3;
        record.link_count = i == 1;
        fwrite(&record, sizeof(record), 1, file);
        fwrite(&five, sizeof(five), 1, file);
        fwrite(&seven, sizeof(seven), 1, file);
        fwrite(&eight, sizeof(eight), 1, file);
        fwrite(i == 1 ? "BBB" : "aaa", 1, 3, file);
        if (i == 1) {
            FileLinkV4 link = { 0, 1, 2 };
            fwrite(&link, sizeof(link), 1, file);
            fwrite(L"zz", sizeof(WCHAR), 2, file);
        }
    }
    fclose(file);
    FILETIME gone = { 2001, 0 }; /* renumbered by one since that copy was written */
    CHECK(NotesRemoveNotes(notes, &gone, 1) == 1);
    CHECK(NotesRemoveNotes(notes, &gone, 1) == 0);
    file = _wfopen(notes, L"rb");
    BYTE read[8192];
    size_t got = file ? fread(read, 1, sizeof(read), file) : 0;
    if (file) fclose(file);
    memcpy(&header, read, sizeof(header));
    CHECK(header.count == 2);
    BOOL still = FALSE;
    for (size_t i = 0; i + 3 <= got; ++i) still = still || memcmp(read + i, "BBB", 3) == 0;
    CHECK(!still);
    EraseFile(notes);
}
static void TestReplaceKeepsOld(void)
{
    WCHAR folder[MAX_PATH], real[MAX_PATH], fresh[MAX_PATH], old[MAX_PATH];
    GetTempPathW(MAX_PATH, folder);
    swprintf(real, MAX_PATH, L"%lsnoted-test-real", folder);
    swprintf(fresh, MAX_PATH, L"%lsnoted-test-fresh", folder);
    swprintf(old, MAX_PATH, L"%lsnoted-test-real.old", folder);
    DeleteFileW(old);
    DeleteFileW(fresh);
    PutBytes(real, (const BYTE *)"before", 6);
    /* the new file never arrives: what was there stays */
    CHECK(!EraseAndReplace(fresh, real));
    CHECK(SameBytes(real, (const BYTE *)"before", 6));
    CHECK(GetFileAttributesW(old) == INVALID_FILE_ATTRIBUTES);
    /* held by another program: nothing changes */
    PutBytes(fresh, (const BYTE *)"after!", 6);
    HANDLE held = CreateFileW(real, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(!EraseAndReplace(fresh, real));
    CloseHandle(held);
    CHECK(SameBytes(real, (const BYTE *)"before", 6));
    CHECK(EraseAndReplace(fresh, real));
    CHECK(SameBytes(real, (const BYTE *)"after!", 6));
    CHECK(GetFileAttributesW(old) == INVALID_FILE_ATTRIBUTES);
    /* left aside by a crash: brought back when the file is missing, erased when it is there */
    CHECK(MoveFileW(real, old));
    CHECK(TidyReplaced(old) && SameBytes(real, (const BYTE *)"after!", 6));
    PutBytes(old, (const BYTE *)"stale", 5);
    CHECK(TidyReplaced(old) && GetFileAttributesW(old) == INVALID_FILE_ATTRIBUTES);
    CHECK(SameBytes(real, (const BYTE *)"after!", 6));
    DeleteFileW(real);
}

static void TestInterruptedLockChange(void)
{
    WCHAR folder[MAX_PATH], settings[MAX_PATH], notes[MAX_PATH], value[64];
    GetTempPathW(MAX_PATH, folder);
    swprintf_s(settings, MAX_PATH, L"%snoted_test_change.ini", folder);
    swprintf_s(notes, MAX_PATH, L"%snoted_test_change.dat", folder);
    DeleteFileW(settings);
    FILE *file = _wfopen(notes, L"wb");
    CHECK(file != NULL);
    if (file) { fputs("before", file); fclose(file); }
    CHECK(NotesFinishInterruptedLockChange(settings, notes) == 0);
    CHECK(!NotesBeginLockChange(settings, notes)); /* no password: nothing to put aside */
    WritePrivateProfileStringW(L"Lock", L"Salt", L"AA", settings);
    WritePrivateProfileStringW(L"Lock", L"Verifier", L"BB", settings);

    /* stopped before the notes were saved: the previous settings come back */
    CHECK(NotesBeginLockChange(settings, notes));
    WritePrivateProfileStringW(L"Lock", L"Salt", L"CC", settings);
    CHECK(NotesFinishInterruptedLockChange(settings, notes) == 1);
    GetPrivateProfileStringW(L"Lock", L"Salt", L"", value, 64, settings);
    CHECK(wcscmp(value, L"AA") == 0);
    CHECK(NotesFinishInterruptedLockChange(settings, notes) == 0);

    /* stopped after: the new settings stay */
    CHECK(NotesBeginLockChange(settings, notes));
    WritePrivateProfileStringW(L"Lock", L"Salt", L"DD", settings);
    file = _wfopen(notes, L"wb");
    if (file) { fputs("after the change", file); fclose(file); }
    CHECK(NotesFinishInterruptedLockChange(settings, notes) == 2);
    GetPrivateProfileStringW(L"Lock", L"Salt", L"", value, 64, settings);
    CHECK(wcscmp(value, L"DD") == 0);
    CHECK(NotesFinishInterruptedLockChange(settings, notes) == 0);
    DeleteFileW(settings);
    DeleteFileW(notes);
}

static void TestPasswordRules(void)
{
    CHECK(NoteLockPasswordProblem(L"Ab1!xyz") != NULL);   /* too short */
    CHECK(NoteLockPasswordProblem(L"abcdefgh!") != NULL); /* no number */
    CHECK(NoteLockPasswordProblem(L"abcdefg12") != NULL); /* no special character */
    CHECK(NoteLockPasswordProblem(L"abc def 12") != NULL); /* a space is not one */
    CHECK(NoteLockPasswordProblem(L"abcdef1!") == NULL);
    CHECK(NoteLockPasswordProblem(L"A much longer one, with 2 marks!") == NULL);

    WCHAR path[MAX_PATH], code[64];
    GetTempPathW(MAX_PATH, path);
    wcscat_s(path, MAX_PATH, L"noted_test_rekey.ini");
    DeleteFileW(path);
    BYTE old_key[NOTE_LOCK_KEY_BYTES], *sealed = NULL, *plain = NULL;
    size_t sealed_len = 0, plain_len = 0;
    CHECK(NoteLockSetPassword(path, L"FirstOne#1", code, _countof(code)));
    CHECK(NoteLockExportKey(old_key));
    CHECK(NoteLockSeal((const BYTE *)"old copy", 8, &sealed, &sealed_len));
    CHECK(NoteLockSetPassword(path, L"SecondOne#2", code, _countof(code)));
    CHECK(!NoteLockOpen(sealed, sealed_len, &plain, &plain_len));
    CHECK(NoteLockOpenUsing(old_key, sealed, sealed_len, &plain, &plain_len) && plain_len == 8);
    free(plain);
    free(sealed);
    NoteLockForget();
    CHECK(!NoteLockExportKey(old_key));
    DeleteFileW(path);
}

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
    CHECK(wcsstr(url, L"&version=1.2.0") != NULL && wcsstr(url, L"&extra=") == NULL); /* nothing saved yet */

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

int TestsAsk(void);

int wmain(void)
{
    TestPasswordAndRecovery();
    TestOlderPassword();
    TestIterations();
    TestShapesText();
    TestLinks();
    TestNotesFile();
    TestRemovePassword();
    TestKeepAsOld();
    TestAttachmentNames();
    TestSealedFiles();
    TestReplaceKeepsOld();
    TestPasswordRules();
    TestInterruptedLockChange();
    TestBackupLockSettings();
    TestShapesTextLost();
    TestEraseAndRewrite();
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
    g_failed += TestsAsk();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}

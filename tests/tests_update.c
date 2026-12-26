/* Updates (src/update.c): versions, update.txt, and what gets refused. */
#include "update.h"

#include <bcrypt.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

static int g_failed, g_checks;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failed; printf("FAIL update line %d: %s\n", __LINE__, #cond); } } while (0)

static int Compare(const wchar_t *a, const wchar_t *b) { BOOL ok; int r = UpdateCompareVersions(a, b, &ok); return ok ? r : 99; }

int RunUpdateTests(int *checks)
{
    CHECK(Compare(L"1.1.0", L"1.0.0") > 0);
    CHECK(Compare(L"1.0.9", L"1.0.10") < 0);
    CHECK(Compare(L"2.0.0", L"1.99.99") > 0);
    CHECK(Compare(L"1.1.0", L"1.1.0") == 0);
    CHECK(Compare(L"1.1", L"1.1.0") == 99);
    CHECK(Compare(L"1.1.0 ", L"1.1.0") == 99);
    CHECK(Compare(L"../..", L"1.1.0") == 99);

    char text[600];
    int n = sprintf_s(text, sizeof(text), "noted-update 1\nversion 1.1.0\nsize 5\nsha256 ");
    for (int i = 0; i < 32; ++i) n += sprintf_s(text + n, sizeof(text) - n, "0a");
    n += sprintf_s(text + n, sizeof(text) - n, "\nsignature ");
    for (int i = 0; i < 64; ++i) n += sprintf_s(text + n, sizeof(text) - n, "0b");
    UpdateInfo info;
    CHECK(UpdateParseManifest(text, (size_t)n, &info));
    CHECK(wcscmp(info.version, L"1.1.0") == 0 && info.size == 5 && info.hash[31] == 0x0a && info.signature[63] == 0x0b);
    CHECK(!UpdateParseManifest(text, (size_t)n - 1, &info)); /* a short signature */
    CHECK(!UpdateParseManifest("noted-update 1\nversion 1.1.0\n", 29, &info));
    CHECK(!UpdateParseManifest("<html>Sign in</html>", 20, &info)); /* a hotel's sign-in page */
    CHECK(!UpdateParseManifest("", 0, &info));

    /* sign with a fresh key, then change one thing at a time */
    BCRYPT_ALG_HANDLE algorithm = NULL;
    BCRYPT_KEY_HANDLE pair = NULL;
    BYTE blob[sizeof(BCRYPT_ECCKEY_BLOB) + 64], digest[32];
    ULONG got = 0;
    CHECK(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_ECDSA_P256_ALGORITHM, NULL, 0) >= 0);
    CHECK(BCryptGenerateKeyPair(algorithm, &pair, 256, 0) >= 0 && BCryptFinalizeKeyPair(pair, 0) >= 0);
    CHECK(BCryptExportKey(pair, NULL, BCRYPT_ECCPUBLIC_BLOB, blob, sizeof(blob), &got, 0) >= 0);
    BYTE *key = blob + sizeof(BCRYPT_ECCKEY_BLOB);
    wcscpy_s(info.version, 24, L"1.1.0");
    info.size = 5;
    CHECK(UpdateHashBytes("hello", 5, info.hash));
    CHECK(UpdateSignedDigest(&info, digest));
    CHECK(BCryptSignHash(pair, NULL, digest, sizeof(digest), info.signature, 64, &got, 0) >= 0 && got == 64);
    CHECK(UpdateVerify(&info, key));
    wcscpy_s(info.version, 24, L"9.0.0");
    CHECK(!UpdateVerify(&info, key)); /* an old installer offered as a new one */
    wcscpy_s(info.version, 24, L"1.1.0");
    info.hash[0] ^= 1;
    CHECK(!UpdateVerify(&info, key));
    info.hash[0] ^= 1;
    info.signature[10] ^= 1;
    CHECK(!UpdateVerify(&info, key));
    info.signature[10] ^= 1;
    key[5] ^= 1;
    CHECK(!UpdateVerify(&info, key)); /* someone else's key */
    BCryptDestroyKey(pair);
    BCryptCloseAlgorithmProvider(algorithm, 0);

    wchar_t path[MAX_PATH], folder[MAX_PATH];
    GetTempPathW(MAX_PATH, folder);
    GetTempFileNameW(folder, L"upd", 0, path);
    HANDLE file = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, NULL);
    DWORD written = 0;
    WriteFile(file, "hello", 5, &written, NULL);
    CHECK(UpdateFileMatches(file, &info));
    WriteFile(file, "!", 1, &written, NULL);
    CHECK(!UpdateFileMatches(file, &info)); /* longer than signed */
    CloseHandle(file);
    DeleteFileW(path);

    *checks += g_checks;
    return g_failed;
}

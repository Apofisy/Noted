/* NotedSign: makes the release key, and signs a release with it. For whoever publishes Noted.
 *
 *   NotedSign keygen <key file> <src\update_key.h>
 *   NotedSign sign   <key file> <Noted-Setup.exe> <version> <update.txt>
 *
 * The key file holds the private key, encrypted (AES-256-GCM) with a key made from your
 * passphrase (PBKDF2-SHA256). Keep it out of the project folder and keep a second copy.
 * The passphrase is asked here and stored nowhere. */
#include <windows.h>
#include <bcrypt.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "update.h"

#define ITERATIONS 600000ULL
#define PRIVATE_BYTES (sizeof(BCRYPT_ECCKEY_BLOB) + 96) /* X, Y, d */

typedef struct {
    char magic[8]; /* "NOTEDKEY" */
    BYTE salt[16];
    BYTE nonce[12];
    BYTE tag[16];
    BYTE sealed[PRIVATE_BYTES];
} KeyFile;

static int Fail(const char *why)
{
    fprintf(stderr, "%s\n", why);
    return 1;
}

static int CannotWrite(const char *what, const wchar_t *path)
{
    char reason[128] = "";
    strerror_s(reason, sizeof(reason), errno);
    fprintf(stderr, "%s could not be written: %ls\n(%s)\n", what, path, reason);
    if (wcschr(path, L'$') || wcschr(path, L'%')) {
        fputs("The path still holds a variable name. Type the folder out in full.\n", stderr);
    }
    return 1;
}

/* One line, not shown on screen. From a pipe when there is no console (the tests). */
static BOOL AskPassphrase(const char *prompt, char *out, size_t capacity)
{
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    fputs(prompt, stdout);
    fflush(stdout);
    if (GetConsoleMode(input, &mode)) {
        wchar_t line[256];
        DWORD got = 0;
        SetConsoleMode(input, mode & ~(DWORD)ENABLE_ECHO_INPUT);
        BOOL ok = ReadConsoleW(input, line, _countof(line) - 1, &got, NULL);
        SetConsoleMode(input, mode);
        fputs("\n", stdout);
        if (!ok) return FALSE;
        while (got && (line[got - 1] == L'\r' || line[got - 1] == L'\n')) --got;
        line[got] = L'\0';
        BOOL fits = WideCharToMultiByte(CP_UTF8, 0, line, -1, out, (int)capacity, NULL, NULL) > 0;
        SecureZeroMemory(line, sizeof(line));
        return fits;
    }
    size_t n = 0;
    char c;
    DWORD got = 0;
    while (ReadFile(input, &c, 1, &got, NULL) && got == 1 && c != '\n') {
        if (c != '\r' && n + 1 < capacity) out[n++] = c;
    }
    out[n] = '\0';
    fputs("\n", stdout);
    return TRUE;
}

static BOOL Seal(KeyFile *file, const char *passphrase, BYTE *plain, BOOL opening)
{
    BYTE key[32];
    BCRYPT_ALG_HANDLE hmac = NULL, aes = NULL;
    BCRYPT_KEY_HANDLE handle = NULL;
    BOOL ok = BCryptOpenAlgorithmProvider(&hmac, BCRYPT_SHA256_ALGORITHM, NULL, BCRYPT_ALG_HANDLE_HMAC_FLAG) >= 0 &&
              BCryptDeriveKeyPBKDF2(hmac, (PUCHAR)passphrase, (ULONG)strlen(passphrase), file->salt,
                                    sizeof(file->salt), ITERATIONS, key, sizeof(key), 0) >= 0 &&
              BCryptOpenAlgorithmProvider(&aes, BCRYPT_AES_ALGORITHM, NULL, 0) >= 0 &&
              BCryptSetProperty(aes, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_GCM,
                                sizeof(BCRYPT_CHAIN_MODE_GCM), 0) >= 0 &&
              BCryptGenerateSymmetricKey(aes, &handle, NULL, 0, key, sizeof(key), 0) >= 0;
    if (ok) {
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
        BCRYPT_INIT_AUTH_MODE_INFO(info);
        info.pbNonce = file->nonce;
        info.cbNonce = sizeof(file->nonce);
        info.pbTag = file->tag;
        info.cbTag = sizeof(file->tag);
        ULONG done = 0;
        ok = opening ? BCryptDecrypt(handle, file->sealed, PRIVATE_BYTES, &info, NULL, 0, plain, PRIVATE_BYTES,
                                     &done, 0) >= 0
                     : BCryptEncrypt(handle, plain, PRIVATE_BYTES, &info, NULL, 0, file->sealed, PRIVATE_BYTES,
                                     &done, 0) >= 0;
    }
    SecureZeroMemory(key, sizeof(key));
    if (handle) BCryptDestroyKey(handle);
    if (aes) BCryptCloseAlgorithmProvider(aes, 0);
    if (hmac) BCryptCloseAlgorithmProvider(hmac, 0);
    return ok;
}

static int KeyGen(const wchar_t *key_path, const wchar_t *header_path)
{
    if (GetFileAttributesW(key_path) != INVALID_FILE_ATTRIBUTES) {
        return Fail("That key file already exists. It is not replaced: choose another name.");
    }
    char first[512], second[512];
    if (!AskPassphrase("New passphrase (12 characters or more): ", first, sizeof(first))) return 1;
    if (strlen(first) < 12) return Fail("Too short.");
    if (!AskPassphrase("The same again: ", second, sizeof(second))) return 1;
    if (strcmp(first, second) != 0) return Fail("They are not the same.");

    BCRYPT_ALG_HANDLE algorithm = NULL;
    BCRYPT_KEY_HANDLE pair = NULL;
    BYTE plain[PRIVATE_BYTES];
    ULONG got = 0;
    KeyFile file = { { 'N', 'O', 'T', 'E', 'D', 'K', 'E', 'Y' } };
    BOOL ok = BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_ECDSA_P256_ALGORITHM, NULL, 0) >= 0 &&
              BCryptGenerateKeyPair(algorithm, &pair, 256, 0) >= 0 && BCryptFinalizeKeyPair(pair, 0) >= 0 &&
              BCryptExportKey(pair, NULL, BCRYPT_ECCPRIVATE_BLOB, plain, sizeof(plain), &got, 0) >= 0 &&
              got == PRIVATE_BYTES &&
              BCryptGenRandom(NULL, file.salt, sizeof(file.salt), BCRYPT_USE_SYSTEM_PREFERRED_RNG) >= 0 &&
              BCryptGenRandom(NULL, file.nonce, sizeof(file.nonce), BCRYPT_USE_SYSTEM_PREFERRED_RNG) >= 0 &&
              Seal(&file, first, plain, FALSE);
    SecureZeroMemory(first, sizeof(first));
    SecureZeroMemory(second, sizeof(second));
    if (pair) BCryptDestroyKey(pair);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    if (!ok) return Fail("The key could not be made.");

    FILE *out = NULL;
    if (_wfopen_s(&out, key_path, L"wb") || !out) return CannotWrite("The key file", key_path);
    ok = fwrite(&file, sizeof(file), 1, out) == 1;
    ok = fclose(out) == 0 && ok;
    if (!ok) return CannotWrite("The key file", key_path);

    if (_wfopen_s(&out, header_path, L"w") || !out) return CannotWrite("The header", header_path);
    fputs("/* The public key that releases are checked against. Written by \"NotedSign keygen\". */\n", out);
    const BYTE *point = plain + sizeof(BCRYPT_ECCKEY_BLOB);
    for (int i = 0; i < UPDATE_PUBLIC_KEY_BYTES; ++i) {
        fprintf(out, "0x%02x,%s", point[i], i % 12 == 11 ? "\n" : " ");
    }
    fputs("\n", out);
    fclose(out);
    SecureZeroMemory(plain, sizeof(plain));
    puts("Done. Keep a second copy of the key file, and build Noted again so it carries the public key.");
    return 0;
}

static int Sign(const wchar_t *key_path, const wchar_t *installer, const wchar_t *version, const wchar_t *out_path)
{
    UpdateInfo info = { 0 };
    BOOL good = FALSE;
    if (wcslen(version) >= _countof(info.version)) return Fail("The version must look like 1.2.3.");
    UpdateCompareVersions(version, version, &good);
    if (!good) return Fail("The version must look like 1.2.3.");
    wcscpy_s(info.version, _countof(info.version), version);

    HANDLE file = CreateFileW(installer, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    LARGE_INTEGER size = { 0 };
    if (file == INVALID_HANDLE_VALUE || !GetFileSizeEx(file, &size) || size.QuadPart <= 0 ||
        size.QuadPart > UPDATE_MAX_BYTES) {
        return Fail("The installer could not be read.");
    }
    BYTE *data = (BYTE *)malloc((size_t)size.QuadPart);
    DWORD got = 0;
    BOOL ok = data && ReadFile(file, data, (DWORD)size.QuadPart, &got, NULL) && got == (DWORD)size.QuadPart &&
              UpdateHashBytes(data, got, info.hash);
    CloseHandle(file);
    free(data);
    if (!ok) return Fail("The installer could not be read.");
    info.size = (unsigned long long)size.QuadPart;

    KeyFile key_file;
    FILE *in = NULL;
    if (_wfopen_s(&in, key_path, L"rb") || !in) return Fail("The key file could not be opened.");
    ok = fread(&key_file, sizeof(key_file), 1, in) == 1 && memcmp(key_file.magic, "NOTEDKEY", 8) == 0;
    fclose(in);
    if (!ok) return Fail("That is not a Noted key file.");

    char passphrase[512];
    BYTE plain[PRIVATE_BYTES], digest[UPDATE_HASH_BYTES];
    if (!AskPassphrase("Passphrase: ", passphrase, sizeof(passphrase))) return 1;
    ok = Seal(&key_file, passphrase, plain, TRUE);
    SecureZeroMemory(passphrase, sizeof(passphrase));
    if (!ok) return Fail("Wrong passphrase, or the key file is damaged.");

    BCRYPT_ALG_HANDLE algorithm = NULL;
    BCRYPT_KEY_HANDLE pair = NULL;
    ULONG made = 0;
    ok = UpdateSignedDigest(&info, digest) &&
         BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_ECDSA_P256_ALGORITHM, NULL, 0) >= 0 &&
         BCryptImportKeyPair(algorithm, NULL, BCRYPT_ECCPRIVATE_BLOB, &pair, plain, sizeof(plain), 0) >= 0 &&
         BCryptSignHash(pair, NULL, digest, sizeof(digest), info.signature, sizeof(info.signature), &made, 0) >= 0 &&
         made == UPDATE_SIGNATURE_BYTES && UpdateVerify(&info, plain + sizeof(BCRYPT_ECCKEY_BLOB));
    /* Signing with a key that this build does not trust would reach nobody. */
    if (ok && !UpdateTrusts(&info)) {
        puts("Warning: this is not the key built into this Noted (src\\update_key.h). Its users will refuse it.");
    }
    SecureZeroMemory(plain, sizeof(plain));
    if (pair) BCryptDestroyKey(pair);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    if (!ok) return Fail("Signing failed.");

    FILE *out = NULL;
    if (_wfopen_s(&out, out_path, L"wb") || !out) return Fail("update.txt could not be written.");
    fprintf(out, "noted-update 1\nversion %ls\nsize %llu\nsha256 ", info.version, info.size);
    for (int i = 0; i < UPDATE_HASH_BYTES; ++i) fprintf(out, "%02x", info.hash[i]);
    fputs("\nsignature ", out);
    for (int i = 0; i < UPDATE_SIGNATURE_BYTES; ++i) fprintf(out, "%02x", info.signature[i]);
    fputs("\n", out);
    fclose(out);
    puts("Signed. Attach update.txt and Noted-Setup.exe to the release.");
    return 0;
}

int wmain(int argc, wchar_t **argv)
{
    if (argc == 4 && wcscmp(argv[1], L"keygen") == 0) return KeyGen(argv[2], argv[3]);
    if (argc == 6 && wcscmp(argv[1], L"sign") == 0) return Sign(argv[2], argv[3], argv[4], argv[5]);
    puts("NotedSign keygen <key file> <src\\update_key.h>\n"
         "NotedSign sign <key file> <Noted-Setup.exe> <version> <update.txt>");
    return 1;
}

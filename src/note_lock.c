/* Password protection for notes: PBKDF2-SHA256 key derivation and AES-256-GCM
 * through Windows CNG (bcrypt), plus a small password dialog. */
#include "note_lock.h"

#include <bcrypt.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "i18n.h"

#define KEY_BYTES 32
#define VERIFY_BYTES 32
#define SALT_BYTES 16
#define NONCE_BYTES 12
#define TAG_BYTES 16
/* PBKDF2 rounds. Accounts made before the count was stored used 200000 (and have no Iter key); new
 * passwords and recovery codes use the larger number, which is written next to them so it can be raised
 * again later without breaking anything already saved. */
#define ITERATIONS 200000
#define ITERATIONS_NEW 1000000
#define ITERATIONS_MAX 20000000
#define HEADER_BYTES (4 + NONCE_BYTES + TAG_BYTES)
#define LOCK_SECTION L"Lock"
#define RECOVERY_GROUPS 6
#define RECOVERY_GROUP_CHARS 4
/* no 0/O/1/I/L: nothing that can be misread when copied by hand */
static const WCHAR RECOVERY_ALPHABET[] = L"23456789ABCDEFGHJKMNPQRSTUVWXYZ";
#define RECOVERY_ALPHABET_SIZE 31

static const BYTE g_magic[4] = { 'N', 'L', 'K', '1' };
static BYTE g_key[KEY_BYTES];
static BOOL g_have_key;

/* ---- Helpers ------------------------------------------------------------- */
static void ToHex(const BYTE *data, size_t length, WCHAR *text)
{
    static const WCHAR digits[] = L"0123456789abcdef";
    for (size_t i = 0; i < length; ++i) {
        text[i * 2] = digits[data[i] >> 4];
        text[i * 2 + 1] = digits[data[i] & 15];
    }
    text[length * 2] = L'\0';
}

static BOOL FromHex(const WCHAR *text, BYTE *data, size_t length)
{
    if (wcslen(text) != length * 2) return FALSE;
    for (size_t i = 0; i < length; ++i) {
        int value = 0;
        for (int k = 0; k < 2; ++k) {
            WCHAR c = text[i * 2 + k];
            int digit = c >= L'0' && c <= L'9' ? c - L'0'
                        : c >= L'a' && c <= L'f' ? c - L'a' + 10
                        : c >= L'A' && c <= L'F' ? c - L'A' + 10 : -1;
            if (digit < 0) return FALSE;
            value = value * 16 + digit;
        }
        data[i] = (BYTE)value;
    }
    return TRUE;
}

/* 64 bytes: the first half is the AES key, the second half the verifier. The
 * text is treated as UTF-8 bytes, whatever its length - a password and a
 * recovery code are derived the same way. */
static BOOL Derive(const WCHAR *text, const BYTE *salt, DWORD iterations, BYTE *out)
{
    char utf8[1024];
    int length = WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8,
                                     (int)sizeof(utf8), NULL, NULL);
    if (length <= 1) return FALSE;
    BCRYPT_ALG_HANDLE algorithm = NULL;
    if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(
            &algorithm, BCRYPT_SHA256_ALGORITHM, NULL,
            BCRYPT_ALG_HANDLE_HMAC_FLAG))) {
        SecureZeroMemory(utf8, sizeof(utf8));
        return FALSE;
    }
    NTSTATUS status = BCryptDeriveKeyPBKDF2(
        algorithm, (PUCHAR)utf8, (ULONG)(length - 1), (PUCHAR)salt, SALT_BYTES,
        iterations, out, KEY_BYTES + VERIFY_BYTES, 0);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    SecureZeroMemory(utf8, sizeof(utf8));
    return BCRYPT_SUCCESS(status);
}

static BOOL ReadStoredIn(const WCHAR *section, const WCHAR *settings_path, const WCHAR *salt_key,
                         const WCHAR *verifier_key, BYTE *salt, BYTE *verifier)
{
    WCHAR salt_text[SALT_BYTES * 2 + 2] = L"";
    WCHAR verify_text[VERIFY_BYTES * 2 + 2] = L"";
    GetPrivateProfileStringW(section, salt_key, L"", salt_text,
                             (DWORD)_countof(salt_text), settings_path);
    GetPrivateProfileStringW(section, verifier_key, L"", verify_text,
                             (DWORD)_countof(verify_text), settings_path);
    return FromHex(salt_text, salt, SALT_BYTES) &&
           FromHex(verify_text, verifier, VERIFY_BYTES);
}

static BOOL ReadStored(const WCHAR *settings_path, const WCHAR *salt_key,
                       const WCHAR *verifier_key, BYTE *salt, BYTE *verifier)
{
    return ReadStoredIn(LOCK_SECTION, settings_path, salt_key, verifier_key, salt, verifier);
}

/* How many rounds a stored password / code was made with: the Iter value, or the old fixed number when
 * there is none. */
static DWORD ReadIterations(const WCHAR *section, const WCHAR *key, const WCHAR *settings_path)
{
    UINT value = GetPrivateProfileIntW(section, key, 0, settings_path);
    if (value == 0) return ITERATIONS;
    return value > ITERATIONS_MAX ? ITERATIONS_MAX : value;
}

static void WriteIterations(const WCHAR *key, const WCHAR *settings_path)
{
    WCHAR text[16];
    swprintf_s(text, _countof(text), L"%lu", (unsigned long)ITERATIONS_NEW);
    WritePrivateProfileStringW(LOCK_SECTION, key, text, settings_path);
}

/* AES-256-GCM of `plain` under `key` (not the global key: used both for a
 * note's text and, with a different key, to wrap the encryption key itself
 * for the recovery code). */
static BOOL EncryptWithKey(const BYTE key[KEY_BYTES], const BYTE *plain, size_t length,
                           BYTE **sealed, size_t *sealed_length)
{
    *sealed = NULL;
    *sealed_length = 0;
    if (!plain || length == 0 || length > 0x7FFFFFFF - HEADER_BYTES) return FALSE;
    BCRYPT_ALG_HANDLE algorithm = NULL;
    BCRYPT_KEY_HANDLE aes_key = NULL;
    if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_AES_ALGORITHM, NULL, 0))) {
        return FALSE;
    }
    BOOL ok = BCRYPT_SUCCESS(BCryptSetProperty(algorithm, BCRYPT_CHAINING_MODE,
                                               (PUCHAR)BCRYPT_CHAIN_MODE_GCM,
                                               sizeof(BCRYPT_CHAIN_MODE_GCM), 0)) &&
              BCRYPT_SUCCESS(BCryptGenerateSymmetricKey(algorithm, &aes_key, NULL, 0,
                                                        (PUCHAR)key, KEY_BYTES, 0));
    BYTE *out = ok ? (BYTE *)malloc(HEADER_BYTES + length) : NULL;
    ok = ok && out != NULL;
    if (ok) {
        memcpy(out, g_magic, 4);
        BYTE *nonce = out + 4;
        BYTE *tag = nonce + NONCE_BYTES;
        ok = BCRYPT_SUCCESS(BCryptGenRandom(NULL, nonce, NONCE_BYTES,
                                            BCRYPT_USE_SYSTEM_PREFERRED_RNG));
        if (ok) {
            BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
            BCRYPT_INIT_AUTH_MODE_INFO(info);
            info.pbNonce = nonce;
            info.cbNonce = NONCE_BYTES;
            info.pbTag = tag;
            info.cbTag = TAG_BYTES;
            info.pbAuthData = (PUCHAR)g_magic;
            info.cbAuthData = 4;
            ULONG written = 0;
            ok = BCRYPT_SUCCESS(BCryptEncrypt(
                     aes_key, (PUCHAR)plain, (ULONG)length, &info, NULL, 0,
                     out + HEADER_BYTES, (ULONG)length, &written, 0)) &&
                 written == (ULONG)length;
        }
    }
    if (aes_key) BCryptDestroyKey(aes_key);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    if (!ok) {
        free(out);
        return FALSE;
    }
    *sealed = out;
    *sealed_length = HEADER_BYTES + length;
    return TRUE;
}

static BOOL DecryptWithKey(const BYTE key[KEY_BYTES], const BYTE *sealed, size_t length,
                           BYTE *plain, size_t plain_capacity)
{
    if (length < HEADER_BYTES || memcmp(sealed, g_magic, 4) != 0) return FALSE;
    size_t body = length - HEADER_BYTES;
    if (body > plain_capacity) return FALSE;
    BCRYPT_ALG_HANDLE algorithm = NULL;
    BCRYPT_KEY_HANDLE aes_key = NULL;
    if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_AES_ALGORITHM, NULL, 0))) {
        return FALSE;
    }
    BOOL ok = BCRYPT_SUCCESS(BCryptSetProperty(algorithm, BCRYPT_CHAINING_MODE,
                                               (PUCHAR)BCRYPT_CHAIN_MODE_GCM,
                                               sizeof(BCRYPT_CHAIN_MODE_GCM), 0)) &&
              BCRYPT_SUCCESS(BCryptGenerateSymmetricKey(algorithm, &aes_key, NULL, 0,
                                                        (PUCHAR)key, KEY_BYTES, 0));
    if (ok) {
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
        BCRYPT_INIT_AUTH_MODE_INFO(info);
        info.pbNonce = (PUCHAR)(sealed + 4);
        info.cbNonce = NONCE_BYTES;
        info.pbTag = (PUCHAR)(sealed + 4 + NONCE_BYTES);
        info.cbTag = TAG_BYTES;
        info.pbAuthData = (PUCHAR)g_magic;
        info.cbAuthData = 4;
        ULONG written = 0;
        ok = BCRYPT_SUCCESS(BCryptDecrypt(
                 aes_key, (PUCHAR)(sealed + HEADER_BYTES), (ULONG)body, &info, NULL, 0,
                 plain, (ULONG)body, &written, 0)) &&
             written == (ULONG)body;
    }
    if (aes_key) BCryptDestroyKey(aes_key);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    return ok;
}

static BOOL OpenAes(BCRYPT_ALG_HANDLE *algorithm, BCRYPT_KEY_HANDLE *key)
{
    *algorithm = NULL;
    *key = NULL;
    if (!g_have_key) return FALSE;
    if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(algorithm, BCRYPT_AES_ALGORITHM,
                                                    NULL, 0))) {
        return FALSE;
    }
    if (!BCRYPT_SUCCESS(BCryptSetProperty(*algorithm, BCRYPT_CHAINING_MODE,
                                          (PUCHAR)BCRYPT_CHAIN_MODE_GCM,
                                          sizeof(BCRYPT_CHAIN_MODE_GCM), 0)) ||
        !BCRYPT_SUCCESS(BCryptGenerateSymmetricKey(*algorithm, key, NULL, 0,
                                                   g_key, KEY_BYTES, 0))) {
        BCryptCloseAlgorithmProvider(*algorithm, 0);
        *algorithm = NULL;
        return FALSE;
    }
    return TRUE;
}

static void CloseAes(BCRYPT_ALG_HANDLE algorithm, BCRYPT_KEY_HANDLE key)
{
    if (key) BCryptDestroyKey(key);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
}

/* Strip spacing and dashes, and make it upper case, so a code copied with its
 * groups, or typed without them, both work. */
static void NormalizeCode(const WCHAR *code, WCHAR *out, size_t capacity)
{
    size_t n = 0;
    for (const WCHAR *p = code; *p && n + 1 < capacity; ++p) {
        if (*p == L'-' || *p == L' ' || *p == L'\t') continue;
        out[n++] = (WCHAR)towupper(*p);
    }
    out[n] = L'\0';
}

/* A random recovery code in groups, from an alphabet with no look-alike
 * characters. Rejection sampling: a byte outside a whole multiple of the
 * alphabet size is thrown away, so every character is equally likely. */
static BOOL RandomCode(WCHAR *text, size_t capacity)
{
    size_t total = RECOVERY_GROUPS * RECOVERY_GROUP_CHARS;
    size_t need = total + (RECOVERY_GROUPS - 1) + 1; /* characters, dashes, the end */
    if (capacity < need) return FALSE;
    BYTE limit = (BYTE)(256 - (256 % RECOVERY_ALPHABET_SIZE));
    size_t n = 0, written = 0;
    while (written < total) {
        BYTE byte;
        if (!BCRYPT_SUCCESS(BCryptGenRandom(NULL, &byte, 1, BCRYPT_USE_SYSTEM_PREFERRED_RNG))) {
            return FALSE;
        }
        if (byte >= limit) continue;
        if (written > 0 && written % RECOVERY_GROUP_CHARS == 0) text[n++] = L'-';
        text[n++] = RECOVERY_ALPHABET[byte % RECOVERY_ALPHABET_SIZE];
        ++written;
    }
    text[n] = L'\0';
    return TRUE;
}

/* ---- Password ------------------------------------------------------------ */
BOOL NoteLockHasPassword(const WCHAR *settings_path)
{
    BYTE salt[SALT_BYTES], verifier[VERIFY_BYTES];
    return settings_path && ReadStored(settings_path, L"Salt", L"Verifier", salt, verifier);
}

BOOL NoteLockHasRecoveryCode(const WCHAR *settings_path)
{
    BYTE salt[SALT_BYTES], verifier[VERIFY_BYTES];
    return settings_path &&
           ReadStored(settings_path, L"RecoverySalt", L"RecoveryVerifier", salt, verifier);
}

/* Wraps the key now in g_key under `code`, and writes the recovery fields.
 * Called with the brand new key already current, from both SetPassword and
 * (kept for a possible future "add a code without changing the password"
 * caller) on its own. */
static BOOL WriteRecoveryWrap(const WCHAR *settings_path, WCHAR *recovery_code,
                              size_t recovery_code_capacity)
{
    if (!RandomCode(recovery_code, recovery_code_capacity)) return FALSE;
    /* Derived from the normalized form, the same one NoteLockTryRecovery derives from
     * whatever the user types back - not from the dashes shown only for reading it. */
    WCHAR normalized[64];
    NormalizeCode(recovery_code, normalized, _countof(normalized));
    BYTE salt[SALT_BYTES];
    BYTE derived[KEY_BYTES + VERIFY_BYTES];
    if (!BCRYPT_SUCCESS(BCryptGenRandom(NULL, salt, SALT_BYTES,
                                        BCRYPT_USE_SYSTEM_PREFERRED_RNG)) ||
        !Derive(normalized, salt, ITERATIONS_NEW, derived)) {
        return FALSE;
    }
    BYTE *wrapped = NULL;
    size_t wrapped_length = 0;
    BOOL ok = EncryptWithKey(derived, g_key, KEY_BYTES, &wrapped, &wrapped_length);
    if (ok) {
        WCHAR salt_text[SALT_BYTES * 2 + 1];
        WCHAR verify_text[VERIFY_BYTES * 2 + 1];
        WCHAR wrapped_text[(HEADER_BYTES + KEY_BYTES) * 2 + 1];
        ToHex(salt, SALT_BYTES, salt_text);
        ToHex(derived + KEY_BYTES, VERIFY_BYTES, verify_text);
        ToHex(wrapped, wrapped_length, wrapped_text);
        WriteIterations(L"RecoveryIter", settings_path);
        ok = WritePrivateProfileStringW(LOCK_SECTION, L"RecoverySalt", salt_text, settings_path) &&
             WritePrivateProfileStringW(LOCK_SECTION, L"RecoveryVerifier", verify_text,
                                        settings_path) &&
             WritePrivateProfileStringW(LOCK_SECTION, L"RecoveryKey", wrapped_text, settings_path);
    }
    free(wrapped);
    SecureZeroMemory(derived, sizeof(derived));
    return ok;
}

BOOL NoteLockCreateRecoveryCode(const WCHAR *settings_path, WCHAR *recovery_code,
                                size_t recovery_code_capacity)
{
    if (!settings_path || !recovery_code || !g_have_key) return FALSE;
    return WriteRecoveryWrap(settings_path, recovery_code, recovery_code_capacity);
}

BOOL NoteLockSetPassword(const WCHAR *settings_path, const WCHAR *password,
                         WCHAR *recovery_code, size_t recovery_code_capacity)
{
    BYTE salt[SALT_BYTES];
    BYTE derived[KEY_BYTES + VERIFY_BYTES];
    if (!settings_path || !password || !password[0] || !recovery_code) return FALSE;
    if (!BCRYPT_SUCCESS(BCryptGenRandom(NULL, salt, SALT_BYTES,
                                        BCRYPT_USE_SYSTEM_PREFERRED_RNG)) ||
        !Derive(password, salt, ITERATIONS_NEW, derived)) {
        return FALSE;
    }
    WCHAR salt_text[SALT_BYTES * 2 + 1];
    WCHAR verify_text[VERIFY_BYTES * 2 + 1];
    ToHex(salt, SALT_BYTES, salt_text);
    ToHex(derived + KEY_BYTES, VERIFY_BYTES, verify_text);
    WriteIterations(L"Iter", settings_path);
    BOOL ok = WritePrivateProfileStringW(LOCK_SECTION, L"Salt", salt_text,
                                         settings_path) &&
              WritePrivateProfileStringW(LOCK_SECTION, L"Verifier", verify_text,
                                         settings_path);
    if (ok) {
        memcpy(g_key, derived, KEY_BYTES);
        g_have_key = TRUE;
        /* The code wraps this exact key, so it is never left pointing at an
         * encryption key nothing is sealed under any more. */
        ok = WriteRecoveryWrap(settings_path, recovery_code, recovery_code_capacity);
    }
    SecureZeroMemory(derived, sizeof(derived));
    return ok;
}

BOOL NoteLockTryPassword(const WCHAR *settings_path, const WCHAR *password)
{
    BYTE salt[SALT_BYTES], verifier[VERIFY_BYTES];
    BYTE derived[KEY_BYTES + VERIFY_BYTES];
    if (!settings_path || !password ||
        !ReadStored(settings_path, L"Salt", L"Verifier", salt, verifier) ||
        !Derive(password, salt, ReadIterations(LOCK_SECTION, L"Iter", settings_path), derived)) {
        return FALSE;
    }
    BYTE difference = 0;
    for (int i = 0; i < VERIFY_BYTES; ++i) {
        difference |= (BYTE)(derived[KEY_BYTES + i] ^ verifier[i]);
    }
    if (difference == 0) {
        memcpy(g_key, derived, KEY_BYTES);
        g_have_key = TRUE;
    }
    SecureZeroMemory(derived, sizeof(derived));
    return difference == 0;
}

BOOL NoteLockTryRecovery(const WCHAR *settings_path, const WCHAR *code)
{
    WCHAR normalized[64];
    if (!settings_path || !code) return FALSE;
    NormalizeCode(code, normalized, _countof(normalized));
    if (!normalized[0]) return FALSE;
    BYTE salt[SALT_BYTES], verifier[VERIFY_BYTES];
    BYTE derived[KEY_BYTES + VERIFY_BYTES];
    if (!ReadStored(settings_path, L"RecoverySalt", L"RecoveryVerifier", salt, verifier) ||
        !Derive(normalized, salt, ReadIterations(LOCK_SECTION, L"RecoveryIter", settings_path), derived)) {
        return FALSE;
    }
    BYTE difference = 0;
    for (int i = 0; i < VERIFY_BYTES; ++i) {
        difference |= (BYTE)(derived[KEY_BYTES + i] ^ verifier[i]);
    }
    BOOL ok = difference == 0;
    if (ok) {
        WCHAR wrapped_text[(HEADER_BYTES + KEY_BYTES) * 2 + 2] = L"";
        GetPrivateProfileStringW(LOCK_SECTION, L"RecoveryKey", L"", wrapped_text,
                                 (DWORD)_countof(wrapped_text), settings_path);
        BYTE wrapped[HEADER_BYTES + KEY_BYTES];
        BYTE recovered[KEY_BYTES];
        ok = FromHex(wrapped_text, wrapped, sizeof(wrapped)) &&
             DecryptWithKey(derived, wrapped, sizeof(wrapped), recovered, sizeof(recovered));
        if (ok) {
            memcpy(g_key, recovered, KEY_BYTES);
            g_have_key = TRUE;
        }
        SecureZeroMemory(recovered, sizeof(recovered));
    }
    SecureZeroMemory(derived, sizeof(derived));
    return ok;
}

/* ---- Older passwords ------------------------------------------------------------------
 * Starting over with a new password does not throw the old password away: it moves its check data
 * to a section [LockOld1], [LockOld2], ... Notes locked under it stay sealed, and open again if the
 * old password (or that old recovery code) is typed. */
#define MAX_OLD_LOCKS 9

static BOOL VerifierMatches(const BYTE derived[KEY_BYTES + VERIFY_BYTES], const BYTE *verifier)
{
    BYTE difference = 0;
    for (int i = 0; i < VERIFY_BYTES; ++i) difference |= (BYTE)(derived[KEY_BYTES + i] ^ verifier[i]);
    return difference == 0;
}

BOOL NoteLockHasOld(const WCHAR *settings_path)
{
    BYTE salt[SALT_BYTES], verifier[VERIFY_BYTES];
    if (!settings_path) return FALSE;
    for (int i = 1; i <= MAX_OLD_LOCKS; ++i) {
        WCHAR section[16];
        swprintf_s(section, _countof(section), L"LockOld%d", i);
        if (ReadStoredIn(section, settings_path, L"Salt", L"Verifier", salt, verifier)) return TRUE;
    }
    return FALSE;
}

BOOL NoteLockOpenWithOld(const WCHAR *settings_path, const WCHAR *text, const BYTE *sealed,
                         size_t length, BYTE **plain, size_t *plain_length)
{
    *plain = NULL;
    *plain_length = 0;
    if (!settings_path || !text || !text[0] || !NoteLockIsSealed(sealed, length)) return FALSE;
    WCHAR normalized[64];
    NormalizeCode(text, normalized, _countof(normalized));
    for (int i = 1; i <= MAX_OLD_LOCKS; ++i) {
        WCHAR section[16];
        swprintf_s(section, _countof(section), L"LockOld%d", i);
        BYTE salt[SALT_BYTES], verifier[VERIFY_BYTES], derived[KEY_BYTES + VERIFY_BYTES];
        BYTE key[KEY_BYTES];
        BOOL have = FALSE;
        if (ReadStoredIn(section, settings_path, L"Salt", L"Verifier", salt, verifier) &&
            Derive(text, salt, ReadIterations(section, L"Iter", settings_path), derived) &&
            VerifierMatches(derived, verifier)) {
            memcpy(key, derived, KEY_BYTES);
            have = TRUE;
        }
        if (!have && normalized[0] &&
            ReadStoredIn(section, settings_path, L"RecoverySalt", L"RecoveryVerifier", salt, verifier) &&
            Derive(normalized, salt, ReadIterations(section, L"RecoveryIter", settings_path), derived) &&
            VerifierMatches(derived, verifier)) {
            WCHAR wrapped_text[(HEADER_BYTES + KEY_BYTES) * 2 + 2] = L"";
            GetPrivateProfileStringW(section, L"RecoveryKey", L"", wrapped_text,
                                     (DWORD)_countof(wrapped_text), settings_path);
            BYTE wrapped[HEADER_BYTES + KEY_BYTES];
            have = FromHex(wrapped_text, wrapped, sizeof(wrapped)) &&
                   DecryptWithKey(derived, wrapped, sizeof(wrapped), key, sizeof(key));
        }
        SecureZeroMemory(derived, sizeof(derived));
        if (have) {
            size_t body = length - HEADER_BYTES;
            BYTE *out = (BYTE *)malloc(body ? body : 1);
            BOOL ok = out && DecryptWithKey(key, sealed, length, out, body);
            SecureZeroMemory(key, sizeof(key));
            if (ok) {
                *plain = out;
                *plain_length = body;
                return TRUE;
            }
            free(out);
        }
    }
    return FALSE;
}

BOOL NoteLockRemovePassword(const WCHAR *settings_path)
{
    if (!NoteLockHasPassword(settings_path)) return FALSE;
    static WCHAR kept[4096];
    DWORD length = GetPrivateProfileSectionW(LOCK_SECTION, kept, (DWORD)_countof(kept), settings_path);
    if (!length || length >= _countof(kept) - 2) return FALSE;
    WCHAR section[16];
    for (int i = 1; i <= MAX_OLD_LOCKS; ++i) {
        swprintf_s(section, _countof(section), L"LockOld%d", i);
        BYTE salt[SALT_BYTES], verifier[VERIFY_BYTES];
        if (!ReadStoredIn(section, settings_path, L"Salt", L"Verifier", salt, verifier)) break;
    }
    /* with every place taken, the last one is used again */
    if (!WritePrivateProfileSectionW(section, kept, settings_path) ||
        !WritePrivateProfileStringW(LOCK_SECTION, NULL, NULL, settings_path)) {
        return FALSE;
    }
    NoteLockForget();
    return TRUE;
}

/* The first free place among the older passwords: 0 when all are taken, -1 when the present password's check
 * data is there already. */
static int OldPlaceFor(const WCHAR *settings_path)
{
    WCHAR salt[80] = L"", other[80];
    GetPrivateProfileStringW(LOCK_SECTION, L"Salt", L"", salt, (DWORD)_countof(salt), settings_path);
    int free_place = 0;
    for (int i = 1; i <= MAX_OLD_LOCKS; ++i) {
        WCHAR section[16];
        swprintf_s(section, _countof(section), L"LockOld%d", i);
        GetPrivateProfileStringW(section, L"Salt", L"", other, (DWORD)_countof(other), settings_path);
        if (salt[0] && _wcsicmp(salt, other) == 0) return -1;
        if (!other[0] && !free_place) free_place = i;
    }
    return free_place;
}

BOOL NoteLockCanKeepAsOld(const WCHAR *settings_path)
{
    return NoteLockHasPassword(settings_path) && OldPlaceFor(settings_path) != 0;
}

BOOL NoteLockKeepAsOld(const WCHAR *settings_path, WCHAR *added, size_t capacity)
{
    if (capacity) added[0] = L'\0';
    if (!NoteLockHasPassword(settings_path)) return FALSE;
    int place = OldPlaceFor(settings_path);
    if (place < 0) return TRUE;
    if (!place) return FALSE;
    static WCHAR kept[4096];
    DWORD length = GetPrivateProfileSectionW(LOCK_SECTION, kept, (DWORD)_countof(kept), settings_path);
    if (!length || length >= _countof(kept) - 2) return FALSE;
    WCHAR section[16];
    swprintf_s(section, _countof(section), L"LockOld%d", place);
    if (!WritePrivateProfileSectionW(section, kept, settings_path)) return FALSE;
    wcsncpy_s(added, capacity, section, _TRUNCATE);
    return TRUE;
}

BOOL NoteLockIsOpen(void)
{
    return g_have_key;
}

void NoteLockForget(void)
{
    SecureZeroMemory(g_key, sizeof(g_key));
    g_have_key = FALSE;
}

/* ---- Encryption of a note's own text -------------------------------------- */
BOOL NoteLockIsSealed(const BYTE *data, size_t length)
{
    return data && length >= HEADER_BYTES && memcmp(data, g_magic, 4) == 0;
}

BOOL NoteLockSeal(const BYTE *plain, size_t length, BYTE **sealed,
                  size_t *sealed_length)
{
    if (!g_have_key) {
        *sealed = NULL;
        *sealed_length = 0;
        return FALSE;
    }
    return EncryptWithKey(g_key, plain, length, sealed, sealed_length);
}

BOOL NoteLockOpen(const BYTE *sealed, size_t length, BYTE **plain,
                  size_t *plain_length)
{
    *plain = NULL;
    *plain_length = 0;
    if (!NoteLockIsSealed(sealed, length)) return FALSE;
    BCRYPT_ALG_HANDLE algorithm;
    BCRYPT_KEY_HANDLE key;
    if (!OpenAes(&algorithm, &key)) return FALSE;
    size_t body = length - HEADER_BYTES;
    BYTE *out = (BYTE *)malloc(body ? body : 1);
    BOOL ok = out != NULL;
    if (ok) {
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
        BCRYPT_INIT_AUTH_MODE_INFO(info);
        info.pbNonce = (PUCHAR)(sealed + 4);
        info.cbNonce = NONCE_BYTES;
        info.pbTag = (PUCHAR)(sealed + 4 + NONCE_BYTES);
        info.cbTag = TAG_BYTES;
        info.pbAuthData = (PUCHAR)g_magic;
        info.cbAuthData = 4;
        ULONG written = 0;
        ok = BCRYPT_SUCCESS(BCryptDecrypt(
                 key, (PUCHAR)(sealed + HEADER_BYTES), (ULONG)body, &info, NULL, 0,
                 out, (ULONG)body, &written, 0)) &&
             written == (ULONG)body;
    }
    CloseAes(algorithm, key);
    if (!ok) {
        free(out);
        return FALSE;
    }
    *plain = out;
    *plain_length = body;
    return TRUE;
}

BOOL NoteLockExportKey(BYTE key[NOTE_LOCK_KEY_BYTES])
{
    if (!g_have_key) return FALSE;
    memcpy(key, g_key, KEY_BYTES);
    return TRUE;
}

BOOL NoteLockOpenUsing(const BYTE key[NOTE_LOCK_KEY_BYTES], const BYTE *sealed, size_t length, BYTE **plain,
                       size_t *plain_length)
{
    *plain = NULL;
    *plain_length = 0;
    if (!NoteLockIsSealed(sealed, length)) return FALSE;
    size_t body = length - HEADER_BYTES;
    BYTE *out = (BYTE *)malloc(body ? body : 1);
    if (!out || !DecryptWithKey(key, sealed, length, out, body)) {
        free(out);
        return FALSE;
    }
    *plain = out;
    *plain_length = body;
    return TRUE;
}

/* Eight characters or more, with a number and a character that is neither a letter nor a number. Only
 * asked of new passwords: one set before still opens. */
const WCHAR *NoteLockPasswordProblem(const WCHAR *password)
{
    BOOL digit = FALSE, special = FALSE;
    size_t length = 0;
    for (const WCHAR *c = password; *c; ++c, ++length) {
        if (iswdigit(*c)) digit = TRUE;
        else if (!iswalpha(*c) && !iswspace(*c)) special = TRUE;
    }
    if (length >= 8 && digit && special) return NULL;
    return L"Use at least 8 characters, with a number and a special character.";
}

static BOOL CALLBACK CancelPrompt(HWND window, LPARAM unused)
{
    WCHAR name[64] = L"";
    (void)unused;
    GetClassNameW(window, name, (int)_countof(name));
    /* the two class names below are those of the boxes that ask */
    if (wcscmp(name, L"NotedPasswordPrompt") == 0 || wcscmp(name, L"NotedRecoveryPrompt") == 0) {
        PostMessageW(window, WM_CLOSE, 0, 0);
    }
    return TRUE;
}

void NoteLockCancelPrompts(void)
{
    EnumThreadWindows(GetCurrentThreadId(), CancelPrompt, 0);
}

/* ---- Dark mode ------------------------------------------------------------ */
static BOOL (*g_dark_source)(void);

void NoteLockSetDarkSource(BOOL (*source)(void))
{
    g_dark_source = source;
}

static BOOL IsDark(void)
{
    return g_dark_source && g_dark_source();
}

#define DK_BACK RGB(32, 32, 32)
#define DK_FIELD RGB(51, 51, 51)
#define DK_TEXT RGB(235, 235, 235)

static HBRUSH BackBrush(void)
{
    static HBRUSH dark;
    if (!IsDark()) return GetSysColorBrush(COLOR_WINDOW);
    if (!dark) dark = CreateSolidBrush(DK_BACK);
    return dark;
}

static HBRUSH FieldBrush(void)
{
    static HBRUSH dark;
    if (!IsDark()) return GetSysColorBrush(COLOR_WINDOW);
    if (!dark) dark = CreateSolidBrush(DK_FIELD);
    return dark;
}

/* Text on the dialog's own background; `error` is the red line under the fields. */
static LRESULT ThemedStatic(HDC dc, BOOL error)
{
    SetBkMode(dc, TRANSPARENT);
    if (error) SetTextColor(dc, IsDark() ? RGB(255, 120, 120) : RGB(196, 30, 30));
    else if (IsDark()) SetTextColor(dc, DK_TEXT);
    return (LRESULT)BackBrush();
}

/* Text boxes (and the read-only squares of the code): dark fill and light text in dark mode. */
static LRESULT ThemedField(HDC dc)
{
    if (IsDark()) {
        SetTextColor(dc, DK_TEXT);
        SetBkColor(dc, DK_FIELD);
    }
    return (LRESULT)FieldBrush();
}

static BOOL CALLBACK DarkChildProc(HWND child, LPARAM unused)
{
    (void)unused;
    SetWindowTheme(child, L"DarkMode_Explorer", NULL);
    return TRUE;
}

/* Called once the dialog's controls exist: the dark title bar and dark buttons/boxes. */
static void StyleDialog(HWND window)
{
    if (!IsDark()) return;
    BOOL on = TRUE;
    DwmSetWindowAttribute(window, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &on, sizeof(on));
    EnumChildWindows(window, DarkChildProc, 0);
}

static void PaintBack(HWND window, HDC dc)
{
    RECT rc;
    GetClientRect(window, &rc);
    FillRect(dc, &rc, BackBrush());
}

/* ---- Password dialog ----------------------------------------------------- */
#define PROMPT_CLASS L"NotedPasswordPrompt"
#define ID_FIRST 101
#define ID_SECOND 102
#define ID_ERROR 103
#define ID_EYE1 104
#define ID_EYE2 105
#define MASK_CHAR L'*'

typedef struct {
    const WCHAR *message;
    BOOL confirm;
    const WCHAR *field_label;
    BOOL mask;
    WCHAR *password;
    size_t capacity;
    BOOL accepted;
    HFONT font;
    BOOL revealed1;
    BOOL revealed2;
} PasswordPrompt;

static HWND AddControl(HWND parent, const WCHAR *klass, const WCHAR *text,
                       DWORD style, int x, int y, int w, int h, int id,
                       HFONT font, DWORD ex_style)
{
    HWND control = CreateWindowExW(ex_style, klass, text, WS_CHILD | WS_VISIBLE | style,
                                   x, y, w, h, parent, (HMENU)(INT_PTR)id,
                                   (HINSTANCE)GetWindowLongPtrW(parent, GWLP_HINSTANCE),
                                   NULL);
    if (control) SendMessageW(control, WM_SETFONT, (WPARAM)font, TRUE);
    return control;
}

/* The classic eye (open, inviting a click to reveal) and eye-with-a-line-through-it
 * (revealed, inviting a click to hide again), drawn directly so it never depends on an
 * icon font being installed. */
static void DrawEyeGlyph(HDC dc, RECT rc, BOOL slashed, COLORREF color)
{
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    int cx = rc.left + w / 2, cy = rc.top + h / 2;
    int ew = (int)(w * 0.56), eh = (int)(h * 0.40);
    if (ew < 10) ew = 10;
    if (eh < 6) eh = 6;
    HPEN pen = CreatePen(PS_SOLID, 2, color);
    HPEN old_pen = (HPEN)SelectObject(dc, pen);
    HBRUSH old_brush = (HBRUSH)SelectObject(dc, GetStockObject(NULL_BRUSH));
    int old_mode = SetBkMode(dc, TRANSPARENT);
    Ellipse(dc, cx - ew / 2, cy - eh / 2, cx + ew / 2, cy + eh / 2);
    HBRUSH pupil = CreateSolidBrush(color);
    HBRUSH old_pupil_brush = (HBRUSH)SelectObject(dc, pupil);
    int pr = eh / 3;
    if (pr < 2) pr = 2;
    Ellipse(dc, cx - pr, cy - pr, cx + pr, cy + pr);
    SelectObject(dc, old_pupil_brush);
    DeleteObject(pupil);
    if (slashed) {
        MoveToEx(dc, cx - ew / 2 - 2, cy + eh / 2 + 3, NULL);
        LineTo(dc, cx + ew / 2 + 2, cy - eh / 2 - 3);
    }
    SetBkMode(dc, old_mode);
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    DeleteObject(pen);
}

static LRESULT CALLBACK PasswordProc(HWND window, UINT message, WPARAM wparam,
                                     LPARAM lparam)
{
    PasswordPrompt *prompt = (PasswordPrompt *)GetWindowLongPtrW(window, GWLP_USERDATA);
    switch (message) {
    case WM_CREATE: {
        prompt = (PasswordPrompt *)((CREATESTRUCTW *)lparam)->lpCreateParams;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)prompt);
        HFONT font = prompt->font;
        int y = 14;
        AddControl(window, L"STATIC", prompt->message, 0, 16, y, 348, 48, 0, font, 0);
        y += 54;
        DWORD edit_style = WS_TABSTOP | ES_AUTOHSCROLL | (prompt->mask ? ES_PASSWORD : 0);
        int edit_w = prompt->mask ? 204 : 236;
        AddControl(window, L"STATIC", prompt->field_label, 0, 16, y + 4, 108, 20, 0, font, 0);
        AddControl(window, L"EDIT", L"", edit_style, 128, y, edit_w, 26, ID_FIRST, font,
                   WS_EX_CLIENTEDGE);
        if (prompt->mask) {
            SendDlgItemMessageW(window, ID_FIRST, EM_SETPASSWORDCHAR, MASK_CHAR, 0);
            AddControl(window, L"BUTTON", L"", BS_OWNERDRAW, 128 + edit_w + 4, y,
                       28, 26, ID_EYE1, font, 0);
        }
        y += 34;
        if (prompt->confirm) {
            AddControl(window, L"STATIC", L"Type it again", 0, 16, y + 4, 108, 20, 0,
                       font, 0);
            AddControl(window, L"EDIT", L"", edit_style, 128, y, edit_w, 26, ID_SECOND, font,
                       WS_EX_CLIENTEDGE);
            if (prompt->mask) {
                SendDlgItemMessageW(window, ID_SECOND, EM_SETPASSWORDCHAR, MASK_CHAR, 0);
                AddControl(window, L"BUTTON", L"", BS_OWNERDRAW, 128 + edit_w + 4, y,
                           28, 26, ID_EYE2, font, 0);
            }
            y += 34;
        }
        AddControl(window, L"STATIC", L"", 0, 16, y + 2, 348, 36, ID_ERROR, font, 0); /* two lines: the longest needs both */
        y += 40;
        AddControl(window, L"BUTTON", L"OK", WS_TABSTOP | BS_DEFPUSHBUTTON, 204, y,
                   76, 28, IDOK, font, 0);
        AddControl(window, L"BUTTON", L"Cancel", WS_TABSTOP, 288, y, 76, 28, IDCANCEL,
                   font, 0);
        StyleDialog(window);
        return 0;
    }
    case WM_CTLCOLORSTATIC:
        return ThemedStatic((HDC)wparam, (HWND)lparam == GetDlgItem(window, ID_ERROR));
    case WM_CTLCOLOREDIT:
        return ThemedField((HDC)wparam);
    case WM_ERASEBKGND:
        PaintBack(window, (HDC)wparam);
        return 1;
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT *item = (DRAWITEMSTRUCT *)lparam;
        if (prompt && (item->CtlID == ID_EYE1 || item->CtlID == ID_EYE2)) {
            BOOL pressed = (item->itemState & ODS_SELECTED) != 0;
            BOOL dark = IsDark();
            HBRUSH back = CreateSolidBrush(dark ? (pressed ? RGB(80, 80, 80) : RGB(60, 60, 60))
                                                : (pressed ? RGB(220, 222, 226) : RGB(242, 243, 245)));
            FillRect(item->hDC, &item->rcItem, back);
            DeleteObject(back);
            HPEN border = CreatePen(PS_SOLID, 1, dark ? RGB(100, 100, 100) : RGB(200, 202, 206));
            HPEN old_pen = (HPEN)SelectObject(item->hDC, border);
            HBRUSH old_brush = (HBRUSH)SelectObject(item->hDC, GetStockObject(NULL_BRUSH));
            Rectangle(item->hDC, item->rcItem.left, item->rcItem.top, item->rcItem.right,
                     item->rcItem.bottom);
            SelectObject(item->hDC, old_brush);
            SelectObject(item->hDC, old_pen);
            DeleteObject(border);
            BOOL revealed = item->CtlID == ID_EYE1 ? prompt->revealed1 : prompt->revealed2;
            DrawEyeGlyph(item->hDC, item->rcItem, revealed, dark ? RGB(215, 215, 215) : RGB(90, 94, 100));
            return TRUE;
        }
        break;
    }
    case WM_COMMAND:
        if (LOWORD(wparam) == IDCANCEL) {
            DestroyWindow(window);
            return 0;
        }
        if ((LOWORD(wparam) == ID_EYE1 || LOWORD(wparam) == ID_EYE2) && prompt) {
            BOOL is_first = LOWORD(wparam) == ID_EYE1;
            BOOL *revealed = is_first ? &prompt->revealed1 : &prompt->revealed2;
            *revealed = !*revealed;
            HWND edit = GetDlgItem(window, is_first ? ID_FIRST : ID_SECOND);
            SendMessageW(edit, EM_SETPASSWORDCHAR, *revealed ? 0 : (WPARAM)MASK_CHAR, 0);
            InvalidateRect(edit, NULL, TRUE);
            UpdateWindow(edit);
            InvalidateRect((HWND)lparam, NULL, TRUE);
            SetFocus(edit);
            SendMessageW(edit, EM_SETSEL, 0x7FFFFFFF, 0x7FFFFFFF);
            return 0;
        }
        if (LOWORD(wparam) == IDOK && prompt) {
            WCHAR first[256] = L"", second[256] = L"";
            GetDlgItemTextW(window, ID_FIRST, first, (int)_countof(first));
            if (prompt->confirm) {
                GetDlgItemTextW(window, ID_SECOND, second, (int)_countof(second));
            }
            const WCHAR *problem = NULL;
            if (!first[0]) problem = L"Type a password.";
            else if (prompt->confirm && NoteLockPasswordProblem(first))
                problem = NoteLockPasswordProblem(first);
            else if (prompt->confirm && wcscmp(first, second) != 0)
                problem = L"The two passwords are different.";
            else if (wcslen(first) >= prompt->capacity)
                problem = L"That password is too long.";
            if (problem) {
                SetDlgItemTextW(window, ID_ERROR, Tr(problem));
                SetFocus(GetDlgItem(window, ID_FIRST));
            } else {
                wcscpy_s(prompt->password, prompt->capacity, first);
                prompt->accepted = TRUE;
                DestroyWindow(window);
            }
            SecureZeroMemory(first, sizeof(first));
            SecureZeroMemory(second, sizeof(second));
            return 0;
        }
        break;
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

BOOL NoteLockPrompt(HWND owner, const WCHAR *title, const WCHAR *message,
                    BOOL confirm, const WCHAR *field_label, BOOL mask,
                    WCHAR *password, size_t capacity)
{
    if (!password || capacity < 2) return FALSE;
    password[0] = L'\0';
    HINSTANCE instance = GetModuleHandleW(NULL);
    static BOOL registered;
    if (!registered) {
        WNDCLASSEXW window_class = { 0 };
        window_class.cbSize = sizeof(window_class);
        window_class.lpfnWndProc = PasswordProc;
        window_class.hInstance = instance;
        window_class.hCursor = LoadCursorW(NULL, IDC_ARROW);
        window_class.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        window_class.lpszClassName = PROMPT_CLASS;
        if (!RegisterClassExW(&window_class) &&
            GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            return FALSE;
        }
        registered = TRUE;
    }

    PasswordPrompt prompt = { message, confirm, field_label, mask, password, capacity,
                              FALSE, NULL, FALSE, FALSE };
    prompt.font = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    DWORD ex_style = WS_EX_DLGMODALFRAME;
    RECT bounds = { 0, 0, 380, confirm ? 228 : 194 };
    AdjustWindowRectEx(&bounds, style, FALSE, ex_style);
    int width = bounds.right - bounds.left, height = bounds.bottom - bounds.top;
    RECT owner_rect = { 0, 0, GetSystemMetrics(SM_CXSCREEN),
                        GetSystemMetrics(SM_CYSCREEN) };
    if (owner && IsWindowVisible(owner)) GetWindowRect(owner, &owner_rect);
    int x = owner_rect.left + (owner_rect.right - owner_rect.left - width) / 2;
    int y = owner_rect.top + (owner_rect.bottom - owner_rect.top - height) / 2;
    HWND window = CreateWindowExW(ex_style, PROMPT_CLASS, title, style, x, y, width,
                                  height, owner, NULL, instance, &prompt);
    if (!window) {
        if (prompt.font) DeleteObject(prompt.font);
        return FALSE;
    }
    if (owner) EnableWindow(owner, FALSE);
    ShowWindow(window, SW_SHOW);
    SetForegroundWindow(window);
    SetFocus(GetDlgItem(window, ID_FIRST));
    MSG msg = { 0 };
    int result = 1;
    while (IsWindow(window) && (result = GetMessageW(&msg, NULL, 0, 0)) > 0) {
        if (!IsDialogMessageW(window, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (result == 0) PostQuitMessage((int)msg.wParam);
    if (owner) {
        EnableWindow(owner, TRUE);
        SetForegroundWindow(owner);
    }
    if (prompt.font) DeleteObject(prompt.font);
    return prompt.accepted;
}

/* ---- Recovery code entry: one square per character --------------------- */
#define RECOVERY_PROMPT_CLASS L"NotedRecoveryPrompt"
#define BOX_COUNT (RECOVERY_GROUPS * RECOVERY_GROUP_CHARS)
#define BOX_BASE_ID 200
#define ID_RECOVERY_ERROR 198
#define RECOVERY_DLG_WIDTH 724

typedef struct {
    const WCHAR *message;
    WCHAR *code;
    size_t capacity;
    BOOL accepted;
    HFONT font;
    HFONT box_font;
} RecoveryPrompt;

static BOOL IsBoxChar(WCHAR c)
{
    return (c >= L'0' && c <= L'9') || (c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z');
}

static WCHAR UpperBoxChar(WCHAR c)
{
    return (c >= L'a' && c <= L'z') ? (WCHAR)(c - L'a' + L'A') : c;
}

/* Whatever text is on the clipboard, starting at `index`: one character per square,
 * anything that is not a letter or digit (spaces, the code's own dashes) skipped over. */
static void DistributeRecoveryPaste(HWND box, HWND parent, int index)
{
    if (!OpenClipboard(box)) return;
    HANDLE data = GetClipboardData(CF_UNICODETEXT);
    const WCHAR *text = data ? (const WCHAR *)GlobalLock(data) : NULL;
    if (text) {
        int target = index;
        for (const WCHAR *p = text; *p && target < BOX_COUNT; ++p) {
            if (!IsBoxChar(*p)) continue;
            WCHAR one[2] = { UpperBoxChar(*p), 0 };
            SetWindowTextW(GetDlgItem(parent, BOX_BASE_ID + target), one);
            ++target;
        }
        GlobalUnlock(data);
        int focus_at = target < BOX_COUNT ? target : BOX_COUNT - 1;
        HWND focus_box = GetDlgItem(parent, BOX_BASE_ID + focus_at);
        SetFocus(focus_box);
        SendMessageW(focus_box, EM_SETSEL, 0, -1);
    }
    CloseClipboard();
}

static LRESULT CALLBACK BoxSubclassProc(HWND box, UINT message, WPARAM wparam, LPARAM lparam,
                                        UINT_PTR subclass_id, DWORD_PTR ref)
{
    int index = (int)ref;
    HWND parent = GetParent(box);
    switch (message) {
    case WM_CHAR: {
        if (wparam == 8 || wparam == 27 || wparam == 9 || wparam == 3 || wparam == 22) {
            break; /* backspace, escape, tab, ctrl+c, ctrl+v: handled elsewhere or let through */
        }
        if (!IsBoxChar((WCHAR)wparam)) return 0; /* only letters and digits go in a square */
        LRESULT result = DefSubclassProc(box, message, wparam, lparam);
        if (GetWindowTextLengthW(box) >= 1 && index + 1 < BOX_COUNT) {
            HWND next = GetDlgItem(parent, BOX_BASE_ID + index + 1);
            SetFocus(next);
            SendMessageW(next, EM_SETSEL, 0, -1);
        }
        return result;
    }
    case WM_KEYDOWN:
        if (wparam == VK_BACK && GetWindowTextLengthW(box) == 0 && index > 0) {
            HWND prev = GetDlgItem(parent, BOX_BASE_ID + index - 1);
            SetWindowTextW(prev, L"");
            SetFocus(prev);
            return 0;
        }
        if (wparam == VK_LEFT && index > 0) {
            SetFocus(GetDlgItem(parent, BOX_BASE_ID + index - 1));
            return 0;
        }
        if (wparam == VK_RIGHT && index + 1 < BOX_COUNT) {
            SetFocus(GetDlgItem(parent, BOX_BASE_ID + index + 1));
            return 0;
        }
        if (wparam == 'V' && (GetKeyState(VK_CONTROL) & 0x8000)) {
            DistributeRecoveryPaste(box, parent, index);
            return 0;
        }
        break;
    case WM_PASTE:
        DistributeRecoveryPaste(box, parent, index);
        return 0;
    case WM_NCDESTROY:
        RemoveWindowSubclass(box, BoxSubclassProc, subclass_id);
        break;
    }
    return DefSubclassProc(box, message, wparam, lparam);
}

static LRESULT CALLBACK RecoveryProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    RecoveryPrompt *prompt = (RecoveryPrompt *)GetWindowLongPtrW(window, GWLP_USERDATA);
    switch (message) {
    case WM_CREATE: {
        prompt = (RecoveryPrompt *)((CREATESTRUCTW *)lparam)->lpCreateParams;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)prompt);
        HFONT font = prompt->font;
        int y = 14;
        AddControl(window, L"STATIC", prompt->message, 0, 20, y, RECOVERY_DLG_WIDTH - 40, 40, 0,
                   font, 0);
        y += 50;
        int x = 20;
        const int box_w = 22, box_h = 34, small_gap = 3, group_gap = 20;
        for (int g = 0; g < RECOVERY_GROUPS; ++g) {
            for (int i = 0; i < RECOVERY_GROUP_CHARS; ++i) {
                int index = g * RECOVERY_GROUP_CHARS + i;
                HWND box = AddControl(window, L"EDIT", L"",
                                      WS_TABSTOP | ES_CENTER | ES_UPPERCASE | ES_AUTOHSCROLL,
                                      x, y, box_w, box_h, BOX_BASE_ID + index, prompt->box_font,
                                      WS_EX_CLIENTEDGE);
                if (box) {
                    SendMessageW(box, EM_SETLIMITTEXT, 1, 0);
                    SetWindowSubclass(box, BoxSubclassProc, 1, (DWORD_PTR)index);
                }
                x += box_w + small_gap;
            }
            if (g + 1 < RECOVERY_GROUPS) {
                AddControl(window, L"STATIC", L"-", SS_CENTER, x, y + 8, group_gap, box_h, 0,
                           font, 0);
                x += group_gap;
            }
        }
        y += box_h + 16;
        AddControl(window, L"STATIC", L"", 0, 20, y, RECOVERY_DLG_WIDTH - 40, 20,
                   ID_RECOVERY_ERROR, font, 0);
        y += 26;
        AddControl(window, L"BUTTON", L"OK", WS_TABSTOP | BS_DEFPUSHBUTTON,
                   RECOVERY_DLG_WIDTH - 180, y, 76, 28, IDOK, font, 0);
        AddControl(window, L"BUTTON", L"Cancel", WS_TABSTOP, RECOVERY_DLG_WIDTH - 96, y, 76, 28,
                   IDCANCEL, font, 0);
        StyleDialog(window);
        SetFocus(GetDlgItem(window, BOX_BASE_ID));
        return 0;
    }
    case WM_CTLCOLORSTATIC:
        return ThemedStatic((HDC)wparam, (HWND)lparam == GetDlgItem(window, ID_RECOVERY_ERROR));
    case WM_CTLCOLOREDIT:
        return ThemedField((HDC)wparam);
    case WM_ERASEBKGND:
        PaintBack(window, (HDC)wparam);
        return 1;
    case WM_COMMAND:
        if (LOWORD(wparam) == IDCANCEL) {
            DestroyWindow(window);
            return 0;
        }
        if (LOWORD(wparam) == IDOK && prompt) {
            WCHAR assembled[64] = L"";
            BOOL any = FALSE;
            for (int i = 0; i < BOX_COUNT; ++i) {
                WCHAR one[4] = L"";
                GetDlgItemTextW(window, BOX_BASE_ID + i, one, (int)_countof(one));
                if (one[0]) {
                    any = TRUE;
                    wcscat_s(assembled, _countof(assembled), one);
                }
                if (i + 1 < BOX_COUNT && (i + 1) % RECOVERY_GROUP_CHARS == 0) {
                    wcscat_s(assembled, _countof(assembled), L"-");
                }
            }
            if (!any) {
                SetDlgItemTextW(window, ID_RECOVERY_ERROR, Tr(L"Type your recovery code."));
                SetFocus(GetDlgItem(window, BOX_BASE_ID));
            } else if (wcslen(assembled) >= prompt->capacity) {
                SetDlgItemTextW(window, ID_RECOVERY_ERROR, Tr(L"That does not fit."));
            } else {
                wcscpy_s(prompt->code, prompt->capacity, assembled);
                prompt->accepted = TRUE;
                DestroyWindow(window);
            }
            return 0;
        }
        break;
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

BOOL NoteLockPromptRecoveryCode(HWND owner, const WCHAR *title, const WCHAR *message,
                                WCHAR *code, size_t capacity)
{
    if (!code || capacity < 2) return FALSE;
    code[0] = L'\0';
    HINSTANCE instance = GetModuleHandleW(NULL);
    static BOOL registered;
    if (!registered) {
        WNDCLASSEXW window_class = { 0 };
        window_class.cbSize = sizeof(window_class);
        window_class.lpfnWndProc = RecoveryProc;
        window_class.hInstance = instance;
        window_class.hCursor = LoadCursorW(NULL, IDC_ARROW);
        window_class.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        window_class.lpszClassName = RECOVERY_PROMPT_CLASS;
        if (!RegisterClassExW(&window_class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            return FALSE;
        }
        registered = TRUE;
    }
    RecoveryPrompt prompt = { message, code, capacity, FALSE, NULL, NULL };
    prompt.font = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                              DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    prompt.box_font = CreateFontW(-17, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                  DEFAULT_PITCH | FF_MODERN, L"Consolas");
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    DWORD ex_style = WS_EX_DLGMODALFRAME;
    RECT bounds = { 0, 0, RECOVERY_DLG_WIDTH, 210 };
    AdjustWindowRectEx(&bounds, style, FALSE, ex_style);
    int width = bounds.right - bounds.left, height = bounds.bottom - bounds.top;
    RECT owner_rect = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    if (owner && IsWindowVisible(owner)) GetWindowRect(owner, &owner_rect);
    int x = owner_rect.left + (owner_rect.right - owner_rect.left - width) / 2;
    int y = owner_rect.top + (owner_rect.bottom - owner_rect.top - height) / 2;
    HWND window = CreateWindowExW(ex_style, RECOVERY_PROMPT_CLASS, title, style, x, y, width,
                                  height, owner, NULL, instance, &prompt);
    if (!window) {
        if (prompt.font) DeleteObject(prompt.font);
        if (prompt.box_font) DeleteObject(prompt.box_font);
        return FALSE;
    }
    if (owner) EnableWindow(owner, FALSE);
    ShowWindow(window, SW_SHOW);
    SetForegroundWindow(window);
    MSG msg = { 0 };
    int result = 1;
    while (IsWindow(window) && (result = GetMessageW(&msg, NULL, 0, 0)) > 0) {
        if (!IsDialogMessageW(window, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (result == 0) PostQuitMessage((int)msg.wParam);
    if (owner) {
        EnableWindow(owner, TRUE);
        SetForegroundWindow(owner);
    }
    if (prompt.font) DeleteObject(prompt.font);
    if (prompt.box_font) DeleteObject(prompt.box_font);
    return prompt.accepted;
}

/* ---- Recovery code display: one read-only square per character ------------------ */
#define SHOW_CLASS L"NotedRecoveryShow"
#define ID_SHOW_COPY 190
#define ID_SHOW_EMAIL 191

typedef struct {
    const WCHAR *message;
    const WCHAR *code;
    int choice;
    HFONT font;
    HFONT box_font;
} ShowPrompt;

/* Marks what is on the clipboard so that Windows keeps it out of the clipboard history and does not send
 * it to other devices. */
void NoteLockKeepOffHistory(void)
{
    static const WCHAR *formats[] = { L"ExcludeClipboardContentFromMonitorProcessing",
                                      L"CanIncludeInClipboardHistory", L"CanUploadToCloudClipboard" };
    for (int i = 0; i < 3; ++i) {
        UINT format = RegisterClipboardFormatW(formats[i]);
        HGLOBAL memory = format ? GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, sizeof(DWORD)) : NULL;
        if (memory && !SetClipboardData(format, memory)) GlobalFree(memory);
    }
}

/* A format of Noted's own: says that what is on the clipboard came from a locked note. */
static UINT LockedCopyFormat(void)
{
    static UINT format;
    if (!format) format = RegisterClipboardFormatW(L"Noted.LockedNoteText");
    return format;
}

void NoteLockMarkLockedCopy(void)
{
    NoteLockKeepOffHistory();
    HGLOBAL memory = LockedCopyFormat() ? GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, sizeof(DWORD)) : NULL;
    if (memory && !SetClipboardData(LockedCopyFormat(), memory)) GlobalFree(memory);
}

BOOL NoteLockEmptyLockedCopy(HWND owner)
{
    if (!LockedCopyFormat() || !IsClipboardFormatAvailable(LockedCopyFormat())) return TRUE;
    if (!OpenClipboard(owner)) return FALSE;
    BOOL emptied = EmptyClipboard();
    CloseClipboard();
    return emptied;
}

static void PutTextOnClipboard(HWND owner, const WCHAR *text)
{
    if (!OpenClipboard(owner)) return;
    EmptyClipboard();
    size_t bytes = (wcslen(text) + 1) * sizeof(WCHAR);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (memory) {
        void *data = GlobalLock(memory);
        if (data) {
            memcpy(data, text, bytes);
            GlobalUnlock(memory);
            if (!SetClipboardData(CF_UNICODETEXT, memory)) GlobalFree(memory);
            else NoteLockKeepOffHistory();
        } else {
            GlobalFree(memory);
        }
    }
    CloseClipboard();
}

static LRESULT CALLBACK ShowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    ShowPrompt *prompt = (ShowPrompt *)GetWindowLongPtrW(window, GWLP_USERDATA);
    switch (message) {
    case WM_CREATE: {
        prompt = (ShowPrompt *)((CREATESTRUCTW *)lparam)->lpCreateParams;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)prompt);
        HFONT font = prompt->font;
        int y = 14;
        AddControl(window, L"STATIC", prompt->message, 0, 20, y, RECOVERY_DLG_WIDTH - 40, 58, 0,
                   font, 0);
        y += 70;
        int x = 20, index = 0;
        const int box_w = 22, box_h = 34, small_gap = 3, group_gap = 20;
        for (int g = 0; g < RECOVERY_GROUPS; ++g) {
            for (int i = 0; i < RECOVERY_GROUP_CHARS; ++i, ++index) {
                WCHAR one[2] = { 0, 0 };
                int seen = 0;
                for (const WCHAR *c = prompt->code; *c; ++c) {
                    if (*c == L'-') continue;
                    if (seen++ == index) {
                        one[0] = *c;
                        break;
                    }
                }
                AddControl(window, L"EDIT", one, ES_CENTER | ES_READONLY, x, y, box_w, box_h,
                           BOX_BASE_ID + index, prompt->box_font, WS_EX_CLIENTEDGE);
                x += box_w + small_gap;
            }
            if (g + 1 < RECOVERY_GROUPS) {
                AddControl(window, L"STATIC", L"-", SS_CENTER, x, y + 8, group_gap, box_h, 0, font,
                           0);
                x += group_gap;
            }
        }
        y += box_h + 24;
        AddControl(window, L"BUTTON", L"Copy", WS_TABSTOP, 20, y, 90, 28, ID_SHOW_COPY, font, 0);
        AddControl(window, L"BUTTON", L"Email it to me", WS_TABSTOP, 118, y, 140, 28,
                   ID_SHOW_EMAIL, font, 0);
        AddControl(window, L"BUTTON", L"Done", WS_TABSTOP | BS_DEFPUSHBUTTON,
                   RECOVERY_DLG_WIDTH - 110, y, 90, 28, IDOK, font, 0);
        StyleDialog(window);
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        int id = GetDlgCtrlID((HWND)lparam);
        if (id >= BOX_BASE_ID && id < BOX_BASE_ID + BOX_COUNT) return ThemedField((HDC)wparam);
        return ThemedStatic((HDC)wparam, FALSE);
    }
    case WM_ERASEBKGND:
        PaintBack(window, (HDC)wparam);
        return 1;
    case WM_COMMAND:
        if (!prompt) break;
        if (LOWORD(wparam) == ID_SHOW_COPY) {
            PutTextOnClipboard(window, prompt->code);
            SetDlgItemTextW(window, ID_SHOW_COPY, Tr(L"Copied"));
            return 0;
        }
        if (LOWORD(wparam) == ID_SHOW_EMAIL) {
            prompt->choice = 1;
            DestroyWindow(window);
            return 0;
        }
        if (LOWORD(wparam) == IDOK || LOWORD(wparam) == IDCANCEL) {
            DestroyWindow(window);
            return 0;
        }
        break;
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

int NoteLockShowRecoveryCode(HWND owner, const WCHAR *title, const WCHAR *message,
                             const WCHAR *code)
{
    if (!code || !code[0]) return 0;
    HINSTANCE instance = GetModuleHandleW(NULL);
    static BOOL registered;
    if (!registered) {
        WNDCLASSEXW window_class = { 0 };
        window_class.cbSize = sizeof(window_class);
        window_class.lpfnWndProc = ShowProc;
        window_class.hInstance = instance;
        window_class.hCursor = LoadCursorW(NULL, IDC_ARROW);
        window_class.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        window_class.lpszClassName = SHOW_CLASS;
        if (!RegisterClassExW(&window_class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            return 0;
        }
        registered = TRUE;
    }
    ShowPrompt prompt = { message, code, 0, NULL, NULL };
    prompt.font = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                              DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    prompt.box_font = CreateFontW(-17, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                  DEFAULT_PITCH | FF_MODERN, L"Consolas");
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    DWORD ex_style = WS_EX_DLGMODALFRAME;
    RECT bounds = { 0, 0, RECOVERY_DLG_WIDTH, 186 };
    AdjustWindowRectEx(&bounds, style, FALSE, ex_style);
    int width = bounds.right - bounds.left, height = bounds.bottom - bounds.top;
    RECT owner_rect = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    if (owner && IsWindowVisible(owner)) GetWindowRect(owner, &owner_rect);
    int x = owner_rect.left + (owner_rect.right - owner_rect.left - width) / 2;
    int y = owner_rect.top + (owner_rect.bottom - owner_rect.top - height) / 2;
    HWND window = CreateWindowExW(ex_style, SHOW_CLASS, title, style, x, y, width, height, owner,
                                  NULL, instance, &prompt);
    if (!window) {
        if (prompt.font) DeleteObject(prompt.font);
        if (prompt.box_font) DeleteObject(prompt.box_font);
        return 0;
    }
    if (owner) EnableWindow(owner, FALSE);
    ShowWindow(window, SW_SHOW);
    SetForegroundWindow(window);
    SetFocus(GetDlgItem(window, IDOK));
    MSG msg = { 0 };
    int result = 1;
    while (IsWindow(window) && (result = GetMessageW(&msg, NULL, 0, 0)) > 0) {
        if (!IsDialogMessageW(window, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (result == 0) PostQuitMessage((int)msg.wParam);
    if (owner) {
        EnableWindow(owner, TRUE);
        SetForegroundWindow(owner);
    }
    if (prompt.font) DeleteObject(prompt.font);
    if (prompt.box_font) DeleteObject(prompt.box_font);
    return prompt.choice;
}

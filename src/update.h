#ifndef NOTED_UPDATE_H
#define NOTED_UPDATE_H
/* Looking for a newer Noted, and fetching it. No windows here.
 *
 * Each release carries update.txt beside the installer:
 *
 *     noted-update 1
 *     version 1.1.0
 *     size 2345678
 *     sha256 <64 hex digits>
 *     signature <128 hex digits>
 *
 * The signature (ECDSA P-256) covers the version, size and hash. Noted only accepts a
 * file signed with the private key belonging to the public key in update_key.h, and only
 * a version newer than itself, so an old release cannot be offered again. */
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

#define UPDATE_PUBLIC_KEY_BYTES 64 /* X then Y */
#define UPDATE_SIGNATURE_BYTES 64
#define UPDATE_HASH_BYTES 32
#define UPDATE_MAX_BYTES (100u * 1024u * 1024u)

typedef struct {
    wchar_t version[24];
    unsigned long long size;
    BYTE hash[UPDATE_HASH_BYTES];
    BYTE signature[UPDATE_SIGNATURE_BYTES];
} UpdateInfo;

typedef enum {
    UPDATE_NONE,        /* this is the newest, or nothing has been published */
    UPDATE_AVAILABLE,
    UPDATE_UNREACHABLE, /* no internet, or the server did not answer */
    UPDATE_REFUSED      /* something answered, but it is not properly signed */
} UpdateResult;

/* <0, 0 or >0, like strcmp. FALSE in *ok when either is not a version. */
int UpdateCompareVersions(const wchar_t *a, const wchar_t *b, BOOL *ok);
BOOL UpdateParseManifest(const char *text, size_t length, UpdateInfo *info);
/* What is signed: SHA-256 of "noted-update\n<version>\n<size>\n<hash>\n". */
BOOL UpdateSignedDigest(const UpdateInfo *info, BYTE digest[UPDATE_HASH_BYTES]);
BOOL UpdateVerify(const UpdateInfo *info, const BYTE key[UPDATE_PUBLIC_KEY_BYTES]);
/* TRUE when a public key has been built in. */
BOOL UpdateHasKey(void);
/* TRUE when the built-in key accepts it. */
BOOL UpdateTrusts(const UpdateInfo *info);

BOOL UpdateHashBytes(const void *data, size_t length, BYTE hash[UPDATE_HASH_BYTES]);
/* Reads the open file from its start; TRUE when its size and hash are the signed ones. */
BOOL UpdateFileMatches(HANDLE file, const UpdateInfo *info);

/* Asks the release server. current is the running version. Slow: call off the UI thread. */
UpdateResult UpdateCheck(const wchar_t *current, UpdateInfo *info);
/* Downloads the installer of that version into path and checks it. */
UpdateResult UpdateDownload(const UpdateInfo *info, const wchar_t *path);

#ifdef __cplusplus
}
#endif
#endif

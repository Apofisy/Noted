#ifndef NOTED_LINKS_H
#define NOTED_LINKS_H
/* Finding links: in what a browser puts on the clipboard, in addresses typed without "http://", and in
 * what a click on a link gives back. No windows here, so it can be tested on its own. */
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PASTED_LINKS_MAX 200
#define PASTED_LABEL_MAX 2048
#define PASTED_TARGET_MAX 1024

typedef struct {
    WCHAR *text;   /* the words that were the link */
    WCHAR *target; /* where it goes: http, https or mailto */
} PastedLink;

/* The links inside clipboard data of the "HTML Format" kind (UTF-8). Returns how many were stored. */
int LinksFromHtml(const char *data, size_t bytes, PastedLink *links, int capacity);
/* The same for what is on the clipboard now. */
int LinksFromClipboard(HWND owner, PastedLink *links, int capacity);
void LinksFree(PastedLink *links, int count);

/* Finds `label` in text[from, length): any run of white space in the label matches any run in the text. */
BOOL LinkFindLabel(const WCHAR *text, LONG length, LONG from, const WCHAR *label, LONG *start, LONG *end);

/* The next address written without "http://" or "www." (those the editor links by itself), such as
 * example.com/page, in text[from, length). `target` gets the full https address. */
BOOL LinkNextBare(const WCHAR *text, LONG length, LONG from, LONG *start, LONG *end, WCHAR *target,
                  size_t capacity);
/* TRUE when `text` as a whole is such an address; `target` as above. */
BOOL LinkIsBare(const WCHAR *text, LONG length, WCHAR *target, size_t capacity);

/* Turns what a clicked link reads as into something that can be opened: "www.x.org" gets https://,
 * "me@x.org" gets mailto:, and the hidden form of a link pasted from a word processor
 * (HYPERLINK "address" words) gives its address. Anything else is copied as it is. */
void LinkCompleteAddress(const WCHAR *written, WCHAR *out, size_t capacity);

/* Does a file name end as a program or script does? Changes `name`. */
BOOL LinkEndsAsProgram(WCHAR *name);
/* TRUE for a file that is safe to open without asking: a picture, PDF, text, ordinary Office file, sound or film. */
BOOL LinkOpensAsData(const WCHAR *name);

#ifdef __cplusplus
}
#endif
#endif

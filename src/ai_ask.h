#ifndef NOTED_AI_ASK_H
#define NOTED_AI_ASK_H
/* Ask your notes: the part that needs no window, engine or network.
 * Finding the parts of notes that matter to a question, writing the question for the AI,
 * checking its answer against the notes, and finding the pictures inside a note. */
#include <windows.h>

#define ASK_PARTS 8               /* at most this many parts of notes go to the AI */
#define ASK_PART_BYTES 900        /* one part, as UTF-8 */
#define ASK_CONTEXT_BYTES 7000    /* all of them together */
#define ASK_ALIKE 2               /* places for pages of one kind, such as a diary, while others wait */
#define ASK_WHOLE_BYTES 2800      /* a note up to this size goes whole when it holds the best part */

typedef struct {
    void *id;       /* the caller's own: which note this is */
    wchar_t *title;
    wchar_t *text;
} AskNote;

typedef struct {
    int note;       /* index into the notes */
    wchar_t *text;  /* a copy; AskFreeParts */
    double score;
} AskPart;

typedef enum {
    ASK_CONFIRMED,    /* one note says it */
    ASK_WORKED_OUT,   /* a sum the AI made */
    ASK_UNCONFIRMED,  /* the AI answered, but no note says exactly this */
    ASK_NOT_FOUND
} AskVerdict;

/* Takes out the sentences of a note that try to give the AI orders. In place. */
void AskRemoveOrders(wchar_t *text);
/* The best parts for the question, best first. 0 when no note shares a word with it. */
int AskSelect(const AskNote *notes, int count, const wchar_t *question, AskPart parts[ASK_PARTS]);
/* The same, also looking for the words in `more`, which count for less than the question's own. */
int AskSelectMore(const AskNote *notes, int count, const wchar_t *question, const wchar_t *more,
                  AskPart parts[ASK_PARTS]);
void AskFreeParts(AskPart *parts, int count);
/* Did the AI say the notes do not hold the answer? */
BOOL AskIsRefusal(const wchar_t *answer);
/* The message that asks the AI for other words to search for; free() it. */
wchar_t *AskWordsPrompt(const wchar_t *question);
/* The message that asks the AI whether the notes really answer the question; free() it. */
wchar_t *AskVerifyPrompt(const wchar_t *title, const wchar_t *text, const wchar_t *question,
                         const wchar_t *answer);
BOOL AskSaysNo(const wchar_t *reply);
/* How long an answer to this question may be: longer when a sum has to be shown. */
int AskTokens(const wchar_t *question);
/* The message for the AI; free() it. */
wchar_t *AskPrompt(const AskNote *notes, const AskPart *parts, int count, const wchar_t *question);
/* *source is the index in parts of the note that confirms the answer, or -1. */
/* The line of a note's text that best matches what was asked and answered, for the window to show
 * when the note is opened. NULL when no line shares a word. The caller frees it. */
wchar_t *AskLine(const wchar_t *text, const wchar_t *question, const wchar_t *answer);

AskVerdict AskCheck(const AskNote *notes, const AskPart *parts, int count, const wchar_t *question,
                    const wchar_t *answer, int *source);

/* text as the inside of a JSON string; free() it. */
char *AskJsonEscape(const wchar_t *text);
/* The first string named key in a JSON reply, unescaped; NULL if there is none. free() it. */
wchar_t *AskJsonString(const char *json, const char *key);

/* The PNG and JPEG pictures inside a note's RTF. Calls found for each. */
typedef void (*AskPictureFound)(void *context, const BYTE *bytes, size_t length, BOOL jpeg);
void AskRtfPictures(const BYTE *rtf, size_t length, AskPictureFound found, void *context);

#endif

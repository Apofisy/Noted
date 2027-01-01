#ifndef NOTED_AI_UI_H
#define NOTED_AI_UI_H
/* Ask your notes as the user meets it: the Ask window, the page in Settings, and the
 * download bar under the list of groups. */
#include <windows.h>

#define ID_AI_USE 4180   /* in Settings */
#define ID_AI_GET 4181
#define ID_AI_REMOVE 4182
#define AI_PAGE_CONTROLS 5

/* One note that may be read. Locked and trashed notes are never handed over. */
typedef struct {
    void *id;
    wchar_t *title, *text;   /* malloc'ed; taken over */
    BOOL pictures;           /* its pictures have to be looked at */
    BYTE *rtf;               /* the contents, fetched one note at a time while they are */
    size_t rtf_length;
    unsigned long long stamp; /* when the note was last changed */
} AiNote;

typedef struct {
    HWND manager;
    HINSTANCE instance;
    HFONT font, title_font;
    const wchar_t *folder;        /* where the AI is kept */
    const wchar_t *settings_path;
    int (*collect)(AiNote **notes); /* returns how many; *notes is malloc'ed */
    /* The contents of one note, pictures included; FALSE when it may not be read any more. */
    BOOL (*contents)(void *id, BYTE **rtf, size_t *length);
    void (*open_note)(void *id, const wchar_t *line); /* line: to be selected, or NULL */
    void (*open_settings)(void);
    void (*relayout)(void);
    /* the look of Noted's dialogs */
    BOOL (*erase)(HWND window, HDC dc);
    LRESULT (*color)(UINT message, HDC dc);
    void (*theme)(HWND window);
    BOOL (*dark)(void);
} AiHost;

void AiUiStart(const AiHost *host);
void AiUiStop(void);                 /* Noted is closing */
void AiUiOpenAsk(void);
BOOL AiUiMessage(MSG *message);      /* TRUE: the Ask window has handled the key */
/* Places the download bar with its bottom edge at bottom. Returns the height it takes, 0 when hidden. */
int AiUiLayout(int x, int bottom, int width);
/* A note was locked: what was read from pictures is forgotten. */
void AiUiForgetPictures(void);
/* What the pictures of this note say is already known: its contents need not be copied. */
BOOL AiUiPicturesKnown(void *id, unsigned long long stamp);

int AiUiCreatePage(HWND settings, HWND *controls);
void AiUiSettingsCommand(int id);
void AiUiPageShown(void);
void AiUiSettingsClosed(void);

#endif

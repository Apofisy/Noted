#ifndef NOTED_AI_SETUP_H
#define NOTED_AI_SETUP_H
/* Getting and removing the AI. Every file comes from where its makers publish it, over https,
 * and is used only if its size and SHA-256 are the ones written in ai_setup.c. */
#include <windows.h>

#define AI_MODEL_FILE L"Qwen3.5-4B-Q4_K_M.gguf"
#define AI_VISION_FILE L"mmproj-Qwen3.5-4B-BF16.gguf"

typedef enum { AI_GET_AI, AI_GET_VISION } AiWhat;

typedef struct {
    BOOL active;                    /* downloading now */
    BOOL failed;                    /* message says why; AiDismiss clears it */
    AiWhat what;
    unsigned long long done, total; /* bytes */
    const wchar_t *message;         /* English, for Tr */
} AiProgress;

BOOL AiInstalled(const wchar_t *folder);  /* the engine and the model */
BOOL AiHasVision(const wchar_t *folder);
/* Puts the Visual C++ files Noted carries beside the engine, which does not start without them. */
void AiPlaceRuntime(const wchar_t *folder);

/* Downloads in the background. FALSE when one is already running. */
BOOL AiStartDownload(const wchar_t *folder, AiWhat what);
void AiStopDownload(void);                /* keeps what has arrived, to carry on later */
void AiGetProgress(AiProgress *progress);
void AiDismiss(void);

void AiRemoveVision(const wchar_t *folder);
void AiRemove(const wchar_t *folder);     /* everything, part-downloads included */
void AiForgetPictures(const wchar_t *folder); /* the text read from pictures */

#endif

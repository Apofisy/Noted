#ifndef NOTED_AI_ENGINE_H
#define NOTED_AI_ENGINE_H
/* The AI on this PC: llama.cpp's llama-server, started when needed, listening on 127.0.0.1
 * only, on a random port with a random key. It ends when Noted ends. */
#include <windows.h>

typedef void (*EngineTrace)(const char *line);

/* folder is the AI folder (holding engine\ and models\). Call once, before anything else. */
void EngineInit(const wchar_t *folder, EngineTrace trace);
/* Starts the engine if needed and sends one chat request. *reply is the whole JSON answer; free() it.
 * FALSE when the engine would not start or did not answer. Only one thread may ask at a time. */
BOOL EngineChat(const char *body, char **reply);
/* Stops the engine now; a request in progress fails. Safe from any thread. */
void EngineStop(void);
/* TRUE: the request in progress is dropped, and none starts until FALSE, so that a question ends.
 * The engine keeps running, with the model loaded. */
void EngineCancel(BOOL cancel);
/* Stops it when it has had nothing to do for 300 seconds. */
void EngineIdle(void);
/* Noted is closing: no more starts. */
void EngineShutdown(void);

#endif

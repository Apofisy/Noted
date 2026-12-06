#ifndef NOTED_RIBBON_DRAW_H
#define NOTED_RIBBON_DRAW_H
/* A tiny drawing layer for the manager ribbon: anti-aliased shapes, crisp
 * text and colour emoji through Direct2D/DirectWrite, with a plain GDI
 * fallback when Direct2D is not available. All coordinates are pixels. */
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { RD_ALIGN_LEFT = 0, RD_ALIGN_CENTER = 1, RD_ALIGN_RIGHT = 2 };

/* Start drawing into a memory DC that holds a 32-bit DIB of the given size. */
void RdBegin(HDC dc, int width, int height);
void RdEnd(void);

void RdFillRect(const RECT *rect, COLORREF color);
void RdFillRound(const RECT *rect, float radius, COLORREF color);
void RdStrokeRound(const RECT *rect, float radius, COLORREF color, float width);
void RdLine(int x1, int y1, int x2, int y2, COLORREF color, float width);
/* Single line of text, vertically centred in rect, trimmed with an ellipsis. */
void RdText(const wchar_t *text, const RECT *rect, const wchar_t *family,
            float size, int weight, COLORREF color, int align);
/* Like RdText, with italic, underline and strikethrough (RD_STYLE_* bits). */
enum { RD_STYLE_ITALIC = 1, RD_STYLE_UNDERLINE = 2, RD_STYLE_STRIKE = 4 };
void RdStyledText(const wchar_t *text, const RECT *rect, const wchar_t *family,
                  float size, int weight, int style, COLORREF color, int align);
/* Colour emoji centred in rect; dimmed draws it faded (disabled buttons). */
void RdEmoji(const wchar_t *emoji, const RECT *rect, float size, BOOL dimmed);
/* Width in pixels of a single line of text. Works outside Begin/End. */
int RdMeasure(const wchar_t *text, const wchar_t *family, float size, int weight);

void RdShutdown(void);

#ifdef __cplusplus
}
#endif
#endif

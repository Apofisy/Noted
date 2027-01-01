#ifndef NOTED_OCR_H
#define NOTED_OCR_H
/* The words in a picture, read by the text recognition built into Windows. Nothing leaves the PC. */
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

/* FALSE when Windows has no recogniser for any installed language. */
BOOL OcrAvailable(void);
/* The text of a PNG, JPEG, GIF, BMP or TIFF file held in memory, row by row ("\r\n" between rows, a tab
 * between columns). "" when the picture holds no text, NULL when it could not be read; free() it. */
wchar_t *OcrRead(const BYTE *bytes, size_t length);

#ifdef __cplusplus
}
#endif
#endif

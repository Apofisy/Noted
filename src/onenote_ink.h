/* OneNote's arrows, boxes and handwriting as Noted shapes. */
#pragma once
#include <windows.h>

typedef struct {
    long cp;           /* where the picture is in the note's text */
    int width, height; /* the size it is shown at, twips */
} OneNoteInkPicture;

/* where the n-th (0 = first) occurrence of some text starts in the note, -1 = not there */
typedef long (*OneNoteFindText)(void *context, const WCHAR *text, int n);

/* Reads the drawings of a page from its XPS printout. Returns one shape per line, in the form
 * ShapesParse takes, with points in twips relative to a character of the note ("|u"). NULL = none.
 * missed counts the strokes that could not be tied to anything and were left out. The caller frees it. */
char *OneNoteInkShapes(const WCHAR *xps_path, const OneNoteInkPicture *pictures, int picture_count,
                       OneNoteFindText find, void *context, int *shapes, int *missed);

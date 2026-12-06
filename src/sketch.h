#ifndef NOTED_SKETCH_H
#define NOTED_SKETCH_H
/* A small drawing canvas: pen, line, arrow, box, circle, marker, text, eraser,
 * numbered steps and cover-up boxes, in
 * a choice of colours and thicknesses. The finished drawing comes back as a
 * PNG so it can be inserted into a note like any other picture. It can also
 * start from the picture on the clipboard (a screenshot, say) to mark it up. */
#include <windows.h>
#include <objidl.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    SKETCH_PEN = 0,
    SKETCH_LINE,
    SKETCH_ARROW,
    SKETCH_BOX,
    SKETCH_CIRCLE,
    SKETCH_MARKER,
    SKETCH_TEXT,
    SKETCH_ERASER, /* rubs out parts of the drawing (not the picture underneath) */
    SKETCH_STEP,   /* a numbered badge: 1, 2, 3... */
    SKETCH_BLOCK,  /* a solid box that covers something up */
    SKETCH_SELECT, /* pick an area by dragging a box */
    SKETCH_WAND,   /* smart select: click a colour, the area of similar colour is picked */
    SKETCH_LASSO,  /* pick the inside of a freehand outline */
    SKETCH_MOVE,   /* drag the picked area somewhere else */
    SKETCH_ROTATE, /* turn the picked area (or the whole picture) with the round handle */
    SKETCH_TOOL_COUNT
};

typedef struct {
    IStream *png; /* positioned at the start; the caller releases it */
    int placement; /* how it sits with the text, chosen on the board: 1 in line, 2 in line centred, 3 in front,
                      4 behind, 5 text around it, 6 text above and below */
    UINT width;   /* pixels */
    UINT height;
} SketchResult;

/* Modal. Returns TRUE with a PNG when the user chose Insert. */
BOOL SketchRun(HWND owner, int tool, COLORREF paper, BOOL from_clipboard,
               SketchResult *result);
BOOL SketchClipboardHasImage(void);

/* One ready-made shape (SKETCH_BOX, _CIRCLE, _ARROW or _LINE) in `color`, on a see-through
 * background, as a PNG to put straight into a note. Returns FALSE for other tools. */
BOOL SketchQuickShape(int tool, COLORREF color, SketchResult *result);

#ifdef __cplusplus
}
#endif
#endif

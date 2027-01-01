#ifndef NOTED_SKETCH_H
#define NOTED_SKETCH_H
/* A small drawing canvas: pen, line, arrow, box, circle, marker, text, eraser,
 * numbered steps and cover-up boxes, in
 * a choice of colours and thicknesses. The finished drawing comes back as a
 * PNG so it can be inserted into a note like any other picture. It can also
 * start from the picture on the clipboard (a screenshot, say) to mark it up.
 * It works like a paint program: layers of pixels, shapes and text that stay
 * editable until you finish them, and a picked area that can be moved, resized
 * and turned with handles. */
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
    SKETCH_ERASER, /* rubs out: see-through on a layer, the paper colour on the background */
    SKETCH_STEP,   /* a numbered badge: 1, 2, 3... */
    SKETCH_BLOCK,  /* (old) a solid box: now a box with a fill */
    SKETCH_SELECT, /* pick an area by dragging a box */
    SKETCH_WAND,   /* smart select: click a colour, the area of similar colour is picked */
    SKETCH_LASSO,  /* pick the inside of a freehand outline */
    SKETCH_MOVE,   /* (old) same as SKETCH_SELECT */
    SKETCH_ROTATE, /* (old) same as SKETCH_SELECT */
    SKETCH_OBJECT, /* (old) same as SKETCH_SELECT */
    SKETCH_FILL,   /* fill an area of one colour */
    SKETCH_PICKER, /* take a colour from the picture */
    SKETCH_RRECT,  /* rounded box */
    SKETCH_TRIANGLE,
    SKETCH_DIAMOND,
    SKETCH_STAR,
    SKETCH_CALLOUT, /* a speech bubble */
    SKETCH_TOOL_COUNT
};

typedef struct {
    IStream *png; /* positioned at the start; the caller releases it */
    int placement; /* how it sits with the text, chosen on the board: 1 in line, 2 in line centred, 3 in front,
                      4 behind, 5 text around it, 6 text above and below */
    UINT width;   /* pixels */
    UINT height;
} SketchResult;

/* Where the board keeps its two colours and the five used last. Call once at start. */
void SketchSetSettingsPath(const WCHAR *path);

/* Modal. Returns TRUE with a PNG when the user chose Insert. */
/* `source` tells whether the window the board is opened from shows a locked note; `mark` is then called with
 * the clipboard open, on each copy. */
void SketchSetPrivateSource(BOOL (*source)(HWND owner), void (*mark)(void));
BOOL SketchRun(HWND owner, int tool, COLORREF paper, BOOL from_clipboard,
               SketchResult *result);
BOOL SketchClipboardHasImage(void);

/* The board on a picture of the note, to change it (bytes of a PNG, JPEG, ... file, turned by `quarter_turns`).
 * `shown_w`/`shown_h` get its size on the board. Returns TRUE with the changed picture as a PNG. */
BOOL SketchEditPicture(HWND owner, const BYTE *bytes, size_t size, int quarter_turns, int *shown_w, int *shown_h,
                       SketchResult *result);
/* The same for a picture file; the changed picture is written to `destination` as a PNG. */
BOOL SketchEditFile(HWND owner, const WCHAR *source, int quarter_turns, const WCHAR *destination, int *old_w,
                    int *old_h, int *new_w, int *new_h);

/* The board for drawing over an animated picture. `gif` is shown underneath and never changed; only what is drawn
 * is saved, as a see-through PNG at `destination`, the size of the picture. `overlay` is the drawing from last time,
 * or NULL. Returns TRUE when the user saved; `empty` is set when nothing is left of the drawing (no file is written). */
BOOL SketchEditOverlay(HWND owner, const WCHAR *gif, int quarter_turns, const WCHAR *overlay, const WCHAR *destination,
                       BOOL *empty);

/* The board frame by frame, for an animated GIF: a strip of its frames, each with its own drawing. `source` is a
 * .gif, or the .nfr project of an earlier frame-by-frame edit (the original GIF with the drawings kept apart).
 * On Save the GIF to show is written to `gif_out` and the project to `project_out`; `no_drawings` is set when
 * nothing is drawn any more (then `gif_out` is the original GIF and no project is written). */
BOOL SketchEditFrames(HWND owner, const WCHAR *source, int quarter_turns, const WCHAR *gif_out,
                      const WCHAR *project_out, BOOL *no_drawings);

/* One ready-made shape (SKETCH_BOX, _CIRCLE, _ARROW or _LINE) in `color`, on a see-through
 * background, as a PNG to put straight into a note. Returns FALSE for other tools. */
BOOL SketchQuickShape(int tool, COLORREF color, SketchResult *result);

#ifdef __cplusplus
}
#endif
#endif

/* Shapes drawn on a note, like the shapes in a word processor: lines, arrows, boxes,
 * triangles, circles and free strokes. They are outlines only, sit over or behind the
 * text, can be selected, moved and resized, and a freehand stroke is recognised and
 * straightened into the shape it looks like. They belong to a note (not to its text) and
 * keep their place on the page while the text changes. */
#ifndef NOTED_SHAPES_H
#define NOTED_SHAPES_H

#include <windows.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ShapeSet ShapeSet;

enum {
    SHAPE_TOOL_NONE = 0, /* normal text editing */
    SHAPE_TOOL_SELECT,
    SHAPE_TOOL_LINE,
    SHAPE_TOOL_ARROW,
    SHAPE_TOOL_RECT,
    SHAPE_TOOL_TRIANGLE,
    SHAPE_TOOL_ELLIPSE,
    SHAPE_TOOL_PEN, /* freehand, recognised as a line, arrow, box, triangle or circle */
    SHAPE_TOOL_STEP, /* a click puts a numbered circle: 1, 2, 3... */
    SHAPE_TOOL_MARKER /* freehand and see-through, like a highlighter pen */
};

enum { SHAPE_ACTION_DELETE = 1, SHAPE_ACTION_BEHIND, SHAPE_ACTION_FRONT, SHAPE_ACTION_SQUARE, SHAPE_ACTION_TOPBOTTOM,
       SHAPE_ACTION_FILL,   /* box, triangle, circle: fill on / off */
       SHAPE_ACTION_DASH,   /* line style: solid, dashed, dotted */
       SHAPE_ACTION_ROTATE, /* a quarter turn clockwise */
       SHAPE_ACTION_FIT,    /* a picture: as wide as the note allows */
       SHAPE_ACTION_TIGHT   /* text follows the outline of the shape (a picture's see-through parts included) */ };

/* The tool and look used for new shapes (shared by every note). */
void ShapesSetTool(int tool);
int ShapesTool(void);
void ShapesSetColor(COLORREF color);
COLORREF ShapesColor(void);
void ShapesSetWidth(int width);
int ShapesWidth(void);
/* The colour and width (pixels) of new marker strokes. */
void ShapesSetMarker(COLORREF color, int width);
COLORREF ShapesMarkerColor(void);
int ShapesMarkerWidth(void);

/* Paints the shapes over an editor; call it after the editor has painted its text. */
void ShapesPaint(HWND editor, ShapeSet *set);
/* The same, drawing into `dc` (an off-screen copy of the editor) instead of onto the window. */
void ShapesPaintDC(HWND editor, ShapeSet *set, HDC dc);
/* TRUE while a shape is being drawn, moved or resized with the mouse. */
BOOL ShapesDragging(void);

/* Gives a mouse or key message to the shape tools. Returns TRUE when the shapes used it
 * (the message must then not reach the editor); *result is its return value. *changed is
 * set when a shape was added, moved or removed (so the note should be saved). */
BOOL ShapesMessage(HWND editor, ShapeSet **set, UINT message, WPARAM wparam, LPARAM lparam,
                   LRESULT *result, BOOL *changed);

/* Does something to the selected shape. Returns TRUE if there was one. */
BOOL ShapesAction(ShapeSet *set, int action, HWND editor);
/* Moves the text out of the way of shapes whose wrapping is Square or Top and bottom (paragraph
 * indents and spacing, undone again when the shape moves or its wrapping changes). Returns TRUE if
 * the text formatting changed. */
BOOL ShapesWrapApply(HWND editor, ShapeSet *set);
BOOL ShapesHasSelection(ShapeSet *set);
/* The numbered steps 1, 2, 3... again, closing the gaps (after one was deleted). */
void ShapesRenumberSteps(ShapeSet *set);
/* How far down the lowest shape reaches (page coordinates), 0 when there are none. */
int ShapesLowestBottom(ShapeSet *set);
/* Puts imported drawings in their place, if any still wait for that. */
void ShapesPlace(HWND editor, ShapeSet *set);
/* The cursor over a rotate handle (a small circular arrow). */
HCURSOR ShapesRotateCursor(void);
/* New colour and/or width (0 = keep) for the selected shape. */
BOOL ShapesStyleSelected(ShapeSet *set, COLORREF color, int width);
BOOL ShapesAny(ShapeSet *set);
/* TRUE when Copy would put shapes on the clipboard: one is picked, or all are. */
BOOL ShapesPicked(ShapeSet *set);
/* Right-click: selects the shape or floating picture under the screen point. Returns 1 for a picture, 2 for
 * another shape, 0 when there is none there. */
int ShapesSelectAt(HWND editor, ShapeSet **set, POINT screen);
/* The text form of all the shapes (free it with free()), and replacing the shapes with such a text.
 * Used to keep the shapes with a version of the note. */
char *ShapesSerialize(ShapeSet *set);
/* The whole text written to `file` (opened for reading and writing), or NULL if any of it was lost. */
char *ShapesTextFrom(FILE *file);
/* The picture files (names only) the shapes use; returns how many were written to `names`. */
int ShapesPictureNames(ShapeSet *set, WCHAR names[][40], int capacity);
void ShapesLoadText(ShapeSet **set, const char *text);
/* Frees a set made by ShapesLoadText and clears the pointer. */
void ShapesFree(ShapeSet **set);
/* Opens the picture editor (any angle, mirror, pick an area by colour) for the selected floating picture;
 * the result replaces it as a new picture file. Returns TRUE if the picture changed. */
BOOL ShapesEditPicture(ShapeSet **set, HWND editor);
/* The file of the selected floating picture; FALSE when the selection is not a picture. */
BOOL ShapesSelectedPictureFile(ShapeSet *set, WCHAR *path, size_t capacity);
/* The selected picture is an animated GIF; it can be edited frame by frame. */
BOOL ShapesSelectedIsAnimated(ShapeSet *set);
BOOL ShapesEditFrames(ShapeSet **set, HWND editor);

/* Shapes follow the text: call this after the text of the editor changed. Each shape is tied to the
 * line it sits next to, and moves down or up with it. Returns TRUE if a shape moved. */
BOOL ShapesTextChanged(HWND editor, ShapeSet *set);

/* Undo / redo of shape changes. Ctrl+Z undoes the last shape change when that was the last thing done
 * to the note, otherwise it is left to the text. Returns TRUE if it did something. */
BOOL ShapesUndo(ShapeSet *set, BOOL redo, HWND editor);

/* Floating pictures: a picture file becomes a shape that sits over or behind the text, can be
 * moved and resized, and keeps its own copy of the file in `directory`. */
void ShapesSetPictureDir(const WCHAR *directory);
/* TRUE for a GIF file with more than one frame. */
BOOL ShapesFileIsAnimated(const WCHAR *file);
BOOL ShapesAddPicture(HWND editor, ShapeSet **set, const WCHAR *file);
/* The same at a given place (page coordinates) and size; width 0 = the usual size. `wrap` is 0 (over the text),
 * 2 (square), 3 (top and bottom) or 4 (tight). Used to turn a picture that sat in the line into a floating one. */
BOOL ShapesAddPictureAt(HWND editor, ShapeSet **set, const WCHAR *file, int x, int y, int width, int height, int wrap);

/* Select all / copy / cut / paste for the shapes of a note. Call this for every message of an
 * editor: `after` is FALSE before the editor handles the message and TRUE after it. Select all
 * (Ctrl+A) also selects every shape; Copy and Cut put the selected shapes on the clipboard next to
 * the text; Paste adds shapes found on the clipboard. *changed is set when shapes were changed. */
void ShapesClipboardHook(HWND editor, ShapeSet **set, UINT message, WPARAM wparam, LPARAM lparam,
                         BOOL after, BOOL *changed);

/* Saving: one line per shape, tagged with `tag` (which note it belongs to). */
void ShapesWrite(ShapeSet *set, FILE *file, const char *tag);
/* `rest` is the part of a line after the tag. */
void ShapesParse(ShapeSet **set, const char *rest);

#ifdef __cplusplus
}
#endif

#endif

#ifndef NOTED_PICTURE_EDITOR_H
#define NOTED_PICTURE_EDITOR_H
/* A small picture editor for floating pictures: turn at any angle, mirror the whole picture or just an
 * area, pick an area by rectangle or by colour ("smart select": click a colour, the area of similar
 * colour is picked), make an area see-through, undo. The result is written to a new PNG file. */
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

/* `source` is the picture file; `quarter_turns` the quarter turns clockwise the note already shows it
 * with. On OK the edited picture is saved as `destination` (PNG) and TRUE is returned; the sizes (in
 * pixels) of the picture as shown before and as saved come back in the four out parameters. */
BOOL PictureEditorRun(HWND owner, const WCHAR *source, int quarter_turns, const WCHAR *destination,
                      int *old_width, int *old_height, int *new_width, int *new_height);

/* No window: turns the picture (shown with `quarter_turns` already applied) by `degrees` clockwise and saves
 * it as `destination` (PNG), the corners it uncovers see-through. Sizes in pixels as above. */
BOOL PictureRotateFile(const WCHAR *source, int quarter_turns, double degrees, const WCHAR *destination,
                       int *old_width, int *old_height, int *new_width, int *new_height);

#ifdef __cplusplus
}
#endif
#endif

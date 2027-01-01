/* Minimal C declarations of the GDI+ flat API, used only for MSVC builds.
 * The Windows SDK's gdiplus.h is C++ only; MinGW ships a C-compatible one. */
#ifndef NOTED_GDIPLUS_C_SHIM_H
#define NOTED_GDIPLUS_C_SHIM_H

#include <windows.h>

typedef struct GpImage GpImage;
typedef struct GpBitmap GpBitmap;
typedef struct GpGraphics GpGraphics;
typedef int GpStatus;
typedef float REAL;
typedef DWORD ARGB;

#define Ok 0
#define PixelFormat32bppARGB 0x0026200A
#define PixelFormat32bppPARGB 0x000E200B
#define InterpolationModeHighQualityBicubic 7

typedef struct {
    UINT32 GdiplusVersion;
    void *DebugEventCallback;
    BOOL SuppressBackgroundThread;
    BOOL SuppressExternalCodecs;
} GdiplusStartupInput;

typedef struct GpBrush GpBrush;
typedef struct GpSolidFill GpSolidFill;
typedef struct GpPen GpPen;
#define SmoothingModeAntiAlias 4
#define UnitPixel 2
#define FillModeAlternate 0

#ifdef __cplusplus
extern "C" {
#endif
GpStatus WINAPI GdipCreateFromHDC(HDC hdc, GpGraphics **graphics);
GpStatus WINAPI GdipSetSmoothingMode(GpGraphics *graphics, INT mode);
GpStatus WINAPI GdipCreateSolidFill(ARGB color, GpSolidFill **brush);
GpStatus WINAPI GdipDeleteBrush(GpBrush *brush);
GpStatus WINAPI GdipFillRectangleI(GpGraphics *graphics, GpBrush *brush, INT x, INT y, INT width, INT height);
GpStatus WINAPI GdipFillPolygonI(GpGraphics *graphics, GpBrush *brush, const void *points, INT count, INT fill_mode);
GpStatus WINAPI GdipFillEllipseI(GpGraphics *graphics, GpBrush *brush, INT x, INT y, INT width, INT height);
GpStatus WINAPI GdipCreatePen1(ARGB color, REAL width, INT unit, GpPen **pen);
GpStatus WINAPI GdipDeletePen(GpPen *pen);
GpStatus WINAPI GdipDrawEllipseI(GpGraphics *graphics, GpPen *pen, INT x, INT y, INT width, INT height);
GpStatus WINAPI GdipDrawLineI(GpGraphics *graphics, GpPen *pen, INT x1, INT y1, INT x2, INT y2);
/* paths, gradients and round line ends (the installer window) */
typedef struct GpPath GpPath;
typedef struct GpLineGradient GpLineGradient;
typedef struct { INT X, Y, Width, Height; } GpRect;
typedef struct { INT X, Y; } GpPoint;
GpStatus WINAPI GdipCreatePath(INT fill_mode, GpPath **path);
GpStatus WINAPI GdipDeletePath(GpPath *path);
GpStatus WINAPI GdipAddPathArcI(GpPath *path, INT x, INT y, INT width, INT height, REAL start, REAL sweep);
GpStatus WINAPI GdipClosePathFigure(GpPath *path);
GpStatus WINAPI GdipFillPath(GpGraphics *graphics, GpBrush *brush, GpPath *path);
GpStatus WINAPI GdipDrawPath(GpGraphics *graphics, GpPen *pen, GpPath *path);
GpStatus WINAPI GdipCreateLineBrushFromRectI(const GpRect *rect, ARGB color1, ARGB color2, INT mode, INT wrap_mode, GpLineGradient **brush);
GpStatus WINAPI GdipSetPenStartCap(GpPen *pen, INT cap);
GpStatus WINAPI GdipSetPenEndCap(GpPen *pen, INT cap);
GpStatus WINAPI GdipSetPenLineJoin(GpPen *pen, INT join);
GpStatus WINAPI GdipSetPenDashStyle(GpPen *pen, INT style);
GpStatus WINAPI GdipImageRotateFlip(GpImage *image, INT type);
GpStatus WINAPI GdipDrawRectangleI(GpGraphics *graphics, GpPen *pen, INT x, INT y, INT width, INT height);
GpStatus WINAPI GdipDrawPolygonI(GpGraphics *graphics, GpPen *pen, const GpPoint *points, INT count);
GpStatus WINAPI GdipDrawLinesI(GpGraphics *graphics, GpPen *pen, const GpPoint *points, INT count);
/* text as a path (the numbered steps) */
typedef struct GpFontFamily GpFontFamily;
typedef struct GpStringFormat GpStringFormat;
typedef struct { REAL X, Y, Width, Height; } GpRectF;
GpStatus WINAPI GdipCreateFontFamilyFromName(const WCHAR *name, void *collection, GpFontFamily **family);
GpStatus WINAPI GdipDeleteFontFamily(GpFontFamily *family);
GpStatus WINAPI GdipCreateStringFormat(INT attributes, LANGID language, GpStringFormat **format);
GpStatus WINAPI GdipDeleteStringFormat(GpStringFormat *format);
GpStatus WINAPI GdipSetStringFormatAlign(GpStringFormat *format, INT align);
GpStatus WINAPI GdipSetStringFormatLineAlign(GpStringFormat *format, INT align);
GpStatus WINAPI GdipAddPathString(GpPath *path, const WCHAR *text, INT length, const GpFontFamily *family, INT style,
                                  REAL size, const GpRectF *layout, const GpStringFormat *format);
GpStatus WINAPI GdipGetPathWorldBoundsI(GpPath *path, GpRect *bounds, const void *matrix, const GpPen *pen);
#ifdef __cplusplus
}
#endif

#ifdef __cplusplus
extern "C" {
#endif
GpStatus WINAPI GdiplusStartup(ULONG_PTR *token, const GdiplusStartupInput *input, void *output);
void WINAPI GdiplusShutdown(ULONG_PTR token);
GpStatus WINAPI GdipLoadImageFromFile(const WCHAR *filename, GpImage **image);
GpStatus WINAPI GdipLoadImageFromStream(IStream *stream, GpImage **image);
GpStatus WINAPI GdipGetImageWidth(GpImage *image, UINT *width);
GpStatus WINAPI GdipGetImageHeight(GpImage *image, UINT *height);
GpStatus WINAPI GdipGetImageHorizontalResolution(GpImage *image, REAL *resolution);
GpStatus WINAPI GdipGetImageVerticalResolution(GpImage *image, REAL *resolution);
GpStatus WINAPI GdipDisposeImage(GpImage *image);
GpStatus WINAPI GdipCreateBitmapFromStream(IStream *stream, GpBitmap **bitmap);
GpStatus WINAPI GdipCreateHBITMAPFromBitmap(GpBitmap *bitmap, HBITMAP *out, ARGB background);
GpStatus WINAPI GdipCreateBitmapFromScan0(INT width, INT height, INT stride, INT format, BYTE *scan0, GpBitmap **bitmap);
GpStatus WINAPI GdipGetImageGraphicsContext(GpImage *image, GpGraphics **graphics);
GpStatus WINAPI GdipGraphicsClear(GpGraphics *graphics, ARGB color);
GpStatus WINAPI GdipSetInterpolationMode(GpGraphics *graphics, INT mode);
GpStatus WINAPI GdipDrawImageRectI(GpGraphics *graphics, GpImage *image, INT x, INT y, INT width, INT height);
GpStatus WINAPI GdipTranslateWorldTransform(GpGraphics *graphics, REAL dx, REAL dy, INT order);
GpStatus WINAPI GdipRotateWorldTransform(GpGraphics *graphics, REAL angle, INT order);
GpStatus WINAPI GdipResetWorldTransform(GpGraphics *graphics);
GpStatus WINAPI GdipDeleteGraphics(GpGraphics *graphics);
GpStatus WINAPI GdipCreateHICONFromBitmap(GpBitmap *bitmap, HICON *icon);
#ifdef __cplusplus
}
#endif

#endif

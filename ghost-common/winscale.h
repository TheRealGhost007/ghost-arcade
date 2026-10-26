#ifndef WINSCALE_H
#define WINSCALE_H

#include <stdbool.h>

/* Every game draws at a fixed logical size into an off-screen texture; this
 * module blows that up to whatever the window is (integer scale when it fits
 * cleanly, smooth otherwise, always letterboxed) and owns F11 / Alt+Enter
 * fullscreen. Mouse positions are remapped so games keep reading logical
 * coordinates. Use Win_BeginFrame / Win_EndFrame where a game would call
 * BeginDrawing / EndDrawing. */
void Win_Init(int logicalW, int logicalH); /* after InitWindow */
/* The same, drawing factor times finer than the logical size: the game
 * still draws in logical coordinates, but circles, lines and edges come out
 * at the finer resolution (Pond Kings' people). Scissor rectangles are in
 * the off-screen texture's pixels, so a game multiplies them by the factor. */
void Win_InitSupersampled(int logicalW, int logicalH, int factor);
int Win_Supersample(void);                 /* the factor: 1 unless supersampled */
void Win_Shutdown(void);                   /* before CloseWindow */
void Win_Update(void);                     /* once per frame, top of the loop */
void Win_BeginFrame(void);
void Win_EndFrame(void);
/* Drawn on top of everything, inside the logical frame (the F2 panel). */
void Win_SetOverlay(void (*draw)(void));
bool Win_IsFullscreen(void);
int Win_LogicalWidth(void);
/* Frames presented so far. A loop iteration that ends without one has not
 * let raylib poll input, so keys pressed then still read as pressed. */
unsigned long Win_FrameCount(void);

#endif

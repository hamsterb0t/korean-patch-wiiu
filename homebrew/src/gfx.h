/* Draws a ui_screen into a 32-bit picture with the console's own fonts. No console APIs (also built by host_stub). */
#ifndef KOPATCH_GFX_H
#define KOPATCH_GFX_H

#include "text.h"

#ifdef __cplusplus
extern "C" {
#endif

/* kr = Korean system font (Korean text), std = standard font (everything else it lacks). 1 = Korean can be drawn. */
int gfx_fonts(const void *kr, uint32_t kr_size, const void *std, uint32_t std_size);

/* Draw s into px (0xRRGGBBAA, w x h, pitch in pixels). prev = what px already shows, NULL = nothing: only the rows
 * that differ are drawn again. now_ms moves the dots of busy_row. */
void gfx_draw(uint32_t *px, int w, int h, int pitch, const ui_screen *s, const ui_screen *prev, uint64_t now_ms);

/* characters no font had so far (tests) */
int gfx_missing(void);

#ifdef __cplusplus
}
#endif
#endif

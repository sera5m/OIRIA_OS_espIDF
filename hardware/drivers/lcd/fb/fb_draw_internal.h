#pragma once
/* fb_draw_internal.h - helpers shared by the fb drawing files (fb_draw.c,
   fb_text_raster.c). Not for code outside hardware/drivers/lcd/fb: colors here are
   already in framebuffer order (lcd_color applied) and nothing is marked
   dirty. */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* width pixels at dst. 32-bit stores, or 128-bit when the run is long. No clip. */
void fb_internal_fill_row(uint16_t* dst, int width, uint16_t fb_color);

/* Inclusive box, clipped to the clip region (box and mask). */
void fb_internal_fill_box(int x0, int y0, int x1, int y1, uint16_t fb_color);

#ifdef __cplusplus
}
#endif

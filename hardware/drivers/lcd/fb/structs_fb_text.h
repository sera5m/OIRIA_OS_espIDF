#pragma once
/* structs_fb_text.h - configuration of the text renderer (fb_text.c). */
#include "enums_fb_draw.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    /* Stripe order of the panel pixels, for subpixel fonts.
       Default FB_SUBPIXEL_RGB: the ST7789V2 runs with MADCTL 0x00, which
       sends R, G, B in that order. The physical stripe order of the glass
       has not been checked (ashtodo.md: subpixel test pattern). If the
       pattern shows BGR, set FB_SUBPIXEL_BGR here or at run time. */
    fb_subpixel_order_t subpixel_order;
    /* 1 bpp glyph rows at most this wide (pixels) take the word path:
       the row is loaded into one 64-bit word, shifted to the screen byte
       grid and ANDed with the clip mask. 56 = 64 bits minus the 7-bit
       shift. Wider rows use the general run path. */
    uint8_t fast_row_max_w;
} fb_text_cfg_t;

/* Defaults: see the field comments. */
#define FB_TEXT_CFG_DEFAULT { FB_SUBPIXEL_RGB, 56 }

#ifdef __cplusplus
}
#endif

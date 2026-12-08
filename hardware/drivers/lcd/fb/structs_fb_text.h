#pragma once
/* structs_fb_text.h - configuration of the text renderer (fb_text.c).
   The stripe order for subpixel fonts is not here: it is a property of
   the panel, read from al_scr with screen_get_subpixel_order(). */

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    /* 1 bpp glyph rows at most this wide (pixels) take the word path:
       the row is loaded into one 64-bit word, shifted to the screen byte
       grid and ANDed with the clip mask. 56 = 64 bits minus the 7-bit
       shift. Wider rows use the general run path. */
    uint8_t fast_row_max_w;
} fb_text_cfg_t;

/* Defaults: see the field comments. */
#define FB_TEXT_CFG_DEFAULT { 56 }

#ifdef __cplusplus
}
#endif

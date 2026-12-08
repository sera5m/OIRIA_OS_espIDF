#pragma once
/* enums_blitmap.h - enums of the blitmap format (see blitmap.h). */

#ifdef __cplusplus
extern "C" {
#endif

/* Version written by desktop/blitmap.sh into every font and image.
   blitmap_font_check() and blitmap_image_check() refuse other versions. */
#define BLITMAP_FORMAT_VERSION 1

/* Bits per pixel of the packed rows. The value is the bit count. */
typedef enum {
    BLITMAP_BPP_1 = 1,   /* on/off */
    BLITMAP_BPP_2 = 2,   /* 4 coverage levels (antialiased) */
    BLITMAP_BPP_4 = 4,   /* 16 coverage levels (antialiased) */
} blitmap_bpp_t;

/* blitmap_font_t.flags / blitmap_image_t.flags bits. */
typedef enum {
    BLITMAP_FLAG_NONE     = 0,
    /* Font only. No glyph table: every glyph is a cell_w x cell_h box at
       the line top, advance cell_w, stored glyph after glyph. */
    BLITMAP_FLAG_CELLS    = 1u << 0,
    /* One stored pixel is one subpixel (1 bpp only). All horizontal
       metrics (w, advance, x_off, cell_w) are in subpixels. The renderer
       puts 3 subpixels in one screen pixel when the text runs along the
       panel's subpixel stripes (angle 0 or 180), and one subpixel per
       pixel otherwise. */
    BLITMAP_FLAG_SUBPIXEL = 1u << 1,
    /* Font only. All advances are cell_w (monospace). Informational; the
       renderer reads the advance of each glyph. */
    BLITMAP_FLAG_FIXED    = 1u << 2,
} blitmap_flag_t;

#define BLITMAP_FLAGS_KNOWN (BLITMAP_FLAG_CELLS | BLITMAP_FLAG_SUBPIXEL | BLITMAP_FLAG_FIXED)

#ifdef __cplusplus
}
#endif

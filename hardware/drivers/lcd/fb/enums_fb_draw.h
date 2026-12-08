#pragma once
/* enums_fb_draw.h - enums for the generic draw layer (fb_draw.h).
   Moved out of the old st7789v2 driver header; names are unchanged so
   existing code (e.g. shapefillpattern::plain) still compiles. */

#ifdef __cplusplus
extern "C" {
#endif

// --------------------- ENUMS ---------------------
/* Fill pattern for fb_circle / fb_triangle / fb_ngon.
   Implemented: plain (fill), border_only (outline), plainAndBorder (both).
   The other patterns are not implemented: the shape functions log an error
   and draw nothing for them. */
typedef enum {
    plain,
    border_only,
    plainAndBorder,
    staticky_plain,
    dots,
    triangletiling,
    diamondtiling,
    checkerboard,
    circles,
    lines,
    waves,
    concentric_layers_gradinent_ofthisshape,
    topographic_fakery,
    circut_fakery,
    honeycomb
} shapefillpattern;

typedef enum {
    none,
    strikethrough,
    underlined,
    italicized,
    bold,
    transparent,
    highlighted
} text_modifier;

/* fb_draw_text angle argument. The value is masked with FB_TEXT_ANGLE_MASK;
   anything else draws unrotated. */
typedef enum {
    FB_TEXT_ANGLE_0   = 0,
    FB_TEXT_ANGLE_90  = 4,    /* runs down the screen, glyph tops face right */
    FB_TEXT_ANGLE_180 = 8,
    FB_TEXT_ANGLE_270 = 12,
} fb_text_angle_t;
#define FB_TEXT_ANGLE_MASK 0x1F

/* Physical order of the color stripes inside one panel pixel, left to right
   in framebuffer x. Used by subpixel text (fb_text_cfg_t). */
typedef enum {
    FB_SUBPIXEL_RGB = 0,
    FB_SUBPIXEL_BGR = 1,
    FB_SUBPIXEL_ORDER_COUNT
} fb_subpixel_order_t;

/* How fb_text.c draws one glyph or image (a mode dispatch, picked per call
   from the bpp, the subpixel flag and the angle). */
typedef enum {
    FB_GLYPH_MODE_MONO = 0,   /* 1 bpp: runs of set pixels become filled boxes */
    FB_GLYPH_MODE_AA,         /* 2/4 bpp: each pixel blended by its coverage */
    FB_GLYPH_MODE_SUBPIXEL,   /* 1 bpp subpixel data across the stripes (angle 0/180) */
    FB_GLYPH_MODE_COUNT
} fb_glyph_mode_t;

#ifdef __cplusplus
}
#endif

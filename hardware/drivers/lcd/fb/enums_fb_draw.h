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


/* fb_glyph_mode_t moved to enums_fb_text.h with the other text enums. */

#ifdef __cplusplus
}
#endif

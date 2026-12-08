#pragma once
/* enums_fb_text.h - enums of the text renderer (fb_text.h).
   fb_text_angle_t stays in enums_fb_draw.h with the other drawing enums. */

#ifdef __cplusplus
extern "C" {
#endif

/* fb_text_style_t.align: where each line sits in the box (or, without a
   box, in the width of the widest line). */
typedef enum {
    FB_TEXT_ALIGN_LEFT = 0,
    FB_TEXT_ALIGN_CENTER,
    FB_TEXT_ALIGN_RIGHT,
    FB_TEXT_ALIGN_COUNT
} fb_text_align_t;

/* fb_text_style_t.wrap: what happens when a line is wider than the box.
   Nothing wraps without a box width. */
typedef enum {
    FB_TEXT_WRAP_NONE = 0,   /* lines end only at '\n' */
    FB_TEXT_WRAP_WORD,       /* break at the last space; a word wider than the box breaks between characters */
    FB_TEXT_WRAP_CHAR,       /* break before the character that does not fit */
    FB_TEXT_WRAP_COUNT
} fb_text_wrap_t;

/* What the shaper (fb_text_shape.c) yields for a piece of the string. */
typedef enum {
    FB_TEXT_ITEM_GLYPH = 0,  /* a font glyph */
    FB_TEXT_ITEM_SPACE,      /* the U+0020 glyph; also a word-wrap break point */
    FB_TEXT_ITEM_ICON,       /* an image from the style's icon set */
    FB_TEXT_ITEM_NEWLINE,    /* '\n': hard line break */
    FB_TEXT_ITEM_COLOR,      /* markup: the ink color changes */
    FB_TEXT_ITEM_SKIP,       /* control character, bad escape, or no glyph: advance only */
    FB_TEXT_ITEM_COUNT
} fb_text_item_kind_t;

/* How one glyph or image is drawn (fb_text_raster.c picks it from the bpp,
   the subpixel flag, the angle and the panel's stripe order). */
typedef enum {
    FB_GLYPH_MODE_MONO = 0,   /* 1 bpp: runs of set pixels become filled boxes */
    FB_GLYPH_MODE_AA,         /* 2/4 bpp: each pixel blended by its coverage */
    FB_GLYPH_MODE_SUBPIXEL,   /* 1 bpp subpixel data across the stripes (angle 0/180) */
    FB_GLYPH_MODE_COUNT
} fb_glyph_mode_t;

#ifdef __cplusplus
}
#endif

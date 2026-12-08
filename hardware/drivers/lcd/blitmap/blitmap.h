#pragma once
/* blitmap.h - the blitmap format: packed bitmap fonts and images.
 *
 * Written by desktop/blitmap.sh (fonts from TTF/OTF/BDF/PCF/PNG grids,
 * images from PNG/BMP). Drawn by fb_draw_text() / fb_draw_blitmap_image()
 * (hardware/drivers/lcd/fb/fb_text.h). Notes: blitmap_notes.md.
 *
 * Row format (fonts and images):
 *   - Every row starts on a byte. row_bytes = ceil(w * bpp / 8).
 *   - Pixels are packed LSB first: pixel x is bits [(x*bpp) % 8, +bpp) of
 *     byte (x*bpp) / 8. At 1 bpp, one byte is 8 pixels and bit (x & 7) is
 *     pixel x, the same order as the framebuffer clip mask (fb_draw.h), so a
 *     row can be shifted by (screen_x & 7) and ANDed with the mask bytes.
 *   - 0 is transparent. At 2 and 4 bpp the value is the coverage, and the
 *     maximum value is full color.
 *
 * Glyph placement: (x_off, y_off) is the top left of the glyph box relative
 * to the pen, where the pen y is the top of the line. The baseline is
 * `baseline` pixels below the line top. The next glyph starts `advance`
 * further along the text direction. The next line starts line_h lower.
 *
 * Codepoint lookup: ranges are sorted by first codepoint and do not
 * overlap. Range i maps [first, first + count) to glyph indices
 * [glyph, glyph + count). The tool puts the range that starts lowest
 * (ASCII for all fonts here) first, and blitmap_glyph_find() tests range 0
 * before the binary search, so ASCII is one compare and one add.
 */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"
#include "hardware/drivers/lcd/blitmap/enums_blitmap.h"

#ifdef __cplusplus
extern "C" {
#endif

/* blitmap_font_t.fallback when the font has no fallback glyph. */
#define BLITMAP_NO_GLYPH 0xFFFFu
/* Replacement for bytes that are not valid UTF-8. */
#define BLITMAP_CP_REPLACEMENT 0xFFFDu

typedef struct {
    uint32_t first;    /* first codepoint */
    uint16_t count;    /* codepoints in the range */
    uint16_t glyph;    /* glyph index of `first` */
} blitmap_range_t;

/* 8 bytes. */
typedef struct {
    uint32_t offset  : 24;   /* byte offset of row 0 in font->bitmap */
    uint32_t advance : 8;    /* pen advance (subpixels for SUBPIXEL fonts) */
    uint8_t  w;              /* box width (subpixels for SUBPIXEL fonts) */
    uint8_t  h;              /* box height */
    int8_t   x_off;          /* box left minus pen x */
    int8_t   y_off;          /* box top minus line top */
} blitmap_glyph_t;

typedef struct {
    uint8_t  version;        /* BLITMAP_FORMAT_VERSION */
    uint8_t  bpp;            /* blitmap_bpp_t */
    uint8_t  flags;          /* blitmap_flag_t bits */
    uint8_t  cell_w;         /* CELLS: box width and advance. Else: widest advance */
    uint8_t  cell_h;         /* CELLS: box height. Else: tallest box */
    uint8_t  line_h;         /* line top to next line top */
    uint8_t  baseline;       /* line top to baseline */
    uint8_t  reserved;       /* 0 */
    uint16_t glyph_count;
    uint16_t range_count;
    uint16_t fallback;       /* glyph for codepoints not in the font, or BLITMAP_NO_GLYPH */
    uint32_t bitmap_size;    /* bytes in bitmap */
    const blitmap_range_t* ranges;
    const blitmap_glyph_t* glyphs;   /* NULL with BLITMAP_FLAG_CELLS */
    const uint8_t* bitmap;
    const char* name;
} blitmap_font_t;

typedef struct {
    uint8_t  version;        /* BLITMAP_FORMAT_VERSION */
    uint8_t  bpp;            /* blitmap_bpp_t */
    uint8_t  flags;          /* BLITMAP_FLAG_SUBPIXEL or 0 */
    uint8_t  reserved;       /* 0 */
    uint16_t w, h;           /* w in subpixels with BLITMAP_FLAG_SUBPIXEL */
    uint16_t row_bytes;
    uint32_t bitmap_size;
    const uint8_t* bitmap;
    const char* name;
} blitmap_image_t;

/* Codepoint of icon 0 in the sets desktop/blitmap.sh icons writes: the
   start of the Unicode private use area (U+E000..U+F8FF), which no font
   here maps. */
#define BLITMAP_ICON_CP_FIRST 0xE000u
#define BLITMAP_ICON_CP_LAST  0xF8FFu

/* Icons drawn inline in text (fb_text.h, fb_text_style_t.icons).
   Codepoint first_cp + i draws icons[i]. The generated header has one
   string #define per icon (its UTF-8 bytes), so an icon goes into a string
   like any other character. */
typedef struct {
    uint32_t first_cp;                   /* BLITMAP_ICON_CP_FIRST from the tool */
    uint16_t count;                      /* icons in the set */
    const blitmap_image_t* const* icons; /* count images */
    const char* name;
} blitmap_icon_set_t;

/* A resolved glyph or image: what the renderer draws. */
typedef struct {
    const uint8_t* bits;     /* row 0 */
    uint16_t w, h;
    uint16_t row_bytes;
    int16_t  x_off, y_off;
    uint16_t advance;
    uint8_t  bpp;
    uint8_t  flags;
} blitmap_view_t;

/* Bytes per packed row of w pixels at bpp. */
static inline uint16_t blitmap_row_bytes(uint16_t w, uint8_t bpp)
{
    return (uint16_t)(((uint32_t)w * bpp + 7u) / 8u);
}

/* Pixel value at x of a packed row (0 .. (1 << bpp) - 1). */
static inline uint8_t blitmap_px(const uint8_t* row, uint16_t x, uint8_t bpp)
{
    const uint32_t bit = (uint32_t)x * bpp;
    return (uint8_t)((row[bit >> 3] >> (bit & 7u)) & ((1u << bpp) - 1u));
}

/* Checks version, bpp, flags, range order and that every glyph lies inside
   the bitmap. ESP_ERR_INVALID_ARG / ESP_ERR_INVALID_VERSION /
   ESP_ERR_INVALID_SIZE on failure (logged). Run once when a font is
   registered, not per draw. */
esp_err_t blitmap_font_check(const blitmap_font_t* font);
/* The constant-time part of blitmap_font_check (version, bpp, flags,
   pointers). The renderer runs this on every draw. */
esp_err_t blitmap_font_header_check(const blitmap_font_t* font);
esp_err_t blitmap_image_check(const blitmap_image_t* img);

/* Checks the set: count > 0, codepoints inside the private use area and
   every image (blitmap_image_check). Run once when a set is registered,
   not per draw. */
esp_err_t blitmap_icon_set_check(const blitmap_icon_set_t* set);

/* The icon for codepoint cp. ESP_ERR_NOT_FOUND when cp is outside the set
   (a NULL set has none). One compare, no search. */
esp_err_t blitmap_icon_find(const blitmap_icon_set_t* set, uint32_t cp, const blitmap_image_t** out);

/* Glyph index of codepoint cp. ESP_ERR_NOT_FOUND if the font has none
   (the caller decides about the fallback). */
esp_err_t blitmap_glyph_find(const blitmap_font_t* font, uint32_t cp, uint16_t* index);

/* The glyph at index. */
esp_err_t blitmap_glyph_view(const blitmap_font_t* font, uint16_t index, blitmap_view_t* out);

/* The image as a view (offsets 0, advance w). */
esp_err_t blitmap_image_view(const blitmap_image_t* img, blitmap_view_t* out);

/* Decodes one UTF-8 codepoint at *p (p < end) and moves *p past it.
   Invalid or truncated sequences give BLITMAP_CP_REPLACEMENT and consume
   one byte. */
uint32_t blitmap_utf8_next(const char** p, const char* end);

#ifdef __cplusplus
}
#endif

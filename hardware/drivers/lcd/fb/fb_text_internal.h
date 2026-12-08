#pragma once
/* fb_text_internal.h - shared between the text renderer's files. Not for
 * use outside hardware/drivers/lcd/fb.
 *
 *   fb_text_shape.c   string -> items (glyphs, spaces, icons, breaks, colors)
 *   fb_text_layout.c  items -> lines (wrap, line metrics), fb_text_layout()
 *   fb_text_raster.c  draw context, glyph modes, draw_view (pixels)
 *   fb_text.c         public calls (style, draw, measure, images)
 *
 * Layout and raster each walk the string once with the shaper; nothing
 * walks it again per line or per glyph, so a draw is O(bytes). */
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "fb_text.h"
#include "hardware/drivers/abstraction_layers/enums_subpixel.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Stripes per panel pixel. */
#define FB_TEXT_SUBPIXELS 3

static inline int fbt_floor_div(int a, int b)
{
    int q = a / b;
    if ((a % b) != 0 && ((a < 0) != (b < 0))) q--;
    return q;
}

static inline int fbt_floor_mod(int a, int b)
{
    const int m = a % b;
    return m < 0 ? m + b : m;
}

static inline int fbt_ceil_div(int a, int b)
{
    return -fbt_floor_div(-a, b);
}

// ===================================================================
// RASTER (fb_text_raster.c)
// ===================================================================

typedef struct {
    int x, y;                 /* origin */
    uint8_t angle, size;
    fb_text_axes_t ax;
    uint16_t color_host;
    uint16_t color_fb;
    fb_glyph_mode_t mode;
    subpixel_order_t order;   /* from the panel, via al_scr; read once per call */
    bool any;                 /* something was placed: the box below is valid */
    int bx0, by0, bx1, by1;   /* union of placed boxes, screen, inclusive */
} fbt_ctx_t;

/* Mode for data of bpp/flags at angle on a panel with stripe order. */
esp_err_t fbt_pick_mode(subpixel_order_t order, uint8_t angle, uint8_t bpp, uint8_t flags,
                        fb_glyph_mode_t* out);
/* 3 for FB_GLYPH_MODE_SUBPIXEL (font units are subpixels), else 1. */
int fbt_units_per_px(fb_glyph_mode_t mode);

void fbt_ctx_init(fbt_ctx_t* c, uint8_t angle, int x, int y, uint8_t size,
                  uint16_t color, subpixel_order_t order, fb_glyph_mode_t mode);
void fbt_ctx_set_color(fbt_ctx_t* c, uint16_t color);
/* Adds another context's drawn box to c (icons draw with their own mode). */
void fbt_ctx_merge(fbt_ctx_t* c, const fbt_ctx_t* other);
/* Marks the drawn box dirty. */
void fbt_ctx_finish(const fbt_ctx_t* c);

/* Draws a glyph or image with its box at text-space (gx, gy): gx in the
   context's units, gy in pixels at size 1. */
esp_err_t fbt_draw_view(fbt_ctx_t* c, const blitmap_view_t* v, int gx, int gy);
/* Fills the text-space rect [gx, gx + gw) x [gy, gy + gh) (units x pixels)
   with fb-order color fb_color, clipped. */
void fbt_fill_rect(fbt_ctx_t* c, int gx, int gy, int gw, int gh, uint16_t fb_color);

// ===================================================================
// SHAPER (fb_text_shape.c)
// ===================================================================

typedef struct {
    fb_text_item_kind_t kind;
    uint32_t start, end;     /* bytes of the string this item came from */
    int32_t  adv;            /* advance in line units; ICON: without the alignment pad (fbt_icon_pen) */
    int16_t  ascent;         /* baseline to top of the line it needs (GLYPH/SPACE: font, ICON: its height) */
    blitmap_view_t view;     /* GLYPH/SPACE/ICON. y_off is relative to the baseline */
    fb_glyph_mode_t icon_mode; /* ICON: mode the image draws in */
    uint16_t color;          /* COLOR: the new ink */
} fbt_item_t;

typedef struct {
    const blitmap_font_t* f;
    const blitmap_icon_set_t* icons;
    const char* base;        /* string start: item offsets are from here */
    const char* p;
    const char* end;
    bool markup;
    uint16_t reset_color;    /* FB_TXT_RESET goes back to this */
    fb_glyph_mode_t mode;    /* the line's (the font's) mode */
    subpixel_order_t order;
    uint8_t angle;
    uint8_t icon_gap;
} fbt_shaper_t;

/* Shaper over bytes [start, end) of str, for style st drawn in the font's
   mode on a panel with stripe order `order`. */
void fbt_shaper_init(fbt_shaper_t* sh, const fb_text_style_t* st, fb_glyph_mode_t mode,
                     subpixel_order_t order, const char* str, uint32_t start, uint32_t end);
/* Same, for a layout's string, style and mode. */
void fbt_shaper_init_layout(fbt_shaper_t* sh, const fb_text_layout_t* lay, uint32_t start, uint32_t end);
/* Next item: true with *it set; false at the end or on an error (*err). */
bool fbt_shaper_next(fbt_shaper_t* sh, fbt_item_t* it, esp_err_t* err);

/* Icons start on a whole pixel: the pen rounded up to units_per_px. */
static inline int32_t fbt_icon_pen(int32_t pen, int upp)
{
    return (int32_t)fbt_ceil_div((int)pen, upp) * upp;
}

// ===================================================================
// LAYOUT (fb_text_layout.c)
// ===================================================================

/* Left edge of line i in units (alignment). */
int32_t fbt_line_x(const fb_text_layout_t* lay, uint16_t i);

#ifdef __cplusplus
}
#endif

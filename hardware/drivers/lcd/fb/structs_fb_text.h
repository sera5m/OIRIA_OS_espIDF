#pragma once
/* structs_fb_text.h - text renderer types (fb_text.h): renderer config,
   text style, and the layout that fb_text_layout() fills.
   The stripe order for subpixel fonts is not here: it is a property of
   the panel, read from al_scr with screen_get_subpixel_order(). */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "enums_fb_draw.h"
#include "enums_fb_text.h"
#include "hardware/drivers/lcd/blitmap/blitmap.h"
#include "hardware/drivers/lcd/fonts/font_basic_types.h"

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

/* Lines one fb_text_layout_t holds. Text past this many lines is cut and
   the layout is marked truncated. 24 lines of the 8 px fonts fill the
   240 px screen 0.8 times over; one line record is 20 bytes, so the layout
   is about 0.5 KB on the caller's stack. */
#define FB_TEXT_MAX_LINES 24

/* How a string is drawn. Make one with fb_text_style() (C and C++) or
   FB_TEXT_STYLE_DEFAULT (C), then change fields. */
typedef struct {
    fontdata font;                    /* required */
    const blitmap_icon_set_t* icons;  /* NULL: no icons (default). Private use codepoints then go to the font */
    uint16_t color;                   /* ink, host RGB565 (default 0xFFFF white) */
    uint16_t bg_color;                /* with draw_bg (default 0x0000 black) */
    bool     draw_bg;                 /* fill each line's advance x height box with bg_color first (default false) */
    uint8_t  size;                    /* every font pixel becomes size x size pixels (default 1) */
    uint8_t  angle;                   /* fb_text_angle_t (default FB_TEXT_ANGLE_0) */
    uint8_t  align;                   /* fb_text_align_t (default FB_TEXT_ALIGN_LEFT) */
    uint8_t  wrap;                    /* fb_text_wrap_t, used with a box width (default FB_TEXT_WRAP_WORD) */
    int8_t   line_gap;                /* extra pixels between lines at size 1 (default 0) */
    uint8_t  icon_gap;                /* pixels after each icon at size 1 (default 1) */
    bool     markup;                  /* read the FB_TXT_* escapes (fb_text.h). Default false:
                                        plain strings are not commands (spec 0.1 #8). */
    uint8_t  decor;                   /* FB_FLAG_UNDERLINE | FB_FLAG_STRIKE. Bold/italic are not drawn. */
} fb_text_style_t;

#define FB_TEXT_STYLE_DEFAULT {          \
    { NULL, false },                     \
    NULL,                                \
    0xFFFFu,                             \
    0x0000u,                             \
    false,                               \
    1,                                   \
    FB_TEXT_ANGLE_0,                     \
    FB_TEXT_ALIGN_LEFT,                  \
    FB_TEXT_WRAP_WORD,                   \
    0,                                   \
    1,                                   \
    false,                               \
    0                                    \
}

/* One laid-out line. Horizontal values are font units: pixels, or
   subpixels when the layout's mode is FB_GLYPH_MODE_SUBPIXEL
   (units_per_px 3). Vertical values are pixels at size 1. */
typedef struct {
    uint32_t start, end;  /* byte range of the string on this line (a break space or '\n' is not in it) */
    int32_t  width;       /* advance of the line */
    int16_t  top;         /* line top below the first line's top */
    int16_t  ascent;      /* line top to baseline: the font's, or more for a tall icon */
    int16_t  height;      /* ascent + the font's descent */
    uint16_t color;       /* ink color at `start` (color spans carry over lines) */
} fb_text_line_t;

/* Output of fb_text_layout(), input of fb_text_draw_layout(). It points
   at the string, which has to stay unchanged until the draw. */
typedef struct {
    const char* str;
    size_t   len;
    fb_text_style_t style;
    uint8_t  mode;          /* fb_glyph_mode_t of the font at this angle on this panel */
    uint8_t  order;         /* subpixel_order_t the mode was picked for */
    uint8_t  units_per_px;  /* 3 in subpixel mode, else 1 */
    bool     truncated;     /* lines were cut: FB_TEXT_MAX_LINES or the box height */
    int32_t  box_w;         /* box width in units, 0 without a box */
    int32_t  width;         /* widest line, units */
    int      w_px, h_px;    /* size of the text block on screen along / across the text, at style.size */
    uint16_t n_lines;
    fb_text_line_t lines[FB_TEXT_MAX_LINES];
} fb_text_layout_t;

#ifdef __cplusplus
}
#endif

#pragma once
/* structs_vfont.h - vector font source data and build config (vfont.h).
 *
 * A vector font source is written by `desktop/blitmap.sh vector` from a
 * TTF/OTF: one SVG path per glyph, in font units, y down, origin at the
 * pen on the baseline. vfont_build() rasterizes it with nanosvg into a
 * normal blitmap font at a pixel size, once; drawing is then the blitmap
 * renderer (fb_text.h). */
#include <stdint.h>
#include <stddef.h>
#include "esp_heap_caps.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Version written by the tool into every vfont_src_t. */
#define VFONT_SRC_VERSION 1
/* vfont_src_t.fallback when the source has no fallback glyph. */
#define VFONT_NO_GLYPH 0xFFFFu

/* 16 bytes. */
typedef struct {
    uint32_t cp;            /* codepoint; the table is sorted by it */
    uint32_t path;          /* byte offset of the path data in vfont_src_t.paths */
    uint16_t path_len;      /* bytes of path data (0: no outline, e.g. space) */
    uint16_t advance;       /* pen advance, font units */
    int16_t  x_min, y_min;  /* outline control box, font units, y down from the baseline */
    int16_t  x_max, y_max;
} vfont_glyph_src_t;

typedef struct {
    uint8_t  version;       /* VFONT_SRC_VERSION */
    uint8_t  reserved[3];   /* 0 */
    uint16_t units_per_em;
    int16_t  ascender;      /* baseline to top of the line box, font units (> 0) */
    int16_t  descender;     /* baseline to bottom of the line box, font units (<= 0) */
    int16_t  line_gap;      /* extra space between lines, font units */
    uint16_t glyph_count;
    uint16_t fallback;      /* glyph index drawn for missing codepoints, or VFONT_NO_GLYPH */
    const vfont_glyph_src_t* glyphs;
    const char* paths;      /* SVG path data of every glyph, back to back (no separators) */
    const char* name;
} vfont_src_t;

/* What vfont_build() makes. */
typedef struct {
    uint16_t size_px;       /* em size in pixels: font units * size_px / units_per_em (default 32) */
    uint8_t  bpp;           /* blitmap_bpp_t of the result: 1, 2 or 4 (default 4, antialiased) */
    uint8_t  threshold;     /* 1 bpp: coverage 0..255 at or above this is ink (default 128) */
    const char* chars;      /* UTF-8 list of the characters to build; NULL builds every glyph (default NULL) */
    uint32_t alloc_caps;    /* heap_caps_malloc caps of the built font (default MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) */
} vfont_cfg_t;

/* Defaults: see the field comments. */
#define VFONT_CFG_DEFAULT { 32, 4, 128, NULL, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT }

#ifdef __cplusplus
}
#endif

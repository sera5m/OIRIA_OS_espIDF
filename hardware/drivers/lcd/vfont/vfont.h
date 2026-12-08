#pragma once
/* vfont.h - vector display fonts, rasterized once into blitmap fonts.
 *
 *   static vfont_t big;
 *   vfont_cfg_t cfg = VFONT_CFG_DEFAULT;
 *   cfg.size_px = 40;
 *   cfg.chars = "0123456789:";               // only what the screen needs
 *   if (vfont_build(&vf_display, &cfg, &big) == ESP_OK) {
 *       fb_text_style_t st = fb_text_style(vfont_fontdata(&big), 0xFFFF);
 *       fb_draw_text(10, 60, "12:34", &st);  // a blitmap blit every frame
 *   }
 *   vfont_free(&big);                         // when the screen goes away
 *
 * The source (vfont_src_t, structs_vfont.h) is SVG path data per glyph
 * written by `desktop/blitmap.sh vector`. vfont_build() parses and
 * rasterizes each selected glyph with nanosvg (components/nanosvg) and
 * packs the coverage into one heap block laid out as a blitmap font
 * (hardware/drivers/lcd/blitmap/blitmap.h). Nothing is rasterized at draw
 * time. Notes: vfont_notes.md. */
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "structs_vfont.h"
#include "hardware/drivers/lcd/blitmap/blitmap.h"
#include "hardware/drivers/lcd/fonts/font_basic_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A built font. `font` points into `mem`. vfont_fontdata() points at
   `font` itself, so keep the vfont_t where it is (static, or in a struct
   that does not move) while anything draws with it. */
typedef struct {
    blitmap_font_t font;
    void* mem;              /* ranges, glyph table and bitmap in one allocation */
    size_t mem_size;
} vfont_t;

/* Builds `out` from `src` at cfg->size_px (cfg NULL = VFONT_CFG_DEFAULT).
   Characters in cfg->chars that the source does not have are skipped (the
   built font's fallback, if built, draws for them). Errors:
   ESP_ERR_INVALID_ARG (NULL arguments, bad config, bad source),
   ESP_ERR_INVALID_VERSION, ESP_ERR_INVALID_SIZE (a glyph too large for
   the blitmap glyph fields at this size), ESP_ERR_NO_MEM,
   ESP_FAIL (nanosvg could not parse a glyph's path). On error `out` is
   left empty and nothing stays allocated. Takes milliseconds per glyph
   on the target: build at screen setup, not per frame. */
esp_err_t vfont_build(const vfont_src_t* src, const vfont_cfg_t* cfg, vfont_t* out);

/* Frees what vfont_build() allocated; `vf` is empty afterwards. NULL and
   an empty vfont_t are fine. */
void vfont_free(vfont_t* vf);

/* The handle the text calls take. Valid until vfont_free(). */
fontdata vfont_fontdata(const vfont_t* vf);

/* Index of codepoint cp in the source, or VFONT_NO_GLYPH. Binary search. */
uint16_t vfont_src_find(const vfont_src_t* src, uint32_t cp);

#ifdef __cplusplus
}
#endif

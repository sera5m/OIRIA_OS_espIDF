#pragma once
/*
 * structs_fb.h - config and shared types for the generic framebuffer layer.
 *
 * The framebuffer layer (fb_core, fb_draw) does not know which panel it
 * feeds. A panel driver receives dirty rectangles through fb_sink_fn and
 * sends them from the front buffer. See fb_notes.md.
 */
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Framebuffer size in pixels. One compile-time size for every panel: the
   window environment lays out for this size. A smaller panel crops (see the
   SSD1351 driver). */
#ifndef SCREEN_W
#define SCREEN_W 240
#endif
#ifndef SCREEN_H
#define SCREEN_H 280
#endif

/* Dirty tracking: one uint32_t per row. Each bit is one column band of
   FB_DIRTY_BAND_PX pixels, so a row with 32 bands covers up to
   32 * FB_DIRTY_BAND_PX columns. 240 / 32 rounded up = 8 px per band. */
#define FB_DIRTY_BANDS     32
#define FB_DIRTY_BAND_PX   ((SCREEN_W + FB_DIRTY_BANDS - 1) / FB_DIRTY_BANDS)

/* Worst case: every row is its own run. */
#define FB_MAX_RUNS        SCREEN_H

/* One dirty rectangle, inclusive on both ends, in framebuffer coordinates. */
typedef struct {
    uint16_t x0;
    uint16_t y0;
    uint16_t x1;
    uint16_t y1;
} fb_run_t;

/* Panel send function. Called with the push token held: `front` is stable
   for the whole call and nothing else touches the panel bus through this
   layer. `runs` are sorted top to bottom and do not overlap. */
typedef esp_err_t (*fb_sink_fn)(const uint16_t* front, const fb_run_t* runs, uint16_t n_runs);

typedef struct {
    /* Byte alignment of both buffers. 16 B keeps every row start (480 B) on
       a 16 B boundary, which the 128-bit PIE loads on the S3 need. */
    size_t     buffer_align;
    /* Two consecutive dirty rows join one run when the union rectangle wastes
       at most this many pixels. 64 px is about the time of one
       CASET/RASET/RAMWR set (6 short polled transactions) at 40 MHz. */
    uint16_t   run_merge_slack_px;
    /* fb_present() waits this long for the previous push. A full 240x280
       push at 40 MHz takes about 27 ms, so 1000 ms means the push task is
       stuck or was never started. */
    uint32_t   present_wait_ms;
} fb_cfg_t;

/* Defaults. fb_core.c defines it; values are documented above. */
extern const fb_cfg_t fb_cfg_default;

#ifdef __cplusplus
}
#endif

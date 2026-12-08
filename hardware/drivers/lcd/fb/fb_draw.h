#pragma once
/*
 * fb_draw.h - generic drawing primitives on the back buffer (`framebuffer`).
 * No panel code. Include this (not a panel driver header) to draw.
 *
 * Color contract (one rule for everything in this file):
 *   - Every color argument and every fb_draw_bitmap() pixel is host-order
 *     RGB565 (0xF800 is red).
 *   - The framebuffer stores pixels in "framebuffer order", which the active
 *     panel picks (lcd_color.h). fb_* functions convert with lcd_color().
 *   - Code that writes `framebuffer` directly must convert the same way
 *     (lcd_color() per pixel, or lcd_swap_buffer() on a whole buffer) and
 *     then call fb_mark_rect_dirty() for what it wrote.
 *
 * Every primitive clips to the screen and to the current clip region (see
 * fb_clip_set below), does nothing if the framebuffer is not allocated, and
 * marks its bounding box, cut to the clip box, dirty.
 */
#include <stdint.h>
#include <stdbool.h>
#include "fb_core.h"
#include "lcd_color.h"
#include "enums_fb_draw.h"
#include "hardware/drivers/lcd/fonts/font_basic_types.h"

#ifdef __cplusplus
extern "C" {
#endif

// --------------------- CLIP REGION ---------------------
/* Bytes per row of a clip mask: one bit per pixel. */
#define FB_CLIP_MASK_STRIDE ((SCREEN_W + 7) / 8)
/* Pixels per clip mask byte. */
#define FB_CLIP_MASK_BITS   8

/* Where the fb_* primitives (and the blits and text writers that call
   fb_clip_test / fb_clip_next_run) may write.
   - x0..x1, y0..y1: inclusive box. fb_clip_set cuts it to the screen.
   - mask: NULL means every pixel of the box. Otherwise SCREEN_H rows of
     FB_CLIP_MASK_STRIDE bytes; pixel x of row y may be written when bit
     (x & 7) of byte mask[y * FB_CLIP_MASK_STRIDE + (x >> 3)] is set. Only
     the bytes inside the box are read. The mask must stay valid until the
     clip is reset or replaced.
   The clip is state of the drawing task: the window manager sets it around
   each window it paints and resets it after. Default: the whole screen. */
typedef struct {
    int16_t x0, y0, x1, y1;
    const uint8_t* mask;
} fb_clip_t;

/* ESP_ERR_INVALID_ARG for NULL. A box that misses the screen is accepted
   and makes every draw a no-op until the next set or reset. */
esp_err_t fb_clip_set(const fb_clip_t* clip);
void      fb_clip_reset(void);
fb_clip_t fb_clip_get(void);
/* True if pixel (x, y) may be written. */
bool      fb_clip_test(int x, int y);
/* First writable pixel of row y in x..x1, or x1 + 1 when there is none.
   On a hit, *run_end is the last pixel of that writable run (<= x1). */
int       fb_clip_next_run(int y, int x, int x1, int* run_end);
/* Mark x0..x1, y0..y1 dirty, cut to the clip box. For code that writes
   `framebuffer` directly under a clip. */
void      fb_clip_mark_dirty(int x0, int y0, int x1, int y1);

/* Called once per rectangle by fb_clip_for_each_rect. Inclusive. */
typedef esp_err_t (*fb_clip_rect_fn)(int x0, int y0, int x1, int y1, void* ctx);
/* Split the clip region inside (x0..x1, y0..y1) into rectangles: each row's writable runs,
   with consecutive rows that have the same runs merged. For painters that
   take a rect, not a clip (the background). Stops at, and returns, the
   first error from fn. */
esp_err_t fb_clip_for_each_rect(int x0, int y0, int x1, int y1,
                                fb_clip_rect_fn fn, void* ctx);

/* Fills the clip region (the whole screen when no clip is set). */
void fb_clear(uint16_t color);

/* Border and fill are placed on the rect as given, then clipped, so a rect
   that is partly off screen keeps its border where it is (off screen). */
void fb_rect(bool isfilled, uint16_t borderThickness,
             int x, int y, int w, int h,
             uint16_t color, uint16_t secondarycolor);

/* Dashed border: colorA / colorB alternate every segment_len pixels. */
void fb_rect_border(bool isfilled, uint16_t borderThickness,
                    int x, int y, int w, int h,
                    uint16_t colorA, uint16_t colorB, uint8_t segment_len);

void fb_line(int x0, int y0, int x1, int y1, uint16_t color);

/* mode: plain = filled with fillColor, border_only = outline in borderColor,
   plainAndBorder = both. Other patterns log an error and draw nothing. */
void fb_circle(int cx, int cy, int r,
               shapefillpattern mode,
               uint16_t fillColor, uint16_t borderColor);

void fb_triangle(int x0, int y0, int x1, int y1, int x2, int y2,
                 shapefillpattern mode,
                 uint16_t fillColor, uint16_t borderColor);

/* Regular polygon, `sides` >= 3, inscribed in radius r, first vertex
   straight up from the center. */
void fb_ngon(int cx, int cy, int r, uint8_t sides,
             shapefillpattern mode,
             uint16_t fillColor, uint16_t borderColor);

/* bitmap: w*h host-order RGB565 pixels, row-major. */
void fb_draw_bitmap(int dst_x, int dst_y, int w, int h, const uint16_t* bitmap);

// --------------------- TEXT ---------------------
void fb_draw_text(uint8_t angle, int x, int y, const char* str,
                  uint16_t color, uint8_t size,
                  uint8_t transparency, bool drawblocksforbackground,
                  uint16_t blockBackground_color,
                  uint16_t maxTLenBeforeAutoWrapToNextLine,
                  fontdata fdat);

/* Text geometry shared with fb_draw_ptext (C++). The glyph column advances
   by (ax, ay) and the glyph row by (ux, uy). */
typedef struct {
    int ax, ay;
    int ux, uy;
} fb_text_axes_t;

fb_text_axes_t fb_text_axes(uint8_t angle);

/* Inclusive bounding box of `nchars` characters drawn by fb_draw_text with
   these arguments. Returns false when there is nothing to draw. */
bool fb_text_aabb(uint8_t angle, int x, int y, int nchars,
                  fontcharsize fcs, uint8_t size,
                  int* x0, int* y0, int* x1, int* y1);

#ifdef __cplusplus
}
#endif

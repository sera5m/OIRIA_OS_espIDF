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
 * Every primitive clips to the screen, does nothing if the framebuffer is not
 * allocated, and marks exactly its bounding box dirty.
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

void fb_clear(uint16_t color);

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

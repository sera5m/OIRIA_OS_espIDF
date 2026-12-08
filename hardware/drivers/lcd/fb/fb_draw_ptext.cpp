
// fb_draw_ptext.cpp (was the st7789v2 C++ add-on)
#include "esp_log.h"
#include <string.h>
#include <math.h>               // ← added for sqrtf, cosf, sinf
#include <algorithm>            // std::fill (background blocks)

#include <stdint.h>
#include <stdbool.h>

#include "../../psram_std/psram_std.hpp" //my custom work for psram stdd things
#include "hardware/drivers/lcd/fb/fb_core.h"
#include "hardware/drivers/lcd/fb/fb_draw.h"
#include "hardware/drivers/lcd/fb/fb_draw_ptext.hpp"
/*
//PSRAMSTRING variant 
void fb_draw_ptext(
    uint8_t angle,
    int x, int y,
    const stdpsram::String& str,
    uint16_t color,
    uint8_t size,
    const uint8_t* font,
    uint8_t transparency,
    bool drawblocksforbackground,
    uint16_t blockBackground_color,
    uint16_t maxTLenBeforeAutoWrapToNextLine,
    struct fontcharsize fdat.fcs
) {

    int ax=1, ay=0;
    int ux=0, uy=1;

    switch (angle & 0x1F) {
        case 0:  ax=1; ay=0;  ux=0;  uy=1;  break;
        case 4:  ax=0; ay=1;  ux=-1; uy=0;  break;
        case 8:  ax=-1;ay=0;  ux=0;  uy=-1; break;
        case 12: ax=0; ay=-1; ux=1;  uy=0;  break;
        default: ax=1; ay=0;  ux=0;  uy=1;  break;
    }

    int cursor = 0;

    for (size_t i = 0; i < str.length(); i++) {

        char c = str[i];

        if (c < ' ' || c > '~') {
            cursor++;
            continue;
        }

        const uint8_t* glyph =
            &font[(c - ' ') * fdat.fcs.x];

        for (int col = 0; col < fdat.fcs.x; col++) {

            uint8_t bits = glyph[col];

            int row = 0;

            while (row < fdat.fcs.y) {

                if (!(bits & (1 << row))) {
                    row++;
                    continue;
                }

                int start = row;

                while (row < fdat.fcs.y && (bits & (1 << row)))
                    row++;

                int end = row - 1;

                int span_len = (end - start + 1) * size;

                int gx = (cursor * fdat.fcs.x + col) * size;
                int gy = start * size;

                int px = x + gx * ax + gy * ux;
                int py = y + gx * ay + gy * uy;

                for (int s = 0; s < span_len; s++) {
                    for (int t = 0; t < size; t++) {

                        int sx = px + s * ux + t * ax;
                        int sy = py + s * uy + t * ay;

                        if (sx >= 0 && sx < SCREEN_W &&
                            sy >= 0 && sy < SCREEN_H)
                            framebuffer[sy * SCREEN_W + sx] = color;
                    }
                }
            }
        }

        cursor++;
    }
}*/

void fb_draw_ptext(
    uint8_t angle,
    int x, int y,
    const stdpsram::String& str,
    uint16_t color,
    uint8_t size,
   // const uint8_t* font,
    uint8_t transparency,
    bool drawblocksforbackground,
    uint16_t blockBackground_color,
    uint16_t maxTLenBeforeAutoWrapToNextLine,
    fontdata fdat
    ) {
    (void)transparency; (void)maxTLenBeforeAutoWrapToNextLine;
    if (!framebuffer || !fdat.fontRef) return;
    color = lcd_color(color);
    blockBackground_color = lcd_color(blockBackground_color);

    const fb_text_axes_t axes = fb_text_axes(angle);
    const int ax = axes.ax, ay = axes.ay, ux = axes.ux, uy = axes.uy;
    const int nchars = (int)str.length();

    int cursor = 0;

    // First pass: Draw background blocks if requested
    if (drawblocksforbackground) {
        for (size_t i = 0; i < str.length(); i++) {
            char c = str[i];
            
            if (c < ' ' || c > '~') {
                cursor++;
                continue;
            }
            
            // Block of one glyph cell, rotated: the exact box from fb_text_aabb
            // (the old corner math reached one pixel past the cell on two sides).
            int min_x, min_y, max_x, max_y;
            if (!fb_text_aabb(angle,
                              x + cursor * fdat.fcs.x * size * ax,
                              y + cursor * fdat.fcs.x * size * ay,
                              1, fdat.fcs, size, &min_x, &min_y, &max_x, &max_y)) {
                cursor++;
                continue;
            }
            // Clipped to the screen and the current clip region (fb_clip_set).
            for (int py = min_y; py <= max_y; py++) {
                int e = 0;
                for (int s = fb_clip_next_run(py, min_x, max_x, &e); s <= max_x;
                     s = fb_clip_next_run(py, e + 1, max_x, &e)) {
                    std::fill(framebuffer + (size_t)py * SCREEN_W + s,
                              framebuffer + (size_t)py * SCREEN_W + e + 1,
                              blockBackground_color);
                    if (e >= max_x) break;
                }
            }
            
            cursor++;
        }
    }

    // Second pass: Draw text (your existing code, reset cursor)
    cursor = 0;
    for (size_t i = 0; i < str.length(); i++) {

        char c = str[i];

        if (c < ' ' || c > '~') {
            cursor++;
            continue;
        }

        const uint8_t* glyph =
            &fdat.fontRef[(c - ' ') * fdat.fcs.x];

        for (int col = 0; col < fdat.fcs.x; col++) {

            uint8_t bits = glyph[col];

            int row = 0;

            while (row < fdat.fcs.y) {

                if (!(bits & (1 << row))) {
                    row++;
                    continue;
                }

                int start = row;

                while (row < fdat.fcs.y && (bits & (1 << row)))
                    row++;

                int end = row - 1;

                int span_len = (end - start + 1) * size;

                int gx = (cursor * fdat.fcs.x + col) * size;
                int gy = start * size;

                int px = x + gx * ax + gy * ux;
                int py = y + gx * ay + gy * uy;

                for (int s = 0; s < span_len; s++) {
                    for (int t = 0; t < size; t++) {

                        int sx = px + s * ux + t * ax;
                        int sy = py + s * uy + t * ay;

                        if (fb_clip_test(sx, sy))
                            framebuffer[sy * SCREEN_W + sx] = color;
                    }
                }
            }
        }

        cursor++;
    }

    int x0, y0, x1, y1;
    if (fb_text_aabb(angle, x, y, nchars, fdat.fcs, size, &x0, &y0, &x1, &y1))
        fb_clip_mark_dirty(x0, y0, x1, y1);
}

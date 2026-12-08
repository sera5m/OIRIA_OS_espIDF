
// fb_draw_ptext.cpp (was the st7789v2 C++ add-on)
#include "esp_log.h"
#include <string.h>
#include <math.h>               // ← added for sqrtf, cosf, sinf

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

/* The renderer is fb_draw_text_n (fb_text.c); this passes the string's
   bytes and length. The two-pass glyph loop that was here (background
   blocks, then column-by-column glyph bits) is replaced by the blitmap
   renderer, which does the same two passes. */
esp_err_t fb_draw_ptext(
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
    return fb_draw_text_n(angle, x, y, str.data(), str.length(), color, size,
                          drawblocksforbackground, blockBackground_color, fdat);
}

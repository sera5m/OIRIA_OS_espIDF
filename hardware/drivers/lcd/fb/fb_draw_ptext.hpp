
// fb_draw_ptext.hpp (was the st7789v2 C++ add-on header)
// fb_draw_text for stdpsram::String. Same color contract and dirty marking
// as fb_draw.h; returns what fb_draw_text_n returns (fb_text.h). The style
// (font, color, size, angle, background, markup, icons) is fb_text_style_t;
// make one with fb_text_style(font, color).
#pragma once

#include "hardware/drivers/lcd/fb/fb_draw.h"  // core C driver (now the generic fb drawing layer)
#include "hardware/drivers/psram_std/psram_std.hpp"   // safe here (C++ only)

#ifdef __cplusplus

esp_err_t fb_draw_ptext(
    int x, int y,
    const stdpsram::String& str,
    const fb_text_style_t* style
    );

/* Same in a box w x h (fb_draw_text_box): wraps and aligns per style. */
esp_err_t fb_draw_ptext_box(
    int x, int y, int w, int h,
    const stdpsram::String& str,
    const fb_text_style_t* style
    );

#endif
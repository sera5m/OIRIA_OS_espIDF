
// fb_draw_ptext.hpp (was the st7789v2 C++ add-on header)
// fb_draw_text for stdpsram::String. Same color contract and dirty marking
// as fb_draw.h; returns what fb_draw_text_n returns (fb_text.h).
#pragma once

#include "hardware/drivers/lcd/fb/fb_draw.h"  // core C driver (now the generic fb drawing layer)
#include "hardware/drivers/psram_std/psram_std.hpp"   // safe here (C++ only)

#ifdef __cplusplus

esp_err_t fb_draw_ptext(
    uint8_t angle,
    int x, int y,
    const stdpsram::String& str,
    uint16_t color,
    uint8_t size,
    uint8_t transparency,
    bool drawblocksforbackground,
    uint16_t blockBackground_color,
    uint16_t maxTLenBeforeAutoWrapToNextLine,
    fontdata fdat
    );

#endif
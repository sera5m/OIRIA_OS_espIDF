#pragma once
#include <stdint.h>
#include "hardware/drivers/lcd/fonts/font_basic_types.h"
/* font_digits_8x8 (font_digits.c) is the source table of the blitmap font;
   it is not in the build. Use ft_digits_8x8. */
extern const uint8_t font_digits_8x8[];
#include "hardware/drivers/lcd/fonts/blitmaps/bm_digits_8x8.h"

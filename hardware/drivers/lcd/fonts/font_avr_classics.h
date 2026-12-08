/*
 * SSD1306xLED - Drivers for SSD1306 controlled dot matrix OLED/PLED 128x64 displays
 *
 * @created: 2014-08-12
 * @author: Neven Boyanov
 *
 * Source code available at: https://bitbucket.org/tinusaur/ssd1306xled
 *
 */

// ----------------------------------------------------------------------------
#ifndef FONT_AVR_CLASSICS_H_
#define FONT_AVR_CLASSICS_H_


// ----------------------------------------------------------------------------

/* Standard ASCII 6x8 font */
#include <math.h>
#include "font_basic_types.h"
/* The tables in font_avr_classics.c are the source data of the blitmap
   fonts and are not in the build. Draw with ft_AVR_classic_6x8 and
   ft_avr_classic_8x16 (blitmaps/, made with desktop/blitmap.sh). */
extern const uint8_t avrclassic_font6x8[];
extern const uint8_t avrclassic_font8x16[];
#include "hardware/drivers/lcd/fonts/blitmaps/bm_avr_classic_6x8.h"
#include "hardware/drivers/lcd/fonts/blitmaps/bm_avr_classic_8x16.h"
// ----------------------------------------------------------------------------
#endif
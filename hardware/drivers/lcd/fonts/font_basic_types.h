#pragma once
#include <stdint.h>
//#include <math.h>
#include <stdbool.h>
#include "hardware/drivers/lcd/blitmap/blitmap.h"

typedef struct{
    uint16_t x;
    uint16_t y;
} fontcharsize;

extern const fontcharsize font6x8;

/* The handle the text calls take (fb_draw_text, fb_draw_ptext, ui_font).
   The glyphs are a blitmap font (blitmap.h); the cell size, line height and
   advances are read from it (fb_font_cell_w / fb_font_line_h / fb_text_width
   in fb_text.h). Fonts are made with desktop/blitmap.sh, which also writes
   the ft_* handle next to each font. */
typedef struct {
   const blitmap_font_t* bm;
    bool useExactColors; //if disabled, uses black and white. if NOT, use normal font coloration. 
    //bool should only be enabled if you need a multicolor font or something wacky
} fontdata;
//very nice collection of the data. 4/13/2026

//
/* Defined in fonts/blitmaps/bm_avr_classic_6x8.c (converted from the AVR
   classic 6x8 table in font_avr_classics.c). C linkage, like the
   declaration in the generated header. */
#ifdef __cplusplus
extern "C" {
#endif
extern const fontdata ft_AVR_classic_6x8;
#ifdef __cplusplus
}
#endif
//end h

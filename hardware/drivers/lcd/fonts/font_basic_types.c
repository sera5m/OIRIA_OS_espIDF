#include "hardware/drivers/lcd/fonts/font_basic_types.h"

const fontcharsize font6x8 = {6, 8};

/* ft_AVR_classic_6x8 is now generated next to the font
   (fonts/blitmaps/bm_avr_classic_6x8.c, desktop/blitmap.sh). It was:

const fontdata ft_AVR_classic_6x8 = {
    avrclassic_font6x8,
    {6, 8}, //typing the reference doesn't work for some fucking reason
    false //normal
};
   (the {6, 8} cell size is now in the font itself) */

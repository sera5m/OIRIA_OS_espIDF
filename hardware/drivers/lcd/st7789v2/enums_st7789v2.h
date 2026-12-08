#pragma once
/* Pixel byte order on the SPI wire vs. in the framebuffer. */
typedef enum {
    /* Panel default (RAMCTRL ENDIAN=0, high byte first). The framebuffer
       stores byte-swapped RGB565 (lcd_byteswap = true); fb_draw swaps at
       draw time via lcd_color(). */
    ST7789V2_BYTE_ORDER_BIG_ENDIAN = 0,
    /* RAMCTRL ENDIAN=1: the panel takes the low byte first, so the
       little-endian host order goes out unchanged (lcd_byteswap = false).
       Untested on hardware, see ashtodo.md. */
    ST7789V2_BYTE_ORDER_LITTLE_ENDIAN,
    ST7789V2_BYTE_ORDER_COUNT
} st7789v2_byte_order_t;

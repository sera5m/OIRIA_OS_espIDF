#pragma once
/* lcd_color.h - host order <-> framebuffer order for RGB565.
   Generic (moved from the st7789v2 folder). The active panel sets the order
   when it is selected (al_scr -> driver select()): the framebuffer stores the
   panel's wire order when lcd_byteswap is true, host order when false.
   Contract: see fb_draw.h. */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// ST7789 wants the high byte of RGB565 first on the wire.
// ESP32 is little-endian, so a raw uint16_t comes out swapped.
// Set this true for panels that need the swap (ST7789 default).
// Panels that take host order (the CRT driver, or the ST7789V2 with
// RAMCTRL little-endian) turn it off.
extern bool lcd_byteswap;

// One instruction on Xtensa. Call this on any host-order color
// before it is written into the framebuffer.
static inline uint16_t lcd_color(uint16_t c)
{
    return lcd_byteswap ? __builtin_bswap16(c) : c;
}

void lcd_set_byteswap(bool on);

// Bulk invert a buffer that is already in the wrong order.
// Uses the same single-instruction swap. n is the pixel count.
// Converts a host-order buffer to framebuffer order (no-op when
// lcd_byteswap is false). The swap is its own inverse, so the same call
// converts framebuffer order back to host order.
void lcd_swap_buffer(uint16_t* buf, size_t n);

#ifdef __cplusplus
}
#endif

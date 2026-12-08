#pragma once
#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "enums_st7789v2.h"
#include "hardware/drivers/abstraction_layers/enums_subpixel.h"

typedef struct {
    spi_host_device_t host;
    gpio_num_t pin_mosi, pin_sclk, pin_cs, pin_dc, pin_rst, pin_bl;
    uint32_t spi_clock_hz;            /* in-spec clock, used when allow_overclock is false */
    uint32_t spi_overclock_hz;        /* used when allow_overclock is true (above the datasheet limit) */
    bool     allow_overclock;         /* false: spi_clock_hz. true: spi_overclock_hz.
                                         Set through al_scr: screen_set_config(). */
    uint8_t  spi_mode;
    uint16_t x_offset, y_offset;      /* panel GRAM offset of framebuffer (0,0) */
    size_t   staging_bytes;           /* per internal DMA staging buffer */
    uint8_t  staging_count;
    st7789v2_byte_order_t byte_order;
    uint8_t  madctl;
    /* Physical order of the R, G, B stripes inside one pixel, left to right
       along framebuffer x, for subpixel text. Read through al_scr:
       screen_get_subpixel_order(). Default SUBPIXEL_ORDER_RGB: unverified,
       MADCTL 0x00 only sets the RGB order in memory, not on the glass.
       SUBPIXEL_ORDER_NONE: subpixel fonts draw one full pixel per subpixel.
       See ashtodo.md (subpixel test pattern). */
    subpixel_order_t subpixel_order;
    uint16_t reset_low_ms, reset_wait_ms, swreset_wait_ms, slpout_wait_ms,
             invon_wait_ms, dispon_wait_ms;
    uint16_t clear_color;             /* GRAM fill before DISPON, as stored (black = 0) */
} st7789v2_cfg_t;

/* Defaults: st7789v2.c (each field commented there). */
extern const st7789v2_cfg_t st7789v2_cfg_default;

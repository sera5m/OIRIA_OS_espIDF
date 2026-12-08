#pragma once
#include <stddef.h>
#include <stdint.h>
#include "driver/gpio.h"
#include "driver/spi_master.h"

typedef struct {
    spi_host_device_t host;
    gpio_num_t pin_mosi, pin_sclk, pin_cs, pin_dc, pin_rst;
    uint32_t spi_clock_hz;
    uint8_t  spi_mode;
    size_t   staging_bytes;
    uint8_t  staging_count;
    uint16_t reset_low_ms, reset_wait_ms, dispon_wait_ms;
    uint16_t clear_color;
} ssd1351_cfg_t;

/* Defaults: ssd1351Driver.c (each field commented there). */
extern const ssd1351_cfg_t ssd1351_cfg_default;

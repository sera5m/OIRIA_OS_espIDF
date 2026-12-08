#pragma once
/*
 * lcd_spi_io.h - SPI transport for 4-wire (DC pin) display panels.
 *
 * Shared by st7789v2 and ssd1351. Same scheme as IDF esp_lcd_panel_io_spi:
 *  - commands and short parameters go out as polled transactions,
 *  - pixel data is gathered from the framebuffer (PSRAM, not DMA capable)
 *    into internal MALLOC_CAP_DMA staging buffers and queued, so the copy
 *    of chunk n+1 overlaps the wire time of chunk n,
 *  - the bus is held (spi_device_acquire_bus) for a whole begin/end block,
 *    so CS can stay low across command, parameters and data.
 * Before any polled command, queued data is drained (IDF does not allow a
 * polled transaction while queued ones are in flight on the same device).
 *
 * Single owner: one io instance is used by one task at a time (the fb push
 * task). Nothing here allocates after lcd_spi_io_open().
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Array bound for staging buffers. The config picks how many are used. */
#define LCD_SPI_IO_MAX_STAGING 4

typedef struct {
    spi_host_device_t host;
    gpio_num_t pin_mosi;
    gpio_num_t pin_sclk;
    gpio_num_t pin_cs;
    gpio_num_t pin_dc;
    uint32_t   clock_hz;        /* requested; the driver picks the nearest at or below */
    uint8_t    spi_mode;        /* CPOL/CPHA */
    size_t     staging_bytes;   /* bytes per staging buffer = max bytes per queued transaction */
    uint8_t    staging_count;   /* 2 = ping-pong; 1 works but cannot overlap copy and wire */
    bool       init_bus;        /* true: open/close also initialize/free the SPI bus */
} lcd_spi_io_cfg_t;

typedef struct {
    lcd_spi_io_cfg_t    cfg;
    spi_device_handle_t dev;
    uint8_t*            staging[LCD_SPI_IO_MAX_STAGING];
    spi_transaction_t   trans[LCD_SPI_IO_MAX_STAGING];
    uint8_t             inflight;   /* queued, result not collected */
    uint8_t             next;       /* staging slot to fill next */
    bool                bus_held;
    bool                bus_owned;  /* this io initialized the bus */
    bool                open;
} lcd_spi_io_t;

/* Initialize the bus (if cfg->init_bus), add the device, allocate staging.
   Calling it on an open io returns ESP_OK and changes nothing. */
esp_err_t lcd_spi_io_open(lcd_spi_io_t* io, const lcd_spi_io_cfg_t* cfg);
/* Drain, remove the device, free staging, free the bus if this io owns it. */
esp_err_t lcd_spi_io_close(lcd_spi_io_t* io);

/* Hold the bus for a block of commands and data. */
esp_err_t lcd_spi_io_begin(lcd_spi_io_t* io);
/* Wait for queued data, release CS and the bus. */
esp_err_t lcd_spi_io_end(lcd_spi_io_t* io);

/* Polled command byte with optional parameters. keep_cs: leave CS low after
   the last byte (pixel data follows). Needs begin(). */
esp_err_t lcd_spi_io_cmd(lcd_spi_io_t* io, uint8_t cmd,
                         const uint8_t* params, size_t n_params, bool keep_cs);

/* Stream rect x0..x1, y0..y1 (inclusive) of a 16bpp image with row stride
   `stride_px`, as stored (no byte swap here). Sent after a write-memory
   command issued with keep_cs. Needs begin(). Returns once the last chunk
   is queued; end() or the next cmd waits for it. */
esp_err_t lcd_spi_io_stream_rect(lcd_spi_io_t* io, const uint16_t* src, size_t stride_px,
                                 int x0, int y0, int x1, int y1);

/* Stream `n_px` copies of one pixel value (as stored), e.g. GRAM clear. */
esp_err_t lcd_spi_io_stream_fill(lcd_spi_io_t* io, uint16_t px, size_t n_px);

/* Change the requested clock. While open, the device is removed and added
   again with the new clock (bus and staging kept). Returns
   ESP_ERR_INVALID_STATE if not open or while a begin/end block holds the bus. */
esp_err_t lcd_spi_io_set_clock(lcd_spi_io_t* io, uint32_t clock_hz);
/* Actual SPI clock after the driver's divider choice, in Hz (0 if not open). */
uint32_t lcd_spi_io_actual_hz(const lcd_spi_io_t* io);

#ifdef __cplusplus
}
#endif

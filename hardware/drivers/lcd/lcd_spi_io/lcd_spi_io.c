/*
 * lcd_spi_io.c - see lcd_spi_io.h. Notes: lcd_spi_io_notes.md
 */
#include "lcd_spi_io.h"

#include <string.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"

static const char* TAG = "lcd_spi_io";

/* Polled transactions of up to this many bytes use the inline TXDATA field
   (4 bytes in spi_transaction_t), which needs no DMA-capable buffer. */
#define LCD_SPI_IO_TXDATA_BYTES 4
/* Staging alignment. Internal DMA on the S3 needs 4; 16 also suits cache
   lines and PIE loads in the gather memcpy. */
#define LCD_SPI_IO_STAGING_ALIGN 16
#define LCD_SPI_IO_BITS_PER_BYTE 8
#define LCD_SPI_IO_DC_CMD  0
#define LCD_SPI_IO_DC_DATA 1

static esp_err_t collect_one(lcd_spi_io_t* io)
{
    spi_transaction_t* done = NULL;
    esp_err_t err = spi_device_get_trans_result(io->dev, &done, portMAX_DELAY);
    if (err != ESP_OK) return err;
    io->inflight--;
    return ESP_OK;
}

static esp_err_t drain(lcd_spi_io_t* io)
{
    esp_err_t first = ESP_OK;
    while (io->inflight > 0) {
        esp_err_t err = collect_one(io);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "get_trans_result: %s", esp_err_to_name(err));
            if (first == ESP_OK) first = err;
            io->inflight = 0;   /* driver state is unknown; do not spin */
        }
    }
    return first;
}

/* Add the SPI device with io->cfg (clock included). */
static esp_err_t add_device(lcd_spi_io_t* io)
{
    const lcd_spi_io_cfg_t* cfg = &io->cfg;
    spi_device_interface_config_t devcfg = {
        .mode = cfg->spi_mode,
        .clock_speed_hz = (int)cfg->clock_hz,
        .spics_io_num = cfg->pin_cs,
        .queue_size = cfg->staging_count,
        .flags = SPI_DEVICE_HALFDUPLEX | SPI_DEVICE_NO_DUMMY,
    };
    esp_err_t err = spi_bus_add_device(cfg->host, &devcfg, &io->dev);
    if (err != ESP_OK) ESP_LOGE(TAG, "spi_bus_add_device: %s", esp_err_to_name(err));
    return err;
}

esp_err_t lcd_spi_io_open(lcd_spi_io_t* io, const lcd_spi_io_cfg_t* cfg)
{
    if (!io || !cfg) return ESP_ERR_INVALID_ARG;
    if (io->open) return ESP_OK;
    if (cfg->staging_count == 0 || cfg->staging_count > LCD_SPI_IO_MAX_STAGING ||
        cfg->staging_bytes < sizeof(uint16_t) || (cfg->staging_bytes & 1u)) {
        ESP_LOGE(TAG, "bad staging config: %u x %u bytes",
                 (unsigned)cfg->staging_count, (unsigned)cfg->staging_bytes);
        return ESP_ERR_INVALID_ARG;
    }

    memset(io, 0, sizeof(*io));
    io->cfg = *cfg;
    esp_err_t err;

    gpio_config_t dc = {
        .pin_bit_mask = 1ULL << cfg->pin_dc,
        .mode = GPIO_MODE_OUTPUT,
    };
    err = gpio_config(&dc);
    if (err != ESP_OK) return err;

    if (cfg->init_bus) {
        spi_bus_config_t bus = {
            .mosi_io_num = cfg->pin_mosi,
            .miso_io_num = -1,
            .sclk_io_num = cfg->pin_sclk,
            .quadwp_io_num = -1,
            .quadhd_io_num = -1,
            .max_transfer_sz = (int)cfg->staging_bytes,
            .flags = SPICOMMON_BUSFLAG_MASTER | SPICOMMON_BUSFLAG_GPIO_PINS,
            .isr_cpu_id = ESP_INTR_CPU_AFFINITY_AUTO,
            .intr_flags = ESP_INTR_FLAG_IRAM,
        };
        err = spi_bus_initialize(cfg->host, &bus, SPI_DMA_CH_AUTO);
        if (err == ESP_OK) {
            io->bus_owned = true;
        } else if (err == ESP_ERR_INVALID_STATE) {
            /* already initialized by someone else: use it, do not free it */
            ESP_LOGW(TAG, "SPI host %d already initialized, sharing it", (int)cfg->host);
        } else {
            ESP_LOGE(TAG, "spi_bus_initialize: %s", esp_err_to_name(err));
            return err;
        }
    }

    err = add_device(io);
    if (err != ESP_OK) goto fail;

    for (uint8_t i = 0; i < cfg->staging_count; i++) {
        io->staging[i] = heap_caps_aligned_alloc(LCD_SPI_IO_STAGING_ALIGN, cfg->staging_bytes,
                                                 MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        if (!io->staging[i]) {
            ESP_LOGE(TAG, "staging alloc %u bytes failed", (unsigned)cfg->staging_bytes);
            err = ESP_ERR_NO_MEM;
            goto fail;
        }
    }

    io->open = true;
    ESP_LOGI(TAG, "open: host %d, %u kHz (asked %u), %u x %u B staging",
             (int)cfg->host, (unsigned)(lcd_spi_io_actual_hz(io) / 1000),
             (unsigned)(cfg->clock_hz / 1000), (unsigned)cfg->staging_count,
             (unsigned)cfg->staging_bytes);
    return ESP_OK;

fail:
    for (uint8_t i = 0; i < LCD_SPI_IO_MAX_STAGING; i++) {
        heap_caps_free(io->staging[i]);
        io->staging[i] = NULL;
    }
    if (io->dev) {
        spi_bus_remove_device(io->dev);
        io->dev = NULL;
    }
    if (io->bus_owned) {
        spi_bus_free(cfg->host);
        io->bus_owned = false;
    }
    return err;
}

esp_err_t lcd_spi_io_close(lcd_spi_io_t* io)
{
    if (!io) return ESP_ERR_INVALID_ARG;
    if (!io->open) return ESP_OK;
    esp_err_t first = ESP_OK;
    esp_err_t err;
    if (io->dev) {   /* NULL after a failed clock change */
        first = lcd_spi_io_end(io);
        err = spi_bus_remove_device(io->dev);
        if (err != ESP_OK && first == ESP_OK) first = err;
        io->dev = NULL;
    }
    for (uint8_t i = 0; i < LCD_SPI_IO_MAX_STAGING; i++) {
        heap_caps_free(io->staging[i]);
        io->staging[i] = NULL;
    }
    if (io->bus_owned) {
        err = spi_bus_free(io->cfg.host);
        if (err != ESP_OK && first == ESP_OK) first = err;
        io->bus_owned = false;
    }
    io->open = false;
    return first;
}

/* The SPI clock is fixed when the device is added, so a new clock means
   removing the device and adding it again. The bus and the staging buffers
   stay. Not while the bus is held (a begin/end block is running). */
esp_err_t lcd_spi_io_set_clock(lcd_spi_io_t* io, uint32_t clock_hz)
{
    if (!io || clock_hz == 0) return ESP_ERR_INVALID_ARG;
    if (!io->open) return ESP_ERR_INVALID_STATE;   /* open() memsets io: pass the clock in the open cfg */
    if (io->cfg.clock_hz == clock_hz) return ESP_OK;
    if (io->bus_held) return ESP_ERR_INVALID_STATE;

    const uint32_t old_hz = io->cfg.clock_hz;
    esp_err_t err = spi_bus_remove_device(io->dev);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "set_clock: remove device: %s", esp_err_to_name(err));
        return err;
    }
    io->dev = NULL;
    io->cfg.clock_hz = clock_hz;
    err = add_device(io);
    if (err != ESP_OK) {
        io->cfg.clock_hz = old_hz;
        if (add_device(io) != ESP_OK) {
            ESP_LOGE(TAG, "set_clock: no SPI device left, reopening needed");
            /* Free the staging buffers and the bus: open() memsets io. */
            esp_err_t cerr = lcd_spi_io_close(io);
            if (cerr != ESP_OK) ESP_LOGW(TAG, "set_clock: close: %s", esp_err_to_name(cerr));
            return err;
        }
    }
    if (err == ESP_OK)
        ESP_LOGI(TAG, "clock: %u kHz (asked %u)", (unsigned)(lcd_spi_io_actual_hz(io) / 1000),
                 (unsigned)(clock_hz / 1000));
    return err;
}

esp_err_t lcd_spi_io_begin(lcd_spi_io_t* io)
{
    if (!io || !io->open) return ESP_ERR_INVALID_STATE;
    if (io->bus_held) return ESP_OK;
    esp_err_t err = spi_device_acquire_bus(io->dev, portMAX_DELAY);
    if (err != ESP_OK) return err;
    io->bus_held = true;
    return ESP_OK;
}

esp_err_t lcd_spi_io_end(lcd_spi_io_t* io)
{
    if (!io || !io->open) return ESP_ERR_INVALID_STATE;
    esp_err_t err = drain(io);
    if (io->bus_held) {
        spi_device_release_bus(io->dev);
        io->bus_held = false;
    }
    return err;
}

/* One polled transaction. Bytes <= 4 go in TXDATA; longer ones are copied
   into staging[0], which is free because everything was drained first. */
static esp_err_t poll_bytes(lcd_spi_io_t* io, const uint8_t* data, size_t n, bool keep_cs)
{
    spi_transaction_t t = {0};
    t.length = n * LCD_SPI_IO_BITS_PER_BYTE;
    t.flags = keep_cs ? SPI_TRANS_CS_KEEP_ACTIVE : 0;
    if (n <= LCD_SPI_IO_TXDATA_BYTES) {
        t.flags |= SPI_TRANS_USE_TXDATA;
        memcpy(t.tx_data, data, n);
    } else {
        if (n > io->cfg.staging_bytes) return ESP_ERR_INVALID_SIZE;
        memcpy(io->staging[0], data, n);
        t.tx_buffer = io->staging[0];
    }
    return spi_device_polling_transmit(io->dev, &t);
}

esp_err_t lcd_spi_io_cmd(lcd_spi_io_t* io, uint8_t cmd,
                         const uint8_t* params, size_t n_params, bool keep_cs)
{
    if (!io || !io->open || !io->bus_held) return ESP_ERR_INVALID_STATE;
    if (n_params && !params) return ESP_ERR_INVALID_ARG;
    esp_err_t err = drain(io);
    if (err != ESP_OK) return err;

    gpio_set_level(io->cfg.pin_dc, LCD_SPI_IO_DC_CMD);
    err = poll_bytes(io, &cmd, 1, keep_cs || n_params > 0);
    if (err != ESP_OK) return err;
    if (n_params == 0) return ESP_OK;

    gpio_set_level(io->cfg.pin_dc, LCD_SPI_IO_DC_DATA);
    return poll_bytes(io, params, n_params, keep_cs);
}

/* Queue staging[slot] holding `bytes`. Reuses the oldest slot when all are
   in flight; results come back in queue order, so the oldest is `next`. */
static esp_err_t claim_slot(lcd_spi_io_t* io, uint8_t** buf)
{
    if (io->inflight >= io->cfg.staging_count) {
        esp_err_t err = collect_one(io);
        if (err != ESP_OK) return err;
    }
    *buf = io->staging[io->next];
    return ESP_OK;
}

static esp_err_t queue_slot(lcd_spi_io_t* io, size_t bytes, bool last)
{
    spi_transaction_t* t = &io->trans[io->next];
    memset(t, 0, sizeof(*t));
    t->length = bytes * LCD_SPI_IO_BITS_PER_BYTE;
    t->tx_buffer = io->staging[io->next];
    t->flags = last ? 0 : SPI_TRANS_CS_KEEP_ACTIVE;
    esp_err_t err = spi_device_queue_trans(io->dev, t, portMAX_DELAY);
    if (err != ESP_OK) return err;
    io->inflight++;
    io->next = (uint8_t)((io->next + 1u) % io->cfg.staging_count);
    return ESP_OK;
}

esp_err_t lcd_spi_io_stream_rect(lcd_spi_io_t* io, const uint16_t* src, size_t stride_px,
                                 int x0, int y0, int x1, int y1)
{
    if (!io || !io->open || !io->bus_held) return ESP_ERR_INVALID_STATE;
    if (!src || x0 < 0 || y0 < 0 || x1 < x0 || y1 < y0 || (size_t)x1 >= stride_px)
        return ESP_ERR_INVALID_ARG;

    const size_t row_bytes = (size_t)(x1 - x0 + 1) * sizeof(uint16_t);
    if (row_bytes > io->cfg.staging_bytes) {
        ESP_LOGE(TAG, "row of %u B exceeds staging %u B", (unsigned)row_bytes,
                 (unsigned)io->cfg.staging_bytes);
        return ESP_ERR_INVALID_SIZE;
    }
    const int rows_per_chunk = (int)(io->cfg.staging_bytes / row_bytes);
    gpio_set_level(io->cfg.pin_dc, LCD_SPI_IO_DC_DATA);

    esp_err_t err = ESP_OK;
    for (int y = y0; y <= y1; y += rows_per_chunk) {
        const int rows = (y1 - y + 1) < rows_per_chunk ? (y1 - y + 1) : rows_per_chunk;
        uint8_t* buf;
        err = claim_slot(io, &buf);
        if (err != ESP_OK) break;
        const uint16_t* s = src + (size_t)y * stride_px + x0;
        if (row_bytes == stride_px * sizeof(uint16_t)) {
            memcpy(buf, s, row_bytes * rows);           /* full-width rows are contiguous */
        } else {
            for (int r = 0; r < rows; r++) {
                memcpy(buf + (size_t)r * row_bytes, s + (size_t)r * stride_px, row_bytes);
            }
        }
        err = queue_slot(io, row_bytes * rows, y + rows > y1);
        if (err != ESP_OK) break;
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "stream_rect: %s", esp_err_to_name(err));
        drain(io);
    }
    return err;
}

esp_err_t lcd_spi_io_stream_fill(lcd_spi_io_t* io, uint16_t px, size_t n_px)
{
    if (!io || !io->open || !io->bus_held) return ESP_ERR_INVALID_STATE;
    const size_t per_chunk = io->cfg.staging_bytes / sizeof(uint16_t);
    gpio_set_level(io->cfg.pin_dc, LCD_SPI_IO_DC_DATA);

    /* Fill every staging buffer once; they are only read from here on. */
    esp_err_t err = drain(io);
    if (err != ESP_OK) return err;
    for (uint8_t i = 0; i < io->cfg.staging_count; i++) {
        uint16_t* b = (uint16_t*)(void*)io->staging[i];
        for (size_t k = 0; k < per_chunk; k++) b[k] = px;
    }
    while (n_px > 0) {
        const size_t n = n_px < per_chunk ? n_px : per_chunk;
        uint8_t* buf;
        err = claim_slot(io, &buf);
        if (err != ESP_OK) break;
        n_px -= n;
        err = queue_slot(io, n * sizeof(uint16_t), n_px == 0);
        if (err != ESP_OK) break;
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "stream_fill: %s", esp_err_to_name(err));
        drain(io);
    }
    return err;
}

uint32_t lcd_spi_io_actual_hz(const lcd_spi_io_t* io)
{
    if (!io || !io->dev) return 0;
    int khz = 0;
    if (spi_device_get_actual_freq(io->dev, &khz) != ESP_OK) return 0;
    return (uint32_t)khz * 1000u;
}

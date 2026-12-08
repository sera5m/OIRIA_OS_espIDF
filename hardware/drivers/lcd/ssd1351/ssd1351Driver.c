/* ssd1351Driver.c
 * SSD1351 panel driver on lcd_spi_io. See ssd1351Driver.h.
 * Key differences from the ST7789V2:
 * - Window set is 0x15 / 0x75 / 0x5C (8-bit coords)
 * - Pointer must be reloaded for every transfer (one window per run here)
 * - Lower max safe SPI speed
 * - RGB565 GDDRAM, horizontal increment default
 */
#include "ssd1351Driver.h"

#include "esp_log.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hardware/wiring/wiring.h"
#include "hardware/drivers/lcd/fb/lcd_color.h"
#include "hardware/drivers/lcd/lcd_spi_io/lcd_spi_io.h"

static const char* TAG = "ssd1351";

#define SSD1351_INIT_MAX_PARAMS 3
#define SSD1351_GPIO_LOW  0
#define SSD1351_GPIO_HIGH 1

const ssd1351_cfg_t ssd1351_cfg_default = {
    .host          = SPI3_HOST,      /* same bus as the onboard LCD would use */
    .pin_mosi      = SPI_MOSI,
    .pin_sclk      = SPI_CLK,
    .pin_cs        = SPI_CS_LCD,
    .pin_dc        = LCD_DC,
    .pin_rst       = LCD_RST,
    .spi_clock_hz  = 15000000,       /* as before (~10-15 MHz safe); the S3 gives 80/6 = 13.3 MHz */
    .spi_mode      = 0,
    .staging_bytes = SSD1351_W * sizeof(uint16_t) * 16,   /* 16 panel rows, 4 KB */
    .staging_count = 2,              /* ping-pong */
    .reset_low_ms   = 20,            /* as before */
    .reset_wait_ms  = 120,           /* as before */
    .dispon_wait_ms = 50,            /* as before */
    .clear_color    = 0x0000,        /* black */
};

typedef struct {
    uint8_t cmd;
    uint8_t n;
    uint8_t p[SSD1351_INIT_MAX_PARAMS];
} ssd1351_init_cmd_t;

/* Sequence from the old lcd_init_simple(), unchanged. */
static const ssd1351_init_cmd_t s_init_seq[] = {
    { SSD1351_CMD_COMMANDLOCK,    1, {0x12} },
    { SSD1351_CMD_COMMANDLOCK,    1, {0xB1} },
    { SSD1351_CMD_DISPLAYOFF,     0, {0} },
    { SSD1351_CMD_CLOCKDIV,       1, {0xF1} },
    { SSD1351_CMD_MUXRATIO,       1, {0x7F} },
    { SSD1351_CMD_SETREMAP,       1, {0x74} },
    { SSD1351_CMD_STARTLINE,      1, {0x00} },
    { SSD1351_CMD_DISPLAYOFFSET,  1, {0x00} },
    { SSD1351_CMD_SETGPIO,        1, {0x00} },
    { SSD1351_CMD_FUNCTIONSEL,    1, {0x01} },
    { SSD1351_CMD_PRECHARGE,      1, {0x32} },
    { SSD1351_CMD_PRECHARGELEVEL, 1, {0x1F} },
    { SSD1351_CMD_VCOMH,          1, {0x05} },
    { SSD1351_CMD_NORMALDISPLAY,  0, {0} },
    { SSD1351_CMD_CONTRASTABC,    3, {0xC8, 0x80, 0xC8} },
    { SSD1351_CMD_CONTRASTMASTER, 1, {0x0F} },
    { SSD1351_CMD_SETVSL,         3, {0xA0, 0xB5, 0x55} },
    { SSD1351_CMD_PRECHARGE2,     1, {0x01} },
    { SSD1351_CMD_DISPLAYENHANCE, 3, {0xA4, 0x00, 0x00} },
};

static lcd_spi_io_t s_io;
static dev_sm_t     s_state = DEV_SM_IDLE;

static void delay_ms(uint32_t ms)
{
    TickType_t t = pdMS_TO_TICKS(ms);
    if (ms > 0 && t == 0) t = 1;
    vTaskDelay(t);
}

dev_sm_t ssd1351_state(void) { return s_state; }

esp_err_t ssd1351_attach(void)
{
    if (s_io.open) return ESP_OK;
    const ssd1351_cfg_t* c = &ssd1351_cfg_default;
    gpio_config_t io = { .pin_bit_mask = 1ULL << c->pin_rst, .mode = GPIO_MODE_OUTPUT };
    esp_err_t err = gpio_config(&io);
    if (err != ESP_OK) return err;
    gpio_set_level(c->pin_rst, SSD1351_GPIO_HIGH);
    const lcd_spi_io_cfg_t ioc = {
        .host = c->host, .pin_mosi = c->pin_mosi, .pin_sclk = c->pin_sclk,
        .pin_cs = c->pin_cs, .pin_dc = c->pin_dc, .clock_hz = c->spi_clock_hz,
        .spi_mode = c->spi_mode, .staging_bytes = c->staging_bytes,
        .staging_count = c->staging_count, .init_bus = true,
    };
    err = lcd_spi_io_open(&s_io, &ioc);
    s_state = (err == ESP_OK) ? DEV_SM_PROBE : DEV_SM_ERROR;
    return err;
}

esp_err_t ssd1351_detach(void)
{
    esp_err_t err = lcd_spi_io_close(&s_io);
    s_state = DEV_SM_IDLE;
    return err;
}

/* SSD1351 65K mode takes the high byte first, like the ST7789V2 default. */
esp_err_t ssd1351_select(void)
{
    lcd_set_byteswap(true);
    return ESP_OK;
}

static esp_err_t set_window(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1)
{
    uint8_t p[2] = { x0, x1 };
    esp_err_t err = lcd_spi_io_cmd(&s_io, SSD1351_CMD_SETCOLUMN, p, sizeof(p), false);
    if (err != ESP_OK) return err;
    p[0] = y0; p[1] = y1;
    err = lcd_spi_io_cmd(&s_io, SSD1351_CMD_SETROW, p, sizeof(p), false);
    if (err != ESP_OK) return err;
    return lcd_spi_io_cmd(&s_io, SSD1351_CMD_WRITERAM, NULL, 0, true);
}

esp_err_t ssd1351_init(void)
{
    esp_err_t err = ssd1351_attach();
    if (err != ESP_OK) return err;
    const ssd1351_cfg_t* c = &ssd1351_cfg_default;

    gpio_set_level(c->pin_rst, SSD1351_GPIO_LOW);
    delay_ms(c->reset_low_ms);
    gpio_set_level(c->pin_rst, SSD1351_GPIO_HIGH);
    delay_ms(c->reset_wait_ms);

    err = lcd_spi_io_begin(&s_io);
    for (size_t i = 0; err == ESP_OK && i < sizeof(s_init_seq) / sizeof(s_init_seq[0]); ++i)
        err = lcd_spi_io_cmd(&s_io, s_init_seq[i].cmd, s_init_seq[i].p, s_init_seq[i].n, false);
    /* Clear GDDRAM before display on. */
    if (err == ESP_OK) err = set_window(0, 0, SSD1351_W - 1, SSD1351_H - 1);
    if (err == ESP_OK) err = lcd_spi_io_stream_fill(&s_io, c->clear_color, (size_t)SSD1351_W * SSD1351_H);
    if (err == ESP_OK) err = lcd_spi_io_cmd(&s_io, SSD1351_CMD_DISPLAYON, NULL, 0, false);
    esp_err_t end = lcd_spi_io_end(&s_io);
    if (err == ESP_OK) err = end;
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "init failed: %s", esp_err_to_name(err));
        s_state = DEV_SM_ERROR;
        return err;
    }
    delay_ms(c->dispon_wait_ms);
    s_state = DEV_SM_READY;
    ESP_LOGI(TAG, "SSD1351 init done (%u Hz)", (unsigned)lcd_spi_io_actual_hz(&s_io));
    return ESP_OK;
}

esp_err_t ssd1351_send_runs(const uint16_t* front, const fb_run_t* runs, uint16_t n_runs)
{
    if (s_state != DEV_SM_READY) return ESP_ERR_INVALID_STATE;
    if (!front || (n_runs && !runs)) return ESP_ERR_INVALID_ARG;
    esp_err_t err = lcd_spi_io_begin(&s_io);
    if (err != ESP_OK) return err;
    for (uint16_t i = 0; i < n_runs && err == ESP_OK; ++i) {
        /* Crop to the panel. */
        if (runs[i].x0 >= SSD1351_W || runs[i].y0 >= SSD1351_H) continue;
        const int x1 = runs[i].x1 < SSD1351_W ? runs[i].x1 : SSD1351_W - 1;
        const int y1 = runs[i].y1 < SSD1351_H ? runs[i].y1 : SSD1351_H - 1;
        err = set_window((uint8_t)runs[i].x0, (uint8_t)runs[i].y0, (uint8_t)x1, (uint8_t)y1);
        if (err == ESP_OK)
            err = lcd_spi_io_stream_rect(&s_io, front, SCREEN_W, runs[i].x0, runs[i].y0, x1, y1);
    }
    esp_err_t end = lcd_spi_io_end(&s_io);
    return err != ESP_OK ? err : end;
}

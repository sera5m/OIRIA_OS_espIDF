#include "lora1262.h"
#include <string.h>
#include "hardware/wiring/wiring.h"
#include "esp_log.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/*
 * SX1262 command set. SPI mode 0.
 * Why: the BOM radio. TX and RX are the same chip, same state machine.
 * How: BUSY is polled before every command. GetStatus (0xC0) is the probe.
 * Connection: hrs_lora.h. Pins from wiring.h. SPI2, same host as SD, own CS.
 * A wrong pin fails the probe. The table then shows absent.
 */
static const char* TAG = "lora";
static dev_sm_t s = DEV_SM_IDLE;
static spi_device_handle_t s_spi;

static void wait_busy(void) {
    for (int i = 0; i < 1000; ++i) {
        if (gpio_get_level(LORA_BUSY) == 0) return;
        vTaskDelay(1);
    }
}

static esp_err_t cmd(uint8_t op, const uint8_t* tx, uint8_t* rx, size_t n) {
    wait_busy();
    uint8_t tbuf[272] = { op };
    uint8_t rbuf[272];
    if (tx && n) memcpy(tbuf + 1, tx, n);
    spi_transaction_t tr = {
        .length = (1 + n) * 8,
        .tx_buffer = tbuf,
        .rx_buffer = rbuf,
    };
    esp_err_t e = spi_device_transmit(s_spi, &tr);
    if (e == ESP_OK && rx && n) memcpy(rx, rbuf, 1 + n);
    return e;
}

esp_err_t lora1262_probe(void* ctx) {
    (void)ctx;
    s = DEV_SM_PROBE;
    gpio_config_t c = {
        .pin_bit_mask = (1ULL << LORA_RST) | (1ULL << LORA_CS),
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&c);
    gpio_config_t in = {
        .pin_bit_mask = (1ULL << LORA_BUSY) | (1ULL << LORA_DIO1),
        .mode = GPIO_MODE_INPUT,
    };
    gpio_config(&in);
    gpio_set_level(LORA_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(2));
    gpio_set_level(LORA_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(5));

    spi_device_interface_config_t dev = {
        .clock_speed_hz = 2000000,
        .mode = 0,
        .spics_io_num = LORA_CS,
        .queue_size = 1,
    };
    if (spi_bus_add_device(SPI2_HOST, &dev, &s_spi) != ESP_OK) {
        s = DEV_SM_ERROR; return ESP_ERR_NOT_FOUND;
    }
    uint8_t rx[2] = {0};
    if (cmd(0xC0, NULL, rx, 1) != ESP_OK) {
        s = DEV_SM_ERROR; return ESP_ERR_NOT_FOUND;
    }
    uint8_t chip = (rx[1] >> 4) & 0x7;
    if (chip == 0) { s = DEV_SM_ERROR; return ESP_ERR_NOT_FOUND; }
    s = DEV_SM_READY;
    ESP_LOGI(TAG, "status 0x%02x", rx[1]);
    return ESP_OK;
}

esp_err_t lora1262_set_standby(void) {
    if (s != DEV_SM_READY) return ESP_ERR_INVALID_STATE;
    uint8_t mode = 0x00; /* STDBY_RC */
    return cmd(0x80, &mode, NULL, 1);
}

esp_err_t lora1262_send(const uint8_t* payload, size_t n) {
    if (s != DEV_SM_READY || !payload || n == 0 || n > 255) return ESP_ERR_INVALID_ARG;
    lora1262_set_standby();
    uint8_t base[3] = { 0x00, 0x00, (uint8_t)n };
    if (cmd(0x8C, base, NULL, 3) != ESP_OK) return ESP_FAIL; /* SetBufferBaseAddress */
    uint8_t wr[260] = { 0x00 };
    memcpy(wr + 1, payload, n);
    if (cmd(0x0E, wr, NULL, 1 + n) != ESP_OK) return ESP_FAIL; /* WriteBuffer */
    uint8_t txp[3] = { 0x00, 0x00, 0x00 };
    return cmd(0x83, txp, NULL, 3); /* SetTx, no timeout */
}

dev_sm_t lora1262_state(void) { return s; }

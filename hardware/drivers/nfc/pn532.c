#include "pn532.h"
#include "i2c_bus.h"
#include "esp_log.h"
#include "driver/i2c_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

/*
 * PN532 over I2C, address 0x24.
 * Frame: 00 00 FF LEN LCS D4+cmd ... DCS 00.
 * Why: tag read is a tool on this device. GetFirmwareVersion proves the chip.
 * How: write frame, poll ready byte, read frame, check checksum.
 * Connection: hrs_pn532.h. Bus from i2c_bus_get.
 */
static const char* TAG = "pn532";
static dev_sm_t s = DEV_SM_IDLE;
static i2c_master_dev_handle_t s_dev;

static esp_err_t write_cmd(uint8_t cmd, const uint8_t* data, uint8_t n) {
    uint8_t frame[64];
    uint8_t len = (uint8_t)(2 + n);
    frame[0] = 0x00; frame[1] = 0x00; frame[2] = 0xFF;
    frame[3] = len; frame[4] = (uint8_t)(~len + 1);
    frame[5] = 0xD4; frame[6] = cmd;
    uint8_t sum = (uint8_t)(0xD4 + cmd);
    for (uint8_t i = 0; i < n; ++i) { frame[7+i] = data[i]; sum = (uint8_t)(sum + data[i]); }
    frame[7+n] = (uint8_t)(~sum + 1);
    frame[8+n] = 0x00;
    return i2c_master_transmit(s_dev, frame, 9 + n, 100);
}

static esp_err_t read_resp(uint8_t* out, size_t cap, size_t* got) {
    for (int i = 0; i < 20; ++i) {
        uint8_t st = 0;
        if (i2c_master_receive(s_dev, &st, 1, 50) == ESP_OK && (st & 1)) break;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    uint8_t buf[64];
    if (i2c_master_receive(s_dev, buf, sizeof(buf), 100) != ESP_OK) return ESP_FAIL;
    if (buf[0] != 0x01 || buf[1] != 0x00 || buf[2] != 0x00 || buf[3] != 0xFF) return ESP_FAIL;
    uint8_t len = buf[4];
    if (len < 2 || 5 + len > sizeof(buf)) return ESP_FAIL;
    size_t n = (size_t)(len - 2);
    if (n > cap) n = cap;
    memcpy(out, buf + 7, n);
    if (got) *got = n;
    return ESP_OK;
}

esp_err_t pn532_probe(void* ctx) {
    (void)ctx;
    s = DEV_SM_PROBE;
    i2c_master_bus_handle_t bus = i2c_bus_get();
    if (!bus) { s = DEV_SM_ERROR; return ESP_ERR_NOT_FOUND; }
    i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = 0x24,
        .scl_speed_hz = 100000,
    };
    if (i2c_master_bus_add_device(bus, &cfg, &s_dev) != ESP_OK) {
        s = DEV_SM_ERROR; return ESP_ERR_NOT_FOUND;
    }
    if (write_cmd(0x02, NULL, 0) != ESP_OK) { /* GetFirmwareVersion */
        s = DEV_SM_ERROR; return ESP_ERR_NOT_FOUND;
    }
    uint8_t resp[8]; size_t n = 0;
    if (read_resp(resp, sizeof(resp), &n) != ESP_OK || n < 4) {
        s = DEV_SM_ERROR; return ESP_ERR_NOT_FOUND;
    }
    s = DEV_SM_READY;
    ESP_LOGI(TAG, "ic=%u ver=%u.%u", resp[0], resp[1], resp[2]);
    return ESP_OK;
}

esp_err_t pn532_poll_tag(uint8_t* uid, size_t cap, size_t* uid_len) {
    if (s != DEV_SM_READY) return ESP_ERR_INVALID_STATE;
    uint8_t arg[3] = { 1, 0x00, 0x00 }; /* one target, 106 kbps type A */
    if (write_cmd(0x4A, arg, 3) != ESP_OK) return ESP_FAIL;
    uint8_t resp[32]; size_t n = 0;
    if (read_resp(resp, sizeof(resp), &n) != ESP_OK || n < 7) return ESP_ERR_NOT_FOUND;
    uint8_t len = resp[5];
    if (len > cap) len = (uint8_t)cap;
    memcpy(uid, resp + 6, len);
    if (uid_len) *uid_len = len;
    return ESP_OK;
}
dev_sm_t pn532_state(void) { return s; }

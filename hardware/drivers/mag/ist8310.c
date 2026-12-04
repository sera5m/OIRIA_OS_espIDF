#include "ist8310.h"
#include "i2c_bus.h"
#include "esp_log.h"
#include "driver/i2c_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/*
 * IST8310. Whoami 0x00 == 0x10. Data at 0x03..0x08, little-endian xyz.
 * Why: heading. One read function for any app.
 * How: probe checks whoami, sets continuous 200 Hz (reg 0x0A = 0x0B).
 * Connection: hrs_ist8310.h. Bus from i2c_bus_get.
 */
static const char* TAG = "ist8310";
static dev_sm_t s = DEV_SM_IDLE;
static i2c_master_dev_handle_t s_dev;

static esp_err_t rd(uint8_t reg, uint8_t* b, size_t n) {
    return i2c_master_transmit_receive(s_dev, &reg, 1, b, n, 50);
}
static esp_err_t wr(uint8_t reg, uint8_t v) {
    uint8_t buf[2] = { reg, v };
    return i2c_master_transmit(s_dev, buf, 2, 50);
}

esp_err_t ist8310_probe(void* ctx) {
    (void)ctx;
    s = DEV_SM_PROBE;
    i2c_master_bus_handle_t bus = i2c_bus_get();
    if (!bus) { s = DEV_SM_ERROR; return ESP_ERR_NOT_FOUND; }
    i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = 0x0E,
        .scl_speed_hz = 400000,
    };
    if (i2c_master_bus_add_device(bus, &cfg, &s_dev) != ESP_OK) {
        s = DEV_SM_ERROR; return ESP_ERR_NOT_FOUND;
    }
    uint8_t id = 0;
    if (rd(0x00, &id, 1) != ESP_OK || id != 0x10) {
        i2c_master_bus_rm_device(s_dev); s_dev = NULL;
        s = DEV_SM_ERROR; return ESP_ERR_NOT_FOUND;
    }
    wr(0x0A, 0x0B); /* continuous 200 Hz */
    s = DEV_SM_READY;
    ESP_LOGI(TAG, "present");
    return ESP_OK;
}

esp_err_t ist8310_read(int16_t* x, int16_t* y, int16_t* z) {
    if (s != DEV_SM_READY) return ESP_ERR_INVALID_STATE;
    uint8_t b[6];
    if (rd(0x03, b, 6) != ESP_OK) return ESP_FAIL;
    if (x) *x = (int16_t)(b[0] | (b[1] << 8));
    if (y) *y = (int16_t)(b[2] | (b[3] << 8));
    if (z) *z = (int16_t)(b[4] | (b[5] << 8));
    return ESP_OK;
}
dev_sm_t ist8310_state(void) { return s; }

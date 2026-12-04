#include "ds3231.h"
#include "i2c_bus.h"
#include "esp_log.h"
#include "driver/i2c_master.h"

/*
 * DS3231. Registers 0x00-0x06 are BCD: sec, min, hour, dow, date, month, year.
 * Why: wall time survives power loss. The S3 RTC does not.
 * How: probe reads reg 0. read_time fills a struct. set_time writes it.
 * Connection: hrs_ds3231.h. Bus from i2c_bus_get.
 */
static const char* TAG = "ds3231";
static dev_sm_t s = DEV_SM_IDLE;
static i2c_master_dev_handle_t s_dev;

static uint8_t bcd(uint8_t v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }
static uint8_t unbcd(uint8_t v) { return (uint8_t)(((v >> 4) * 10) + (v & 0x0F)); }

esp_err_t ds3231_probe(void* ctx) {
    (void)ctx;
    s = DEV_SM_PROBE;
    i2c_master_bus_handle_t bus = i2c_bus_get();
    if (!bus) { s = DEV_SM_ERROR; return ESP_ERR_NOT_FOUND; }
    i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = 0x68,
        .scl_speed_hz = 100000,
    };
    if (i2c_master_bus_add_device(bus, &cfg, &s_dev) != ESP_OK) {
        s = DEV_SM_ERROR; return ESP_ERR_NOT_FOUND;
    }
    uint8_t reg = 0x00, sec = 0;
    if (i2c_master_transmit_receive(s_dev, &reg, 1, &sec, 1, 50) != ESP_OK) {
        i2c_master_bus_rm_device(s_dev); s_dev = NULL;
        s = DEV_SM_ERROR; return ESP_ERR_NOT_FOUND;
    }
    s = DEV_SM_READY;
    ESP_LOGI(TAG, "present, sec=%u", unbcd(sec & 0x7F));
    return ESP_OK;
}

esp_err_t ds3231_read_time(ds3231_time_t* out) {
    if (s != DEV_SM_READY || !out) return ESP_ERR_INVALID_STATE;
    uint8_t reg = 0x00, b[7];
    if (i2c_master_transmit_receive(s_dev, &reg, 1, b, 7, 50) != ESP_OK) return ESP_FAIL;
    out->sec = unbcd(b[0] & 0x7F);
    out->min = unbcd(b[1] & 0x7F);
    out->hour = unbcd(b[2] & 0x3F);
    out->day = unbcd(b[4] & 0x3F);
    out->month = unbcd(b[5] & 0x1F);
    out->year = (uint16_t)(2000 + unbcd(b[6]));
    return ESP_OK;
}

esp_err_t ds3231_set_time(const ds3231_time_t* t) {
    if (s != DEV_SM_READY || !t) return ESP_ERR_INVALID_STATE;
    uint8_t buf[8] = { 0x00, bcd(t->sec), bcd(t->min), bcd(t->hour), 1,
                       bcd(t->day), bcd(t->month), bcd((uint8_t)(t->year - 2000)) };
    return i2c_master_transmit(s_dev, buf, 8, 50);
}

esp_err_t ds3231_read_seconds(uint8_t* out) {
    ds3231_time_t t;
    esp_err_t e = ds3231_read_time(&t);
    if (e == ESP_OK && out) *out = t.sec;
    return e;
}
dev_sm_t ds3231_state(void) { return s; }

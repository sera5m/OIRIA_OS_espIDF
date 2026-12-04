#include "ds3231.h"
#include "esp_log.h"
static const char* TAG = "ds3231";
static dev_sm_t s = DEV_SM_IDLE;

esp_err_t ds3231_probe(void* ctx) {
    (void)ctx;
    /* Bus is not passed at table-check time. Report absent until
       a later init owns the I2C bus and calls this with a handle. */
    s = DEV_SM_PROBE;
    s = DEV_SM_ERROR;
    ESP_LOGW(TAG, "probe: no bus yet");
    return ESP_ERR_NOT_FOUND;
}
esp_err_t ds3231_read_seconds(uint8_t* out) {
    (void)out;
    if (s != DEV_SM_READY) return ESP_ERR_INVALID_STATE;
    return ESP_ERR_NOT_SUPPORTED;
}
dev_sm_t ds3231_state(void) { return s; }

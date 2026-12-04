#include "ist8310.h"
#include "esp_log.h"
static const char* TAG = "ist8310";
static dev_sm_t s = DEV_SM_IDLE;
esp_err_t ist8310_probe(void* ctx) {
    (void)ctx;
    s = DEV_SM_PROBE;
    s = DEV_SM_ERROR;
    ESP_LOGW(TAG, "probe: no bus yet, whoami 0x10 expected");
    return ESP_ERR_NOT_FOUND;
}
esp_err_t ist8310_read(int16_t* x, int16_t* y, int16_t* z) {
    (void)x; (void)y; (void)z;
    return ESP_ERR_INVALID_STATE;
}
dev_sm_t ist8310_state(void) { return s; }

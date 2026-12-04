#include "pn532.h"
#include "esp_log.h"
static const char* TAG = "pn532";
static dev_sm_t s = DEV_SM_IDLE;
esp_err_t pn532_probe(void* ctx) {
    (void)ctx;
    s = DEV_SM_PROBE;
    s = DEV_SM_ERROR;
    ESP_LOGW(TAG, "probe: no bus yet");
    return ESP_ERR_NOT_FOUND;
}
dev_sm_t pn532_state(void) { return s; }

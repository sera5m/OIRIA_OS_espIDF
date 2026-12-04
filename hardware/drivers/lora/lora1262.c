#include "lora1262.h"
#include "esp_log.h"
static const char* TAG = "lora";
static dev_sm_t s = DEV_SM_IDLE;
esp_err_t lora1262_probe(void* ctx) {
    (void)ctx;
    s = DEV_SM_PROBE;
    s = DEV_SM_ERROR;
    ESP_LOGW(TAG, "probe: SPI bus not owned yet");
    return ESP_ERR_NOT_FOUND;
}
dev_sm_t lora1262_state(void) { return s; }

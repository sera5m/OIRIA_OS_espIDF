#include "ist8310.h"
#include "esp_log.h"
static const char* TAG = "test_ist8310";
int ist8310_test(void) {
    int fail = 0;
    if (ist8310_probe(NULL) != ESP_OK) { ESP_LOGW(TAG, "absent"); return 0; }
    int16_t x, y, z;
    if (ist8310_read(&x, &y, &z) != ESP_OK) { ESP_LOGE(TAG, "read"); fail++; }
    else ESP_LOGI(TAG, "xyz %d %d %d", x, y, z);
    if (ist8310_state() != DEV_SM_READY) { ESP_LOGE(TAG, "state"); fail++; }
    ESP_LOGI(TAG, "%s", fail ? "FAIL" : "ok");
    return fail;
}

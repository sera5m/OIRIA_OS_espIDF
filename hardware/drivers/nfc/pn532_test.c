#include "pn532.h"
#include "esp_log.h"
static const char* TAG = "test_pn532";
int pn532_test(void) {
    int fail = 0;
    if (pn532_probe(NULL) != ESP_OK) { ESP_LOGW(TAG, "absent"); return 0; }
    uint8_t uid[10]; size_t n = 0;
    esp_err_t e = pn532_poll_tag(uid, sizeof(uid), &n);
    if (e == ESP_OK) ESP_LOGI(TAG, "tag %u bytes", (unsigned)n);
    else ESP_LOGI(TAG, "no tag");
    if (pn532_state() != DEV_SM_READY) { ESP_LOGE(TAG, "state"); fail++; }
    ESP_LOGI(TAG, "%s", fail ? "FAIL" : "ok");
    return fail;
}

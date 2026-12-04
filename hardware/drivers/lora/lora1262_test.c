#include "lora1262.h"
#include "esp_log.h"
static const char* TAG = "test_lora";
int lora1262_test(void) {
    int fail = 0;
    if (lora1262_probe(NULL) != ESP_OK) { ESP_LOGW(TAG, "absent"); return 0; }
    if (lora1262_config(915000000, 7, 125000) != ESP_OK) { ESP_LOGE(TAG, "config"); fail++; }
    if (lora1262_set_standby() != ESP_OK) { ESP_LOGE(TAG, "standby"); fail++; }
    uint8_t pkt[4] = { 'p','i','n','g' };
    esp_err_t e = lora1262_send(pkt, 4);
    if (e != ESP_OK && e != ESP_ERR_TIMEOUT) { ESP_LOGE(TAG, "send %d", e); fail++; }
    else ESP_LOGI(TAG, "send returned %d", e);
    if (lora1262_rx_continuous() != ESP_OK) { ESP_LOGE(TAG, "rx"); fail++; }
    ESP_LOGI(TAG, "%s", fail ? "FAIL" : "ok");
    return fail;
}

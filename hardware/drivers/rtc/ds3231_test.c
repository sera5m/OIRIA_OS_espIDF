#include "ds3231.h"
#include "esp_log.h"
/* Run: ds3231_test(). Returns number of failed checks. */
static const char* TAG = "test_ds3231";
int ds3231_test(void) {
    int fail = 0;
    esp_err_t e = ds3231_probe(NULL);
    if (e != ESP_OK) { ESP_LOGW(TAG, "absent"); return 0; }
    ds3231_time_t t;
    if (ds3231_read_time(&t) != ESP_OK) { ESP_LOGE(TAG, "read"); fail++; }
    else ESP_LOGI(TAG, "%04u-%02u-%02u %02u:%02u:%02u", t.year, t.month, t.day, t.hour, t.min, t.sec);
    if (ds3231_state() != DEV_SM_READY) { ESP_LOGE(TAG, "state"); fail++; }
    ESP_LOGI(TAG, "%s", fail ? "FAIL" : "ok");
    return fail;
}

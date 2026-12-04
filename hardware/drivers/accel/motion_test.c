#include "motion_svc.h"
#include "esp_log.h"
static const char* TAG = "test_motion";
int motion_test(void) {
    int fail = 0;
    if (motion_start() != ESP_OK) { ESP_LOGW(TAG, "no sensor"); return 0; }
    motion_snap_t s; motion_get(&s);
    ESP_LOGI(TAG, "up %s steps %u lin %.2f", motion_up_str(s.up), s.steps, s.lin_g);
    if (motion_set_rate(50) != ESP_OK) { ESP_LOGE(TAG, "rate"); fail++; }
    if (motion_set_range(4) != ESP_OK) { ESP_LOGE(TAG, "range"); fail++; }
    if (motion_lock() != ESP_OK) { ESP_LOGE(TAG, "lock"); fail++; }
    else motion_unlock();
    ESP_LOGI(TAG, "%s", fail ? "FAIL" : "ok");
    return fail;
}

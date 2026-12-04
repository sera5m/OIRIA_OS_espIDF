#include "heartrate_sensor.h"
#include "i2c_bus.h"
#include "esp_log.h"
#include "driver/gpio.h"
static const char* TAG = "test_hr";
int heartrate_test(void) {
    int fail = 0;
    i2c_master_bus_handle_t bus = i2c_bus_get();
    if (!bus) { ESP_LOGW(TAG, "no bus"); return 0; }
    max30102_dev_t dev;
    if (max30102_init(&dev, bus, GPIO_NUM_NC) != ESP_OK) { ESP_LOGW(TAG, "absent"); return 0; }
    float t = 0;
    if (max30102_read_temperature(&dev, &t) != ESP_OK) { ESP_LOGE(TAG, "temp"); fail++; }
    else ESP_LOGI(TAG, "die %.1f C", t);
    ESP_LOGI(TAG, "%s", fail ? "FAIL" : "ok");
    return fail;
}

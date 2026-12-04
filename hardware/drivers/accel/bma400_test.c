#include "bma400_driver.h"
#include "i2c_bus.h"
#include "esp_log.h"
#include "driver/gpio.h"
static const char* TAG = "test_bma400";
int bma400_test(void) {
    int fail = 0;
    i2c_master_bus_handle_t bus = i2c_bus_get();
    if (!bus) { ESP_LOGW(TAG, "no bus"); return 0; }
    bma400_dev_t dev;
    if (bma400_init(&dev, bus, GPIO_NUM_NC, GPIO_NUM_NC) != ESP_OK) { ESP_LOGW(TAG, "absent"); return 0; }
    bma400_set_mode(&dev, BMA400_STATE_NORMAL);
    bma400_g_t g;
    if (bma400_read_g(&dev, &g) != ESP_OK) { ESP_LOGE(TAG, "read"); fail++; }
    else ESP_LOGI(TAG, "g %.2f %.2f %.2f", g.x_g, g.y_g, g.z_g);
    ESP_LOGI(TAG, "%s", fail ? "FAIL" : "ok");
    return fail;
}

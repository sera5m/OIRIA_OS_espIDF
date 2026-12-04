#include "cst816.h"
#include "esp_log.h"
#include "i2c_bus.h"
#include "driver/gpio.h"
static const char* TAG = "test_cst816";
int cst816_test(void) {
    int fail = 0;
    cst816_dev_t* dev = NULL;
    i2c_master_bus_handle_t bus = i2c_bus_get();
    if (!bus) { ESP_LOGW(TAG, "no bus"); return 0; }
    cst816_cfg_t cfg = { .bus = bus, .rst = GPIO_NUM_NC, .irq = GPIO_NUM_NC, .speed_hz = 0 };
    if (cst816_init(&cfg, &dev) != ESP_OK || !dev) { ESP_LOGW(TAG, "absent"); return 0; }
    uint8_t id = 0;
    if (cst816_read_id(dev, &id) != ESP_OK) { ESP_LOGE(TAG, "id"); fail++; }
    else ESP_LOGI(TAG, "id 0x%02x", id);
    cst816_report_t r;
    if (cst816_read(dev, &r) != ESP_OK) { ESP_LOGE(TAG, "read"); fail++; }
    ESP_LOGI(TAG, "%s", fail ? "FAIL" : "ok");
    return fail;
}

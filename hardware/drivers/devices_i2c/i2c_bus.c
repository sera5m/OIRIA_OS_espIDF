#include "i2c_bus.h"
#include "esp_log.h"
#include "driver/gpio.h"

static const char* TAG = "i2c";
static i2c_master_bus_handle_t s_bus;

i2c_master_bus_handle_t i2c_bus_get(void) {
    if (s_bus) return s_bus;
    i2c_master_bus_config_t cfg = {
        .i2c_port = I2C_NUM_1,
        .sda_io_num = GPIO_NUM_9,
        .scl_io_num = GPIO_NUM_8,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    if (i2c_new_master_bus(&cfg, &s_bus) != ESP_OK) {
        ESP_LOGE(TAG, "bus create failed");
        s_bus = NULL;
    }
    return s_bus;
}

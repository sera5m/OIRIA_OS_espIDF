#include "esp_err.h"
#include "driver/gpio.h"
#include "hardware/wiring/wiring.h"
#include "dev_sm.h"
/*
 * Button probe. Why: menu-hold used the pin, the table did not.
 * How: claim the encoder switch pin. Connection: hrs_button.h.
 */
static dev_sm_t s = DEV_SM_IDLE;
esp_err_t probe_button(void* ctx) {
    (void)ctx;
    s = DEV_SM_PROBE;
    gpio_config_t c = {
        .pin_bit_mask = 1ULL << ENCODER0_SW_PIN,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    if (gpio_config(&c) != ESP_OK) { s = DEV_SM_ERROR; return ESP_FAIL; }
    s = DEV_SM_READY;
    return ESP_OK;
}
dev_sm_t button_state(void) { return s; }

#include "esp_err.h"
#include "driver/gpio.h"
#include "hardware/wiring/wiring.h"
#include "dev_sm.h"
/*
 * Encoder probe. Why: the table had no probe, so a missing knob looked present.
 * How: configure CLK as input and read it. A floating pin still reads. This
 * only checks the pin is claimable. Connection: hrs_encoder.h.
 */
static dev_sm_t s = DEV_SM_IDLE;
esp_err_t probe_encoder(void* ctx) {
    (void)ctx;
    s = DEV_SM_PROBE;
    gpio_config_t c = {
        .pin_bit_mask = 1ULL << ENCODER0_CLK_PIN,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    if (gpio_config(&c) != ESP_OK) { s = DEV_SM_ERROR; return ESP_FAIL; }
    (void)gpio_get_level(ENCODER0_CLK_PIN);
    s = DEV_SM_READY;
    return ESP_OK;
}
dev_sm_t encoder_state(void) { return s; }

#include "charge_policy.h"
#include "hardware/wiring/wiring.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/*
 * CE is active low on the TP4056. Off means the pin is high.
 * 95% stops charge. 99% is full and beeps once.
 * Recovery ignores the don't-charge setting.
 */
static const char* TAG = "charge";
static int s_enabled = 0;
static int s_recovery = 0;
static int s_soc = -1;
static charge_state_t s_state = CHG_OFF;
static int s_beeped = 0;

const char* charge_state_str(charge_state_t s) {
    switch (s) {
        case CHG_OFF: return "off";
        case CHG_CHARGING: return "charging";
        case CHG_HOLD: return "hold";
        case CHG_FULL: return "full";
        case CHG_BAD: return "bad";
        default: return "?";
    }
}

static void ce(int allow) {
    if (CHARGE_CE == GPIO_NUM_NC) return;
    gpio_set_level(CHARGE_CE, allow ? 0 : 1);
}

static void led(uint8_t r, uint8_t g, uint8_t b) {
    (void)r; (void)g; (void)b;
    /* GPIO 48 is the onboard. A real WS2812 write lands here when the
       driver is owned. Until then the state is in the env. */
}

static void beep_once(void) {
    if (CHARGE_BEEP == GPIO_NUM_NC || s_beeped) return;
    gpio_set_level(CHARGE_BEEP, 1);
    vTaskDelay(pdMS_TO_TICKS(80));
    gpio_set_level(CHARGE_BEEP, 0);
    s_beeped = 1;
}

static void apply(void) {
    int allow = s_recovery || s_enabled;
    if (!allow) { s_state = CHG_OFF; ce(0); led(0, 0, 0); return; }
    /* LED is on only while charging, or when something is wrong.
       Low battery is not red. Red is a fault. */
    if (s_soc >= 99) { s_state = CHG_FULL; ce(0); led(0, 0, 0); beep_once(); return; }
    if (s_soc >= 95) { s_state = CHG_HOLD; ce(0); led(0, 0, 0); return; }
    s_state = CHG_CHARGING; ce(1); led(40, 30, 0); s_beeped = 0;
}

void charge_set_fault(int on) {
    if (on) { s_state = CHG_BAD; led(40, 0, 0); }
    else apply();
}

esp_err_t charge_start(void) {
    if (CHARGE_CE != GPIO_NUM_NC) {
        gpio_set_direction(CHARGE_CE, GPIO_MODE_OUTPUT);
    }
    if (CHARGE_BEEP != GPIO_NUM_NC) {
        gpio_set_direction(CHARGE_BEEP, GPIO_MODE_OUTPUT);
        gpio_set_level(CHARGE_BEEP, 0);
    }
    s_enabled = 0;
    apply();
    ESP_LOGI(TAG, "off until conf");
    return ESP_OK;
}

void charge_set_enabled(int on) { s_enabled = on ? 1 : 0; apply(); }
void charge_set_recovery(int on) { s_recovery = on ? 1 : 0; apply(); }
void charge_set_soc(int percent) {
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    s_soc = percent;
    apply();
}
charge_state_t charge_state(void) { return s_state; }
int charge_soc(void) { return s_soc; }

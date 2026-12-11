#include "boot_kind.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "driver/gpio.h"
#include "hardware/wiring/wiring.h"
#include <string.h>

static const char* TAG = "boot_kind";

#define BOOT_APPS 8
#define BOOT_NAME 24

static RTC_DATA_ATTR uint8_t s_hibernate;
static RTC_DATA_ATTR uint8_t s_n;
static RTC_DATA_ATTR char s_names[BOOT_APPS][BOOT_NAME];
static boot_kind_t s_last = BOOT_KIND_COLD;

int boot_button_held(void)
{
    gpio_config_t io = {
        .pin_bit_mask = (1ULL << ENCODER0_SW_PIN),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io);
    return gpio_get_level(ENCODER0_SW_PIN) == 0;
}

static int is_periodic(const wake_check_t* w)
{
    if (!w) return 0;
    if (w->reasons & (WAKE_MSG_BUTTON | WAKE_MSG_SHAKE | WAKE_MSG_ALARM | WAKE_MSG_POWER))
        return 0;
    if (w->primary == WAKE_REASON_PERIODIC || w->primary == WAKE_REASON_TIMER ||
        w->primary == WAKE_REASON_ULP)
        return 1;
    return (w->reasons & (WAKE_MSG_PERIODIC | WAKE_MSG_TIMER | WAKE_MSG_ULP)) != 0;
}

const char* boot_kind_name(boot_kind_t k)
{
    switch (k) {
        case BOOT_KIND_PERIODIC_DEEP:  return "periodic-deep";
        case BOOT_KIND_PERIODIC_LIGHT: return "periodic-light";
        case BOOT_KIND_NORMAL_DEEP:    return "normal-deep";
        case BOOT_KIND_NORMAL_LIGHT:   return "normal-light";
        default:                       return "cold";
    }
}

void boot_note_app(const char* name)
{
    if (!name || !name[0]) return;
    for (int i = 0; i < s_n; ++i) {
        if (strncmp(s_names[i], name, BOOT_NAME) == 0) return;
    }
    if (s_n >= BOOT_APPS) return;
    memset(s_names[s_n], 0, BOOT_NAME);
    strncpy(s_names[s_n], name, BOOT_NAME - 1);
    s_n++;
}

void boot_forget_app(const char* name)
{
    if (!name) return;
    for (int i = 0; i < s_n; ++i) {
        if (strncmp(s_names[i], name, BOOT_NAME) != 0) continue;
        if (i + 1 < s_n)
            memmove(s_names[i], s_names[i + 1], (size_t)(s_n - i - 1) * BOOT_NAME);
        s_n--;
        return;
    }
}

void boot_mark_hibernate(void) { s_hibernate = 1; }
void boot_clear_hibernate(void) { s_hibernate = 0; }

boot_kind_t boot_classify(int from_light, const wake_check_t* w, int held)
{
    int periodic = is_periodic(w) && !held;
    boot_kind_t k;
    if (from_light)
        k = periodic ? BOOT_KIND_PERIODIC_LIGHT : BOOT_KIND_NORMAL_LIGHT;
    else if (!w || w->primary == WAKE_REASON_UNKNOWN)
        k = BOOT_KIND_COLD;
    else
        k = periodic ? BOOT_KIND_PERIODIC_DEEP : BOOT_KIND_NORMAL_DEEP;
    s_last = k;
    ESP_LOGI(TAG, "%s hibernate=%d apps=%u", boot_kind_name(k), s_hibernate, s_n);
    return k;
}

boot_kind_t boot_take_reset(void)
{
    wake_check_t w = boot_check_why_awake();
    boot_kind_t k = boot_classify(0, &w, boot_button_held());
    if (k != BOOT_KIND_PERIODIC_DEEP) return k;
    /* The ULP already ticked. Do not enter dplbs and do not restore apps. */
    ESP_LOGI(TAG, "periodic deep: back to sleep, state machine not entered");
    esp_sleep_enable_timer_wakeup(5ULL * 60ULL * 1000000ULL);
#ifdef CONFIG_ULP_COPROC_ENABLED
    esp_sleep_enable_ulp_wakeup();
#endif
    esp_deep_sleep_start();
    return k;
}

int boot_wants_restore(void)
{
    return s_last == BOOT_KIND_NORMAL_DEEP && s_hibernate;
}

int boot_app_count(void) { return s_n; }

const char* boot_app_name(int i)
{
    if (i < 0 || i >= s_n) return "";
    return s_names[i];
}

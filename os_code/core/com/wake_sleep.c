#include "wake_sub.h"
#include "os_code/yapSys/yap_backend.h"
#include "hardware/wiring/wiring.h"
#include "driver/gpio.h"
#include "esp_sleep.h"
#include "esp_log.h"

static const char* TAG = "wake";

void wake_sleep_if_idle(void)
{
    if (!wake_wants_sleep()) return;
    esp_sleep_enable_timer_wakeup(5ULL * 60ULL * 1000000ULL);
#ifdef CONFIG_ULP_COPROC_ENABLED
    esp_sleep_enable_ulp_wakeup();
#endif
    if (yap_tx_armed()) {
        gpio_wakeup_enable(LORA_DIO1, GPIO_INTR_HIGH_LEVEL);
        esp_sleep_enable_gpio_wakeup();
    }
    ESP_LOGI(TAG, "light sleep");
    esp_light_sleep_start();
}

void wake_service_return(void)
{
    wake_on_cpu_return();
    wake_sleep_if_idle();
}

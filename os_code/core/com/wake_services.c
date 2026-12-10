#include "wake_sub.h"
#include "os_code/yapSys/yap_backend.h"
#include "os_code/core/notification_sys/rs_notif_dispatcher.h"
#include "hardware/drivers/heartMonitor/heartrate_sensor.h"
#include "hardware/drivers/heartMonitor/hr_live.h"
#include "hardware/drivers/accel/motion_svc.h"
#include "hardware/drivers/audio/audio.h"
#include "hardware/drivers/power/charge_policy.h"
#include "hardware/wiring/wiring.h"
#include "os_code/core/com/ble_link.h"
#include "driver/gpio.h"
#include "esp_log.h"

static const char* TAG = "wake";
static int charge_logged;

static void on_lora(wake_reason_t reason, void* user)
{
    (void)reason; (void)user;
    yap_lora_kick();
}

static void on_notif(wake_reason_t reason, void* user)
{
    (void)reason; (void)user;
    notification_process();
}

static void on_hr(wake_reason_t reason, void* user)
{
    (void)reason; (void)user;
    if (hr_live_state() == HR_LIVE_RUNNING) return;
    max30102_wake_sample();
}

static void on_shake(wake_reason_t reason, void* user)
{
    motion_snap_t m;
    (void)reason; (void)user;
    motion_get(&m);
    ESP_LOGI(TAG, "shake lin=%.2f up=%s", m.lin_g, motion_up_str(m.up));
    if (m.moving) audio_tone(1760);
}

static void on_ble(wake_reason_t reason, void* user)
{
    (void)reason; (void)user;
    ble_link_heartbeat();
}

static void on_charge(wake_reason_t reason, void* user)
{
    (void)reason; (void)user;
    if (CHARGE_BEEP == GPIO_NUM_NC) {
        if (!charge_logged) {
            ESP_LOGI(TAG, "charge beep has no pin");
            charge_logged = 1;
        }
        return;
    }
    if (charge_state() == CHG_FULL) audio_tone(880);
}

void wake_services_init(void)
{
    wake_listen("lora", WAKE_REASON_PERIODIC, on_lora, 0);
    wake_listen("notif-alarm", WAKE_REASON_ALARM, on_notif, 0);
    wake_listen("notif-timer", WAKE_REASON_TIMER, on_notif, 0);
    wake_listen("hr", WAKE_REASON_PERIODIC, on_hr, 0);
    wake_listen("shake", WAKE_REASON_SENSOR_PING, on_shake, 0);
    wake_listen("ble", WAKE_REASON_PERIODIC, on_ble, 0);
    wake_listen("charge", WAKE_REASON_PERIODIC, on_charge, 0);
    ESP_LOGI(TAG, "listeners registered");
}

#include "rs_notif_dispatcher.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "shared_state.h"   // This now properly declares ULP variables
#include <string.h>         // For memset, strncpy
#include "shared_state.h"
// shared_state.c

#include "hardware/drivers/audio/audio.h"      
static const char* TAG = "NOTIF";

#define MAX_NOTIFICATIONS 8
static Notification notifs[MAX_NOTIFICATIONS];
static uint8_t notif_count = 0;

void notification_system_init(void) {
    notif_count = 0;
    memset(notifs, 0, sizeof(notifs));
    shared_state_init();                    // Initialize ULP interface
    ESP_LOGI(TAG, "Notification system ready (using local + ULP)");
}



bool notification_post(const char* title, const char* msg, uint8_t duration_s,
                       bool immediate, bool run_even_sleep, uint8_t loudness, bool buzzer) {
    
    if (notif_count >= MAX_NOTIFICATIONS) return false;

    Notification* n = &notifs[notif_count++];
    n->id = notif_count;  // simple ID
    n->duration_s = duration_s ? duration_s : 30;
    n->loudness = loudness;
    n->use_buzzer = buzzer;
    n->run_even_when_sleep = run_even_sleep;
    n->immediate = immediate;
    n->timestamp = (uint32_t)(esp_timer_get_time() / 1000000ULL);

    strncpy(n->title, title ? title : "Alert", sizeof(n->title)-1);
    strncpy(n->message, msg ? msg : "", sizeof(n->message)-1);

    ESP_LOGI(TAG, "Posted: %s", n->title);

    if (immediate) {
        // TODO: call your alert handler here
    }

    return true;
}

void notification_process(void)
{
    for (int i = 0; i < notif_count; ++i) {
        Notification* n = &notifs[i];
        if (!n->run_even_when_sleep && !n->immediate) continue;
        if (n->use_buzzer) audio_tone(n->loudness ? 440 + n->loudness * 20 : 440);
        ESP_LOGI(TAG, "fired: %s", n->title);
        n->run_even_when_sleep = false;
        n->immediate = false;
    }
}

void ulp_add_alarm_from_main(uint8_t hour, uint8_t minute, uint8_t days, bool enabled, bool vibrate, bool repeat_daily)
{
    extern uint8_t ulp_alarm0_hh __attribute__((weak));
    extern uint8_t ulp_alarm0_mm __attribute__((weak));
    extern uint8_t ulp_alarm_enabled __attribute__((weak));
    (void)days; (void)vibrate; (void)repeat_daily;
    if (!&ulp_alarm0_hh || !&ulp_alarm0_mm || !&ulp_alarm_enabled) {
        ESP_LOGW(TAG, "alarm %02d:%02d, ULP symbols absent", hour, minute);
        return;
    }
    ulp_alarm0_hh = hour;
    ulp_alarm0_mm = minute;
    if (enabled) ulp_alarm_enabled |= 1u;
    else ulp_alarm_enabled &= ~1u;
    ESP_LOGI(TAG, "alarm %02d:%02d %s", hour, minute, enabled ? "on" : "off");
}

void ulp_add_timer_from_main(uint32_t seconds, uint8_t id)
{
    extern uint16_t ulp_timer0_remain_min __attribute__((weak));
    extern uint16_t ulp_timer1_remain_min __attribute__((weak));
    extern uint16_t ulp_timer2_remain_min __attribute__((weak));
    extern uint8_t ulp_timer_running __attribute__((weak));
    uint16_t mins = (uint16_t)((seconds + 59) / 60);
    uint16_t* slot = 0;
    if (!mins) mins = 1;
    if (id > 2) id = 0;
    if (!&ulp_timer_running) {
        ESP_LOGW(TAG, "timer %u, ULP symbols absent", (unsigned)seconds);
        return;
    }
    if (id == 0 && &ulp_timer0_remain_min) slot = &ulp_timer0_remain_min;
    if (id == 1 && &ulp_timer1_remain_min) slot = &ulp_timer1_remain_min;
    if (id == 2 && &ulp_timer2_remain_min) slot = &ulp_timer2_remain_min;
    if (!slot) return;
    *slot = mins;
    ulp_timer_running |= (uint8_t)(1u << id);
    ESP_LOGI(TAG, "timer %u set to %u min", id, mins);
}
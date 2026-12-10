#include "wake_sub.h"
#include "esp_log.h"
#include <string.h>

static const char* TAG = "wake";

#define WAKE_SUB_MAX 16
#define WAKE_NAME 24

typedef struct {
    char name[WAKE_NAME];
    wake_reason_t reason;
    uint32_t seen;
    int used;
} wake_sub_t;

static wake_sub_t subs[WAKE_SUB_MAX];
static wake_resume_fn resume_fn;
static wake_check_t last_wake;
static int have_last;
static uint32_t wake_gen;

static uint32_t bit_for(wake_reason_t r)
{
    switch (r) {
        case WAKE_REASON_BUTTON_PUSH:       return WAKE_MSG_BUTTON;
        case WAKE_REASON_SENSOR_PING:       return WAKE_MSG_SHAKE;
        case WAKE_REASON_GENERIC_INTERRUPT: return WAKE_MSG_GPIO;
        case WAKE_REASON_POWER_RESTORED:    return WAKE_MSG_POWER;
        case WAKE_REASON_TIMER:             return WAKE_MSG_TIMER;
        case WAKE_REASON_ALARM:             return WAKE_MSG_ALARM;
        case WAKE_REASON_PERIODIC:          return WAKE_MSG_PERIODIC;
        case WAKE_REASON_ULP:               return WAKE_MSG_ULP;
        case WAKE_REASON_FORCE:             return WAKE_MSG_FORCE;
        default:                            return 0;
    }
}

static int matches(wake_reason_t sub, const wake_check_t* w)
{
    if (!w || sub == WAKE_REASON_UNKNOWN) return 0;
    if (w->primary == sub) return 1;
    uint32_t bit = bit_for(sub);
    return bit && (w->reasons & bit);
}

static void deliver(const char* app, wake_reason_t reason)
{
    if (resume_fn) {
        resume_fn(app, reason);
        return;
    }
    ESP_LOGW(TAG, "%s for '%s', no resume hook", wake_reason_name(reason), app);
}

void wake_set_resume(wake_resume_fn fn)
{
    resume_fn = fn;
}

static void deliver_once(wake_sub_t* s)
{
    if (!have_last || !matches(s->reason, &last_wake)) return;
    if (s->seen == wake_gen) return;
    s->seen = wake_gen;
    deliver(s->name, s->reason);
}

esp_err_t wake_subscribe(const char* app, wake_reason_t reason)
{
    int free_i = -1;
    if (!app || !app[0] || reason <= WAKE_REASON_UNKNOWN || reason >= WAKE_REASON_COUNT)
        return ESP_ERR_INVALID_ARG;
    for (int i = 0; i < WAKE_SUB_MAX; ++i) {
        if (!subs[i].used) {
            if (free_i < 0) free_i = i;
            continue;
        }
        if (subs[i].reason == reason && strncmp(subs[i].name, app, WAKE_NAME) == 0) {
            deliver_once(&subs[i]);
            return ESP_OK;
        }
    }
    if (free_i < 0) {
        ESP_LOGE(TAG, "subscribe list full, '%s' not added", app);
        return ESP_ERR_NO_MEM;
    }
    memset(&subs[free_i], 0, sizeof(subs[free_i]));
    strncpy(subs[free_i].name, app, WAKE_NAME - 1);
    subs[free_i].reason = reason;
    subs[free_i].used = 1;
    ESP_LOGI(TAG, "'%s' subscribed to %s", app, wake_reason_name(reason));
    deliver_once(&subs[free_i]);
    return ESP_OK;
}

void wake_unsubscribe(const char* app)
{
    if (!app) return;
    for (int i = 0; i < WAKE_SUB_MAX; ++i) {
        if (subs[i].used && strncmp(subs[i].name, app, WAKE_NAME) == 0)
            subs[i].used = 0;
    }
}

void wake_dispatch(const wake_check_t* why)
{
    int n = 0;
    if (!why) return;
    last_wake = *why;
    have_last = 1;
    if (why->primary == WAKE_REASON_UNKNOWN && !why->reasons) {
        ESP_LOGI(TAG, "no wake reason");
        return;
    }
    if (++wake_gen == 0) wake_gen = 1;
    for (int i = 0; i < WAKE_SUB_MAX; ++i) {
        if (!subs[i].used || !matches(subs[i].reason, why)) continue;
        deliver_once(&subs[i]);
        n++;
    }
    if (!n) {
        ESP_LOGI(TAG, "%s, no subscriber", wake_reason_name(why->primary));
    }
}

wake_check_t wake_last(void)
{
    return last_wake;
}

void wake_on_cpu_return(void)
{
    wake_check_t w = boot_check_why_awake();
    wake_dispatch(&w);
}

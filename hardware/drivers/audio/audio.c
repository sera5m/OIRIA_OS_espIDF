#include "audio.h"
#include "hardware/wiring/wiring.h"
#include "driver/ledc.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char* TAG = "audio";

#define AUDIO_SPEED LEDC_LOW_SPEED_MODE
#define AUDIO_TIMER LEDC_TIMER_1
#define AUDIO_CHAN  LEDC_CHANNEL_1
#define AUDIO_BITS  10
#define AUDIO_HZ_MIN 20
#define AUDIO_HZ_MAX 16000

static int pin = -1;
static int inited;
static int busy;

static esp_err_t config_timer(int hz)
{
    ledc_timer_config_t t = {
        .speed_mode = AUDIO_SPEED,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = AUDIO_TIMER,
        .freq_hz = (uint32_t)hz,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    return ledc_timer_config(&t);
}

esp_err_t audio_init(int gpio)
{
    int g = gpio < 0 ? (int)BUZZER_PIN : gpio;
    esp_err_t e = config_timer(1000);
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "timer: %s", esp_err_to_name(e));
        return e;
    }
    ledc_channel_config_t c = {
        .gpio_num = g,
        .speed_mode = AUDIO_SPEED,
        .channel = AUDIO_CHAN,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = AUDIO_TIMER,
        .duty = 0,
        .hpoint = 0,
    };
    e = ledc_channel_config(&c);
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "channel gpio %d: %s", g, esp_err_to_name(e));
        return e;
    }
    pin = g;
    inited = 1;
    busy = 0;
    ESP_LOGI(TAG, "buzzer gpio %d", g);
    return ESP_OK;
}

esp_err_t audio_stop(void)
{
    if (!inited) return ESP_OK;
    ledc_stop(AUDIO_SPEED, AUDIO_CHAN, 0);
    busy = 0;
    return ESP_OK;
}

esp_err_t audio_tone(int hz)
{
    esp_err_t e;
    if (hz == 0) return audio_stop();
    if (hz < AUDIO_HZ_MIN || hz > AUDIO_HZ_MAX) return ESP_ERR_INVALID_ARG;
    if (!inited) {
        e = audio_init(-1);
        if (e != ESP_OK) return e;
    }
    e = config_timer(hz);
    if (e != ESP_OK) return e;
    e = ledc_set_duty(AUDIO_SPEED, AUDIO_CHAN, (1u << AUDIO_BITS) / 2);
    if (e != ESP_OK) return e;
    e = ledc_update_duty(AUDIO_SPEED, AUDIO_CHAN);
    if (e != ESP_OK) return e;
    busy = 1;
    return ESP_OK;
}

esp_err_t audio_play(const audio_note_t* notes, int n)
{
    if (!notes || n < 0) return ESP_ERR_INVALID_ARG;
    for (int i = 0; i < n; ++i) {
        esp_err_t e = audio_tone(notes[i].hz);
        if (e != ESP_OK) return e;
        if (notes[i].ms) vTaskDelay(pdMS_TO_TICKS(notes[i].ms));
    }
    return audio_stop();
}

int audio_busy(void) { return busy; }
int audio_gpio(void) { return pin; }

#pragma once
/* The buzzer. One pin, square tones.
   The S3 has no DAC. BUZZER_PIN (GPIO 2) is the buzzer. siggen is the
   function generator on its own LEDC timer and its own pin. This uses
   timer 1 and channel 1, so a tone and a wave can both run.
   A clip is a list of notes. This does not play a file. */
#include "esp_err.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint16_t hz;   /* 0 is a rest */
    uint16_t ms;
} audio_note_t;

/* gpio < 0 uses BUZZER_PIN. A second init moves the pin. */
esp_err_t audio_init(int gpio);
/* Square wave, 50% duty. 0 stops. 20 Hz .. 16 kHz. */
esp_err_t audio_tone(int hz);
esp_err_t audio_stop(void);
/* Plays notes in the caller, then stops. Do not call this from the
   compositor. A later audio_tone or audio_stop replaces the current one
   only between notes. */
esp_err_t audio_play(const audio_note_t* notes, int n);
int audio_busy(void);
int audio_gpio(void);

#ifdef __cplusplus
}
#endif

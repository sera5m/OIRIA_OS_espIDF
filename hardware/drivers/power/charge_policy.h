#pragma once
/*
 * Charge policy. Sits on the TP4056 CE pin and a fuel gauge.
 * Why: trickle charging a full cell is how packs die.
 * How: charge until 95, then hold CE off. Full at 99.
 * Default is off until conf loads. Recovery forces it on.
 * Connection: env power.charge and power.soc. LED on GPIO 48.
 */
#include "esp_err.h"
#include <stdint.h>

typedef enum {
    CHG_OFF = 0,
    CHG_CHARGING,
    CHG_HOLD,
    CHG_FULL,
    CHG_BAD
} charge_state_t;

esp_err_t charge_start(void);
void      charge_set_enabled(int on);
void      charge_set_recovery(int on);
void      charge_set_soc(int percent);
void      charge_set_fault(int on);
charge_state_t charge_state(void);
int       charge_soc(void);
const char* charge_state_str(charge_state_t s);

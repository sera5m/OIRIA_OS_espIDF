#pragma once
/*
 * DS3231 RTC. I2C 0x68.
 * Why: BOM has it. Time should not depend on the S3's RTC alone.
 * How: state machine. Probe reads register 0. Read returns seconds.
 * Connection: hrs_ds3231.h. Boot table sees it. Absent is degraded.
 * Stub: alarm and temperature are not implemented.
 */
#include "esp_err.h"
#include "dev_sm.h"

esp_err_t ds3231_probe(void* ctx);
esp_err_t ds3231_read_seconds(uint8_t* out);
dev_sm_t  ds3231_state(void);

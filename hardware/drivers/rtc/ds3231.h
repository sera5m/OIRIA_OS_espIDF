#pragma once
#include "esp_err.h"
#include "dev_sm.h"
typedef struct { uint8_t sec, min, hour, day, month; uint16_t year; } ds3231_time_t;
esp_err_t ds3231_probe(void* ctx);
esp_err_t ds3231_read_time(ds3231_time_t* out);
esp_err_t ds3231_set_time(const ds3231_time_t* t);
esp_err_t ds3231_read_seconds(uint8_t* out);
dev_sm_t  ds3231_state(void);

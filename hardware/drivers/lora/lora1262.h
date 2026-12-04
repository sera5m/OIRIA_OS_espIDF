#pragma once
#include "esp_err.h"
#include "dev_sm.h"
#include <stddef.h>
#include <stdint.h>
esp_err_t lora1262_probe(void* ctx);
esp_err_t lora1262_set_standby(void);
esp_err_t lora1262_send(const uint8_t* payload, size_t n);
dev_sm_t  lora1262_state(void);

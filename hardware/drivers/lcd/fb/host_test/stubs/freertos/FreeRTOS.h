#pragma once
#include <stdint.h>
typedef uint32_t TickType_t;
#define portMAX_DELAY 0xFFFFFFFFu
#ifndef configTICK_RATE_HZ
#define configTICK_RATE_HZ 100
#endif
#define pdMS_TO_TICKS(ms) ((TickType_t)(((uint64_t)(ms) * configTICK_RATE_HZ) / 1000u))
#define pdTRUE 1
#define pdFALSE 0

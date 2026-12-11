#pragma once
#include <stdint.h>
#include "esp_attr.h"
#include <stdbool.h>
#include "ulp_riscv.h"
#include "wake_bits.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Shared RTC variables between ULP RISC-V and main CPU.
 * After ESP-IDF ULP build these appear as ulp_hour, ulp_minute, etc.
 * Do NOT use C arrays – IDF flattens them into a single uint32_t.
 * ULP is expected to be woken once per minute by the ULP timer.
 */

extern RTC_DATA_ATTR uint8_t hour;
extern RTC_DATA_ATTR uint8_t minute;
extern RTC_DATA_ATTR bool    wake_main_now;
extern RTC_DATA_ATTR uint8_t wake_reason;

/* Same bits as WAKE_MSG_*. Names kept so the ULP source stays readable. */
#define ULP_WAKE_PERIODIC   WAKE_MSG_PERIODIC
#define ULP_WAKE_ALARM      WAKE_MSG_ALARM
#define ULP_WAKE_TIMER      WAKE_MSG_TIMER
#define ULP_WAKE_MANUAL     WAKE_MSG_FORCE
#define ULP_WAKE_SHAKE      WAKE_MSG_SHAKE
#define ULP_WAKE_FORCE      WAKE_MSG_FORCE

// Main CPU (or BMA path) sets this; ULP ORs it into wake_reason on next tick.
extern RTC_DATA_ATTR uint8_t force_tag;

#define ULP_TIMER_COUNT 3
extern RTC_DATA_ATTR uint16_t timer0_remain_min;
extern RTC_DATA_ATTR uint16_t timer1_remain_min;
extern RTC_DATA_ATTR uint16_t timer2_remain_min;
extern RTC_DATA_ATTR uint8_t  timer_running;

#define ULP_ALARM_COUNT 4
extern RTC_DATA_ATTR uint8_t alarm0_hh;
extern RTC_DATA_ATTR uint8_t alarm0_mm;
extern RTC_DATA_ATTR uint8_t alarm1_hh;
extern RTC_DATA_ATTR uint8_t alarm1_mm;
extern RTC_DATA_ATTR uint8_t alarm2_hh;
extern RTC_DATA_ATTR uint8_t alarm2_mm;
extern RTC_DATA_ATTR uint8_t alarm3_hh;
extern RTC_DATA_ATTR uint8_t alarm3_mm;
extern RTC_DATA_ATTR uint8_t alarm_enabled;
extern RTC_DATA_ATTR uint8_t alarm_fired;

#ifdef __cplusplus
}
#endif

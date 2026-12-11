#pragma once
/* One wake reason. The ULP and the main CPU both use these values.
   The enum is the single best reason. The bits can be combined in the
   RTC byte ulp_wake_reason. Do not invent a second numbering. */
#include <stdint.h>

typedef enum {
    WAKE_REASON_UNKNOWN = 0,
    WAKE_REASON_BUTTON_PUSH,
    WAKE_REASON_SENSOR_PING,
    WAKE_REASON_GENERIC_INTERRUPT,
    WAKE_REASON_POWER_RESTORED,
    WAKE_REASON_TIMER,
    WAKE_REASON_ALARM,
    WAKE_REASON_PERIODIC,
    WAKE_REASON_ULP,
    WAKE_REASON_FORCE,
    WAKE_REASON_COUNT
} wake_reason_t;

#define WAKE_MSG_NONE     0
#define WAKE_MSG_ULP      (1u << 0)
#define WAKE_MSG_ALARM    (1u << 1)
#define WAKE_MSG_TIMER    (1u << 2)
#define WAKE_MSG_PERIODIC (1u << 3)
#define WAKE_MSG_GPIO     (1u << 4)
#define WAKE_MSG_SHAKE    (1u << 5)
#define WAKE_MSG_FORCE    (1u << 6)
#define WAKE_MSG_BUTTON   (1u << 7)
#define WAKE_MSG_POWER    (1u << 8)

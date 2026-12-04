#pragma once
/*
 * Shared device state machine.
 * Why: every driver was inventing its own states. One set means the
 * boot table and the app API can ask "is it ready" the same way.
 * How: IDLE -> PROBE -> READY. SLEEP is gated power. ERROR is a failed probe.
 * Connection: device_table status maps PRESENT from READY, ABSENT from a
 * probe that returns NOT_FOUND.
 */
typedef enum {
    DEV_SM_IDLE = 0,
    DEV_SM_PROBE,
    DEV_SM_READY,
    DEV_SM_SLEEP,
    DEV_SM_ERROR
} dev_sm_t;

static inline const char* dev_sm_str(dev_sm_t s) {
    switch (s) {
        case DEV_SM_IDLE:  return "idle";
        case DEV_SM_PROBE: return "probe";
        case DEV_SM_READY: return "ready";
        case DEV_SM_SLEEP: return "sleep";
        case DEV_SM_ERROR: return "error";
        default:           return "?";
    }
}

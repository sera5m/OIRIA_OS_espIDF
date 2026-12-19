/*
 * dplbs.h — data-table polymorphic lean boot system
 *
 * Ordered state machine. Merges serial rescue, time, ULP, boot reason,
 * device table, and the existing stage functions. Does not remove capabilities.
 *
 * Sequence:
 *   DEBUG_TERM → TIME → ULP → BOOT_REASON → EMERGENCY_EXIT →
 *   LIGHT_HW → MEDIUM_HW (card + os.conf) →
 *   then, once the role is known:
 *   SCREEN (unless puppet) → TABLE_CHECK → ROLE_RESOLVE →
 *   HEAVY_HW (unless puppet) → OPTIONAL
 *
 * The menu or /bootseq can pick the role before this runs. Otherwise
 * the loaded os.conf does.
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "boot_role.hpp"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    DPLBS_S_DEBUG_TERM = 0,
    DPLBS_S_TIME,
    DPLBS_S_ULP,
    DPLBS_S_BOOT_REASON,
    DPLBS_S_EMERGENCY_EXIT,
    DPLBS_S_LIGHT_HW,
    DPLBS_S_SCREEN,
    DPLBS_S_TABLE_CHECK,
    DPLBS_S_MEDIUM_HW,
    DPLBS_S_HEAVY_HW,
    DPLBS_S_OPTIONAL,
    DPLBS_S_ROLE_RESOLVE,
    DPLBS_S_DONE,
    DPLBS_S_RESCUE          /* stayed in rescue; apps not started */
} dplbs_state_t;

typedef struct {
    dplbs_state_t state;
    bool          rescue;
    boot_role_t   early_role;
    /* full wake record so later states can act on it */
    int           wake_primary;
    uint32_t      wake_reasons;
    bool          force_wake;
    uint8_t       ulp_raw;
    /* set when force_wake: later PM / sleep must not re-enter until handled */
    bool          stay_awake;
} dplbs_ctx_t;

/* Run the sequence for the given role. Returns final state.
   All existing stage functions are called from inside the states.
   rescue is set if a critical device failed or emergency exit requested. */
dplbs_state_t dplbs_run(boot_role_t role, dplbs_ctx_t* ctx);

/* Name of a state, for logs. */
const char* dplbs_state_name(dplbs_state_t s);

#ifdef __cplusplus
}
#endif

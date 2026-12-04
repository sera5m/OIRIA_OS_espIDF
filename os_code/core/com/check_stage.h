#pragma once
/*
 * Shared check vocabulary.
 *
 * Stage and result are different enums. Never increment one
 * to get the other. A loop over stage stops at DONE.
 * A loop over result is a classification, not a progression.
 *
 * Used by the hardware check and any later kernel check.
 */
#include <stdint.h>

typedef enum {
    CHECK_STAGE_INIT = 0,
    CHECK_STAGE_SEARCH,
    CHECK_STAGE_DONE
} check_stage_t;

typedef enum {
    CHECK_OK = 0,
    CHECK_DEGRADED,
    CHECK_MISSING,
    CHECK_UNKNOWN
} check_result_t;

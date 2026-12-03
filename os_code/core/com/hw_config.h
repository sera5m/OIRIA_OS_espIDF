#pragma once
/*
 * Hardware configurations. The device table has a default criticality.
 * A config overrides it. Rescue only needs a screen and an input.
 * Bench is bare and flags that. Shipping expects the full set.
 */
#include "device_table.h"

typedef enum {
    HW_CFG_RESCUE = 0,   /* screen + input. everything else optional */
    HW_CFG_BENCH,        /* bare. flag missing, do not rescue unless screen/input gone */
    HW_CFG_SHIPPING,     /* full watch. sensors and radios expected */
    HW_CFG_XL,           /* shipping plus extra storage / radios */
    HW_CFG_HANDHELD,     /* co-processor, i2c keyboard. not established */
    HW_CFG_COUNT
} hw_config_t;

const char* hw_config_name(hw_config_t c);
hw_config_t hw_config_from_name(const char* name);

/* Returns 1 and writes crit if the config names the device. 0 if not. */
int hw_config_crit(hw_config_t cfg, const char* device, device_criticality_t* out);

void hw_config_set(hw_config_t c);
hw_config_t hw_config_get(void);

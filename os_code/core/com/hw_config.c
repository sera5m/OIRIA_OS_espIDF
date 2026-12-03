#include "hw_config.h"
#include <string.h>

static hw_config_t s_cfg = HW_CFG_PRODUCT;

typedef struct {
    const char* device;
    device_criticality_t crit;
} hw_override_t;

/* Rescue: serial only. Screen is pretended if absent. Nothing is critical. */
static const hw_override_t rescue_ov[] = {
    { "st7789",  DEV_CRIT_OPTIONAL },
    { "encoder", DEV_CRIT_OPTIONAL },
    { "button",  DEV_CRIT_OPTIONAL },
    { "cst816",  DEV_CRIT_OPTIONAL },
    { "sd",      DEV_CRIT_OPTIONAL },
    { "bma400",  DEV_CRIT_OPTIONAL },
    { "max30102",DEV_CRIT_OPTIONAL },
    { "ble",     DEV_CRIT_OPTIONAL },
    { "lora1262",DEV_CRIT_OPTIONAL },
    { "usb_ser", DEV_CRIT_OPTIONAL },
};

/* Bench: bare. Flag missing, only screen is critical. */
static const hw_override_t bench_ov[] = {
    { "st7789",  DEV_CRIT_CRITICAL },
    { "encoder", DEV_CRIT_DEGRADED },
    { "button",  DEV_CRIT_DEGRADED },
    { "sd",      DEV_CRIT_DEGRADED },
    { "bma400",  DEV_CRIT_OPTIONAL },
    { "max30102",DEV_CRIT_OPTIONAL },
    { "ble",     DEV_CRIT_OPTIONAL },
    { "lora1262",DEV_CRIT_OPTIONAL },
};

/* Shipping: full watch. */
static const hw_override_t shipping_ov[] = {
    { "st7789",  DEV_CRIT_CRITICAL },
    { "encoder", DEV_CRIT_CRITICAL },
    { "button",  DEV_CRIT_DEGRADED },
    { "cst816",  DEV_CRIT_DEGRADED },
    { "sd",      DEV_CRIT_DEGRADED },
    { "bma400",  DEV_CRIT_DEGRADED },
    { "max30102",DEV_CRIT_DEGRADED },
    { "ble",     DEV_CRIT_DEGRADED },
    { "lora1262",DEV_CRIT_OPTIONAL },
    { "usb_ser", DEV_CRIT_OPTIONAL },
};

static const struct {
    const hw_override_t* rows;
    int count;
} tables[HW_CFG_COUNT] = {
    [HW_CFG_RESCUE]   = { rescue_ov,   sizeof(rescue_ov)/sizeof(rescue_ov[0]) },
    [HW_CFG_DEFAULT]    = { bench_ov,    sizeof(bench_ov)/sizeof(bench_ov[0]) },
    [HW_CFG_PRODUCT] = { shipping_ov, sizeof(shipping_ov)/sizeof(shipping_ov[0]) },
};

const char* hw_config_name(hw_config_t c) {
    switch (c) {
        case HW_CFG_RESCUE:  return "rescue";
        case HW_CFG_DEFAULT: return "default";
        case HW_CFG_PRODUCT: return "product";
        default:              return "?";
    }
}

hw_config_t hw_config_from_name(const char* name) {
    if (!name) return HW_CFG_PRODUCT;
    if (!strcasecmp(name, "rescue"))  return HW_CFG_RESCUE;
    if (!strcasecmp(name, "default") || !strcasecmp(name, "bench")) return HW_CFG_DEFAULT;
    if (!strcasecmp(name, "product") || !strcasecmp(name, "shipping")) return HW_CFG_PRODUCT;
    return HW_CFG_PRODUCT;
}

int hw_config_crit(hw_config_t cfg, const char* device, device_criticality_t* out) {
    if (cfg >= HW_CFG_COUNT || !device || !out) return 0;
    const hw_override_t* rows = tables[cfg].rows;
    int n = tables[cfg].count;
    for (int i = 0; i < n; ++i) {
        if (!strcasecmp(rows[i].device, device)) { *out = rows[i].crit; return 1; }
    }
    return 0;
}

void hw_config_set(hw_config_t c) { if (c < HW_CFG_COUNT) s_cfg = c; }
hw_config_t hw_config_get(void) { return s_cfg; }

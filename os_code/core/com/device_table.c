#include "device_table.h"
#include "esp_log.h"
#include <string.h>

static const char* TAG = "devtab";

device_entry_t g_device_table[DEV_TABLE_MAX];
int            g_device_table_count = 0;

/* Stub probes. Real ones are weak-linked from their drivers.
   If the driver is not built, the stub returns NOT_FOUND. */
static esp_err_t probe_bma400(void* ctx) {
    (void)ctx;
    /* Real probe lives in bma400_driver. Weak symbol or direct call later. */
    return ESP_ERR_NOT_FOUND;
}
static esp_err_t probe_max30102(void* ctx) { (void)ctx; return ESP_ERR_NOT_FOUND; }
static esp_err_t probe_st7789(void* ctx)   { (void)ctx; return ESP_ERR_NOT_FOUND; }
static esp_err_t probe_cst816(void* ctx)   { (void)ctx; return ESP_ERR_NOT_FOUND; }
static esp_err_t probe_sd(void* ctx)       { (void)ctx; return ESP_ERR_NOT_FOUND; }

const driver_reg_t g_driver_registry[] = {
    { "st7789",   DEV_CLASS_DISPLAY,  DEV_CRIT_CRITICAL, "panel",          probe_st7789,   NULL },
    { "cst816",   DEV_CLASS_INPUT,    DEV_CRIT_DEGRADED, "touch",          probe_cst816,   NULL },
    { "encoder",  DEV_CLASS_INPUT,    DEV_CRIT_DEGRADED, "knob",           NULL,           NULL },
    { "bma400",   DEV_CLASS_SENSOR,   DEV_CRIT_DEGRADED, "accel, shake",   probe_bma400,   NULL },
    { "max30102", DEV_CLASS_SENSOR,   DEV_CRIT_OPTIONAL, "hr, spo2",       probe_max30102, NULL },
    { "sd",       DEV_CLASS_STORAGE,  DEV_CRIT_DEGRADED, "microsd",        probe_sd,       NULL },
    { "ble",      DEV_CLASS_WIRELESS, DEV_CRIT_OPTIONAL, "bt link",        NULL,           NULL },
    { "usb_ser",  DEV_CLASS_USB,      DEV_CRIT_OPTIONAL, "serial console", NULL,           NULL },
};
const int g_driver_registry_count = sizeof(g_driver_registry) / sizeof(g_driver_registry[0]);

static const char* status_str(device_status_t s) {
    switch (s) {
        case DEV_STATUS_PROBE:   return "probe";
        case DEV_STATUS_PRESENT: return "present";
        case DEV_STATUS_ABSENT:  return "absent";
        case DEV_STATUS_ERROR:   return "error";
        case DEV_STATUS_VIRTUAL: return "virtual";
        default:                 return "unknown";
    }
}

static const char* crit_str(device_criticality_t c) {
    switch (c) {
        case DEV_CRIT_OPTIONAL:  return "opt";
        case DEV_CRIT_DEGRADED:  return "deg";
        case DEV_CRIT_CRITICAL:  return "crit";
        default:                 return "?";
    }
}

esp_err_t device_table_boot(bool* rescue_needed) {
    if (rescue_needed) *rescue_needed = false;
    g_device_table_count = 0;

    for (int i = 0; i < g_driver_registry_count && g_device_table_count < DEV_TABLE_MAX; ++i) {
        const driver_reg_t* d = &g_driver_registry[i];
        device_entry_t* e = &g_device_table[g_device_table_count++];
        e->name = d->name;
        e->class_ = d->class_;
        e->criticality = d->criticality;
        e->detail = d->does;
        e->flags = 0;

        if (!d->probe) {
            e->status = DEV_STATUS_PROBE;
            continue;
        }
        esp_err_t err = d->probe(d->probe_ctx);
        if (err == ESP_OK) {
            e->status = DEV_STATUS_PRESENT;
        } else if (err == ESP_ERR_NOT_FOUND) {
            e->status = DEV_STATUS_ABSENT;
        } else {
            e->status = DEV_STATUS_ERROR;
        }

        if (e->status != DEV_STATUS_PRESENT && d->criticality == DEV_CRIT_CRITICAL) {
            ESP_LOGE(TAG, "critical %s failed", d->name);
            if (rescue_needed) *rescue_needed = true;
        }
    }
    return ESP_OK;
}

int device_table_add(const char* name, device_class_t class_,
                     device_criticality_t crit, device_status_t status,
                     const char* detail) {
    if (g_device_table_count >= DEV_TABLE_MAX) return -1;
    device_entry_t* e = &g_device_table[g_device_table_count++];
    e->name = name;
    e->class_ = class_;
    e->criticality = crit;
    e->status = status;
    e->detail = detail ? detail : "";
    e->flags = 0;
    return g_device_table_count - 1;
}

const device_entry_t* device_table_find(const char* name) {
    for (int i = 0; i < g_device_table_count; ++i) {
        if (g_device_table[i].name && strcmp(g_device_table[i].name, name) == 0)
            return &g_device_table[i];
    }
    return NULL;
}

int device_table_count_class(device_class_t class_) {
    int n = 0;
    for (int i = 0; i < g_device_table_count; ++i)
        if (g_device_table[i].class_ == class_ && g_device_table[i].status == DEV_STATUS_PRESENT)
            n++;
    return n;
}

bool device_table_any_critical_failed(void) {
    for (int i = 0; i < g_device_table_count; ++i) {
        const device_entry_t* e = &g_device_table[i];
        if (e->criticality == DEV_CRIT_CRITICAL && e->status != DEV_STATUS_PRESENT)
            return true;
    }
    return false;
}

void device_table_dump(void) {
    ESP_LOGI(TAG, "=== device table (%d) ===", g_device_table_count);
    for (int i = 0; i < g_device_table_count; ++i) {
        const device_entry_t* e = &g_device_table[i];
        ESP_LOGI(TAG, "  %-12s %-8s %-6s %s",
                 e->name ? e->name : "?",
                 status_str(e->status),
                 crit_str(e->criticality),
                 e->detail ? e->detail : "");
    }
    if (device_table_any_critical_failed())
        ESP_LOGW(TAG, "critical device missing — rescue path");
}

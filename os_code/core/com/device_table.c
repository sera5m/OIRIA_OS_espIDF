#include "device_table.h"
#include "hw_config.h"
#include "hardware_auto_regtable.h"
#include "esp_log.h"
#include <string.h>

static const char* TAG = "devtab";

device_entry_t g_device_table[DEV_TABLE_MAX];
int            g_device_table_count = 0;

/* Immutable registry comes from hardware_auto_regtable (generated).
   Mutable runtime state is g_device_table below. */
const driver_reg_t* g_driver_registry = g_hw_auto_registry;
const int           g_driver_registry_count_alias = 0; /* use g_hw_auto_registry_count */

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

    for (int i = 0; i < g_hw_auto_registry_count && g_device_table_count < DEV_TABLE_MAX; ++i) {
        const driver_reg_t* d = &g_driver_registry[i];
        device_entry_t* e = &g_device_table[g_device_table_count++];
        e->name = d->name;
        e->class_ = d->class_;
        device_criticality_t ov;
        if (hw_config_crit(hw_config_get(), d->name, &ov))
            e->criticality = ov;
        else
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

        if (e->status != DEV_STATUS_PRESENT && e->criticality == DEV_CRIT_CRITICAL) {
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
    ESP_LOGI(TAG, "hw config: %s", hw_config_name(hw_config_get()));
    if (hw_config_get() == HW_CFG_DEFAULT)
        ESP_LOGW(TAG, "default: bare hardware, missing devices are expected");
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
    for (int i = 0; i < g_device_table_count; ++i) {
        const device_entry_t* e = &g_device_table[i];
        if (e->criticality == DEV_CRIT_DEGRADED && e->status != DEV_STATUS_PRESENT)
            ESP_LOGW(TAG, "degraded: %s absent, continuing", e->name);
    }
}

void device_table_check(dev_request_t* req) {
    if (!req) return;
    req->state = DEV_REQ_LOOKUP;
    req->found = device_table_find(req->name);
    if (!req->found) {
        /* Not in the runtime table. Is it even a known driver? */
        int known = 0;
        for (int i = 0; i < g_hw_auto_registry_count; ++i)
            if (g_hw_auto_registry[i].name && strcmp(g_hw_auto_registry[i].name, req->name) == 0)
                known = 1;
        req->state = known ? DEV_REQ_MISSING : DEV_REQ_UNKNOWN;
        return;
    }
    if (req->found->status == DEV_STATUS_PRESENT || req->found->status == DEV_STATUS_VIRTUAL) {
        req->state = DEV_REQ_MATCH;
        return;
    }
    /* Absent or error. Critical ask is a miss. Anything less is degraded. */
    req->state = (req->need == DEV_CRIT_CRITICAL) ? DEV_REQ_MISSING : DEV_REQ_DEGRADED;
}

int device_table_check_all(dev_request_t* reqs, int n) {
    int missing = 0;
    for (int i = 0; i < n; ++i) {
        device_table_check(&reqs[i]);
        if (reqs[i].state == DEV_REQ_MISSING || reqs[i].state == DEV_REQ_UNKNOWN)
            missing++;
    }
    return missing;
}

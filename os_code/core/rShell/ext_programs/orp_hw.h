#pragma once
/*
 * ORP hardware bits to device-table names.
 * The app sets bits. The loader turns them into dev_request_t
 * and asks the registry. One list of devices, not two.
 */
#include "orp.h"
#include "os_code/core/com/device_table.h"

static inline int orp_hw_to_requests(uint32_t hw, dev_request_t* out, int max) {
    struct { uint32_t bit; const char* name; } map[] = {
        { ORP_HW_BMA400,   "bma400" },
        { ORP_HW_MAX30102, "max30102" },
        { ORP_HW_DS3231,   "ds3231" },
        { ORP_HW_IST8310,  "ist8310" },
        { ORP_HW_PN532,    "pn532" },
        { ORP_HW_LORA,     "lora1262" },
        { ORP_HW_CST816,   "cst816" },
        { ORP_HW_ST7789,   "st7789" },
        { ORP_HW_SD,       "sd" },
        { ORP_HW_BLE,      "ble" },
        { ORP_HW_GAUGE,    "max17048" },
    };
    int n = 0;
    for (int i = 0; i < (int)(sizeof(map)/sizeof(map[0])) && n < max; ++i) {
        if (hw & map[i].bit) {
            out[n].name = map[i].name;
            out[n].need = DEV_CRIT_CRITICAL;
            out[n].stage = CHECK_STAGE_INIT;
            out[n].result = CHECK_OK;
            out[n].found = 0;
            n++;
        }
    }
    return n;
}

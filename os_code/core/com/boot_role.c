#include "boot_role.hpp"
#include "boot_mode_select.h"
#include "os_conf.h"
#include "os_code/core/rShell/enviroment/env_vars.h"
#include "esp_log.h"
#include "nvs.h"
#include "os_code/core/com/rs_collective_uart.h"
static const char* TAG = "boot_role";

// Optional: force at compile time
// #define CONFIG_RS_BOOT_ROLE  BOOT_ROLE_PUPPET

const char* boot_role_name(boot_role_t r) {
    switch (r) {
        case BOOT_ROLE_TYRANT: return "TYRANT";
        case BOOT_ROLE_PUPPET: return "PUPPET";
        default:               return "SOLO";
    }
}

boot_role_t boot_role_resolve(void) {
#ifdef CONFIG_RS_BOOT_ROLE
    boot_role_t forced = (boot_role_t)CONFIG_RS_BOOT_ROLE;
    ESP_LOGI(TAG, "role from Kconfig: %s", boot_role_name(forced));
    return forced;
#endif
    /* This boot: menu or /bootseq, then the file, then a stale NVS byte. */
    if (boot_role_was_chosen()) {
        boot_role_t r = boot_role_chosen();
        ESP_LOGI(TAG, "role from this boot: %s", boot_role_name(r));
        return r;
    }
    {
        const os_conf_extras_t* e = os_conf_get();
        if (e && e->boot_role_set) {
            ESP_LOGI(TAG, "role from os.conf: %s", boot_role_name(e->boot_role));
            return e->boot_role;
        }
    }
    if (v_env.headless) {
        ESP_LOGI(TAG, "role from os.conf headless → PUPPET");
        return BOOT_ROLE_PUPPET;
    }

    nvs_handle_t h;
    if (nvs_open("rshell", NVS_READONLY, &h) == ESP_OK) {
        uint8_t v = 0xFF;
        if (nvs_get_u8(h, "boot_role", &v) == ESP_OK && v <= BOOT_ROLE_PUPPET) {
            nvs_close(h);
            ESP_LOGI(TAG, "role from NVS: %s", boot_role_name((boot_role_t)v));
            return (boot_role_t)v;
        }
        nvs_close(h);
    }

    ESP_LOGI(TAG, "role default → SOLO");
    return BOOT_ROLE_SOLO;
}

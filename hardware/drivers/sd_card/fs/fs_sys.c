#include "fs_sys.h"
#include "fs_littlefs.h"
#include "esp_log.h"

static const char* TAG = "fs_sys";
static int s_mounted;

esp_err_t fs_sys_mount(void) {
    if (s_mounted) return ESP_OK;
    esp_err_t err = fs_littlefs_mount("/sys", "sys");
    if (err == ESP_OK) {
        s_mounted = 1;
        ESP_LOGI(TAG, "system partition at /sys");
    } else {
        ESP_LOGW(TAG, "system partition not mounted: %s", esp_err_to_name(err));
    }
    return err;
}

esp_err_t fs_sys_unmount(void) {
    if (!s_mounted) return ESP_OK;
    esp_err_t err = fs_littlefs_unmount("/sys");
    if (err == ESP_OK) s_mounted = 0;
    return err;
}

int fs_sys_mounted(void) { return s_mounted; }

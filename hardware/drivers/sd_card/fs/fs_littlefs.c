/*
 * LittleFS mount. Links against joltwallet/littlefs when present.
 * If the headers are absent, the functions return NOT_SUPPORTED.
 */
#include "fs_littlefs.h"
#include "esp_log.h"

static const char* TAG = "fs";

#if __has_include("esp_littlefs.h")
#include "esp_littlefs.h"
#define HAS_LITTLEFS 1
#else
#define HAS_LITTLEFS 0
#endif

esp_err_t fs_littlefs_mount(const char* base, const char* partition_label)
{
#if HAS_LITTLEFS
    esp_vfs_littlefs_conf_t conf = {
        .base_path = base,
        .partition_label = partition_label,
        .format_if_mount_failed = false,
        .dont_mount = false,
    };
    esp_err_t err = esp_vfs_littlefs_register(&conf);
    if (err == ESP_OK)
        ESP_LOGI(TAG, "littlefs mounted at %s", base);
    else
        ESP_LOGE(TAG, "littlefs mount failed: %s", esp_err_to_name(err));
    return err;
#else
    (void)base; (void)partition_label;
    ESP_LOGW(TAG, "littlefs component not present");
    return ESP_ERR_NOT_SUPPORTED;
#endif
}

esp_err_t fs_littlefs_unmount(const char* base)
{
#if HAS_LITTLEFS
    return esp_vfs_littlefs_unregister(base);
#else
    (void)base;
    return ESP_ERR_NOT_SUPPORTED;
#endif
}

esp_err_t fs_littlefs_format(const char* partition_label)
{
#if HAS_LITTLEFS
    return esp_littlefs_format(partition_label);
#else
    (void)partition_label;
    return ESP_ERR_NOT_SUPPORTED;
#endif
}

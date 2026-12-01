#pragma once
#include "esp_err.h"
esp_err_t fs_littlefs_mount(const char* base, const char* partition_label);
esp_err_t fs_littlefs_unmount(const char* base);
esp_err_t fs_littlefs_format(const char* partition_label);

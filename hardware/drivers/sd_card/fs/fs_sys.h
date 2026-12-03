#pragma once
/*
 * 1 MiB on-device partition, mounted at /sys.
 * Survives an app reflash because it is not part of the factory partition.
 * Small files only: config, a note, a script. Not media.
 */
#include "esp_err.h"

esp_err_t fs_sys_mount(void);
esp_err_t fs_sys_unmount(void);
int       fs_sys_mounted(void);

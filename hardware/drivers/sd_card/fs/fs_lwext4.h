#pragma once
/*
 * lwext4 mount over fs_block.
 * Inspection (fs_ext4_list_root) stays. This is the read/write path.
 */
#include "esp_err.h"
#include "fs_manager.h"

esp_err_t fs_lwext4_mount(fs_volume_t* vol, const fs_part_t* part, int read_only);
esp_err_t fs_lwext4_unmount(void);
int       fs_lwext4_mounted(void);

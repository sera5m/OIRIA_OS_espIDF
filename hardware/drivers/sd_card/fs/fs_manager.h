/*
 * Storage manager. Owns the card handle, partition table, and mount state.
 * Detection does not require a successful mount.
 */
#pragma once
#include "esp_err.h"
#include "sdmmc_cmd.h"
#include "fs_partition.h"

typedef enum {
    FS_ACCESS_NONE = 0,
    FS_ACCESS_RW,       /* mounted read/write */
    FS_ACCESS_RO,       /* mounted read-only */
    FS_ACCESS_RAW       /* recognized but not mounted; sector access only */
} fs_access_t;

typedef struct {
    sdmmc_card_t* card;
    uint64_t capacity_bytes;
    uint32_t sector_size;
    fs_part_table_t table;
    fs_access_t access[FS_MAX_PARTS];
    char mount_point[16];
    int mounted_index;          /* which partition is at mount_point, or -1 */
} fs_volume_t;

/* Initialize the card (SPI) and fill capacity. Does not mount. */
/* Attach an already-initialized card. Does not mount. */
esp_err_t fs_attach(fs_volume_t* vol, sdmmc_card_t* card);

/* Read the partition table and probe each partition's filesystem. */
esp_err_t fs_scan(fs_volume_t* vol);

/* Mount the first supported partition (FAT) at /sdcard. */
esp_err_t fs_mount_first(fs_volume_t* vol);

/* Raw sector read. Used for analysis of unsupported partitions. */
esp_err_t fs_read_sectors(fs_volume_t* vol, uint32_t lba, void* buf, size_t count);

/* Print a summary to the log. */
void fs_print_info(const fs_volume_t* vol);

esp_err_t fs_unmount(fs_volume_t* vol);

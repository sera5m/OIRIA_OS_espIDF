/*
 * Identify a filesystem from raw sector data. Does not mount.
 */
#pragma once
#include <stdint.h>
#include <stddef.h>

typedef enum {
    FS_UNKNOWN = 0,
    FS_FAT12,
    FS_FAT16,
    FS_FAT32,
    FS_EXFAT,
    FS_EXT4,
    FS_NTFS,
    FS_RAW
} fs_type_t;

/* Probe the first sector of a partition (or the whole card). */
fs_type_t fs_probe_sector(const uint8_t* sector, size_t len);

const char* fs_type_name(fs_type_t t);

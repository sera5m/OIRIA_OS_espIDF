#pragma once
/*
 * Small NTFS reader. Mount, list, read.
 * Write is a stub. Journal, ACLs, compression, and alternate streams
 * are not here. That is the part that makes ntfs-3g large.
 */
#include "esp_err.h"
#include "fs_manager.h"

#define NTFS_NAME_MAX 64
#define NTFS_LIST_MAX 32

typedef struct {
    char     name[NTFS_NAME_MAX];
    uint64_t mft_no;
    uint64_t size;
    int      is_dir;
} ntfs_dirent_t;

typedef struct {
    int count;
    ntfs_dirent_t entries[NTFS_LIST_MAX];
} ntfs_dir_t;

esp_err_t fs_ntfs_mount(fs_volume_t* vol, const fs_part_t* part);
esp_err_t fs_ntfs_list_root(ntfs_dir_t* out);
esp_err_t fs_ntfs_read(uint64_t mft_no, uint64_t offset, void* buf, size_t len, size_t* got);
int       fs_ntfs_mounted(void);

/* Stub. Returns NOT_SUPPORTED. */
esp_err_t fs_ntfs_write(uint64_t mft_no, uint64_t offset, const void* buf, size_t len);

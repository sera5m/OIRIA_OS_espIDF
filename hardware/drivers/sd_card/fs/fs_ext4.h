/* Decision: ext4 is read-only. Write needs lwext4 and is deferred. */
/*
 * Minimal ext4 reader for analysis. Not a full mount.
 * Reads the superblock and the root directory entries.
 * Full read/write belongs to lwext4; this is the inspection path.
 */
#pragma once
#include "fs_manager.h"

#define FS_EXT4_MAX_ENTRIES 32

typedef struct {
    char name[64];
    uint32_t inode;
    uint8_t type;   /* 1=file 2=dir 7=symlink, from dirent */
} fs_ext4_dirent_t;

typedef struct {
    int count;
    fs_ext4_dirent_t entries[FS_EXT4_MAX_ENTRIES];
} fs_ext4_dir_t;

/* Read root directory entries of an ext4 partition. */
esp_err_t fs_ext4_list_root(fs_volume_t* vol, const fs_part_t* part, fs_ext4_dir_t* out);

/* Journal state from the superblock. 1=clean 2=errors. */
const char* fs_ext4_state_name(uint16_t state);

/* Journal inode is typically 8. Report whether the journal looks dirty. */
typedef struct {
    uint32_t journal_inode;
    uint32_t journal_blocks;
    int      dirty;          /* 1 if superblock state != clean or journal has commit */
} fs_ext4_journal_t;

esp_err_t fs_ext4_journal(fs_volume_t* vol, const fs_part_t* part, fs_ext4_journal_t* out);

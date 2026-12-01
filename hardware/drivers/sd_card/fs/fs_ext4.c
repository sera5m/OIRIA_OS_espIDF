#include "fs_ext4.h"
#include "esp_log.h"
#include <string.h>

static const char* TAG = "fs";

const char* fs_ext4_state_name(uint16_t state)
{
    if (state == 1) return "clean";
    if (state == 2) return "errors";
    return "unknown";
}

/* Inode is 256 bytes on modern ext4. Root is inode 2. */
#define EXT4_INODE_SIZE 256
#define EXT4_ROOT_INO   2

static uint32_t rd32(const uint8_t* p)
{
    return p[0] | (p[1]<<8) | (p[2]<<16) | (p[3]<<24);
}

esp_err_t fs_ext4_list_root(fs_volume_t* vol, const fs_part_t* part, fs_ext4_dir_t* out)
{
    if (!vol || !part || !out) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));

    uint8_t sb_buf[1024];
    if (fs_read_sectors(vol, part->start_lba, sb_buf, 2) != ESP_OK) return ESP_FAIL;
    const uint8_t* sb = sb_buf + 1024;
    if ((sb[56] | (sb[57]<<8)) != 0xEF53) return ESP_ERR_NOT_FOUND;

    uint32_t block_size = 1024u << rd32(sb + 24);
    uint32_t inodes_per_group = rd32(sb + 40);
    uint32_t inode_size = sb[88] | (sb[89]<<8);
    if (inode_size == 0) inode_size = EXT4_INODE_SIZE;
    uint32_t first_data_block = rd32(sb + 20);

    /* Group descriptor is the block after the superblock. */
    uint64_t gd_lba = part->start_lba + ((block_size == 1024) ? 2 : 1) * (block_size / 512);
    uint8_t gd[512];
    if (fs_read_sectors(vol, gd_lba, gd, 1) != ESP_OK) return ESP_FAIL;

    uint32_t inode_table_block = rd32(gd + 8);
    /* Root inode is number 2, so index 1 in the table. */
    uint32_t inode_index = EXT4_ROOT_INO - 1;
    uint32_t inode_offset_bytes = inode_index * inode_size;
    uint64_t inode_lba = part->start_lba
        + (uint64_t)inode_table_block * (block_size / 512)
        + (inode_offset_bytes / 512);

    uint8_t inode[512];
    if (fs_read_sectors(vol, inode_lba, inode, 1) != ESP_OK) return ESP_FAIL;
    const uint8_t* in = inode + (inode_offset_bytes % 512);

    /* i_block starts at offset 40. For extents, the header magic is 0xF30A. */
    const uint8_t* iblock = in + 40;
    uint16_t ext_magic = iblock[0] | (iblock[1]<<8);
    uint64_t dir_lba = 0;
    if (ext_magic == 0xF30A) {
        /* Extent header. First extent is at +12. ee_start is at +8 of the extent. */
        const uint8_t* ext = iblock + 12;
        uint32_t start_lo = rd32(ext + 8);
        uint16_t start_hi = ext[10] | (ext[11]<<8);
        uint64_t start = ((uint64_t)start_hi << 32) | start_lo;
        dir_lba = part->start_lba + start * (block_size / 512);
    } else {
        /* Direct block pointer. */
        uint32_t blk = rd32(iblock);
        dir_lba = part->start_lba + (uint64_t)blk * (block_size / 512);
    }

    uint8_t dir[512];
    if (fs_read_sectors(vol, dir_lba, dir, 1) != ESP_OK) return ESP_FAIL;

    size_t off = 0;
    while (off + 8 < 512 && out->count < FS_EXT4_MAX_ENTRIES) {
        uint32_t ino = rd32(dir + off);
        uint16_t rec_len = dir[off+4] | (dir[off+5]<<8);
        uint8_t name_len = dir[off+6];
        uint8_t type = dir[off+7];
        if (rec_len < 8 || off + rec_len > 512) break;
        if (ino != 0 && name_len > 0 && name_len < 64) {
            fs_ext4_dirent_t* e = &out->entries[out->count++];
            e->inode = ino;
            e->type = type;
            size_t n = name_len < 63 ? name_len : 63;
            memcpy(e->name, dir + off + 8, n);
            e->name[n] = 0;
        }
        off += rec_len;
    }
    ESP_LOGI(TAG, "ext4 root: %d entries", out->count);
    (void)inodes_per_group; (void)first_data_block;
    return ESP_OK;
}

esp_err_t fs_ext4_journal(fs_volume_t* vol, const fs_part_t* part, fs_ext4_journal_t* out)
{
    if (!vol || !part || !out) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    fs_ext4_info_t info;
    if (fs_ext4_read_super(vol, part, &info) != ESP_OK) return ESP_FAIL;
    out->dirty = (info.state != 1);
    /* Journal inode number is stored in the superblock at offset 0xE0 (s_journal_inum). */
    uint8_t sb[1024];
    if (fs_read_sectors(vol, part->start_lba, sb, 2) != ESP_OK) return ESP_FAIL;
    const uint8_t* s = sb + 1024;
    out->journal_inode = s[0xE0] | (s[0xE1]<<8) | (s[0xE2]<<16) | (s[0xE3]<<24);
    if (out->journal_inode == 0) out->journal_inode = 8;
    ESP_LOGI(TAG, "ext4 journal ino %u dirty %d", out->journal_inode, out->dirty);
    return ESP_OK;
}

#include "fs_manager.h"
#include "fs_probe.h"
#include "esp_vfs_fat.h"
#include "esp_log.h"
#include <string.h>

static const char* TAG = "fs";

esp_err_t fs_attach(fs_volume_t* vol, sdmmc_card_t* card)
{
    if (!vol || !card) return ESP_ERR_INVALID_ARG;
    memset(vol, 0, sizeof(*vol));
    vol->card = card;
    vol->mounted_index = -1;
    strcpy(vol->mount_point, "/sdcard");
    vol->sector_size = card->csd.sector_size ? card->csd.sector_size : 512;
    vol->capacity_bytes = (uint64_t)card->csd.capacity * vol->sector_size;
    return ESP_OK;
}

esp_err_t fs_read_sectors(fs_volume_t* vol, uint32_t lba, void* buf, size_t count)
{
    if (!vol || !vol->card || !buf) return ESP_ERR_INVALID_ARG;
    return sdmmc_read_sectors(vol->card, buf, lba, count);
}

esp_err_t fs_scan(fs_volume_t* vol)
{
    if (!vol || !vol->card) return ESP_ERR_INVALID_STATE;
    uint8_t sec[512];
    esp_err_t err = fs_read_sectors(vol, 0, sec, 1);
    if (err != ESP_OK) return err;

    vol->sector_size = vol->card->csd.sector_size ? vol->card->csd.sector_size : 512;
    vol->capacity_bytes = (uint64_t)vol->card->csd.capacity * vol->sector_size;

    if (fs_parse_mbr(sec, &vol->table) < 0) {
        /* No partition table; treat the whole card as one volume. */
        vol->table.count = 1;
        vol->table.parts[0].start_lba = 0;
        vol->table.parts[0].sectors = vol->card->csd.capacity;
        vol->table.parts[0].fs = fs_probe_sector(sec, 512);
        return ESP_OK;
    }

    if (vol->table.is_gpt) {
        uint32_t entry_lba = 0, entry_count = 0;
        uint8_t gpt[512];
        if (fs_read_sectors(vol, 1, gpt, 1) == ESP_OK)
            fs_parse_gpt_header(gpt, &entry_lba, &entry_count);
        /* Full GPT entry walk is a follow-up. For now we note it. */
        ESP_LOGI(TAG, "GPT detected, entry LBA %u count %u", entry_lba, entry_count);
    }

    for (int i = 0; i < vol->table.count; ++i) {
        fs_part_t* p = &vol->table.parts[i];
        uint8_t boot[512];
        if (fs_read_sectors(vol, p->start_lba, boot, 1) == ESP_OK)
            p->fs = fs_probe_sector(boot, 512);
        else
            p->fs = FS_UNKNOWN;
    }
    return ESP_OK;
}

esp_err_t fs_mount_first(fs_volume_t* vol)
{
    if (!vol) return ESP_ERR_INVALID_ARG;
    /* Prefer the existing boot path for the actual mount.
       This records which partition we would have chosen. */
    for (int i = 0; i < vol->table.count; ++i) {
        fs_type_t t = vol->table.parts[i].fs;
        if (t == FS_FAT12 || t == FS_FAT16 || t == FS_FAT32 || t == FS_EXFAT) {
            vol->access[i] = FS_ACCESS_RW;
            vol->mounted_index = i;
            ESP_LOGI(TAG, "would mount part %d (%s) at %s", i, fs_type_name(t), vol->mount_point);
            return ESP_OK;
        }
        if (t == FS_EXT4 || t == FS_NTFS)
            vol->access[i] = FS_ACCESS_RAW;
    }
    return ESP_ERR_NOT_FOUND;
}

void fs_print_info(const fs_volume_t* vol)
{
    if (!vol) return;
    ESP_LOGI(TAG, "capacity %llu bytes, %u-byte sectors, %s",
             (unsigned long long)vol->capacity_bytes, vol->sector_size,
             vol->table.is_gpt ? "GPT" : "MBR");
    for (int i = 0; i < vol->table.count; ++i) {
        const fs_part_t* p = &vol->table.parts[i];
        ESP_LOGI(TAG, "  part %d  LBA %u  %u sectors  %s  access %d",
                 i, p->start_lba, p->sectors, fs_type_name(p->fs), vol->access[i]);
    }
}

esp_err_t fs_unmount(fs_volume_t* vol)
{
    if (!vol) return ESP_ERR_INVALID_ARG;
    vol->mounted_index = -1;
    return ESP_OK;
}

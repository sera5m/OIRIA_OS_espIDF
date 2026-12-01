/*
 * Shared block device. SD and USB-C host both implement this.
 * 64-bit LBA even if a given FS driver is still 32-bit.
 */
#pragma once
#include "esp_err.h"
#include <stdint.h>
#include <stddef.h>

typedef struct fs_blockdev fs_blockdev_t;

typedef struct {
    esp_err_t (*read)(fs_blockdev_t* dev, uint64_t lba, void* buf, size_t count);
    esp_err_t (*write)(fs_blockdev_t* dev, uint64_t lba, const void* buf, size_t count);
    esp_err_t (*flush)(fs_blockdev_t* dev);
    uint64_t  (*capacity_sectors)(fs_blockdev_t* dev);
    uint32_t  (*sector_size)(fs_blockdev_t* dev);
} fs_block_ops_t;

struct fs_blockdev {
    const fs_block_ops_t* ops;
    void* ctx;              /* sdmmc_card_t* or USB MSC handle */
    const char* name;       /* "sd0", "usb0" */
};

esp_err_t fs_block_read(fs_blockdev_t* d, uint64_t lba, void* buf, size_t n);
esp_err_t fs_block_write(fs_blockdev_t* d, uint64_t lba, const void* buf, size_t n);
uint64_t  fs_block_capacity(fs_blockdev_t* d);
uint32_t  fs_block_sector_size(fs_blockdev_t* d);

/* SD wrapper. ctx is sdmmc_card_t*. */
void fs_block_from_sd(fs_blockdev_t* out, void* card);

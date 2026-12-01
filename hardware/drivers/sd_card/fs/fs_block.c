#include "fs_block.h"
#include "sdmmc_cmd.h"
#include "esp_log.h"

static const char* TAG = "fs";

esp_err_t fs_block_read(fs_blockdev_t* d, uint64_t lba, void* buf, size_t n)
{
    if (!d || !d->ops || !d->ops->read) return ESP_ERR_INVALID_ARG;
    return d->ops->read(d, lba, buf, n);
}

esp_err_t fs_block_write(fs_blockdev_t* d, uint64_t lba, const void* buf, size_t n)
{
    if (!d || !d->ops || !d->ops->write) return ESP_ERR_NOT_SUPPORTED;
    return d->ops->write(d, lba, buf, n);
}

uint64_t fs_block_capacity(fs_blockdev_t* d)
{
    if (!d || !d->ops || !d->ops->capacity_sectors) return 0;
    return d->ops->capacity_sectors(d);
}

uint32_t fs_block_sector_size(fs_blockdev_t* d)
{
    if (!d || !d->ops || !d->ops->sector_size) return 512;
    return d->ops->sector_size(d);
}

static esp_err_t sd_read(fs_blockdev_t* d, uint64_t lba, void* buf, size_t n)
{
    sdmmc_card_t* card = (sdmmc_card_t*)d->ctx;
    if (!card) return ESP_ERR_INVALID_STATE;
    if (lba > 0xFFFFFFFFULL) return ESP_ERR_INVALID_ARG; /* sdmmc is 32-bit today */
    return sdmmc_read_sectors(card, buf, (uint32_t)lba, n);
}

static esp_err_t sd_write(fs_blockdev_t* d, uint64_t lba, const void* buf, size_t n)
{
    sdmmc_card_t* card = (sdmmc_card_t*)d->ctx;
    if (!card) return ESP_ERR_INVALID_STATE;
    if (lba > 0xFFFFFFFFULL) return ESP_ERR_INVALID_ARG;
    return sdmmc_write_sectors(card, buf, (uint32_t)lba, n);
}

static uint64_t sd_cap(fs_blockdev_t* d)
{
    sdmmc_card_t* card = (sdmmc_card_t*)d->ctx;
    return card ? card->csd.capacity : 0;
}

static uint32_t sd_ss(fs_blockdev_t* d)
{
    sdmmc_card_t* card = (sdmmc_card_t*)d->ctx;
    return (card && card->csd.sector_size) ? card->csd.sector_size : 512;
}

static const fs_block_ops_t sd_ops = {
    .read = sd_read,
    .write = sd_write,
    .flush = NULL,
    .capacity_sectors = sd_cap,
    .sector_size = sd_ss,
};

void fs_block_from_sd(fs_blockdev_t* out, void* card)
{
    if (!out) return;
    out->ops = &sd_ops;
    out->ctx = card;
    out->name = "sd0";
}

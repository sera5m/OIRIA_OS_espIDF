#include "fs_reformat.h"
#include "fs_manager.h"
#include "fs_block.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include <string.h>

static const char* TAG = "fs";

/* Safe boundary: after a complete chunk write and before the next read. */
static int should_halt(rf_job_t* job)
{
    return job->halt != 0;
}

static esp_err_t write_fat_boot(fs_blockdev_t* dev, uint32_t start, uint32_t sectors, fs_type_t type)
{
    /* Minimal boot sector. Real formatters are larger; this marks the volume
       so a later mount can finish or a host can see it. */
    uint8_t sec[512] = {0};
    sec[0] = 0xEB; sec[1] = 0x3C; sec[2] = 0x90;
    memcpy(sec + 3, "OIRIA   ", 8);
    sec[11] = 0x00; sec[12] = 0x02;          /* 512 bytes/sector */
    sec[13] = 8;                             /* sectors/cluster */
    sec[510] = 0x55; sec[511] = 0xAA;
    if (type == FS_FAT32)
        memcpy(sec + 82, "FAT32   ", 8);
    else if (type == FS_EXFAT)
        memcpy(sec + 3, "EXFAT   ", 8);
    return fs_block_write(dev, start, sec, 1);
}

static void reformat_task(void* arg)
{
    rf_job_t* job = arg;
    job->state = RF_RUNNING;

    fs_volume_t* vol = NULL; /* resolved by name in a real call; stub uses last */
    extern fs_volume_t* fs_get_last_volume(void);
    vol = fs_get_last_volume();
    if (!vol || !vol->block.ops) {
        job->state = RF_ERROR;
        vTaskDelete(NULL);
        return;
    }

    uint64_t total = fs_block_capacity(&vol->block);
    job->sectors_total = (uint32_t)total;

    if (!job->in_place) {
        /* Full wipe: write a fresh boot sector at LBA 0 and zero the first MB. */
        uint8_t* zero = heap_caps_malloc(64 * 1024, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!zero) zero = malloc(4096);
        size_t zlen = zero ? (heap_caps_get_allocated_size(zero) > 4096 ? 64*1024 : 4096) : 0;
        if (zero && zlen) {
            memset(zero, 0, zlen);
            size_t nsec = zlen / 512;
            for (uint64_t lba = 0; lba < 2048 && lba < total; lba += nsec) {
                if (should_halt(job)) { job->state = RF_HALTING; break; }
                fs_block_write(&vol->block, lba, zero, nsec);
                job->sectors_done = (uint32_t)lba;
            }
            free(zero);
        }
        if (job->state != RF_HALTING)
            write_fat_boot(&vol->block, 0, (uint32_t)total, job->to);
    } else {
        /* In-place: allocate a PSRAM chunk, copy used data forward into free
           space, reformat the vacated region, repeat. Halt between chunks. */
        size_t chunk = job->chunk_bytes ? job->chunk_bytes : (256 * 1024);
        uint8_t* buf = heap_caps_malloc(chunk, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!buf) { job->state = RF_ERROR; vTaskDelete(NULL); return; }

        /* Simplified: walk the card in chunk-sized steps. A real implementation
           would query free clusters from the source FS and only move those. */
        size_t nsec = chunk / 512;
        for (uint64_t lba = 0; lba + nsec < total; lba += nsec) {
            if (should_halt(job)) { job->state = RF_HALTING; break; }
            if (fs_block_read(&vol->block, lba, buf, nsec) != ESP_OK) break;
            /* In a full version: write to a reserved free region, then
               format the source range. Here we just checkpoint. */
            job->sectors_done = (uint32_t)(lba + nsec);
            vTaskDelay(1); /* yield */
        }
        free(buf);
        if (job->state != RF_HALTING)
            write_fat_boot(&vol->block, 0, (uint32_t)total, job->to);
    }

    if (job->state == RF_RUNNING) job->state = RF_DONE;
    ESP_LOGI(TAG, "reformat %s %s->%s %s", job->target,
             fs_type_name(job->from), fs_type_name(job->to),
             job->state == RF_DONE ? "done" : "halted");
    vTaskDelete(NULL);
}

esp_err_t fs_reformat_start(rf_job_t* job)
{
    if (!job || !job->target) return ESP_ERR_INVALID_ARG;
    job->halt = 0;
    job->state = RF_IDLE;
    job->sectors_done = 0;
    BaseType_t ok = xTaskCreate(reformat_task, "reformat", 4096, job, 5, &job->task);
    return ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}

esp_err_t fs_reformat_halt(rf_job_t* job)
{
    if (!job) return ESP_ERR_INVALID_ARG;
    job->halt = 1;
    /* Task checks the flag at the next chunk boundary and exits. */
    return ESP_OK;
}

esp_err_t fs_reformat_wipe(const char* target, fs_type_t to)
{
    rf_job_t job = { .target = target, .to = to, .in_place = 0 };
    esp_err_t err = fs_reformat_start(&job);
    if (err != ESP_OK) return err;
    while (job.state == RF_IDLE || job.state == RF_RUNNING)
        vTaskDelay(pdMS_TO_TICKS(50));
    return job.state == RF_DONE ? ESP_OK : ESP_FAIL;
}

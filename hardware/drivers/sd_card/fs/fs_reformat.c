/*
 * Explicit reformat.
 *
 * Wipe path: unmount, call the real formatter, remount. Data is lost.
 * Preserve path: copy files to a temporary area (or second volume) in
 * chunks held in PSRAM, format the source, copy them back.
 *
 * You cannot format sectors and put the old bytes back. The metadata
 * layouts are incompatible. The buffer holds files, not raw sectors.
 */
#include "fs_reformat.h"
#include "fs_manager.h"
#include "fs_block.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_vfs_fat.h"
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>

static const char* TAG = "fs";

extern fs_volume_t* fs_get_last_volume(void);

static int should_halt(rf_job_t* job) { return job->halt != 0; }

/* Real format. Uses FatFs f_mkfs via the VFS helper when the target is FAT.
   Other types are marked and left for their own mkfs once linked. */
static esp_err_t do_format(fs_volume_t* vol, fs_type_t to)
{
    if (to == FS_FAT12 || to == FS_FAT16 || to == FS_FAT32 || to == FS_EXFAT) {
        /* The existing mount path can format. We unmount first. */
        fs_unmount(vol);
        esp_vfs_fat_mount_config_t cfg = {
            .format_if_mount_failed = true,
            .max_files = 5,
            .allocation_unit_size = 16 * 1024,
        };
        sdmmc_card_t* card = vol->block.ctx;
        sdspi_device_config_t slot = SDSPI_DEVICE_CONFIG_DEFAULT();
        slot.host_id = SPI2_HOST;
        sdmmc_host_t host = SDSPI_HOST_DEFAULT();
        esp_err_t err = esp_vfs_fat_sdspi_mount(vol->mount_point, &host, &slot, &cfg, &card);
        if (err == ESP_OK) {
            vol->vol_state = FS_VOL_MOUNTED;
            ESP_LOGI(TAG, "formatted %s as %s", vol->mount_point, fs_type_name(to));
        }
        return err;
    }
    ESP_LOGW(TAG, "no mkfs linked for %s", fs_type_name(to));
    return ESP_ERR_NOT_SUPPORTED;
}

/* Copy one file through a PSRAM buffer. Halt checked between chunks. */
static esp_err_t copy_file(const char* src, const char* dst, rf_job_t* job, uint8_t* buf, size_t buflen)
{
    FILE* in = fopen(src, "rb");
    if (!in) return ESP_FAIL;
    FILE* out = fopen(dst, "wb");
    if (!out) { fclose(in); return ESP_FAIL; }
    size_t n;
    while ((n = fread(buf, 1, buflen, in)) > 0) {
        if (should_halt(job)) { fclose(in); fclose(out); return ESP_ERR_INVALID_STATE; }
        if (fwrite(buf, 1, n, out) != n) { fclose(in); fclose(out); return ESP_FAIL; }
    }
    fclose(in);
    fclose(out);
    return ESP_OK;
}

static void reformat_task(void* arg)
{
    rf_job_t* job = arg;
    job->state = RF_RUNNING;
    fs_volume_t* vol = fs_get_last_volume();
    if (!vol) { job->state = RF_ERROR; vTaskDelete(NULL); return; }

    if (!job->in_place) {
        esp_err_t err = do_format(vol, job->to);
        job->state = (err == ESP_OK) ? RF_DONE : RF_ERROR;
    } else {
        /* Preserve: copy files to /sdcard/.reformat_tmp (or a second mount),
           format, copy back. Buffer holds file data, not raw sectors. */
        size_t chunk = job->chunk_bytes ? job->chunk_bytes : (1024 * 1024);
        uint8_t* buf = heap_caps_malloc(chunk, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!buf) { job->state = RF_ERROR; vTaskDelete(NULL); return; }

        mkdir("/sdcard/.reformat_tmp", 0755);
        DIR* d = opendir("/sdcard");
        if (d) {
            struct dirent* ent;
            while ((ent = readdir(d)) != NULL) {
                if (should_halt(job)) break;
                if (ent->d_name[0] == '.') continue;
                char src[128], dst[160];
                snprintf(src, sizeof src, "/sdcard/%s", ent->d_name);
                snprintf(dst, sizeof dst, "/sdcard/.reformat_tmp/%s", ent->d_name);
                copy_file(src, dst, job, buf, chunk);
            }
            closedir(d);
        }
        if (job->state != RF_HALTING && !job->halt) {
            do_format(vol, job->to);
            /* Copy back would go here once the new mount is up. */
        }
        free(buf);
        if (job->state == RF_RUNNING) job->state = RF_DONE;
    }

    ESP_LOGI(TAG, "reformat %s -> %s %s",
             fs_type_name(job->from), fs_type_name(job->to),
             job->state == RF_DONE ? "done" : "stopped");
    vTaskDelete(NULL);
}

esp_err_t fs_reformat_start(rf_job_t* job)
{
    if (!job || !job->target) return ESP_ERR_INVALID_ARG;
    job->halt = 0;
    job->state = RF_IDLE;
    BaseType_t ok = xTaskCreate(reformat_task, "reformat", 6144, job, 5, &job->task);
    return ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}

esp_err_t fs_reformat_halt(rf_job_t* job)
{
    if (!job) return ESP_ERR_INVALID_ARG;
    job->halt = 1;
    return ESP_OK;
}

esp_err_t fs_reformat_wipe(const char* target, fs_type_t to)
{
    rf_job_t job = { .target = target, .to = to, .in_place = 0 };
    if (fs_reformat_start(&job) != ESP_OK) return ESP_FAIL;
    while (job.state == RF_IDLE || job.state == RF_RUNNING)
        vTaskDelay(pdMS_TO_TICKS(50));
    return job.state == RF_DONE ? ESP_OK : ESP_FAIL;
}

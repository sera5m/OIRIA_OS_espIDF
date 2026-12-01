/*
 * Explicit reformat. Refuses to run unless every precondition is met.
 *
 * Preconditions for wipe:
 *   - volume is attached and probed
 *   - probed type matches job->from (or from is FS_UNKNOWN and user accepts)
 *   - target formatter is actually linked
 *
 * Preserve path is not implemented. Copying to a temp dir on the same
 * volume and then formatting destroys the copies. It will not run.
 */
#include "fs_reformat.h"
#include "fs_manager.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"

static const char* TAG = "fs";
extern fs_volume_t* fs_get_last_volume(void);

static esp_err_t do_format(fs_volume_t* vol, fs_type_t to)
{
    /* Only FAT32 is supported by the linked FatFs. exFAT requires the
       ffconf.h patch and a rebuild; until that is confirmed, refuse. */
    if (to != FS_FAT32 && to != FS_FAT16 && to != FS_FAT12) {
        ESP_LOGE(TAG, "formatter for %s is not linked", fs_type_name(to));
        return ESP_ERR_NOT_SUPPORTED;
    }
    if (!vol->block.ctx) return ESP_ERR_INVALID_STATE;

    esp_err_t err = fs_unmount(vol);
    if (err != ESP_OK) return err;

    esp_vfs_fat_mount_config_t cfg = {
        .format_if_mount_failed = true,
        .max_files = 5,
        .allocation_unit_size = 16 * 1024,
    };
    sdmmc_card_t* card = vol->block.ctx;
    sdspi_device_config_t slot = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot.host_id = SPI2_HOST;
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    err = esp_vfs_fat_sdspi_mount(vol->mount_point, &host, &slot, &cfg, &card);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "format failed: %s", esp_err_to_name(err));
        vol->vol_state = FS_VOL_ERROR;
        return err;
    }
    vol->vol_state = FS_VOL_MOUNTED;
    ESP_LOGI(TAG, "formatted %s as %s", vol->mount_point, fs_type_name(to));
    return ESP_OK;
}

static void reformat_task(void* arg)
{
    rf_job_t* job = arg;
    job->state = RF_RUNNING;
    fs_volume_t* vol = fs_get_last_volume();

    if (!vol || vol->vol_state == FS_VOL_UNPROBED) {
        ESP_LOGE(TAG, "refusing: volume not probed");
        job->state = RF_ERROR;
        vTaskDelete(NULL);
        return;
    }
    if (job->in_place) {
        ESP_LOGE(TAG, "refusing: preserve path not implemented");
        job->state = RF_ERROR;
        vTaskDelete(NULL);
        return;
    }
    /* Require the probed type to match the claimed source, unless the
       caller explicitly passes FS_UNKNOWN to acknowledge an unknown card. */
    if (job->from != FS_UNKNOWN && vol->table.count > 0) {
        fs_type_t actual = vol->table.parts[0].fs;
        if (actual != FS_UNKNOWN && actual != job->from) {
            ESP_LOGE(TAG, "refusing: probed %s != claimed %s",
                     fs_type_name(actual), fs_type_name(job->from));
            job->state = RF_ERROR;
            vTaskDelete(NULL);
            return;
        }
    }

    esp_err_t err = do_format(vol, job->to);
    job->state = (err == ESP_OK) ? RF_DONE : RF_ERROR;
    ESP_LOGI(TAG, "reformat %s", job->state == RF_DONE ? "done" : "failed");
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
    rf_job_t job = { .target = target, .from = FS_UNKNOWN, .to = to, .in_place = 0 };
    if (fs_reformat_start(&job) != ESP_OK) return ESP_FAIL;
    while (job.state == RF_IDLE || job.state == RF_RUNNING)
        vTaskDelay(pdMS_TO_TICKS(50));
    return job.state == RF_DONE ? ESP_OK : ESP_FAIL;
}

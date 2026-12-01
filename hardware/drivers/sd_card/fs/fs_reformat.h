/*
 * Explicit reformat. Never called automatically.
 *
 * fs_reformat(target, from, to) wipes and formats.
 * In-place mode uses free space + a PSRAM buffer to move data in chunks,
 * reformatting behind the cursor. Halt checks a flag at sector boundaries.
 */
#pragma once
#include "esp_err.h"
#include "fs_probe.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

typedef enum {
    RF_IDLE = 0,
    RF_RUNNING,
    RF_HALTING,
    RF_DONE,
    RF_ERROR
} rf_state_t;

typedef struct {
    const char* target;         /* "sd0", "usb0" */
    fs_type_t   from;
    fs_type_t   to;
    int         in_place;       /* 0 = full wipe, 1 = move-then-format */
    size_t      chunk_bytes;    /* PSRAM buffer size, 0 = auto */
    volatile int halt;          /* set to 1 to stop at next boundary */
    rf_state_t  state;
    uint32_t    sectors_done;
    uint32_t    sectors_total;
    TaskHandle_t task;
} rf_job_t;

/* Start the job. Returns immediately. Progress in job->state. */
esp_err_t fs_reformat_start(rf_job_t* job);

/* Request halt. Returns when the task has stopped or finished. */
esp_err_t fs_reformat_halt(rf_job_t* job);

/* Full wipe + format. Blocking. */
esp_err_t fs_reformat_wipe(const char* target, fs_type_t to);

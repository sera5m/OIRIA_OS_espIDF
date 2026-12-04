#include "motion_svc.h"
#include "bma400_driver.h"
#include "i2c_bus.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <math.h>
#include <string.h>

/*
 * 25 Hz poll. Gravity is a slow average of the vector. The step signal
 * is the magnitude of (sample - gravity). A peak over 0.15 g, then a
 * drop, with at least 300 ms since the last step, counts as one.
 * Orientation is the axis with the largest gravity component.
 */
static const char* TAG = "motion";
static bma400_dev_t s_dev;
static motion_snap_t s_snap;
static int s_run;

static float mag(float x, float y, float z) { return sqrtf(x*x + y*y + z*z); }

const char* motion_up_str(motion_up_t u) {
    switch (u) {
        case MOTION_UP_X: return "+x";
        case MOTION_UP_Y: return "+y";
        case MOTION_UP_Z: return "+z";
        case MOTION_UP_NEG_X: return "-x";
        case MOTION_UP_NEG_Y: return "-y";
        case MOTION_UP_NEG_Z: return "-z";
        default: return "?";
    }
}

static motion_up_t which_up(float x, float y, float z) {
    float ax = fabsf(x), ay = fabsf(y), az = fabsf(z);
    if (ax >= ay && ax >= az) return x >= 0 ? MOTION_UP_X : MOTION_UP_NEG_X;
    if (ay >= ax && ay >= az) return y >= 0 ? MOTION_UP_Y : MOTION_UP_NEG_Y;
    return z >= 0 ? MOTION_UP_Z : MOTION_UP_NEG_Z;
}

static void task(void* arg) {
    (void)arg;
    float gx = 0, gy = 0, gz = 1;
    float prev = 0;
    int rising = 0;
    TickType_t last_step = 0;
    while (s_run) {
        bma400_g_t g;
        if (bma400_read_g(&s_dev, &g) != ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(40));
            continue;
        }
        /* Slow gravity estimate. */
        gx = gx * 0.95f + g.x_g * 0.05f;
        gy = gy * 0.95f + g.y_g * 0.05f;
        gz = gz * 0.95f + g.z_g * 0.05f;
        float lx = g.x_g - gx, ly = g.y_g - gy, lz = g.z_g - gz;
        float lin = mag(lx, ly, lz);

        /* Peak with a refractory gap. */
        if (!rising && lin > 0.15f && prev < 0.15f) rising = 1;
        if (rising && lin < 0.08f) {
            TickType_t now = xTaskGetTickCount();
            if ((now - last_step) > pdMS_TO_TICKS(300)) {
                s_snap.steps++;
                last_step = now;
            }
            rising = 0;
        }
        prev = lin;

        s_snap.x_g = g.x_g; s_snap.y_g = g.y_g; s_snap.z_g = g.z_g;
        s_snap.lin_g = lin;
        s_snap.pitch_deg = atan2f(gx, sqrtf(gy*gy + gz*gz)) * (180.0f / 3.14159265f);
        s_snap.roll_deg = atan2f(gy, gz) * (180.0f / 3.14159265f);
        s_snap.up = which_up(gx, gy, gz);
        s_snap.moving = lin > 0.05f;
        vTaskDelay(pdMS_TO_TICKS(40));
    }
    vTaskDelete(NULL);
}

esp_err_t motion_start(void) {
    if (s_run) return ESP_OK;
    i2c_master_bus_handle_t bus = i2c_bus_get();
    if (!bus) return ESP_ERR_NOT_FOUND;
    esp_err_t e = bma400_init(&s_dev, bus, GPIO_NUM_NC, GPIO_NUM_NC);
    if (e != ESP_OK) return e;
    bma400_configure(&s_dev, BMA400_RANGE_2G, BMA400_ODR_25HZ);
    bma400_set_mode(&s_dev, BMA400_STATE_NORMAL);
    memset(&s_snap, 0, sizeof(s_snap));
    s_run = 1;
    xTaskCreate(task, "motion", 3072, NULL, 3, NULL);
    ESP_LOGI(TAG, "started");
    return ESP_OK;
}

void motion_get(motion_snap_t* out) { if (out) *out = s_snap; }
uint32_t motion_steps(void) { return s_snap.steps; }

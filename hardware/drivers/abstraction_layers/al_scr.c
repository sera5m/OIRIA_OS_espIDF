// al_scr.c
#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#include "esp_log.h"
#include "hardware/drivers/abstraction_layers/al_scr.h"
#include "hardware/drivers/lcd/fb/fb_core.h"
#include "hardware/drivers/lcd/fb/lcd_color.h"
#include "hardware/drivers/lcd/st7789v2/st7789v2.h"
#include "hardware/drivers/lcd/crt_rca_mono/crt_rm.h"

static const char* TAG = "al_scr";

static const ScreenDriver *active_driver = NULL;

/* CRT matches host order, and scans the whole front buffer per present. */
static esp_err_t crt_select(void)
{
    lcd_set_byteswap(false);
    return ESP_OK;
}

static esp_err_t crt_init(void)
{
    crt_rm_init();
    return crt_rm_running() ? ESP_OK : ESP_FAIL;
}

static esp_err_t crt_send(const uint16_t* front, const fb_run_t* runs, uint16_t n_runs)
{
    (void)runs;
    (void)n_runs;
    crt_rm_present(front);
    return ESP_OK;
}

/* Driver instances */
const ScreenDriver onboard_screen_driver = {
    .name   = "st7789v2",
    .select = st7789v2_select,
    .init   = st7789v2_init,
    .send   = st7789v2_send_runs,
};

const ScreenDriver external_screen_driver = {
    .name   = "crt_rm",
    .select = crt_select,
    .init   = crt_init,
    .send   = crt_send,
};

esp_err_t screen_set_driver(const ScreenDriver *driver)
{
    if (!driver) {
        active_driver = NULL;
        return fb_set_sink(NULL);
    }
    esp_err_t err = driver->select ? driver->select() : ESP_OK;
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "select %s: %s", driver->name, esp_err_to_name(err));
        return err;
    }
    active_driver = driver;
    /* The framebuffer was drawn for the previous byte order (or the
       previous panel); resend all of it to the new one. */
    fb_mark_all_dirty();
    return fb_set_sink(driver->send);
}

const ScreenDriver* screen_get_driver(void)
{
    return active_driver;
}

esp_err_t screen_init(void)
{
    if (!active_driver) return ESP_ERR_INVALID_STATE;
    if (!active_driver->init) return ESP_OK;
    esp_err_t err = active_driver->init();
    if (err != ESP_OK) ESP_LOGE(TAG, "init %s: %s", active_driver->name, esp_err_to_name(err));
    return err;
}

esp_err_t screen_present(void)
{
    return fb_present();
}

esp_err_t screen_push_service(uint32_t wait_ms)
{
    return fb_push_service(wait_ms);
}

esp_err_t refreshScreen(void)
{
    return fb_present_sync();
}

esp_err_t screen_full_refresh(void)
{
    fb_mark_all_dirty();
    return fb_present_sync();
}

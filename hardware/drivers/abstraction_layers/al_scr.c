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

const ScreenConfig screen_cfg_default = {
    .allow_overclock = false,   /* default: in-spec SPI clock */
};

static const ScreenDriver *active_driver = NULL;
static ScreenConfig        s_config;
static bool                s_config_set = false;

static const ScreenConfig* config(void)
{
    return s_config_set ? &s_config : &screen_cfg_default;
}

/* Only push the properties once someone set them, so a panel configured
   directly (st7789v2_configure) keeps its own value until then. */
static esp_err_t apply_config(const ScreenDriver* driver)
{
    if (!s_config_set || !driver || !driver->set_config) return ESP_OK;
    esp_err_t err = driver->set_config(config());
    if (err != ESP_OK) ESP_LOGE(TAG, "config %s: %s", driver->name, esp_err_to_name(err));
    return err;
}

static esp_err_t st7789v2_apply_screen_config(const ScreenConfig* config)
{
    return st7789v2_set_allow_overclock(config->allow_overclock);
}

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
    .set_config = st7789v2_apply_screen_config,
    .get_subpixel_order = st7789v2_get_subpixel_order,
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
    err = apply_config(driver);
    if (err != ESP_OK) return err;
    active_driver = driver;
    /* The framebuffer was drawn for the previous byte order (or the
       previous panel); resend all of it to the new one. */
    fb_mark_all_dirty();
    return fb_set_sink(driver->send);
}

esp_err_t screen_set_config(const ScreenConfig* cfg)
{
    if (cfg) {
        s_config = *cfg;
        s_config_set = true;
    } else {
        /* Back to the defaults, and push them so a panel that was
           overclocked returns to its in-spec clock. */
        s_config = screen_cfg_default;
        s_config_set = true;
    }
    if (active_driver) return apply_config(active_driver);
    /* No screen selected yet, but the SPI boot stage may already have
       attached the onboard panel: apply to it now. */
    return apply_config(&onboard_screen_driver);
}

const ScreenConfig* screen_get_config(void)
{
    return config();
}

const ScreenDriver* screen_get_driver(void)
{
    return active_driver;
}

subpixel_order_t screen_get_subpixel_order(void)
{
    /* No fallback to the onboard panel here: without a selected screen the
       framebuffer is not sent anywhere, and NONE draws full pixels. */
    if (!active_driver || !active_driver->get_subpixel_order) return SUBPIXEL_ORDER_NONE;
    const subpixel_order_t order = active_driver->get_subpixel_order();
    if ((unsigned)order >= SUBPIXEL_ORDER_COUNT) {
        ESP_LOGE(TAG, "%s: subpixel order %d not known", active_driver->name, (int)order);
        return SUBPIXEL_ORDER_NONE;
    }
    return order;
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

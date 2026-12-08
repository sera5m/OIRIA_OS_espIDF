// Host test for al_scr's subpixel stripe order property. Not part of the
// firmware build. From the repo root:
//   S=hardware/drivers/lcd/fb/host_test/stubs
//   T=/workspace/lcd-ref/syntax_stubs   (driver/gpio.h, driver/spi_master.h)
//   cc -std=gnu11 -Wall -Wextra -fsanitize=address,undefined -I$T -I$S -I.
//      hardware/drivers/abstraction_layers/host_test/test_alscr_subpixel.c
//      hardware/drivers/abstraction_layers/al_scr.c -o /tmp/alscr_test
// The panel drivers and fb sink are stubbed below.
#include "hardware/drivers/abstraction_layers/al_scr.h"

#include <stdio.h>

static int failures = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

/* --- stubs for the drivers al_scr.c calls --- */
static subpixel_order_t fake_panel_order = SUBPIXEL_ORDER_RGB;
static subpixel_order_t fake_get(void) { return fake_panel_order; }
esp_err_t st7789v2_select(void) { return ESP_OK; }
esp_err_t st7789v2_init(void) { return ESP_OK; }
esp_err_t st7789v2_send_runs(const uint16_t* f, const fb_run_t* r, uint16_t n) { (void)f; (void)r; (void)n; return ESP_OK; }
esp_err_t st7789v2_set_allow_overclock(bool a) { (void)a; return ESP_OK; }
subpixel_order_t st7789v2_get_subpixel_order(void) { return fake_get(); }
void crt_rm_init(void) {}
bool crt_rm_running(void) { return true; }
void crt_rm_present(const uint16_t* f) { (void)f; }
void lcd_set_byteswap(bool on) { (void)on; }
esp_err_t fb_set_sink(fb_sink_fn s) { (void)s; return ESP_OK; }
void fb_mark_all_dirty(void) {}

int main(void)
{
    /* Nothing selected: NONE. */
    CHECK(screen_get_subpixel_order() == SUBPIXEL_ORDER_NONE);
    CHECK(screen_set_driver(&onboard_screen_driver) == ESP_OK);
    CHECK(screen_get_subpixel_order() == SUBPIXEL_ORDER_RGB);
    fake_panel_order = SUBPIXEL_ORDER_BGR;
    CHECK(screen_get_subpixel_order() == SUBPIXEL_ORDER_BGR);
    fake_panel_order = SUBPIXEL_ORDER_NONE;
    CHECK(screen_get_subpixel_order() == SUBPIXEL_ORDER_NONE);
    fake_panel_order = (subpixel_order_t)7;   /* bad value from a driver */
    CHECK(screen_get_subpixel_order() == SUBPIXEL_ORDER_NONE);
    /* CRT: no getter, so NONE. */
    CHECK(screen_set_driver(&external_screen_driver) == ESP_OK);
    CHECK(screen_get_subpixel_order() == SUBPIXEL_ORDER_NONE);
    CHECK(screen_set_driver(NULL) == ESP_OK);
    CHECK(screen_get_subpixel_order() == SUBPIXEL_ORDER_NONE);
    printf("%d checks, %s (%d failures)\n", checks, failures ? "FAILED" : "all passed", failures);
    return failures ? 1 : 0;
}

/* Symbols al_scr.c uses that are not part of this test. */
const char* esp_err_to_name(esp_err_t e) { (void)e; return "?"; }
esp_err_t fb_present(void) { return ESP_OK; }
esp_err_t fb_push_service(uint32_t w) { (void)w; return ESP_OK; }
esp_err_t fb_present_sync(void) { return ESP_OK; }
esp_err_t fb_full_refresh_sync(void) { return ESP_OK; }

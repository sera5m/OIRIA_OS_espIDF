#ifndef AL_SCR_H_
#define AL_SCR_H_
/*
 * al_scr - screen abstraction. Picks the panel driver and connects it to
 * the generic framebuffer layer (hardware/drivers/lcd/fb) as its sink.
 *
 * Frame flow:
 *   draw into `framebuffer` (fb_draw.h) -> screen_present()
 *   -> push task: screen_push_service() -> driver->send(front, runs)
 * Boot code without a push task uses refreshScreen() (sends in the caller).
 */
#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "hardware/drivers/lcd/fb/structs_fb.h"
#include "hardware/drivers/abstraction_layers/enums_subpixel.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Generic screen properties, the same for every panel. A panel that has no
   use for a property leaves its set_config NULL. */
typedef struct
{
    /* SPI panels only. false (default): the panel's in-spec SPI clock
       (ST7789V2: 40 MHz, datasheet limit 62.5 MHz). true: the panel's
       overclock (ST7789V2: 80 MHz, the S3 APB clock directly, ~28 % over
       spec). The S3 gives only 80 MHz / n, so 60 MHz is not available. */
    bool allow_overclock;
} ScreenConfig;

typedef struct
{
    const char* name;
    /* Set the framebuffer byte order for this panel (lcd_set_byteswap).
       Called by screen_set_driver(). Must not need the bus. */
    // True if this panel wants RGB565 bytes swapped on the wire.
    // ST7789: true. CRT / panels that already match host order: false.
    // (was the `byteswap` field; select() now calls lcd_set_byteswap())
    esp_err_t (*select)(void);
    /* Reset and init the panel. Called by screen_init(). */
    esp_err_t (*init)(void);
    /* fb sink: send dirty runs from the front buffer. */
    fb_sink_fn send;
    /* Optional. Apply generic properties. Called by screen_set_config(),
       and by screen_set_driver() when this driver is selected. */
    esp_err_t (*set_config)(const ScreenConfig* config);
    /* Optional. Physical stripe order of this panel, for subpixel text.
       NULL means SUBPIXEL_ORDER_NONE (no stripes). */
    subpixel_order_t (*get_subpixel_order)(void);
} ScreenDriver;

extern const ScreenConfig screen_cfg_default;   /* allow_overclock = false */

/* Select a driver: runs its select() and makes it the fb sink.
   NULL detaches (presents keep their marks until a driver is set). */
esp_err_t screen_set_driver(const ScreenDriver *driver);
const ScreenDriver* screen_get_driver(void);

/* Generic properties. al_scr is the owner of the value. If a driver is
   active, its set_config() applies it now; otherwise it goes to the
   onboard driver (attached early by the SPI boot stage). A driver with set_config NULL
   ignores it (ESP_OK). NULL config restores screen_cfg_default.
   Until the first call, a driver uses its own config (st7789v2_cfg_default). */
esp_err_t screen_set_config(const ScreenConfig* config);
const ScreenConfig* screen_get_config(void);

/* Stripe order of the selected panel (ScreenDriver.get_subpixel_order).
   SUBPIXEL_ORDER_NONE when no screen is selected or the driver has no
   getter. The text renderer reads this once per layout (fb_text_layout.c)
   and per image or measure call (fb_text.c). */
subpixel_order_t screen_get_subpixel_order(void);
/* Init the selected panel. */
esp_err_t screen_init(void);

/* Hand the frame to the push task (async). See fb_present(). */
esp_err_t screen_present(void);
/* Push task body; see fb_push_service(). */
esp_err_t screen_push_service(uint32_t wait_ms);
/* Send what is dirty now, in the caller's task. Boot screens. */
esp_err_t refreshScreen(void);
/* Resend the whole screen, in the caller's task. */
esp_err_t screen_full_refresh(void);

/* Available drivers */
extern const ScreenDriver onboard_screen_driver;   /* ST7789V2 */
extern const ScreenDriver external_screen_driver;  /* CRT composite */

#ifdef __cplusplus
}
#endif

#endif /* AL_SCR_H_ */

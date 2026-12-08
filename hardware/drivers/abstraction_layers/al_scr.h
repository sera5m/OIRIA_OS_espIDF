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

#ifdef __cplusplus
extern "C" {
#endif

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
} ScreenDriver;

/* Select a driver: runs its select() and makes it the fb sink.
   NULL detaches (presents keep their marks until a driver is set). */
esp_err_t screen_set_driver(const ScreenDriver *driver);
const ScreenDriver* screen_get_driver(void);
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

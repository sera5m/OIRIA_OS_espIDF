#pragma once
/*
 * fb_core.h - framebuffer ownership, dirty tracking and the present/push
 * handoff. Generic: no panel code here. Panel drivers plug in through
 * fb_set_sink(). See fb_notes.md for the design and why.
 *
 * Buffers (both PSRAM, same size, 16 B aligned):
 *   framebuffer        back buffer, the draw target. Any task may write it.
 *                      Write the pixels first, then mark them dirty.
 *   framebuffer_front  mirror of what the panel shows (its GRAM). Only the
 *                      holder of the push token reads it: the sink during a
 *                      push, or code between fb_front_acquire() and
 *                      fb_front_release(). Nothing outside fb_core writes it.
 *
 * Push token state machine (fb_core.c owns it):
 *   IDLE     token free. fb_present() / fb_present_sync() may take it.
 *   PENDING  fb_present() copied the dirty rects back -> front and published
 *            the run list. The push task owns the token.
 *   SENDING  fb_push_service() is inside the sink.
 *   back to IDLE when the sink returns. fb_present_sync() goes
 *   IDLE -> SENDING -> IDLE in the caller's task.
 * Why: the push only ever reads front, and front only changes while the
 * token is held, so drawing never races the push and no row is sent half
 * drawn.
 */
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "structs_fb.h"

#ifdef __cplusplus
extern "C" {
#endif

extern uint16_t* framebuffer;        /* back buffer: draw here */
extern uint16_t* framebuffer_front;  /* panel mirror: read with the token only */

/* Allocate both buffers and the handoff semaphores. Idempotent. Marks the
   whole screen dirty so the first present sends everything.
   ESP_ERR_NO_MEM if either buffer fails (nothing is left allocated). */
esp_err_t framebuffer_alloc(void);

/* Free both buffers. Waits for the push token first, so a push in progress
   finishes. Sets framebuffer and framebuffer_front to NULL.
   ESP_ERR_INVALID_STATE if already freed, ESP_ERR_TIMEOUT if the token
   did not come back. Do not call while another task draws. */
esp_err_t framebuffer_delete(void);

bool fb_ready(void);

/* Dirty marks. Any task, lock-free (__atomic). Inclusive coordinates,
   clamped to the screen; an empty or off-screen rect is ignored. */
void fb_mark_rect_dirty(int x0, int y0, int x1, int y1);
/* Full-width rows y0..y1. Kept for code that writes whole rows. */
void fb_mark_rows_dirty(int y0, int y1);
void fb_mark_all_dirty(void);

/* Panel send function, set by al_scr when a screen driver is selected.
   NULL detaches. */
esp_err_t fb_set_sink(fb_sink_fn sink);

/* Frame done (drawing task). Waits for the previous push, snapshots and
   clears the dirty mask, copies the dirty rects back -> front, and hands
   them to the push task (fb_push_service). Returns at once when nothing is
   dirty. ESP_ERR_TIMEOUT if the previous push did not finish within
   fb_cfg_default.present_wait_ms. */
esp_err_t fb_present(void);

/* Same as fb_present(), but sends in the caller's task and returns when
   the panel has the frame. For boot screens and code that runs before the
   push task exists. */
esp_err_t fb_present_sync(void);

/* Push task body. Waits up to wait_ms for a frame from fb_present(),
   sends it through the sink, and frees the token. ESP_ERR_TIMEOUT when no
   frame came (not an error: loop and feed the watchdog). On a sink error
   the runs are marked dirty again so the next present retries them. */
esp_err_t fb_push_service(uint32_t wait_ms);

/* Hold the push token to read framebuffer_front (screenshots). Blocks
   presents until fb_front_release(). Keep it short. */
esp_err_t fb_front_acquire(uint32_t wait_ms);
void      fb_front_release(void);

#ifdef __cplusplus
}
#endif

# fb notes (generic framebuffer layer)

December 08, 2026, 02:55 CST

Goal: split the old single-file ST7789V2 driver into a generic framebuffer layer (this folder) and panel drivers (`st7789v2`, `ssd1351`, `crt_rca_mono`), and fix the bugs found in the review of December 07, 2026.

## Where things are

| File | What |
|------|------|
| `structs_fb.h` | `SCREEN_W`/`SCREEN_H`, dirty band size, `fb_run_t`, `fb_sink_fn`, `fb_cfg_t` |
| `fb_core.h/.c` | buffer ownership, dirty mask, present / push handoff |
| `fb_draw.h/.c` | drawing primitives, the color contract, rotated-text bounds |
| `enums_fb_draw.h` | `shapefillpattern`, `text_modifier`, `fb_text_angle_t` |
| `fb_draw_ptext.hpp/.cpp` | `fb_draw_text` for `stdpsram::String` (was the C++ add-on file) |
| `lcd_color.h/.c` | host order to framebuffer order (`lcd_color`, `lcd_swap_buffer`) |
| `t_shapes.h` | shape list for `Canvas` |
| `host_test/` | host unit test with stub IDF headers |

Layering: this is driver-level code (`hardware/drivers/lcd/fb`). Panel drivers consume it (front buffer, run list), and a driver may not include upward, so it cannot live in middle or core. `al_scr` (`hardware/drivers/abstraction_layers`) connects them: `screen_set_driver()` calls the panel's `select()` (byte order) and `fb_set_sink(panel->send)`. Apps and the window environment draw through `fb_draw.h` and present through `al_scr.h`. Apps including `fb_draw.h` directly is the same layering exception the old driver header had; there is no HAL wrapper for drawing yet.

## Design

Two PSRAM buffers, 16 B aligned:
- `framebuffer` (back): the draw target. Any task may write it. Write first, then mark dirty.
- `framebuffer_front`: a copy of what the panel shows. Only the holder of the push token reads it. Only `fb_core.c` writes it.

Dirty mask: one `uint32_t` per row, one bit per 8-px column band (`FB_DIRTY_BAND_PX` = ceil(240/32)). `fb_mark_rect_dirty()` does an `__atomic_fetch_or` per row, so any task can mark without a lock and no mark is lost (the old byte-wise read-modify-write could lose marks).

Present (`fb_present`, drawing task):
1. take the push token (waits for the previous push, `present_wait_ms`),
2. per row, `__atomic_exchange_n` the mask to 0 and build runs: the dirty bands of a row give x0..x1; consecutive rows merge while the union rectangle wastes at most `run_merge_slack_px` pixels,
3. copy the runs back to front,
4. give the work semaphore. The push task (`fb_push_service`) sends the runs from front through the sink, then gives the token back.

`fb_present_sync()` does steps 1 to 3 and sends in the caller's task (boot screens, before the push task exists). `fb_front_acquire()` / `fb_front_release()` hold the token for a reader (screenshot).

Push token states (written in `fb_core.h`): IDLE (token free), PENDING (runs published, push task owns the token), SENDING (inside the sink). No mutex is dropped mid-frame and front never changes during a send.

A sink error marks its runs dirty again, so the next present retries them. With no sink set, presents return `ESP_ERR_INVALID_STATE` and keep the marks.

Color contract (`fb_draw.h`): every color argument and every `fb_draw_bitmap()` pixel is host-order RGB565. The framebuffer holds the order the active panel picked (`lcd_byteswap`). `fb_*` functions convert with `lcd_color()`. Code that writes `framebuffer` directly converts the same way and marks what it wrote.

## Bugs fixed (from the review)

1. Dirty bits were cleared for the wrong buffer, and marking was a non-atomic byte RMW shared by draw and push: replaced by the atomic per-row mask, snapshot-and-clear in present.
2. The full refresh dropped the frame mutex every 24 rows and then cleared all marks: there is no mutex now; the token is held for the whole send and only the snapshot clears marks.
3. Boot screens drew to back and pushed front without a swap: `fb_present_sync()` copies back to front first.
4. `fb_draw_text` marked the wrong rows for rotated text: `fb_text_aabb()` gives the exact box for 0/90/180/270 (her commented-out AABB block is now live through it). `nchars` counts every character, as the cursor does.
5. Dead `vTaskDelay`/WDT reset in the delta path: removed with the old push.
6. `fb_rect_border` had no bottom edge: added.
7. `framebuffer_delete` tested the wrong pointer, never set `framebuffer` to NULL, and draw functions had no NULL checks: delete waits for the token, NULLs both pointers and frees; alloc frees a partial allocation; every primitive returns when `framebuffer` is NULL.
8. Dead `SPI_TRANS_DMA_USE_PSRAM` block: gone (the panel driver gathers into internal DMA buffers).
9. `fill_row32` did 32-bit stores at 2-byte-aligned addresses: one 16-bit head store when needed, 32-bit body through a `may_alias` type, 16-bit tail.
- WDT resets inside draw primitives: removed. Task loops feed the watchdog.
- `fb_circle`, `fb_triangle`, `fb_ngon` were empty stubs: integer midpoint circle (span fill, 8-way outline), scanline triangle (vertices clamped to +-16383 so products fit int32), n-gon as a center fan of triangles with vertices from the `unit_circle_i16.h` lerp tables (first vertex straight up). Modes: `plain`, `border_only`, `plainAndBorder`; other patterns log an error and draw nothing. Each marks its bounding box.
- `fb_draw_bitmap`: one contract (host order in); converts per pixel when swapping, `memcpy` otherwise.
- Found on the way: `fb_draw_ptext` had no color conversion, no dirty mark and no NULL check (fixed; its background blocks use the exact cell box). `t_shapes.h` `fb_shape_add()` checked `FB_MAX_SHAPES` instead of the allocated count (overflow when fewer were allocated); the layer sort was O(n^2) with a 256-struct stack temp, now a stable counting sort.

## Not done

- `fb_draw_text` `transparency`, `drawblocksforbackground` and word wrap are accepted and ignored (as before). Listed in `ashtodo.md`.
- Changing the panel byte order at run time does not convert pixels already in the back buffer or in pre-swapped tiles; `screen_set_driver()` marks everything dirty, so the next full redraw fixes it.

## Verification

- Host test (`host_test/test_fb_host.c`, command in its header) with ASan/UBSan/alignment checks: alloc failure, idempotent alloc, no-sink behavior, run building and merging, async present / push service / token timeout, sink error retry, front acquire, rect and odd-width fills, dashed border bottom edge, exact rotated-text bounds at all four angles and that every drawn pixel is inside the marked runs, circle/triangle/n-gon bounds and coverage, clipping, bitmap contract in both byte orders, delete. All pass.
- Not built with ESP-IDF. Not run on hardware.


December 08, 2026, 14:40 CST

Goal: a clip region in the draw layer, so the window compositor can paint each window only where it is visible and damaged.

Changes:
- `fb_clip_t { x0, y0, x1, y1, mask }` (`fb_draw.h`): a box (end exclusive) and an optional mask, 1 bit per pixel, `FB_CLIP_MASK_STRIDE` = (SCREEN_W + 7) / 8 bytes per row, bit (x & 7) of byte x >> 3. NULL mask means the whole box.
- `fb_clip_set` / `fb_clip_reset` / `fb_clip_get` / `fb_clip_test`, `fb_clip_next_run(y, x, x1, &end)` (word scans with ctz), `fb_clip_mark_dirty`, and `fb_clip_for_each_rect` (row runs merged into rects with identical runs on consecutive rows; static buffers, re-entry is refused).
- Every primitive honors the clip: spans and fills (`hspan`, `fill_box`), single pixels, `fb_clear` (fills only the clip), `fb_draw_bitmap` (copies per run), triangle (clip y range), text and ptext (per-pixel test, background blocks filled per run), and `icon_draw_1bit`. Dirty marks are clipped too, so nothing outside the clip is pushed.
- `fb_rect` / `fb_rect_border`: border and fill are placed on the original rect, then clipped. Before, the rect was clamped to the screen first, so a rect hanging off screen got a border drawn along the screen edge.
- The clip belongs to the drawing task. The window compositor sets it per layer and resets it after the frame.

Why: the compositor needs pixel-exact visibility (8 px cells for the coverage map, exact edges from the mask) without each primitive knowing about windows.

Verification: `host_test/test_fb_host.c` still passes. `os_code/core/window_env/host_test/test_compose_host.cpp` checks 400 random primitive draws and 200 rect splits against the mask (ASan/UBSan). Not built with ESP-IDF, not run on hardware.

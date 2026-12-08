# Bugs squashed

One sentence per bug, newest at the bottom. Format: date, commit, what was wrong.

## 2026-12-08 — display driver pass (0ceeab3, f8a4676)
- 0ceeab3: One dirty-row mask was shared by both buffers and cleared live by the push, so changes for the next frame were sent from the stale buffer and then lost.
- 0ceeab3: Dirty bits were set and cleared with non-atomic byte read-modify-writes on two cores, so either side could drop the other's bits.
- 0ceeab3: Full refresh released the framebuffer mutex mid-frame, so a swap could land mid-push and tear, and it then wiped every mark made during that gap.
- 0ceeab3: Boot screens drew into the back buffer but pushed the front buffer without ever swapping, so they could show a blank screen.
- 0ceeab3: Rotated text (angles 4, 8, 12) marked only a horizontal strip dirty, so most of the string was never pushed.
- 0ceeab3: The delta push's delay and watchdog reset sat behind `rows > 8` while runs were capped at 8 rows, so they were dead code.
- 0ceeab3: `fb_rect_border` drew the top border twice and never drew the bottom one.
- 0ceeab3: `framebuffer_delete` tested the back pointer twice, never nulled `framebuffer` (use-after-free), and leaked a buffer on partial alloc failure.
- 0ceeab3: The `SPI_TRANS_DMA_USE_PSRAM` block was guarded by a flag that doesn't exist in IDF 5.5.2, so it never compiled.
- 0ceeab3: `fill_row32` did misaligned 32-bit stores into the framebuffer when x was odd.
- 0ceeab3: Every SPI chunk sent from PSRAM made IDF malloc, copy and free a hidden bounce buffer while the CPU polled, so nothing overlapped and failed sends were ignored.
- 0ceeab3: The SPI clock was requested at 76 MHz, which IDF snaps to 80 MHz, about 28% over the ST7789V2's 62.5 MHz limit.
- 0ceeab3: Framebuffers were allocated as SPIRAM|DMA, which IDF 5.x's PSRAM heap never grants.
- 0ceeab3: `pdMS_TO_TICKS(1)` and `pdMS_TO_TICKS(2)` were relied on to yield, but are 0 ticks at the committed 100 Hz tick rate.
- 0ceeab3: The window was reset with CASET/RASET/RAMWR every 8 rows instead of once per dirty run.
- 0ceeab3: The panel was switched on before GRAM was cleared, flashing noise at boot.
- 0ceeab3: Watchdog resets inside `fb_rect` hid real stalls and cost cycles in a hot loop.
- 0ceeab3: `fb_draw_bitmap` didn't byte-swap while every other draw call did, so its input contract was inconsistent.
- 0ceeab3: Four `fb_draw_text` calls in MWenv passed their arguments in the wrong order.
- 0ceeab3: The screenshot, image loader, icons and background tiles were missing the byte swap, so their colors were wrong.
- 0ceeab3: Boot mode select used the undefined `font_avr_classics` instead of `ft_AVR_classic_6x8`.
- 0ceeab3: `boot_ui.c` wasn't in CMake and had a wrong extern declaration.
- 0ceeab3: `bootfunctions` and `dplbs.c` disagreed on C vs C++ linkage.
- 0ceeab3: `t_shapes` could overflow its buffer and sorted in O(n²).
- 0ceeab3: `fill_circle` was O(r²).
- 0ceeab3: The I2C scan colors were byte-swapped twice and came out wrong.
- 0ceeab3: `fb_circle`, `fb_triangle` and `fb_ngon` were empty stubs.
- 0ceeab3: The background painted damage twice as a workaround for the shared-mask bug.

## 2026-12-08 — background tiles (7c83bc7)
- 7c83bc7: Background tiles were allocated as SPIRAM|DMA, which always failed, so tiled and patterned backgrounds always fell back to a solid color.
- 7c83bc7: `blit_tile_clipped` took uint16 coordinates, so negative positions wrapped around.
- 7c83bc7: Tile blits copied one pixel at a time and bounds-checked every pixel even though the rect was already clipped.

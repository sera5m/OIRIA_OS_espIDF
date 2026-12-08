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

## 2026-12-08 — window manager (85535b8)
- 85535b8: The window list and visibility cache had no lock, so app tasks and the compositor could change and walk them at the same time.
- 85535b8: `UpdateAll` called from app tasks wrote the framebuffer at the same time as core1.
- 85535b8: Halted windows were painted over by the background and windows below, so their last pixels were lost.
- 85535b8: Occlusion was decided with per-window rect tests instead of a coverage map, and windows hidden under opaque ones were still painted.
- 85535b8: Tiled window bodies were clipped away or drawn unrotated when the window was rotated 90 or 270 degrees.
- 85535b8: `restore_from_fullscreen` restored whichever window was fullscreen, so one app could end another app's fullscreen.
- 85535b8: A transparent-pattern window blitted a tile that was never initialized.
- 85535b8: The window tile was not re-baked when `lcd_byteswap` changed, so its colors went wrong.
- 85535b8: The position log used function statics shared by all windows, so it spammed whenever two windows were drawn.
- 85535b8: The highlight blink counter was a function static shared by all windows, so every highlighted window advanced it.
- 85535b8: Text, canvas and widgets were drawn at the previous frame's position.
- 85535b8: `SetText(string_view)`, `SetText(std::string)` and `AppendText` didn't take `text_mtx`, and drawing read the text without it.
- 85535b8: `UpdateAll(force)` set `enable_refresh_override` on every window for good, so they redrew every frame after one forced frame.
- 85535b8: Raising or lowering a window didn't damage its rect, so stale pixels stayed on screen.
- 85535b8: `std::sort` left equal-layer order unstable, and `raise_to_front` couldn't go above other windows already at layer 254.
- 85535b8: A fullscreen window at rotation 1 or 3 got a transposed size.
- 85535b8: `rotPointLocal` and the `registerWindow` toolbar switch had no default, and the text tag switch default didn't log.
- 85535b8: `fb_rect` and `fb_rect_border` clamped to the screen before drawing the border, so off-screen borders were drawn along the screen edge.
- 85535b8: `WindowAndUpdateInterval` called `WinDraw` directly from outside the frame.
- 85535b8: The readme said `raise_to_front` used layer 255, which is reserved for the OS.

## 2026-12-08 — text and blitmap fonts (5b73727)
- 5b73727: `'|'`, `'}'` and `'~'` read past the end of the 92-glyph 6x8 font table.
- 5b73727: The 8x16 font was read with the 6x8 stride and only 8 rows, so every 8x16 glyph drew garbage.
- 5b73727: The 8x8 digits font is stored row by row but was read as columns, so digits were drawn transposed.
- 5b73727: Glyph bits were tested with `1 << row` on a byte, so rows 8 and up of taller fonts were never drawn.
- 5b73727: Layout widths were `strlen * cell width`, wrong for any font that isn't 6 px monospace and for UTF-8.
- 5b73727: `fb_draw_ptext` had its own copy of the renderer with the same font bugs.
- 5b73727: `fb_draw_text` accepted `drawblocksforbackground` and ignored it.

## 2026-12-08 — text step 2 (789ef62, 40ab7d8)
- 789ef62: `third_party/nanosvg` was a gitlink with no `.gitmodules` entry, so `git submodule update --init` could not fetch it.
- 40ab7d8: The wrap length passed to `fb_draw_text` was ignored, so long text ran off the edge of its box.
- 40ab7d8: `'\n'` drew a blank cell instead of starting a new line.
- 40ab7d8: MWenv copied every text run into a `std::string` each frame before drawing it.

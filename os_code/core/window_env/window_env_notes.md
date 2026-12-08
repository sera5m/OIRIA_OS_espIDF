# window_env notes

December 06, 2026, 22:30 CST

Goal: fullscreen hides the other windows and stops updating them. It no longer destroys them. Hidden and registered are separate states. Add a system background surface.

Bugs found (checked in the code on main at 39e5dbd):
1. `make_window_fullscreen()` erased every other window from `WindowManager::windows`, including the toolbar window. `restore_from_fullscreen()` loops over `windows` to resume windows, but they were no longer in it. The watch face and the toolbar never came back.
2. `UpdateAll()` erased every window with `IsWindowShown == false` on each frame. "Hidden" meant "destroyed". No window could be hidden and still alive.
3. `SetToolbarActive(true)` only registers the toolbar window when `toolbar_win_` is null. After fullscreen the toolbar had been erased but `toolbar_win_` was still set, so it was never registered again.
4. `app_launcher_menu::on_start()` called `SetToolbarActive(false)` before `make_window_fullscreen()`. The window manager then saved "toolbar off" as the state to restore.
5. There was no background surface. `unregisterWindow()` and `Window::set_position()` called `fb_clear(0x0000)`, which wiped the screen and did not mark the other windows dirty.

Changes:
- New `enums_window_env.h`: `WindowVisibility` (`WIN_VIS_SHOWN`, `WIN_VIS_HIDDEN`, `WIN_VIS_SUSPENDED_BY_FULLSCREEN`, `WIN_VIS_COUNT`). The transitions are written in the header.
- New `structs_window_env.h`: `BackgroundCfg` and `WENV_BG_TILE_SIZE`.
- `Window::IsWindowShown` is removed. Replaced by a private atomic `visibility_`, `get_visibility()`, `is_shown()`, `hide()` and `show()`. All uses were updated: `MWenv.cpp`, `Canvas.cpp`, `mwenv_dom_pack.cpp`. No code outside `window_env` used it.
- `hide()` on a suspended window sets `HIDDEN`, so fullscreen restore does not show it. `show()` on a suspended window does nothing; fullscreen restore shows it.
- `HaltDrawing()` / `ResumeDrawing()` keep one meaning: freeze a window's drawing while it stays visible. The window manager no longer uses them to hide windows. The comment in `MWenv.hpp` says so.
- Only `unregisterWindow()` removes a live window from `windows`. `PruneDeadWindows()` and `UpdateAll()` remove null entries only. `registerWindow()` returns false for a window that is already registered.
- Fullscreen is a draw filter. `make_window_fullscreen()` saves the window's layer, position, size and borders, hides the toolbar, and sets every other shown window to `SUSPENDED_BY_FULLSCREEN`. A window registered during fullscreen is suspended too. `is_drawable()` is the single rule that `UpdateAll()` and `rebuild_vis_cache()` use, so only the fullscreen window is drawn and hit-tested.
- `restore_from_fullscreen()` restores the saved window state, sets only suspended windows back to `SHOWN`, clears the filter, restores the toolbar state saved before fullscreen, repositions, re-sorts, and calls `request_full_redraw()`.
- `unregisterWindow()` of the fullscreen window ends fullscreen first. `make_window_fullscreen()` of a second window ends the first fullscreen first. It returns with an error log for a window that is not registered.
- Removed `vTaskDelay(50)` and the direct `win->WinDraw()` call from `make_window_fullscreen()`. They were there to let the compositor task finish a frame before the other windows were erased. Nothing is erased now, and `UpdateAll()` is the only code that writes the framebuffer, so it draws the fullscreen window on its next frame.
- Background surface, owned by `WindowManager`, not in `windows`, not in `vis_cache`. `window_at()` still returns `nullptr` over it. API: `set_background(const BackgroundCfg&)`, `get_background()`, `request_full_redraw()`. `set_background()` rejects `Transparent` and `count` with `ESP_ERR_INVALID_ARG`. The compositor task applies the config and draws it first in a frame where it changed. Windows drawn in that frame are marked dirty. It is skipped while an opaque fullscreen window covers the whole screen. The default config is solid black, which is what the old `fb_clear(0x0000)` produced. Pattern tiles are generated with `lcd_color()` because `blit_tile_clipped()` writes raw words into the framebuffer.
- `Window::set_position()` and `unregisterWindow()` call `request_full_redraw()` instead of `fb_clear(0x0000)`.
- Layers: `BACKGROUND_LAYER` (0) and `APP_LAYER_MIN` (1) are new. `registerWindow()` moves a window at layer 0 to layer 1 and logs a warning. `WindowCfg::Layer` defaults to `APP_LAYER_MIN`. `OS_LAYER` is not checked in `registerWindow()`, because the toolbar and the keyboard app use `claim_os_layer()`.
- Callers: all apps that set `.Layer = 0` now use `APP_LAYER_MIN`. `app_menu.cpp` no longer calls `SetToolbarActive(false)` before fullscreen. `MS_browserapp.cpp` no longer calls it after fullscreen. The window manager does both.
- `MWenv.cpp` now includes `icons/adafruit_icons.h` and `icons/icon_draw.h`. The toolbar code used `epd_bmp_wifi_full`, `epd_bmp_bat_full` and `icon_draw_1bit` without including them.
- `readme.md` and `window_env/README.md` updated.

Why: the author's intent is that fullscreen hides windows and stops updating them. Deleting them also lost them, so they could not be restored. A background needs its own place in the frame order so that it can be repainted without erasing other windows.

Behavior changes for apps:
- A window at layer 0 is placed at layer 1 (warning in the log).
- After a fullscreen app closes, the other windows and the toolbar return.
- Moving or unregistering a window repaints the background and every window. Before, it cleared the screen to black.
- `IsWindowShown` no longer exists. Use `is_shown()`, `hide()`, `show()`.

Verification level: not built with ESP-IDF (`idf.py` is not installed on the machine that made this change). `MWenv.cpp` and the edited app files were run through a host `clang -fsyntax-only` with stub ESP-IDF headers. The only errors left came from the stubs (ULP symbols, some `ESP_ERR_*` constants) and from `Canvas.cpp` lines 295-296 (`m_zone_n`, `kMaxZones`, `m_zones`), which fail the same way on main. Nothing was run on the device.

Not done, follow-ups:
- Skipping windows that are fully covered by an opaque window (not fullscreen) is not implemented.
- `windows` has no lock. `UpdateAll()` sorts and iterates it on the compositor task while app tasks call `registerWindow()`, `unregisterWindow()` and `make_window_fullscreen()`. This was already the case.
- `PsramBackgroundTile` windows (non-solid fills in `Window::WinDraw()`) do not byte-swap their tile colors. The background surface does. Not changed here.
- `keyboard.cpp`, `MS_healthapp.cpp` and `MS_settings.cpp` call `Window` constructors and `WindowManager::add_window()` / `remove_window()` that do not exist. They do not build on main. Not changed here.
- `appManager::set_focused_app()` sets the focused window to `FULLSCREEN_LAYER`. A suspended window that gets focus stays suspended.
- `RepositionAllWindows()` also moves the toolbar window.

---

December 07, 2026, 13:20 CST

Goal: real background rendering. The background is still not a window. It can be solid, a repeating tile (the same `PsramBackgroundTile` technique the windows use), or a procedural field, with overlay curves on top. It is repainted only where pixels are exposed.

Changes:
- New `enums_wenv_background.h`: `BgMode` (Solid, Tiled, Field) and `BgCurveType` (Line, QuadBezier, Parabola, Circle, Arc).
- New `ui/ui_style_role.h`: `ui_style_role_t` (bg, fg, accent, border, highlight). `ui_style.h` gained `ui_style_role_color()`.
- `structs_window_env.h`: `BackgroundCfg` replaced. Old fields `pattern`, `primary`, `secondary` (raw RGB565) are gone. New fields: `mode`, `ramp` (`BgRampRoles`: lo, hi, edge, overlay as theme roles), `tile_pattern`, `field` (`BgFieldCfg`: `uv_scale`, `zone_w_log2`, `zone_h_log2`, `bands`, `contour_edges`, `dither_fill`, up to 8 Gaussian blobs and 4 sin*cos waves), `curves[8]` + `curve_count` (`BgCurveCfg`). Also `BgPalette` (resolved colors) and the capacity constants. Defaults give solid black, as before.
- New `wenv_background.hpp/.cpp`:
  - `WenvBackground` renderer. `apply()` does all setup work: tile bake (generated in host order, then byte-swapped once with `lcd_swap_buffer()`), field grid, parabola-to-Bezier conversion. `draw_rect()` is integer only.
  - Field: the screen is split into zones (16x16 by default, 16..64 px, powers of two). `build_field()` evaluates the field (float `expf`/`sinf`/`cosf`) only at zone corners, normalizes to Q12 and stores it in a 16x19 grid (608 bytes). Per pixel, `field_band_row()` interpolates bilinearly in integer, stepping across each zone with one add. The corners are shared by neighboring zones, so the field is continuous and there are no seams. Band = (z * bands) >> 12. A pixel is a contour pixel when its band differs from the pixel to the right or below (one pixel of margin is evaluated). Other pixels are Bayer-dithered between the lo and hi roles, with a density per band.
  - `WenvBgDamage`: exposed rects from any task (spinlock), active for `WENV_FB_BUFFER_AGE` (2) frames because the ST7789V2 driver of that time double-buffered and swapped after every frame (removed December 08, 2026; see below). More than 8 new rects in a frame become one full repaint.
  - `WenvRect` helpers including `wenv_rect_subtract()` (old minus new, up to 4 rects) and `wenv_bg_palette()`.
- New `wenv_bg_presets.hpp/.cpp`: `wenv_bg_preset_solid()` (the default), `wenv_bg_preset_topography()` (three blobs + 0.5 sin x cos y, dithered bands, contours, one rotated parabola and two arcs), `wenv_bg_preset_contours()`. None is enabled. To try one: `WindowManager::getInstance().set_background(wenv_bg_preset_topography());`. To go back: `set_background(wenv_bg_preset_solid())`.
- `MWenv.hpp/.cpp` (`WindowManager`):
  - `set_background()` validates (`ESP_ERR_INVALID_ARG`) and hands the config to the compositor under a spinlock. `get_background()` returns the last requested config.
  - New `set_theme()` / `get_theme()`: the style the background roles resolve against (default `ui_style_dark()`). A theme change keeps the field grid and only re-colors. Windows keep their own `style`.
  - New `draw_background_rect(x, y, w, h, palette_override)`: compositor task only. A transparent panel can call it for its own rect from its `WinDraw()`, with a palette from `wenv_bg_palette()` to tint the background.
  - New `invalidate_background_rect()` and `invalidate_exposed(old, new)`.
  - `UpdateAll()`: applies a pending config/theme (full repaint), paints the damage rects, then in the window loop marks a window dirty when background was painted under it, or when a window below it redrew over part of it (bounding box of everything drawn so far: one rect test per window, not pairwise). Damage is aged at the end of the frame. Under an opaque fullscreen window nothing is painted and full damage waits.
  - Exposure sources: `Window::set_position()` and `Window::set_size()` (old rect minus new rect), `Window::hide()` (its rect), `unregisterWindow()` (its rect if it was drawn), `SetToolbarActive(false)` (toolbar rect), `RepositionAllWindows()` and `ClampWinToArea()` (they write positions directly, so they now report old minus new). Full repaint: `make_window_fullscreen()`, `restore_from_fullscreen()`, `set_background()`, `set_theme()`, first frame.
  - New `Window::screen_rect()`.
  - Removed `BackgroundSurface`, `draw_background()`, `bg_pending_cfg_`, `bg_pending_`.
  - `RepositionAllWindows()` switch got a `default`.
- The ST7789V2 driver (then one file; this part is now `hardware/drivers/lcd/fb/fb_core.c/.h`): new `fb_mark_rows_dirty(y0, y1)`, a public form of the static `mark_rows_dirty()`. The background writes `framebuffer` directly; without this the delta refresh would not send those rows. The old background relied on `fb_clear()` marking every row.
- `main/CMakeLists.txt`: added `wenv_background.cpp`, `wenv_bg_presets.cpp`.
- `README.md` here, root `readme.md` and `styleguide.md` updated.

Why: a background redrawn in full on every window change costs a full-screen pass and erased windows that did not need it. A field evaluated with `expf` per pixel is hundreds of cycles per pixel; corners plus integer bilinear is a few. Ordered dither and a fixed zone grid depend only on the pixel position, so any rect repaints exactly as the full screen does, which is what makes partial repaint safe.

Verification level:
- Host test (not in the repo build; in `/workspace/oiria-bg-hostcheck` on the machine that made this change) of `wenv_background.cpp` + `PsramBackgroundTile.cpp` + `gfx_raster_i16.c` with a host framebuffer: default is black; for solid, topography, contours, tiled + arc, and 32x64 zones with 32 bands, painting the screen as random disjoint rects, and as 300 random overlapping rects (some partly off screen), gives the same framebuffer as one full repaint; dirty rows match each rect; the topography preset uses only palette colors; a theme change changes colors and moves no pixel; a palette override stays inside its rect and uses only its colors; validation rejects bad zones, bands, counts, parabola, transparent tile, mode and role; `wenv_rect_subtract()` checked pixel by pixel on 20000 random pairs; damage aging, overflow, covered frames and off-screen rects.
- `clang++ -fsyntax-only` with stub ESP-IDF headers on every file that includes `MWenv.hpp`, `structs_window_env.h`, `ui_style.h` or the ST7789V2 driver header: the error count per file is the same as on main (all from the stubs or pre-existing).
- Not built with ESP-IDF. Not run on the device. The per-pixel cost on the S3 was not measured.

Not done, follow-ups:
- Contours follow the bilinear interpolation, so with 16 px zones small closed contours look like polygons. Smaller zones need a larger grid; 16 px is the minimum (`WENV_BG_ZONE_LOG2_MIN`).
- No transparent panel uses `draw_background_rect()` yet. `WIN_OPT_TRANSPARENCY` is still not implemented in `Window::WinDraw()`.
- A window frozen with `HaltDrawing()` does not redraw, so background painted under it erases it. This was also true of the old full repaint.
- `enable_refresh_override` is set by `UpdateAll(force = true)` and never cleared (pre-existing). Such windows draw every frame, so with the new overlap rule every window above them that overlaps them also redraws every frame. Correct, but slower.
- Windows still repaint their whole rect when dirty, not only the damaged part.
- Internal RAM: `WenvBackground` is about 2 KB (field grid 608 B, two band rows 482 B, a config copy), `WenvBgDamage` about 0.2 KB, plus two `BackgroundCfg` copies of about 0.7 KB (the request and the compositor's static copy). All live in the `WindowManager` singleton or as statics, not in PSRAM. Sizes measured on the host (64-bit), the S3 is slightly smaller.
- Window tiles (`Window::WinDraw()` non-solid fills) still are not byte-swapped, and `Window::bgTile` rows are not marked for the delta refresh. Not changed here.
- Pre-existing breakage left alone: `Canvas.cpp` (`m_zone_n`, `kMaxZones`, `m_zones`), and the old Window API in `keyboard.cpp`, `MS_healthapp.cpp`, `MS_settings.cpp`.

December 08, 2026, 02:50 CST

Goal: follow the display driver rewrite (generic framebuffer layer in `hardware/drivers/lcd/fb`, panel driver `st7789v2`). See `hardware/drivers/lcd/fb/fb_notes.md`.

Changes:
- `WenvBgDamage`: each damage rect is painted in one frame. `WENV_FB_BUFFER_AGE`, the per-rect ages and `ACTIVE_MAX` are gone; `full_age_` is now a bool `full_`. `begin_frame()` moves pending rects in; `end_frame()` drops them. Full damage still survives a covered frame.
- `WenvBackground::draw_rect()` marks the rect dirty (`fb_mark_rect_dirty`), not whole rows.
- `core2_push()`: waits in `screen_push_service()` with a timeout (`fb_cfg_default.present_wait_ms`) and feeds the WDT on every pass. It no longer waits on a task notification forever, and does not take `g_display_mutex`.
- `g_display_mutex` removed (definition, `MWenv.hpp` extern, creation in `bootloader_final_app`). The framebuffer layer owns the front buffer through its push token.
- `UpdateAll()` no longer notifies `core2TaskHandle`. `core1_createData` calls `screen_present()` after `UpdateAll()`.
- `fb_draw_text` calls with shifted arguments fixed (window title in `WinDraw`, `draw_toolbar_text()`, two toolbar text calls in `DrawToolBar`): x was passed as `angle`, y as x and the width as y.
- `Window::setupBackgroundTile()`: the tile is converted with `lcd_swap_buffer()` after `generate_pattern()` (host order in, framebuffer order out). The tiled window body is marked dirty after `blit_tile_clipped()`.
- `icons/icon_draw.cpp`: `icon_draw_1bit()` converts the color with `lcd_color()` and marks its box dirty.
- `ui/ui_widget.cpp`: `fill_circle()` calls `fb_circle()` (the old span loop was O(r^2) and skipped the top and bottom rows).
- Includes moved from `st7789v2/lcDriver.h` / `lcdriverAddon.hpp` / `t_shapes.h` / `lcd_color.h` to `fb/fb_draw.h`, `fb/fb_draw_ptext.hpp`, `fb/t_shapes.h`, `fb/lcd_color.h`.
- `bootloader_final_app.snippet.cpp` updated the same way (it is not compiled).

Why: the old driver swapped two buffers, so every pixel drawn in one frame was missing from the other buffer, and the background had to paint each rect twice. The new layer copies dirty rects into a front buffer that mirrors the panel, so the drawing buffer always holds the full last frame.

Verification: host test of the framebuffer layer (`hardware/drivers/lcd/fb/host_test`). `clang -fsyntax-only` with stub IDF headers on `MWenv.cpp` and the other changed files: no new errors compared with the previous commit. Not built with ESP-IDF, not run on hardware.


December 08, 2026, 13:15 CST

Goal: make the background/tile blits faster (row copies instead of per-pixel loops) and fix negative tile positions.

Changes:
- `blit_tile()` and `blit_tile_clipped()` (`PsramBackgroundTile.hpp/.cpp`): coordinates are now signed `int` (were `uint16_t`; a negative position wrapped to ~65535 and the tile was not drawn). Both return `esp_err_t`. New last argument `tile_src_order_t src_order` (new `enums_tile_blit.h`), default `TILE_SRC_FB_ORDER`.
- Clipping is done once: tile rect, clip rect and screen are intersected before copying. Each row is then one `memcpy` (same byte order) or one word-wise byte swap (two pixels per 32-bit access, `__builtin_bswap16` for odd pixels) when the source is host order and the panel wants swapped pixels. No per-pixel bounds checks. Each blit marks its clipped destination rect dirty (`fb_mark_rect_dirty`).
- Callers: `MWenv.cpp` (`Window::WinDraw()` tiled window body) and `wenv_background.cpp` (`draw_tiled()` fallback) no longer cast positions to `uint16_t`. `blit_tile()` had no callers.
- Row run for the tiled background: `PsramBackgroundTile::build_row_run()` builds, for each tile row, that row repeated across the screen width (PSRAM, 16-byte aligned, `SCREEN_W * tileH * 2` B = 15,360 B for 32-row tiles). `blit_row_run()` copies one `memcpy` per screen row for a rect, grid anchored at (0, 0). `WenvBackground::bake_tile()` builds it after baking and swapping; `draw_tiled()` uses it when valid and falls back to per-tile blits otherwise. It is marked invalid if `lcd_byteswap` changed since the build.
- Tile allocation: `heap_caps_aligned_alloc(16, SPIRAM | 8BIT)` instead of `heap_caps_malloc(SPIRAM | DMA)`. The PSRAM heap has no DMA capability in IDF 5.x (see `fb_core.c`), so the old request returned NULL and tiles fell back to solid color. Check on hardware.

Where the assets live:
- Background tiles (`pseudoframebuffer`) and row runs: PSRAM.
- Framebuffer (back/front): PSRAM.
- Icons (`icons/adafruit_icons.h`): `const` 1-bit bitmaps in flash, drawn by `icon_draw_1bit()` pixel by pixel (not through the tile blit). That loop is a candidate for PIE later, together with the word-wise swap.

Why: the per-pixel loops paid loop overhead, index math and bounds checks for every pixel. Row `memcpy` moves whole rows; the row run removes the per-tile call overhead for a repeating background (one copy per screen row).

Verification: host test `host_test/test_tile_blit_host.cpp` (22,500 random cases: negative/offscreen positions, both byte orders, odd 2-byte alignments, dirty coverage, row run) under ASan/UBSan/alignment sanitizers: 0 failures. `clang -fsyntax-only` with stub IDF headers: no new errors. Not built with ESP-IDF, not run on hardware.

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

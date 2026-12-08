# al_scr notes

December 08, 2026, 12:51 CST

## Screen properties (overclock)

- New generic `ScreenConfig { bool allow_overclock; }`, default `screen_cfg_default` (false). Generic on purpose: a panel with no SPI clock leaves `set_config` NULL (CRT does).
- `ScreenDriver` gains an optional `set_config(const ScreenConfig*)`. The onboard driver maps it to `st7789v2_set_allow_overclock()`.
- `screen_set_config(cfg)` stores it (NULL = defaults) and applies it to the active driver, or to the onboard driver if no screen is selected yet (the SPI boot stage attaches the panel early). `screen_set_driver()` applies the stored properties after `select()`. Until the first `screen_set_config()`, nothing is pushed, so a panel configured directly with `st7789v2_configure()` keeps its own value.
- Usage: `screen_set_config(&(ScreenConfig){ .allow_overclock = true });` before or after `screen_set_driver()`.

December 08, 2026, 03:00 CST

Goal: `al_scr` picks the panel and connects it to the generic framebuffer layer.

Changes:
- `ScreenDriver` is now `{name, select, init, send}`. `select()` sets the framebuffer byte order, `init()` brings the panel up, `send` is the `fb_sink_fn`.
- `screen_set_driver()` runs `select()`, marks the whole screen dirty and sets the sink. New: `screen_get_driver()`, `screen_init()`, `screen_present()` (async), `screen_push_service()` (push task body), `screen_full_refresh()`. `refreshScreen()` now returns `esp_err_t` and sends in the caller's task.
- Removed `display_framebuffer()` and the `byteswap` field (the panel's `select()` does it).
- Onboard driver = st7789v2. External driver = CRT: `select()` turns the swap off, `send` passes the front buffer to `crt_rm_present(front)`.

Why: the old table pushed the framebuffer itself, so each panel driver had its own copy of the buffers and dirty tracking. Now only the send differs per panel.


December 08, 2026, 16:05 CST

Goal: a generic way for the text renderer to learn the panel's subpixel stripe order.

Changes:
- `enums_subpixel.h` (new): `subpixel_order_t` { SUBPIXEL_ORDER_NONE, SUBPIXEL_ORDER_RGB, SUBPIXEL_ORDER_BGR, SUBPIXEL_ORDER_COUNT }. NONE: no color stripes or unknown; subpixel fonts draw full pixels.
- `ScreenDriver` gets an optional `get_subpixel_order()`. The onboard driver (ST7789V2) returns `st7789v2_get_subpixel_order()` = `cfg.subpixel_order`. The CRT driver leaves it NULL.
- `screen_get_subpixel_order()`: the selected driver's value; NONE when no screen is selected, the driver has no getter, or the value is out of range (logged).

Why: the renderer should not keep its own copy of a panel property.

Verification: `host_test/test_alscr_subpixel.c` (stubbed drivers): nothing selected, RGB, BGR, NONE from the panel, bad value, CRT, detached. 10 checks pass under ASan/UBSan; making the no-driver case return RGB fails 3.

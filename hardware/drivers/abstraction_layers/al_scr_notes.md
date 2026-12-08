# al_scr notes

December 08, 2026, 03:00 CST

Goal: `al_scr` picks the panel and connects it to the generic framebuffer layer.

Changes:
- `ScreenDriver` is now `{name, select, init, send}`. `select()` sets the framebuffer byte order, `init()` brings the panel up, `send` is the `fb_sink_fn`.
- `screen_set_driver()` runs `select()`, marks the whole screen dirty and sets the sink. New: `screen_get_driver()`, `screen_init()`, `screen_present()` (async), `screen_push_service()` (push task body), `screen_full_refresh()`. `refreshScreen()` now returns `esp_err_t` and sends in the caller's task.
- Removed `display_framebuffer()` and the `byteswap` field (the panel's `select()` does it).
- Onboard driver = st7789v2. External driver = CRT: `select()` turns the swap off, `send` passes the front buffer to `crt_rm_present(front)`.

Why: the old table pushed the framebuffer itself, so each panel driver had its own copy of the buffers and dirty tracking. Now only the send differs per panel.

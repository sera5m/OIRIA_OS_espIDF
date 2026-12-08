# boot display notes (boot_ui, boot_mode_select, dplbs, hw_report)

December 08, 2026, 03:05 CST

Goal: follow the display driver rewrite (`hardware/drivers/lcd/fb`, `st7789v2`, `al_scr`).

Changes:
- `boot_ui.c`: was not in `main/CMakeLists.txt` (dplbs.c calls it: link error). Added. It declared `fb_draw_text` and `refreshScreen` itself with a wrong signature (x, y, width, ... , font as int); it now includes `fb_draw.h` / `al_scr.h` and passes the real arguments and `ft_AVR_classic_6x8`.
- `boot_mode_select.c`: the early mode-select screen called `lcd_init_simple()` before any SPI device existed, and used `font_avr_classics`, which is not defined anywhere. It now allocates the framebuffer, selects the onboard driver and calls `screen_init()` (the panel driver brings up its own bus), uses `ft_AVR_classic_6x8`, and shows frames with `refreshScreen()`.
- `dplbs.c` SCREEN stage: selects the onboard driver and runs `screen_init()` before `boot_ui_begin()`. Before this no driver was set during dplbs, so `refreshScreen()` did nothing and the boot log never reached the panel.
- `hw_report.c`: include moved to `fb/fb_draw.h`.

Why: these paths drew into the framebuffer but could never show it, or did not compile or link.

Verification: `clang -fsyntax-only` with stub IDF headers, no new errors compared with the previous commit. Not run on hardware. Note: dplbs.c also calls `os_conf_load` and `bootloader_final_app`, which are `static` in `tusb_hid_example_main.cpp`; that link problem is not part of this change and is not fixed.


December 08, 2026, 17:30 CST

Goal: move the boot screens to the text step 2 API (`hardware/drivers/lcd/fb/fb_notes.md`).

Changes:
- `boot_mode_select.c`: `mode_text()` draws one line (6x8 font on black). The selected mode's description is drawn with `fb_draw_text_box` in a 230 x 76 box from y 180, so it wraps at word breaks above the hint line at 260. Before, 230 was passed as a wrap width that the renderer ignored, and a long description ran off the right edge.
- `boot_ui.c`: `boot_text()` draws one line. The detail line wraps in a 230 x 22 box from y 48 (two lines, above the device list at 72); it was the same ignored wrap width before. Stage, status and device lines stay single lines.
- `hw_report.c`: `report_line()`. The wrap length 20 it passed was not a pixel width ("hardware" alone is 48 px) and was never used; the lines stay single lines.
- `Fboot/bootfunctions.cpp` (i2c scan title and labels) and `tusb_hid_example_main.cpp` ("booting"): argument change only, angle 90 through `style.angle`. Their wrap length 40 is narrower than the text, so honoring it would have split the words; dropped.

Why: the old 11-argument `fb_draw_text` is removed.

Verification: clang syntax check with the stub headers, no new errors against the previous commit. Not run on hardware.

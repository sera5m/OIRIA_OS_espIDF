# bootfunctions notes

December 08, 2026, 03:05 CST

Goal: follow the display driver rewrite.

Changes:
- `lcd_spi_set()` calls `st7789v2_attach()` / `st7789v2_detach()`. The driver owns SPI3, its device (40 MHz, was a 76 MHz request that ran at 80 MHz) and its DMA staging buffers. The bus `max_transfer_sz` is the staging size (4800 B), not a whole frame.
- `lcd_gpio_set()` returns errors instead of `ESP_ERROR_CHECK`.
- `lcd_deinit()` frees the bus before resetting the pins and returns errors. `lcd_reinit()` calls `st7789v2_init()` and marks the screen dirty (the init clears GRAM).
- `boot_stage2andaHalf()` returns the `framebuffer_alloc()` result.
- I2C scan colors: 0x08F1 / 0x02FF were pre-swapped values. Colors are host order now (`fb_draw.h`), so they are 0xF800 (red) and 0x07E0 (green). These circles were never visible before, because `fb_circle` was an empty stub.
- `bootfunctions.hpp` prototypes are `extern "C"` and `bootfunctions.cpp` includes its own header. `dplbs.c` (C) calls `stage_3_spi_set` and the other stages; without C linkage that does not link.

Verification: `clang++ -fsyntax-only` with stub IDF headers, no new errors compared with the previous commit. Not run on hardware.

# screenshot notes

December 08, 2026, 03:05 CST

Goal: follow the display driver rewrite.

Changes: `screenshot_save()` copies `framebuffer_front` into a PSRAM snapshot while holding the push token (`fb_front_acquire`), releases it, then writes the BMP. Pixels go through `lcd_color()` before the RGB conversion.

Why: the front buffer holds framebuffer order (byte-swapped for the ST7789V2), so the old code wrote swapped colors, and it read the buffer while a push could be using it. Copying first keeps presents from waiting on SD writes.

# file viewer notes

December 08, 2026, 03:05 CST

Goal: follow the display driver rewrite.

Changes: `show_image()` converts the decoded image with `lcd_swap_buffer()` and marks the screen dirty after `img_load()` writes the framebuffer. It no longer notifies `core2TaskHandle` (the push task waits on presents now).

Why: `img_load()` writes host-order RGB565 (the JPEG decoder is set to little endian), and the framebuffer holds the panel's order, so images showed with swapped bytes. Nothing marked the rows dirty, so only rows that something else marked were sent.

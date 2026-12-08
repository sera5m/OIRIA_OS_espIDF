# SSD1351 driver (OIRIA style)

Panel driver with the same structure as `hardware/drivers/lcd/st7789v2`:
panel code only (reset, init sequence, window commands, SPI through
`lcd_spi_io`). The framebuffer, dirty tracking and drawing come from
`hardware/drivers/lcd/fb`. To use it, add a `ScreenDriver` entry in
`al_scr.c` that points at `ssd1351_select` / `ssd1351_init` /
`ssd1351_send_runs`, and add `ssd1351Driver.c` to `main/CMakeLists.txt`.
Not in the build and not tested on hardware.

## Differences accounted for

| Item | ST7789V2 | SSD1351 |
|------|----------|---------|
| Window commands | 0x2A / 0x2B / 0x2C (16-bit) | 0x15 / 0x75 / 0x5C (8-bit) |
| GDDRAM pointer | Window set once per dirty run | Window set once per dirty run (must re-issue before every transfer) |
| Resolution | 240×280 (GRAM 240×320, y offset 20) | 128×128; shows the top-left 128×128 of the 240×280 framebuffer |
| SPI clock | 40 MHz (80/2, under the 62.5 MHz limit) | 15 MHz requested (13.3 MHz actual) |
| Color | RGB565, high byte first | RGB565, high byte first (65K via remap 0x74) |

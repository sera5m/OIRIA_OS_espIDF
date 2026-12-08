# lcd_spi_io notes

December 08, 2026, 12:51 CST

- New `lcd_spi_io_set_clock(io, hz)`: the device clock is fixed at `spi_bus_add_device()`, so it removes the device and adds it again with the new clock. Bus and staging buffers stay. Refused while a begin/end block holds the bus, or if not open. The add-device code is now a helper used by open and set_clock.

December 08, 2026, 02:55 CST

Goal: one SPI transport for DC-pin panels, shared by st7789v2 and ssd1351, in the same scheme as IDF `esp_lcd_panel_io_spi`.

Changes (new):
- `lcd_spi_io_open()`: DC pin, bus (optional, shares an already-initialized host), device (`queue_size` = staging count), internal `MALLOC_CAP_DMA` staging buffers allocated once.
- `begin()`/`end()`: `spi_device_acquire_bus()` for a whole frame, so CS can stay low from RAMWR through the last data chunk (`SPI_TRANS_CS_KEEP_ACTIVE`).
- `cmd()`: drains queued data, then polled command + parameters (TXDATA up to 4 bytes, staging buffer above that).
- `stream_rect()`: gathers rows of the rect from the (PSRAM) front buffer into the next staging buffer and queues it; when all buffers are in flight it collects the oldest first. With 2 buffers the copy of chunk n+1 overlaps the wire time of chunk n.
- `stream_fill()`: one pixel value, for the GRAM clear.
- Every `esp_err_t` is returned; on a stream error the queue is drained before returning.

Why: the old driver polled every chunk from a PSRAM pointer. The SPI driver cannot DMA from PSRAM, so it malloc'd an internal bounce buffer and copied for every transaction, and nothing overlapped. See `st7789v2/st7789v2_notes.md` for the measured-slower history.

Verification: `clang -fsyntax-only` with stub headers. Not built with ESP-IDF, not run on hardware.

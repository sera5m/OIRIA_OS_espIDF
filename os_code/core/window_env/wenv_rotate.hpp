#pragma once
// Window rotation math, shared by the window code (MWenv.cpp) and its host
// test. A window is laid out in logical space (W x H, origin top-left) and
// shown rotated by a quadrant: 0, 90, 180 or 270 degrees.

#include <stdint.h>

#include "esp_err.h"

/* Logical (x, y) in a W x H window to its offset in the rotated (physical)
   rect. rot is a quadrant; only its low two bits are used. The physical
   rect is W x H at 0/180 and H x W at 90/270. */
esp_err_t wenv_rot_point(int x, int y, int W, int H, int rot, int& xr, int& yr);

/* Rotate a TW x TH tile in place, the same way the window rotates: pixel
   (tx, ty) moves to wenv_rot_point(tx, ty, TW, TH, rot). scratch must hold
   TW * TH pixels. *out_w / *out_h get the rotated size (swapped at 90/270).
   ESP_ERR_INVALID_ARG for NULL buffers or a non-positive size. */
esp_err_t wenv_rotate_tile(uint16_t* tile, int TW, int TH, int rot, uint16_t* scratch,
                           int* out_w, int* out_h);

/* Where to start blitting a rotated tile grid over a rotated window, so the
   result equals tiling the window in logical space and then rotating it.
   phys_x/phys_y: the physical rect's top-left. raw_w/raw_h: the logical
   size. TW/TH: the tile size before rotation; RW/RH after.
   *x0 and *y0: the first tile's top-left, at or before phys_x/phys_y; step by
   RW/RH from there to cover the rect. */
void wenv_tile_grid_start(int phys_x, int phys_y, int raw_w, int raw_h, int rot,
                          int TW, int TH, int* x0, int* y0);

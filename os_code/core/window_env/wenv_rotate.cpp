// Window rotation math. See wenv_rotate.hpp.
#include "wenv_rotate.hpp"

#include <string.h>
#include <algorithm>

#include "esp_log.h"

static const char* TAG = "WenvRot";

esp_err_t wenv_rot_point(int x, int y, int W, int H, int rot, int& xr, int& yr)
{
    switch (rot & 3) {
        case 0: xr = x;         yr = y;         return ESP_OK;
        case 1: xr = H - 1 - y; yr = x;         return ESP_OK;
        case 2: xr = W - 1 - x; yr = H - 1 - y; return ESP_OK;
        case 3: xr = y;         yr = W - 1 - x; return ESP_OK;
        default:
            ESP_LOGE(TAG, "wenv_rot_point: rotation %d", rot);
            xr = x; yr = y;
            return ESP_ERR_INVALID_ARG;
    }
}

esp_err_t wenv_rotate_tile(uint16_t* tile, int TW, int TH, int rot, uint16_t* scratch,
                           int* out_w, int* out_h)
{
    if (!tile || !scratch || !out_w || !out_h || TW <= 0 || TH <= 0) return ESP_ERR_INVALID_ARG;
    rot &= 3;
    const int RW = (rot & 1) ? TH : TW;
    *out_w = RW;
    *out_h = (rot & 1) ? TW : TH;
    if (rot == 0) return ESP_OK;
    memcpy(scratch, tile, (size_t)TW * TH * sizeof(uint16_t));
    for (int ty = 0; ty < TH; ++ty) {
        for (int tx = 0; tx < TW; ++tx) {
            int rx = 0, ry = 0;
            wenv_rot_point(tx, ty, TW, TH, rot, rx, ry);
            tile[(size_t)ry * RW + rx] = scratch[(size_t)ty * TW + tx];
        }
    }
    return ESP_OK;
}

void wenv_tile_grid_start(int phys_x, int phys_y, int raw_w, int raw_h, int rot,
                          int TW, int TH, int* x0, int* y0)
{
    // The tile cell holding logical (0, 0) spans logical (0..TW-1, 0..TH-1);
    // its rotated box starts at the smaller of its two rotated corners.
    int ax0, ay0, ax1, ay1;
    wenv_rot_point(0, 0, raw_w, raw_h, rot, ax0, ay0);
    wenv_rot_point(TW - 1, TH - 1, raw_w, raw_h, rot, ax1, ay1);
    const int gx = phys_x + std::min(ax0, ax1);
    const int gy = phys_y + std::min(ay0, ay1);
    const int RW = (rot & 1) ? TH : TW;
    const int RH = (rot & 1) ? TW : TH;
    // Step back to the first grid line at or before the rect's edge.
    const int offx = ((gx - phys_x) % RW + RW) % RW;
    const int offy = ((gy - phys_y) % RH + RH) % RH;
    *x0 = phys_x + offx - (offx ? RW : 0);
    *y0 = phys_y + offy - (offy ? RH : 0);
}

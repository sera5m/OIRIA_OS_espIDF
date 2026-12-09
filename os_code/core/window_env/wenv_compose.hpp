#pragma once
// Occlusion for the window manager's frame. Given the layers drawn this frame
// (the background, then the windows bottom to top) and what changed, it
// builds, per layer, the clip mask of the pixels that layer has to repaint.
// No drawing here: the window manager sets each mask with fb_clip_set() and
// calls the layer's painter. See window_env_notes.md (2026-12-08, window
// manager fixes) for the rules.
//
// Grid: one cell is one screen row by WENV_CELL_PX columns, which is one clip
// mask byte. 8 px also matches FB_DIRTY_BAND_PX on the 240 px wide screen.
//
// Per frame:
//   top_    per cell, index of the topmost opaque or halted layer that covers
//           the whole cell (WENV_COMPOSE_NO_OWNER if none).
//   frozen_ per cell, a pixel bitmask: pixels whose topmost opaque cover is a
//           halted layer (its last pixels stay; nothing paints over them).
//   damage_ per row, one bit per cell: cells that change this frame. Built
//           from the background damage rects and the visible cells of every
//           layer that redraws.
// Layer L repaints damaged cells inside its rect where no opaque layer above
// it covers the whole cell, minus frozen pixels. Cost per frame is the cell
// count of the screen plus the cell count of every layer rect: O(area / 8 + n),
// never pairwise over windows.

#include <stdint.h>
#include <stddef.h>

#include "esp_err.h"
#include "esp_heap_caps.h"
#include "hardware/drivers/lcd/fb/fb_draw.h"   // fb_clip_t, FB_CLIP_MASK_STRIDE, SCREEN_W, SCREEN_H
#include "wenv_rect.hpp"

/* Pixels per cell: one clip mask byte. */
#define WENV_CELL_PX        FB_CLIP_MASK_BITS
/* Cells per screen row. */
#define WENV_CELLS_PER_ROW  FB_CLIP_MASK_STRIDE

/* top_ value for "no layer covers this cell". Layer indices are 0..254. */
constexpr uint8_t WENV_COMPOSE_NO_OWNER  = 0xFF;
/* Most layers one frame can have: every index below WENV_COMPOSE_NO_OWNER. */
constexpr size_t  WENV_COMPOSE_MAX_LAYERS = WENV_COMPOSE_NO_OWNER;
/* layer_clip() index of the background. */
constexpr int     WENV_COMPOSE_BACKGROUND = -1;

struct WenvComposeCfg {
    /* Heap for the four per-cell maps (about 27 KB at 240x280). PSRAM by
       default: they are touched once per cell per frame. */
    uint32_t alloc_caps        = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    /* Try internal RAM when alloc_caps fails. Default true. */
    bool     fallback_internal = true;
};

/* One layer of a frame. */
struct WenvComposeLayer {
    WenvRect rect;            // screen rect; cut to the screen here
    bool     opaque = false;  // paints every pixel of rect: hides what is below
    bool     halted = false;  // keeps its last pixels: covers like opaque, never paints
    bool     redraw = false;  // its content changed this frame
    /* Window-space pixels that changed, already in screen coordinates.
       Empty means the whole rect (spec 0.1 #10). A clock tick sets this
       to the slot box so the rest of the window is not repainted. */
    WenvRect damage{};
};

struct WenvComposeStats {
    uint32_t damaged_cells = 0;   // cells set in damage_ after plan()
    uint32_t clip_pixels   = 0;   // pixels in the masks handed out since plan()
};

class WenvCompositor {
public:
    WenvCompositor() = default;
    ~WenvCompositor();
    WenvCompositor(const WenvCompositor&) = delete;
    WenvCompositor& operator=(const WenvCompositor&) = delete;

    /* Allocate the maps. Idempotent. ESP_ERR_NO_MEM if they do not fit. */
    esp_err_t init(const WenvComposeCfg& cfg = WenvComposeCfg{});
    bool ready() const { return top_ != nullptr; }

    /* Plan one frame.
       layers:   the layers drawn this frame, bottom to top (index 0 lowest).
       damage:   background damage (exposed rects); full_damage = whole screen.
       ESP_ERR_INVALID_STATE before init(), ESP_ERR_INVALID_SIZE for more
       than WENV_COMPOSE_MAX_LAYERS layers, ESP_ERR_INVALID_ARG for a NULL
       array with a non-zero count. The layers array must stay valid until
       the last layer_clip() of the frame. */
    esp_err_t plan(const WenvComposeLayer* layers, size_t n_layers,
                   const WenvRect* damage, size_t n_damage, bool full_damage);

    /* Clip for one layer (WENV_COMPOSE_BACKGROUND or 0..n_layers-1): the
       box is the layer rect, the mask is owned here and valid until the next
       layer_clip() or plan(). *pixels is the number of pixels in the mask
       (0: the layer paints nothing this frame). A halted layer always gets 0.
       ESP_ERR_INVALID_ARG for a bad index or NULL outputs. */
    esp_err_t layer_clip(int layer, fb_clip_t* out, uint32_t* pixels);

    const WenvComposeStats& stats() const { return stats_; }

private:
    uint8_t*  top_    = nullptr;   // SCREEN_H * WENV_CELLS_PER_ROW
    uint8_t*  frozen_ = nullptr;   // SCREEN_H * WENV_CELLS_PER_ROW
    uint8_t*  mask_   = nullptr;   // SCREEN_H * FB_CLIP_MASK_STRIDE
    uint32_t* damage_ = nullptr;   // SCREEN_H

    const WenvComposeLayer* layers_ = nullptr;
    size_t n_layers_ = 0;
    WenvComposeStats stats_;

    void cover(uint8_t idx, const WenvRect& r, bool halted);
    void damage_rect(const WenvRect& r);
    void damage_visible(uint8_t idx, const WenvRect& r);
    bool cell_visible(int layer, size_t cell) const;
};

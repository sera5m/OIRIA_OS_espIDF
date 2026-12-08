#ifndef OS_CODE_CORE_WINDOW_ENV_PSRAM_BACKGROUND_TILE_HPP_
#define OS_CODE_CORE_WINDOW_ENV_PSRAM_BACKGROUND_TILE_HPP_

#include <stdint.h>
#include <memory>
#include "esp_heap_caps.h"
#include "esp_err.h"
#include "esp_log.h"
#include "enums_tile_blit.h"

// ---------------------------------------------------------------------------
// Background fill patterns
// ---------------------------------------------------------------------------

enum class BgFillType : uint8_t {
    Solid,
    GradientVertical,
    GradientHorizontal,
    Checkerboard,
    Noise,
    Diagonal_lines,
    Transparent,
    triangles,
    waves,
    dots,
    count
};

struct HasDelta {
    bool dx;
    bool dy;
};

// true = pattern repeats on that axis and can be tiled by reference
constexpr HasDelta fillTypeRules[] = {
    /* Solid */              {true,  true },
    /* GradientVertical */   {true,  false},
    /* GradientHorizontal */ {false, true },
    /* Checkerboard */       {true,  true },
    /* Noise */              {false, false},
    /* Diagonal_lines */     {true,  true },
    /* Transparent */        {false, false},
    /* Waves */              {false, true },
    /* dots */               {false, false}
};

struct p_bgTile_cfg {
    uint8_t    win_rotation = 1;
    BgFillType fill_type    = BgFillType::Solid;
    uint16_t   tileSize_x   = 32;
    uint16_t   tileSize_y   = 32;
};

// ---------------------------------------------------------------------------
// Free blit helpers (usable for tiles, icons, bitmaps, etc.)
//
// All coordinates are signed int: a tile placed partly off the left or top
// edge has a negative targetX/targetY. (They were uint16_t, so a negative
// position wrapped to ~65535 and the tile vanished.)
// The clip rect is intersected with the screen and the framebuffer clip box
// (fb_clip_set) once, before copying; each row is then one copy, or one copy
// per writable run when the framebuffer clip has a mask.
// Each blit marks its clipped destination rect dirty (fb_mark_rect_dirty).
// ---------------------------------------------------------------------------

esp_err_t blit_tile(
    int targetX, int targetY,
    uint16_t* framebuffer,
    const uint16_t* tileBuffer,
    int tileW, int tileH,
    tile_src_order_t src_order = TILE_SRC_FB_ORDER);

esp_err_t blit_tile_clipped(
    int targetX, int targetY,
    int clipX,   int clipY,
    int clipW,   int clipH,
    uint16_t* framebuffer,
    const uint16_t* tileBuffer,
    int tileW,   int tileH,
    tile_src_order_t src_order = TILE_SRC_FB_ORDER);

// ---------------------------------------------------------------------------
// PSRAM-backed repeating background tile
// ---------------------------------------------------------------------------

class PsramBackgroundTile : public std::enable_shared_from_this<PsramBackgroundTile> {
public:
    bool       allocated          = false;
    uint16_t*  pseudoframebuffer  = nullptr;   // PSRAM, framebuffer byte order after baking
    /* Pre-built row run for a repeating (tiled) background: for each tile
       row, that row repeated across the full screen width, starting at
       screen x = 0. One memcpy per screen row instead of one per tile.
       PSRAM, built by build_row_run(); nullptr if it could not be allocated
       (the per-tile blit is used then). */
    uint16_t*  row_run            = nullptr;
    /* Byte order the row run was built for (lcd_byteswap at build time). */
    bool       row_run_swapped    = false;
    p_bgTile_cfg pbt_cfg;
    uint16_t   primaryColor       = 0xFFFF;
    uint16_t   secondaryColor     = 0x0000;

    explicit PsramBackgroundTile(uint16_t tileSizeX = 32, uint16_t tileSizeY = 32);

    void generate_pattern(BgFillType type, uint16_t primary, uint16_t secondary);

    /* (Re)build row_run from pseudoframebuffer, in the current framebuffer
       byte order. Call after the tile is baked and swapped. */
    esp_err_t build_row_run();
    /* True if row_run exists and matches the current framebuffer byte order. */
    bool row_run_valid() const;
    /* Copy screen rows y0..y1 (inclusive), columns x0..x1 (inclusive), from
       the row run, with the tile grid anchored at screen (0, 0), inside the
       framebuffer clip (fb_clip_set). Marks the rect dirty. ESP_ERR_INVALID_STATE if the row run is not valid. */
    esp_err_t blit_row_run(uint16_t* framebuffer, int x0, int y0, int x1, int y1) const;

    ~PsramBackgroundTile();
};

#endif // OS_CODE_CORE_WINDOW_ENV_PSRAM_BACKGROUND_TILE_HPP_

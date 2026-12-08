#include "PsramBackgroundTile.hpp"

#include <math.h>
#include <stdlib.h>
#include <algorithm>
#include <string.h>

#include "hardware/drivers/abstraction_layers/al_scr.h" // SCREEN_W, SCREEN_H
#include "hardware/drivers/lcd/fb/fb_core.h"            // fb_mark_rect_dirty
#include "hardware/drivers/lcd/fb/fb_draw.h"            // fb_clip_get, fb_clip_next_run
#include "hardware/drivers/lcd/fb/lcd_color.h"          // lcd_byteswap

/* 16-byte alignment: what the S3 128-bit (PIE) loads want. */
#define TILE_ALIGN_BYTES 16u

// ---------------------------------------------------------------------------
// Construction / destruction
// ---------------------------------------------------------------------------

PsramBackgroundTile::PsramBackgroundTile(uint16_t tileSizeX, uint16_t tileSizeY) {
    if (allocated) return;

    pbt_cfg.tileSize_x = tileSizeX;
    pbt_cfg.tileSize_y = tileSizeY;

    size_t sz = (size_t)tileSizeX * tileSizeY * sizeof(uint16_t);
    ESP_LOGI("PsramBG", "Allocating %u×%u tile (%u bytes)", tileSizeX, tileSizeY, (unsigned)sz);

    /* PSRAM only, 16-byte aligned. The PSRAM heap has no MALLOC_CAP_DMA in
       IDF 5.x, so the old SPIRAM | DMA request returned NULL and every tile
       fell back to a solid color. Nothing DMAs from a tile: the blit copies
       it into the framebuffer with the CPU. 16-byte alignment keeps row
       starts aligned for future 128-bit (PIE) copies when tileSize_x * 2 is
       a multiple of 16 (32 px tiles: 64 B rows). */
    pseudoframebuffer = (uint16_t*)heap_caps_aligned_alloc(TILE_ALIGN_BYTES, sz,
                                                           MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

    if (pseudoframebuffer) {
        allocated = true;
        ESP_LOGI("PsramBG", "PSRAM tile allocated at %p", pseudoframebuffer);
    } else {
        ESP_LOGE("PsramBG", "Failed to allocate background tile!");
    }
}

PsramBackgroundTile::~PsramBackgroundTile() {
    if (pseudoframebuffer) {
        heap_caps_free(pseudoframebuffer);
        pseudoframebuffer = nullptr;
        allocated = false;
    }
    if (row_run) {
        heap_caps_free(row_run);
        row_run = nullptr;
    }
}

// ---------------------------------------------------------------------------
// Pattern generation (runs once into PSRAM)
// ---------------------------------------------------------------------------

void PsramBackgroundTile::generate_pattern(BgFillType type, uint16_t primary, uint16_t secondary) {
    if (!allocated || !pseudoframebuffer) return;

    primaryColor   = primary;
    secondaryColor = secondary;
    uint16_t* bmp  = pseudoframebuffer;
    const uint16_t SX = pbt_cfg.tileSize_x;
    const uint16_t SY = pbt_cfg.tileSize_y;

    ESP_LOGE("PsramBG", "colors %u %u", primary, secondary);

    switch (type) {

        case BgFillType::Solid:
            for (uint16_t i = 0; i < SX * SY; ++i)
                bmp[i] = primary;
            break;

        case BgFillType::GradientVertical:
            for (uint16_t y = 0; y < SY; ++y) {
                uint16_t c = primary + ((secondary - primary) * y) / (SY - 1);
                for (uint16_t x = 0; x < SX; ++x)
                    bmp[y * SX + x] = c;
            }
            break;

        case BgFillType::GradientHorizontal:
            for (uint16_t y = 0; y < SY; ++y)
                for (uint16_t x = 0; x < SX; ++x) {
                    uint16_t c = primary + ((secondary - primary) * x) / (SX - 1);
                    bmp[y * SX + x] = c;
                }
            break;

        case BgFillType::Checkerboard:
            for (uint16_t y = 0; y < SY; ++y)
                for (uint16_t x = 0; x < SX; ++x)
                    bmp[y * SX + x] = ((x / 4 + y / 4) % 2 == 0) ? primary : secondary;
            break;

        case BgFillType::Noise:
            for (uint16_t i = 0; i < SX * SY; ++i)
                bmp[i] = (rand() & 1) ? primary : secondary;
            break;

        case BgFillType::Diagonal_lines:
            for (uint16_t y = 0; y < SY; ++y)
                for (uint16_t x = 0; x < SX; ++x)
                    bmp[y * SX + x] = ((x + y) % 8 < 4) ? primary : secondary;
            break;

        case BgFillType::Transparent:
            // Leave untouched
            break;

        case BgFillType::waves: // WARNING: not especially efficient
            for (uint16_t y = 0; y < SY; ++y) {
                for (uint16_t x = 0; x < SX; ++x) {
                    float t = (float)x * 0.19635f; // ~2π / 32
                    int y_center = (int)(sinf(t) * 8 + 16);
                    if (abs((int)y - y_center) <= 2)
                        bmp[y * SX + x] = secondary;
                    else
                        bmp[y * SX + x] = primary;
                }
            }
            break;

        case BgFillType::triangles:
            for (uint16_t y = 0; y < SY; ++y)
                for (uint16_t x = 0; x < SX; ++x) {
                    int val = (x + y) % 16;
                    bmp[y * SX + x] = (val < 8) ? primary : secondary;
                }
            break;

        case BgFillType::dots:
            for (uint16_t y = 0; y < SY; ++y)
                for (uint16_t x = 0; x < SX; ++x) {
                    bool is_dot = ((x % 4 == 0) && (y % 4 == 0));
                    bmp[y * SX + x] = is_dot ? primary : secondary;
                }
            break;

        case BgFillType::count:
            ESP_LOGW("PsramBG", "BgFillType::count should not be used as a pattern");
            [[fallthrough]];

        default:
            ESP_LOGW("PsramBG", "Unknown pattern %d – using Solid", (int)type);
            for (uint16_t i = 0; i < SX * SY; ++i)
                bmp[i] = primary;
            break;
    }
}

// ---------------------------------------------------------------------------
// Blit helpers
// ---------------------------------------------------------------------------

typedef uint32_t tile_u32_alias_t __attribute__((may_alias));

static_assert(TILE_SRC_ORDER_COUNT == 2, "update blit byte order handling");

static inline int imax(int a, int b) { return a > b ? a : b; }
static inline int imin(int a, int b) { return a < b ? a : b; }

/* Swap the two bytes of each 16-bit pixel in a 32-bit word (two pixels). */
static inline uint32_t swap16_pairs(uint32_t v)
{
    return ((v & 0x00FF00FFu) << 8) | ((v & 0xFF00FF00u) >> 8);
}

/* Copy n pixels, swapping each pixel's bytes. Word-wise (two pixels per
   32-bit access) while both pointers are 4-byte aligned; odd leading or
   trailing pixels and differently aligned pointers go 16 bits at a time. */
static void copy_row_swapped(uint16_t* d, const uint16_t* s, int n)
{
    int i = 0;
    const bool d_odd = ((uintptr_t)d & 2u) != 0;
    const bool s_odd = ((uintptr_t)s & 2u) != 0;
    if (d_odd != s_odd) {
        for (; i < n; ++i) d[i] = __builtin_bswap16(s[i]);
        return;
    }
    if (d_odd && n > 0) {
        d[0] = __builtin_bswap16(s[0]);
        i = 1;
    }
    tile_u32_alias_t* d32 = (tile_u32_alias_t*)(void*)(d + i);
    const tile_u32_alias_t* s32 = (const tile_u32_alias_t*)(const void*)(s + i);
    const int words = (n - i) / 2;
    for (int w = 0; w < words; ++w) d32[w] = swap16_pairs(s32[w]);
    i += words * 2;
    if (i < n) d[i] = __builtin_bswap16(s[i]);
}

static esp_err_t row_copy(uint16_t* d, const uint16_t* s, int n, tile_src_order_t order)
{
    switch (order) {
        case TILE_SRC_FB_ORDER:
            memcpy(d, s, (size_t)n * sizeof(uint16_t));
            return ESP_OK;
        case TILE_SRC_HOST_ORDER:
            if (lcd_byteswap) copy_row_swapped(d, s, n);
            else              memcpy(d, s, (size_t)n * sizeof(uint16_t));
            return ESP_OK;
        case TILE_SRC_ORDER_COUNT:
        default:
            ESP_LOGE("PsramBG", "blit: unknown source byte order %d", (int)order);
            return ESP_ERR_INVALID_ARG;
    }
}

/* Intersect the tile's destination rect, the clip rect, the screen and the
   framebuffer clip box (fb_clip_set). All exclusive right/bottom. Returns
   false if nothing is visible. */
static bool clip_blit(int targetX, int targetY, int tileW, int tileH,
                      int clipX, int clipY, int clipW, int clipH,
                      int* left, int* top, int* right, int* bottom)
{
    if (tileW <= 0 || tileH <= 0 || clipW <= 0 || clipH <= 0) return false;
    const fb_clip_t fc = fb_clip_get();
    int l = imax(imax(imax(targetX, clipX), 0), fc.x0);
    int t = imax(imax(imax(targetY, clipY), 0), fc.y0);
    int r = imin(imin(imin(targetX + tileW, clipX + clipW), SCREEN_W), fc.x1 + 1);
    int b = imin(imin(imin(targetY + tileH, clipY + clipH), SCREEN_H), fc.y1 + 1);
    if (l >= r || t >= b) return false;
    *left = l; *top = t; *right = r; *bottom = b;
    return true;
}

esp_err_t blit_tile_clipped(
    int targetX, int targetY,
    int clipX,   int clipY,
    int clipW,   int clipH,
    uint16_t* framebuffer,
    const uint16_t* tileBuffer,
    int tileW,   int tileH,
    tile_src_order_t src_order)
{
    if (!framebuffer || !tileBuffer) return ESP_ERR_INVALID_ARG;
    if ((unsigned)src_order >= TILE_SRC_ORDER_COUNT) {
        ESP_LOGE("PsramBG", "blit: unknown source byte order %d", (int)src_order);
        return ESP_ERR_INVALID_ARG;
    }

    int left, top, right, bottom;
    if (!clip_blit(targetX, targetY, tileW, tileH, clipX, clipY, clipW, clipH,
                   &left, &top, &right, &bottom)) {
        return ESP_OK;   // fully clipped: nothing drawn, nothing marked
    }

    const bool masked = fb_clip_get().mask != nullptr;
    for (int y = top; y < bottom; ++y) {
        uint16_t* drow = framebuffer + (size_t)y * SCREEN_W;
        // Tile row; tile column = screen x - targetX.
        const uint16_t* srow = tileBuffer + (size_t)(y - targetY) * tileW;
        if (!masked) {
            esp_err_t err = row_copy(drow + left, srow + (left - targetX), right - left, src_order);
            if (err != ESP_OK) return err;
            continue;
        }
        // Clip mask: one copy per writable run.
        int e = 0;
        for (int s = fb_clip_next_run(y, left, right - 1, &e); s < right;
             s = fb_clip_next_run(y, e + 1, right - 1, &e)) {
            esp_err_t err = row_copy(drow + s, srow + (s - targetX), e - s + 1, src_order);
            if (err != ESP_OK) return err;
            if (e >= right - 1) break;
        }
    }
    fb_mark_rect_dirty(left, top, right - 1, bottom - 1);
    return ESP_OK;
}

esp_err_t blit_tile(
    int targetX, int targetY,
    uint16_t* framebuffer,
    const uint16_t* tileBuffer,
    int tileW, int tileH,
    tile_src_order_t src_order)
{
    return blit_tile_clipped(targetX, targetY, 0, 0, SCREEN_W, SCREEN_H,
                             framebuffer, tileBuffer, tileW, tileH, src_order);
}

// ---------------------------------------------------------------------------
// Row run for repeating backgrounds
// ---------------------------------------------------------------------------

esp_err_t PsramBackgroundTile::build_row_run()
{
    if (!allocated || !pseudoframebuffer) return ESP_ERR_INVALID_STATE;
    const int TW = pbt_cfg.tileSize_x;
    const int TH = pbt_cfg.tileSize_y;
    if (TW <= 0 || TH <= 0) return ESP_ERR_INVALID_ARG;

    if (!row_run) {
        const size_t sz = (size_t)SCREEN_W * TH * sizeof(uint16_t);
        row_run = (uint16_t*)heap_caps_aligned_alloc(TILE_ALIGN_BYTES, sz,
                                                     MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!row_run) {
            ESP_LOGW("PsramBG", "row run allocation failed (%u B), using per-tile blits", (unsigned)sz);
            return ESP_ERR_NO_MEM;
        }
    }
    /* Tile rows are already in framebuffer byte order (baked + swapped). */
    for (int ty = 0; ty < TH; ++ty) {
        const uint16_t* src = pseudoframebuffer + (size_t)ty * TW;
        uint16_t* dst = row_run + (size_t)ty * SCREEN_W;
        int x = 0;
        while (x < SCREEN_W) {
            const int n = imin(TW, SCREEN_W - x);
            memcpy(dst + x, src, (size_t)n * sizeof(uint16_t));
            x += n;
        }
    }
    row_run_swapped = lcd_byteswap;
    return ESP_OK;
}

bool PsramBackgroundTile::row_run_valid() const
{
    return row_run != nullptr && row_run_swapped == lcd_byteswap;
}

esp_err_t PsramBackgroundTile::blit_row_run(uint16_t* fb, int x0, int y0, int x1, int y1) const
{
    if (!fb) return ESP_ERR_INVALID_ARG;
    if (!row_run_valid()) return ESP_ERR_INVALID_STATE;
    const int TH = pbt_cfg.tileSize_y;
    const fb_clip_t fc = fb_clip_get();
    x0 = imax(imax(x0, 0), fc.x0);
    y0 = imax(imax(y0, 0), fc.y0);
    x1 = imin(imin(x1, SCREEN_W - 1), fc.x1);
    y1 = imin(imin(y1, SCREEN_H - 1), fc.y1);
    if (x0 > x1 || y0 > y1) return ESP_OK;

    for (int y = y0; y <= y1; ++y) {
        uint16_t* drow = fb + (size_t)y * SCREEN_W;
        const uint16_t* srow = row_run + (size_t)(y % TH) * SCREEN_W;
        if (!fc.mask) {
            memcpy(drow + x0, srow + x0, (size_t)(x1 - x0 + 1) * sizeof(uint16_t));
            continue;
        }
        int e = 0;
        for (int s = fb_clip_next_run(y, x0, x1, &e); s <= x1; s = fb_clip_next_run(y, e + 1, x1, &e)) {
            memcpy(drow + s, srow + s, (size_t)(e - s + 1) * sizeof(uint16_t));
            if (e >= x1) break;
        }
    }
    fb_mark_rect_dirty(x0, y0, x1, y1);
    return ESP_OK;
}

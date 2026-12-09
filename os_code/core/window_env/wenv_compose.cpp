// Occlusion for the window manager's frame. See wenv_compose.hpp.
#include "wenv_compose.hpp"

#include <string.h>
#include <algorithm>

#include "esp_log.h"

static const char* TAG = "WenvCompose";

static_assert(WENV_CELL_PX == 8, "a cell is one clip mask byte");
static_assert(WENV_CELLS_PER_ROW <= 32, "damage_ keeps one row of cells in a uint32_t");

/* Cells that exist on a row: bit c set for c < WENV_CELLS_PER_ROW. */
static constexpr uint32_t ROW_CELLS_ALL =
    (WENV_CELLS_PER_ROW >= 32) ? 0xFFFFFFFFu : ((1u << WENV_CELLS_PER_ROW) - 1u);

/* Pixels of cell c that are on the screen and inside x0..x1 (inclusive). */
static inline uint8_t cell_bits(int c, int x0, int x1)
{
    const int cx0 = c * WENV_CELL_PX;
    const int lo = std::max(x0, cx0);
    const int hi = std::min(std::min(x1, cx0 + WENV_CELL_PX - 1), (int)SCREEN_W - 1);
    if (lo > hi) return 0;
    const unsigned n = (unsigned)(hi - lo + 1);
    return (uint8_t)(((1u << n) - 1u) << (lo - cx0));
}

/* Pixels of cell c that are on the screen. */
static inline uint8_t cell_screen_bits(int c)
{
    return cell_bits(c, 0, SCREEN_W - 1);
}

template <typename T>
static T* alloc_map(size_t count, const WenvComposeCfg& cfg)
{
    void* p = heap_caps_malloc(count * sizeof(T), cfg.alloc_caps);
    if (!p && cfg.fallback_internal) {
        p = heap_caps_malloc(count * sizeof(T), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    }
    return static_cast<T*>(p);
}

WenvCompositor::~WenvCompositor()
{
    heap_caps_free(top_);
    heap_caps_free(frozen_);
    heap_caps_free(mask_);
    heap_caps_free(damage_);
}

esp_err_t WenvCompositor::init(const WenvComposeCfg& cfg)
{
    if (ready()) return ESP_OK;
    const size_t cells = (size_t)SCREEN_H * WENV_CELLS_PER_ROW;
    uint8_t*  t = alloc_map<uint8_t>(cells, cfg);
    uint8_t*  f = alloc_map<uint8_t>(cells, cfg);
    uint8_t*  m = alloc_map<uint8_t>((size_t)SCREEN_H * FB_CLIP_MASK_STRIDE, cfg);
    uint32_t* d = alloc_map<uint32_t>(SCREEN_H, cfg);
    if (!t || !f || !m || !d) {
        heap_caps_free(t);
        heap_caps_free(f);
        heap_caps_free(m);
        heap_caps_free(d);
        ESP_LOGE(TAG, "init: no memory for the coverage maps");
        return ESP_ERR_NO_MEM;
    }
    top_ = t;
    frozen_ = f;
    mask_ = m;
    damage_ = d;
    return ESP_OK;
}

/* Layer idx covers r: cells it covers whole take it as top owner; cells it
   covers in part update the frozen pixels only (a halted layer freezes its
   pixels, any other opaque layer unfreezes them). */
void WenvCompositor::cover(uint8_t idx, const WenvRect& r, bool halted)
{
    const int x0 = r.x, x1 = r.x + r.w - 1;
    const int c0 = x0 / WENV_CELL_PX, c1 = x1 / WENV_CELL_PX;
    for (int y = r.y; y < r.y + r.h; ++y) {
        uint8_t* top = top_ + (size_t)y * WENV_CELLS_PER_ROW;
        uint8_t* frz = frozen_ + (size_t)y * WENV_CELLS_PER_ROW;
        for (int c = c0; c <= c1; ++c) {
            const uint8_t m = cell_bits(c, x0, x1);
            if (m == cell_screen_bits(c)) {
                top[c] = idx;
                frz[c] = halted ? m : 0;
            } else if (halted) {
                frz[c] |= m;
            } else {
                frz[c] &= (uint8_t)~m;
            }
        }
    }
}

void WenvCompositor::damage_rect(const WenvRect& r)
{
    const int c0 = r.x / WENV_CELL_PX, c1 = (r.x + r.w - 1) / WENV_CELL_PX;
    const uint32_t bits = (c1 >= 31 ? 0xFFFFFFFFu : ((1u << (c1 + 1)) - 1u)) & ~((1u << c0) - 1u);
    for (int y = r.y; y < r.y + r.h; ++y) damage_[y] |= bits;
}

bool WenvCompositor::cell_visible(int layer, size_t cell) const
{
    const uint8_t t = top_[cell];
    if (t == WENV_COMPOSE_NO_OWNER) return true;
    return layer >= 0 && (int)t <= layer;
}

/* Cells of r where layer idx is not covered by an opaque layer above it. */
void WenvCompositor::damage_visible(uint8_t idx, const WenvRect& r)
{
    const int c0 = r.x / WENV_CELL_PX, c1 = (r.x + r.w - 1) / WENV_CELL_PX;
    for (int y = r.y; y < r.y + r.h; ++y) {
        const size_t row = (size_t)y * WENV_CELLS_PER_ROW;
        uint32_t bits = 0;
        for (int c = c0; c <= c1; ++c) {
            if (cell_visible(idx, row + c)) bits |= 1u << c;
        }
        damage_[y] |= bits;
    }
}

esp_err_t WenvCompositor::plan(const WenvComposeLayer* layers, size_t n_layers,
                               const WenvRect* damage, size_t n_damage, bool full_damage)
{
    if (!ready()) return ESP_ERR_INVALID_STATE;
    if ((n_layers && !layers) || (n_damage && !damage)) return ESP_ERR_INVALID_ARG;
    if (n_layers > WENV_COMPOSE_MAX_LAYERS) {
        ESP_LOGE(TAG, "plan: %u layers, at most %u", (unsigned)n_layers,
                 (unsigned)WENV_COMPOSE_MAX_LAYERS);
        return ESP_ERR_INVALID_SIZE;
    }
    layers_ = layers;
    n_layers_ = n_layers;
    stats_ = WenvComposeStats{};

    const size_t cells = (size_t)SCREEN_H * WENV_CELLS_PER_ROW;
    memset(top_, WENV_COMPOSE_NO_OWNER, cells);
    memset(frozen_, 0, cells);
    memset(damage_, 0, SCREEN_H * sizeof(uint32_t));

    const WenvRect screen = wenv_rect_screen();

    // 1. Coverage, bottom to top, so a higher layer overwrites the owner.
    for (size_t i = 0; i < n_layers; ++i) {
        const WenvComposeLayer& L = layers[i];
        if (!L.opaque && !L.halted) continue;   // transparent: covers nothing
        const WenvRect r = wenv_rect_intersect(L.rect, screen);
        if (wenv_rect_empty(r)) continue;
        cover((uint8_t)i, r, L.halted);
    }

    // 2. Damage: exposed background, then what each redrawing layer shows.
    if (full_damage) {
        for (int y = 0; y < SCREEN_H; ++y) damage_[y] = ROW_CELLS_ALL;
    } else {
        for (size_t i = 0; i < n_damage; ++i) {
            const WenvRect r = wenv_rect_intersect(damage[i], screen);
            if (!wenv_rect_empty(r)) damage_rect(r);
        }
        for (size_t i = 0; i < n_layers; ++i) {
            const WenvComposeLayer& L = layers[i];
            if (!L.redraw || L.halted) continue;
            WenvRect area = L.rect;
            if (!wenv_rect_empty(L.damage))
                area = wenv_rect_intersect(L.rect, L.damage);
            const WenvRect r = wenv_rect_intersect(area, screen);
            if (!wenv_rect_empty(r)) damage_visible((uint8_t)i, r);
        }
    }
    for (int y = 0; y < SCREEN_H; ++y) {
        stats_.damaged_cells += (uint32_t)__builtin_popcount(damage_[y]);
    }
    return ESP_OK;
}

esp_err_t WenvCompositor::layer_clip(int layer, fb_clip_t* out, uint32_t* pixels)
{
    if (!out || !pixels) return ESP_ERR_INVALID_ARG;
    if (!ready()) return ESP_ERR_INVALID_STATE;
    if (layer < WENV_COMPOSE_BACKGROUND || layer >= (int)n_layers_) {
        ESP_LOGE(TAG, "layer_clip: layer %d out of range (%u layers)", layer, (unsigned)n_layers_);
        return ESP_ERR_INVALID_ARG;
    }
    *pixels = 0;
    const WenvRect screen = wenv_rect_screen();
    WenvRect r = screen;
    if (layer != WENV_COMPOSE_BACKGROUND) {
        if (layers_[layer].halted) {   // keeps its pixels: never painted
            out->x0 = 0; out->y0 = 0; out->x1 = -1; out->y1 = -1; out->mask = mask_;
            return ESP_OK;
        }
        r = wenv_rect_intersect(layers_[layer].rect, screen);
    }
    out->mask = mask_;
    if (wenv_rect_empty(r)) {
        out->x0 = 0; out->y0 = 0; out->x1 = -1; out->y1 = -1;
        return ESP_OK;
    }
    const int x0 = r.x, x1 = r.x + r.w - 1;
    const int c0 = x0 / WENV_CELL_PX, c1 = x1 / WENV_CELL_PX;
    uint32_t count = 0;
    for (int y = r.y; y < r.y + r.h; ++y) {
        const uint32_t dmg = damage_[y];
        const size_t row = (size_t)y * WENV_CELLS_PER_ROW;
        uint8_t* m = mask_ + (size_t)y * FB_CLIP_MASK_STRIDE;
        for (int c = c0; c <= c1; ++c) {
            uint8_t b = 0;
            if ((dmg >> c) & 1u) {
                if (cell_visible(layer, row + c)) {
                    b = (uint8_t)(cell_bits(c, x0, x1) & ~frozen_[row + c]);
                }
            }
            m[c] = b;
            count += (uint32_t)__builtin_popcount(b);
        }
    }
    out->x0 = (int16_t)x0;
    out->y0 = r.y;
    out->x1 = (int16_t)x1;
    out->y1 = (int16_t)(r.y + r.h - 1);
    *pixels = count;
    stats_.clip_pixels += count;
    return ESP_OK;
}

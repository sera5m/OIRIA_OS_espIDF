#pragma once
// System background surface: renderer and damage tracking.
// Not a window. Owned by WindowManager (MWenv.hpp); see window_env_notes.md.

#include <stdint.h>
#include <memory>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"

#include "hardware/drivers/lcd/st7789v2/lcDriver.h"   // SCREEN_W, SCREEN_H, framebuffer
#include "os_code/core/window_env/ui/ui_style.h"
#include "PsramBackgroundTile.hpp"
#include "structs_window_env.h"

// ---------------------------------------------------------------------------
// Rects
// ---------------------------------------------------------------------------

/* Screen rect, x/y top-left, w/h size. Empty when w <= 0 or h <= 0. */
struct WenvRect {
    int16_t x = 0;
    int16_t y = 0;
    int16_t w = 0;
    int16_t h = 0;
};

static inline bool wenv_rect_empty(const WenvRect& r) { return r.w <= 0 || r.h <= 0; }
bool     wenv_rect_overlaps(const WenvRect& a, const WenvRect& b);
WenvRect wenv_rect_intersect(const WenvRect& a, const WenvRect& b);
/* Bounding box of both. An empty input is ignored. */
WenvRect wenv_rect_union(const WenvRect& a, const WenvRect& b);
/* a minus b as up to 4 disjoint rects (top, bottom, left, right bands).
   Returns how many were written to out. */
uint8_t  wenv_rect_subtract(const WenvRect& a, const WenvRect& b, WenvRect out[4]);
WenvRect wenv_rect_screen();

/* Resolve ramp roles against a style. Use this to build the palette a
   transparent panel passes to WindowManager::draw_background_rect(). */
BgPalette wenv_bg_palette(const ui_style_t& style, const BgRampRoles& roles);

// ---------------------------------------------------------------------------
// Damage
// ---------------------------------------------------------------------------

/* lcDriver double-buffers (framebuffer_swap() after every UpdateAll()), so a
   pixel changed in one frame is missing from the other buffer. Every damaged
   rect is therefore painted in this many consecutive frames. */
constexpr uint8_t WENV_FB_BUFFER_AGE = 2;
/* New damage rects kept per frame before they collapse into one full
   repaint. 8 covers a window move (up to 4 exposed bands) plus a hide. */
constexpr uint8_t WENV_BG_DAMAGE_MAX = 8;

/* Exposed-background tracker. State machine per rect:
     pending  added by any task (add / add_full), under a spinlock
     active   moved in by begin_frame() with WENV_FB_BUFFER_AGE frames left;
              painted by the compositor each frame, aged by end_frame()
     dropped  when its frames run out, or when an opaque fullscreen window
              covers it (end_frame(false))
   Full damage follows the same path with its own age. It survives a covered
   frame, because fullscreen end repaints everything anyway and the old
   background behaved the same way. Overflowing either list becomes full
   damage, which is always correct, only slower. */
class WenvBgDamage {
public:
    /* Any task. */
    void add(const WenvRect& r);
    void add_full();

    /* Compositor task only. */
    void begin_frame();
    void end_frame(bool painted);
    bool full() const { return full_age_ > 0; }
    bool empty() const { return full_age_ == 0 && active_n_ == 0; }
    uint8_t count() const { return active_n_; }
    const WenvRect& rect(uint8_t i) const { return active_[i]; }
    /* True when r overlaps anything painted this frame. */
    bool touches(const WenvRect& r) const;

private:
    portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
    WenvRect pending_[WENV_BG_DAMAGE_MAX];
    uint8_t  pending_n_    = 0;
    bool     pending_full_ = true;   // the first frame paints everything

    static constexpr uint8_t ACTIVE_MAX = WENV_BG_DAMAGE_MAX * WENV_FB_BUFFER_AGE;
    WenvRect active_[ACTIVE_MAX];
    uint8_t  active_age_[ACTIVE_MAX] = {};
    uint8_t  active_n_ = 0;
    uint8_t  full_age_ = 0;
};

// ---------------------------------------------------------------------------
// Renderer
// ---------------------------------------------------------------------------

/* Field intensities are Q12: 0 .. WENV_BG_FIELD_ONE-1 after normalization. */
constexpr int32_t WENV_BG_FIELD_SHIFT = 12;
constexpr int32_t WENV_BG_FIELD_ONE   = 1 << WENV_BG_FIELD_SHIFT;

/* Zone-corner grid size for the smallest zone (WENV_BG_ZONE_LOG2_MIN). */
constexpr int WENV_BG_GRID_W_MAX = ((SCREEN_W + (1 << WENV_BG_ZONE_LOG2_MIN) - 1) >> WENV_BG_ZONE_LOG2_MIN) + 1;
constexpr int WENV_BG_GRID_H_MAX = ((SCREEN_H + (1 << WENV_BG_ZONE_LOG2_MIN) - 1) >> WENV_BG_ZONE_LOG2_MIN) + 1;

/* Renders the background into the framebuffer. Compositor task only: it
   writes `framebuffer` and owns all of its members. Everything costly
   (float field evaluation, tile generation, parabola conversion) happens in
   apply()/set_theme(); draw_rect() is integer only. */
class WenvBackground {
public:
    WenvBackground();

    /* Checks every field. ESP_ERR_INVALID_ARG on the first bad one (logged). */
    static esp_err_t validate(const BackgroundCfg& cfg);

    /* Take a validated config. ESP_ERR_NO_MEM when a PSRAM tile could not be
       allocated; the Tiled mode then draws the solid lo color. */
    esp_err_t apply(const BackgroundCfg& cfg, const ui_style_t& theme);
    /* Re-resolve the ramp and re-color the tiles. The field grid holds
       intensities, not colors, so it is kept. */
    esp_err_t set_theme(const ui_style_t& theme);

    /* Paint any rect exactly as a full repaint would paint it (ordered
       dither and zone corners depend only on the pixel position). The rect
       is clipped to the screen. `palette_override` replaces the resolved
       palette for this call only (transparent panels). */
    esp_err_t draw_rect(const WenvRect& r, const BgPalette* palette_override = nullptr);

    const BackgroundCfg& cfg() const { return cfg_; }
    const BgPalette& palette() const { return pal_; }

private:
    struct ResolvedCurve {
        BgCurveType type = BgCurveType::Line;
        gfx_pt16_t  p[3] = {{0, 0}, {0, 0}, {0, 0}};
        int16_t     radius = 0;
    };

    esp_err_t setup_tiles();
    esp_err_t bake_tile(PsramBackgroundTile& tile, const BgPalette& pal);
    void      build_field();
    esp_err_t resolve_curves();

    void draw_solid(const WenvRect& r, const BgPalette& pal);
    void draw_tiled(const WenvRect& r, const BgPalette& pal);
    void draw_field(const WenvRect& r, const BgPalette& pal);
    void draw_curves(const WenvRect& r, const BgPalette& pal);
    void field_band_row(int y, int x0, int x1, uint8_t* out) const;

    BackgroundCfg cfg_;
    ui_style_t    theme_;
    BgPalette     pal_;

    std::shared_ptr<PsramBackgroundTile> tile_;       // baked with pal_
    std::shared_ptr<PsramBackgroundTile> alt_tile_;   // baked with the last override palette
    BgPalette alt_pal_;
    bool      alt_valid_ = false;

    uint16_t grid_[WENV_BG_GRID_W_MAX * WENV_BG_GRID_H_MAX] = {};
    uint8_t  grid_w_ = 0;
    uint8_t  grid_h_ = 0;
    uint8_t  levels_[WENV_BG_MAX_BANDS] = {};   // Bayer density 0..16 per band

    uint8_t band_a_[SCREEN_W + 1] = {};   // band row y (+1 px margin on the right)
    uint8_t band_b_[SCREEN_W + 1] = {};   // band row y + 1

    ResolvedCurve curves_[WENV_BG_MAX_CURVES];
    uint8_t       curve_n_ = 0;
};

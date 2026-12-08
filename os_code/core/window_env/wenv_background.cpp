// System background surface: renderer and damage tracking.
// See wenv_background.hpp and window_env_notes.md.
#include "wenv_background.hpp"

#include <math.h>
#include <string.h>
#include <algorithm>

#include "esp_log.h"
#include "freertos/task.h"
#include "hardware/drivers/lcd/fb/lcd_color.h"
#include "code_stuff/precomputed_math/gfx_raster_i16.h"

static const char* TAG = "WenvBg";

// ---------------------------------------------------------------------------
// Rects
// ---------------------------------------------------------------------------

bool wenv_rect_overlaps(const WenvRect& a, const WenvRect& b)
{
    if (wenv_rect_empty(a) || wenv_rect_empty(b)) return false;
    return a.x < b.x + b.w && b.x < a.x + a.w &&
           a.y < b.y + b.h && b.y < a.y + a.h;
}

WenvRect wenv_rect_intersect(const WenvRect& a, const WenvRect& b)
{
    const int x0 = std::max<int>(a.x, b.x);
    const int y0 = std::max<int>(a.y, b.y);
    const int x1 = std::min<int>(a.x + a.w, b.x + b.w);
    const int y1 = std::min<int>(a.y + a.h, b.y + b.h);
    WenvRect r;
    if (x1 <= x0 || y1 <= y0) return r;
    r.x = (int16_t)x0; r.y = (int16_t)y0;
    r.w = (int16_t)(x1 - x0); r.h = (int16_t)(y1 - y0);
    return r;
}

WenvRect wenv_rect_union(const WenvRect& a, const WenvRect& b)
{
    if (wenv_rect_empty(a)) return b;
    if (wenv_rect_empty(b)) return a;
    const int x0 = std::min<int>(a.x, b.x);
    const int y0 = std::min<int>(a.y, b.y);
    const int x1 = std::max<int>(a.x + a.w, b.x + b.w);
    const int y1 = std::max<int>(a.y + a.h, b.y + b.h);
    WenvRect r;
    r.x = (int16_t)x0; r.y = (int16_t)y0;
    r.w = (int16_t)(x1 - x0); r.h = (int16_t)(y1 - y0);
    return r;
}

uint8_t wenv_rect_subtract(const WenvRect& a, const WenvRect& b, WenvRect out[4])
{
    if (wenv_rect_empty(a)) return 0;
    const WenvRect i = wenv_rect_intersect(a, b);
    if (wenv_rect_empty(i)) { out[0] = a; return 1; }
    uint8_t n = 0;
    const int ax1 = a.x + a.w, ay1 = a.y + a.h;
    const int ix1 = i.x + i.w, iy1 = i.y + i.h;
    if (i.y > a.y) { out[n++] = WenvRect{a.x, a.y, a.w, (int16_t)(i.y - a.y)}; }          // top band
    if (iy1 < ay1) { out[n++] = WenvRect{a.x, (int16_t)iy1, a.w, (int16_t)(ay1 - iy1)}; } // bottom band
    if (i.x > a.x) { out[n++] = WenvRect{a.x, i.y, (int16_t)(i.x - a.x), i.h}; }          // left of i
    if (ix1 < ax1) { out[n++] = WenvRect{(int16_t)ix1, i.y, (int16_t)(ax1 - ix1), i.h}; } // right of i
    return n;
}

WenvRect wenv_rect_screen()
{
    return WenvRect{0, 0, (int16_t)SCREEN_W, (int16_t)SCREEN_H};
}

BgPalette wenv_bg_palette(const ui_style_t& style, const BgRampRoles& roles)
{
    BgPalette p;
    p.lo      = ui_style_role_color(&style, roles.lo);
    p.hi      = ui_style_role_color(&style, roles.hi);
    p.edge    = ui_style_role_color(&style, roles.edge);
    p.overlay = ui_style_role_color(&style, roles.overlay);
    return p;
}

static bool palette_equal(const BgPalette& a, const BgPalette& b)
{
    return a.lo == b.lo && a.hi == b.hi && a.edge == b.edge && a.overlay == b.overlay;
}

// ---------------------------------------------------------------------------
// Damage
// ---------------------------------------------------------------------------

void WenvBgDamage::add(const WenvRect& r)
{
    const WenvRect c = wenv_rect_intersect(r, wenv_rect_screen());
    if (wenv_rect_empty(c)) return;
    taskENTER_CRITICAL(&mux_);
    if (!pending_full_) {
        if (pending_n_ < WENV_BG_DAMAGE_MAX) pending_[pending_n_++] = c;
        else pending_full_ = true;   // overflow: one full repaint is always correct
    }
    taskEXIT_CRITICAL(&mux_);
}

void WenvBgDamage::add_full()
{
    taskENTER_CRITICAL(&mux_);
    pending_full_ = true;
    pending_n_ = 0;
    taskEXIT_CRITICAL(&mux_);
}

void WenvBgDamage::begin_frame()
{
    WenvRect local[WENV_BG_DAMAGE_MAX];
    taskENTER_CRITICAL(&mux_);
    const uint8_t n = pending_n_;
    const bool    f = pending_full_;
    memcpy(local, pending_, sizeof(WenvRect) * n);
    pending_n_ = 0;
    pending_full_ = false;
    taskEXIT_CRITICAL(&mux_);

    if (f) full_ = true;
    for (uint8_t i = 0; i < n; ++i) {
        if (active_n_ >= WENV_BG_DAMAGE_MAX) { full_ = true; break; }
        active_[active_n_++] = local[i];
    }
}

void WenvBgDamage::end_frame(bool painted)
{
    active_n_ = 0;
    if (painted) full_ = false;   // covered: full damage is kept for later
}

bool WenvBgDamage::touches(const WenvRect& r) const
{
    if (wenv_rect_empty(r)) return false;
    if (full()) return true;
    for (uint8_t i = 0; i < active_n_; ++i) {
        if (wenv_rect_overlaps(active_[i], r)) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Validation
// ---------------------------------------------------------------------------

static bool role_ok(ui_style_role_t r) { return r >= UI_ROLE_BG && r < UI_ROLE_COUNT; }

static esp_err_t validate_ramp(const BgRampRoles& ramp)
{
    if (role_ok(ramp.lo) && role_ok(ramp.hi) && role_ok(ramp.edge) && role_ok(ramp.overlay)) return ESP_OK;
    ESP_LOGE(TAG, "ramp: role out of range (lo %d hi %d edge %d overlay %d)",
             (int)ramp.lo, (int)ramp.hi, (int)ramp.edge, (int)ramp.overlay);
    return ESP_ERR_INVALID_ARG;
}

static esp_err_t validate_field(const BgFieldCfg& f)
{
    const bool zones_ok = f.zone_w_log2 >= WENV_BG_ZONE_LOG2_MIN && f.zone_w_log2 <= WENV_BG_ZONE_LOG2_MAX &&
                          f.zone_h_log2 >= WENV_BG_ZONE_LOG2_MIN && f.zone_h_log2 <= WENV_BG_ZONE_LOG2_MAX;
    if (!zones_ok) {
        ESP_LOGE(TAG, "field: zone log2 %u x %u outside %u..%u", f.zone_w_log2, f.zone_h_log2,
                 WENV_BG_ZONE_LOG2_MIN, WENV_BG_ZONE_LOG2_MAX);
        return ESP_ERR_INVALID_ARG;
    }
    if (f.bands < WENV_BG_MIN_BANDS || f.bands > WENV_BG_MAX_BANDS) {
        ESP_LOGE(TAG, "field: bands %u outside %u..%u", f.bands, WENV_BG_MIN_BANDS, WENV_BG_MAX_BANDS);
        return ESP_ERR_INVALID_ARG;
    }
    if (f.blob_count > WENV_BG_MAX_BLOBS || f.wave_count > WENV_BG_MAX_WAVES) {
        ESP_LOGE(TAG, "field: %u blobs / %u waves, max %u / %u", f.blob_count, f.wave_count,
                 WENV_BG_MAX_BLOBS, WENV_BG_MAX_WAVES);
        return ESP_ERR_INVALID_ARG;
    }
    for (uint8_t i = 0; i < f.blob_count; ++i) {
        if (!(f.blobs[i].spread > 0.0f)) {
            ESP_LOGE(TAG, "field: blob %u spread must be > 0", i);
            return ESP_ERR_INVALID_ARG;
        }
    }
    if (!(f.uv_scale > 0.0f)) {
        ESP_LOGE(TAG, "field: uv_scale must be > 0");
        return ESP_ERR_INVALID_ARG;
    }
    return ESP_OK;
}

static esp_err_t validate_curve(const BgCurveCfg& c, uint8_t i)
{
    switch (c.type) {
        case BgCurveType::Line:
        case BgCurveType::QuadBezier:
            return ESP_OK;
        case BgCurveType::Circle:
        case BgCurveType::Arc:
            if (c.radius >= 0) return ESP_OK;
            ESP_LOGE(TAG, "curve %u: negative radius", i);
            return ESP_ERR_INVALID_ARG;
        case BgCurveType::Parabola: {
            const gfx_parabola_cfg_t& p = c.parabola;
            if (p.s0 != p.s1 && p.scale_x != 0.0f && p.scale_y != 0.0f) return ESP_OK;
            ESP_LOGE(TAG, "curve %u: parabola needs s0 != s1 and non-zero scales", i);
            return ESP_ERR_INVALID_ARG;
        }
        case BgCurveType::count:
        default:
            ESP_LOGE(TAG, "curve %u: unknown type %d", i, (int)c.type);
            return ESP_ERR_INVALID_ARG;
    }
}

esp_err_t WenvBackground::validate(const BackgroundCfg& cfg)
{
    if (cfg.mode >= BgMode::count) {
        ESP_LOGE(TAG, "unknown mode %d", (int)cfg.mode);
        return ESP_ERR_INVALID_ARG;
    }
    if (validate_ramp(cfg.ramp) != ESP_OK) return ESP_ERR_INVALID_ARG;
    if (cfg.mode == BgMode::Tiled &&
        (cfg.tile_pattern == BgFillType::Transparent || cfg.tile_pattern >= BgFillType::count)) {
        ESP_LOGE(TAG, "tile pattern %d is not drawable as a background", (int)cfg.tile_pattern);
        return ESP_ERR_INVALID_ARG;
    }
    if (cfg.mode == BgMode::Field && validate_field(cfg.field) != ESP_OK) return ESP_ERR_INVALID_ARG;
    if (cfg.curve_count > WENV_BG_MAX_CURVES) {
        ESP_LOGE(TAG, "%u curves, max %u", cfg.curve_count, WENV_BG_MAX_CURVES);
        return ESP_ERR_INVALID_ARG;
    }
    for (uint8_t i = 0; i < cfg.curve_count; ++i) {
        if (validate_curve(cfg.curves[i], i) != ESP_OK) return ESP_ERR_INVALID_ARG;
    }
    return ESP_OK;
}

// ---------------------------------------------------------------------------
// Setup (compositor task, not per frame)
// ---------------------------------------------------------------------------

WenvBackground::WenvBackground()
    : theme_(ui_style_dark())
{
    pal_ = wenv_bg_palette(theme_, cfg_.ramp);
}

esp_err_t WenvBackground::apply(const BackgroundCfg& cfg, const ui_style_t& theme)
{
    cfg_   = cfg;
    theme_ = theme;
    pal_   = wenv_bg_palette(theme_, cfg_.ramp);
    alt_valid_ = false;

    esp_err_t err = ESP_OK;
    switch (cfg_.mode) {
        case BgMode::Solid:
            tile_.reset();       // no tile needed; free the PSRAM
            alt_tile_.reset();
            break;
        case BgMode::Tiled:
            err = setup_tiles();
            break;
        case BgMode::Field:
            tile_.reset();
            alt_tile_.reset();
            build_field();
            break;
        case BgMode::count:
        default:
            ESP_LOGE(TAG, "apply: unknown mode %d", (int)cfg_.mode);
            return ESP_ERR_INVALID_ARG;
    }
    const esp_err_t cerr = resolve_curves();
    if (err == ESP_OK) err = cerr;
    ESP_LOGI(TAG, "applied: mode %d, %u curves, lo=0x%04X hi=0x%04X edge=0x%04X overlay=0x%04X",
             (int)cfg_.mode, curve_n_, pal_.lo, pal_.hi, pal_.edge, pal_.overlay);
    return err;
}

esp_err_t WenvBackground::set_theme(const ui_style_t& theme)
{
    theme_ = theme;
    pal_   = wenv_bg_palette(theme_, cfg_.ramp);
    alt_valid_ = false;
    if (cfg_.mode == BgMode::Tiled && tile_ && tile_->allocated) return bake_tile(*tile_, pal_);
    return ESP_OK;
}

esp_err_t WenvBackground::setup_tiles()
{
    // Both tiles are allocated here, never in draw_rect(): the alternate tile
    // is only re-baked when a panel passes a different palette.
    if (!tile_)     tile_     = std::make_shared<PsramBackgroundTile>(WENV_BG_TILE_SIZE, WENV_BG_TILE_SIZE);
    if (!alt_tile_) alt_tile_ = std::make_shared<PsramBackgroundTile>(WENV_BG_TILE_SIZE, WENV_BG_TILE_SIZE);
    if (!tile_->allocated) {
        ESP_LOGW(TAG, "background tile allocation failed, drawing the solid lo color");
        return ESP_ERR_NO_MEM;
    }
    if (!alt_tile_->allocated) {
        ESP_LOGW(TAG, "alternate tile allocation failed, palette overrides draw solid");
    }
    return bake_tile(*tile_, pal_);
}

esp_err_t WenvBackground::bake_tile(PsramBackgroundTile& tile, const BgPalette& pal)
{
    if (!tile.allocated) return ESP_ERR_NO_MEM;
    tile.pbt_cfg.fill_type = cfg_.tile_pattern;
    // Generate in host order (the gradient patterns do arithmetic on the
    // value), then swap the whole tile once for the panel. blit_tile_clipped()
    // copies raw words into the framebuffer.
    tile.generate_pattern(cfg_.tile_pattern, pal.lo, pal.hi);
    lcd_swap_buffer(tile.pseudoframebuffer, (size_t)tile.pbt_cfg.tileSize_x * tile.pbt_cfg.tileSize_y);
    // Row run for the tiled background: each tile row repeated across the
    // screen width. Failure is not fatal: draw_tiled() falls back to blits.
    esp_err_t rerr = tile.build_row_run();
    if (rerr != ESP_OK && rerr != ESP_ERR_NO_MEM) return rerr;
    return ESP_OK;
}

static float field_eval(const BgFieldCfg& f, float x, float y)
{
    float z = 0.0f;
    for (uint8_t i = 0; i < f.blob_count; ++i) {
        const BgBlobCfg& b = f.blobs[i];
        const float dx = x - b.cx, dy = y - b.cy;
        z += b.weight * expf(-(dx * dx + dy * dy) / b.spread);
    }
    for (uint8_t i = 0; i < f.wave_count; ++i) {
        const BgWaveCfg& w = f.waves[i];
        z += w.weight * sinf(w.fx * x + w.phase_x) * cosf(w.fy * y + w.phase_y);
    }
    return z;
}

void WenvBackground::build_field()
{
    const BgFieldCfg& f = cfg_.field;
    const int zw = 1 << f.zone_w_log2;
    const int zh = 1 << f.zone_h_log2;
    grid_w_ = (uint8_t)(((SCREEN_W + zw - 1) >> f.zone_w_log2) + 1);
    grid_h_ = (uint8_t)(((SCREEN_H + zh - 1) >> f.zone_h_log2) + 1);

    // Screen center is (0, 0); half the width is 1.0 on both axes, so the
    // field is not stretched. v grows upward, like a math plot.
    const float half_w = 0.5f * (float)SCREEN_W;
    const float half_h = 0.5f * (float)SCREEN_H;
    const float k = f.uv_scale / half_w;

    // Two passes over the corners (min/max, then quantize) instead of a
    // float buffer: this runs once per set_background(), not per frame.
    float zmin = 0.0f, zmax = 0.0f;
    for (int gy = 0; gy < grid_h_; ++gy) {
        for (int gx = 0; gx < grid_w_; ++gx) {
            const float z = field_eval(f, ((float)(gx * zw) - half_w) * k, (half_h - (float)(gy * zh)) * k);
            if ((gx == 0 && gy == 0) || z < zmin) zmin = z;
            if ((gx == 0 && gy == 0) || z > zmax) zmax = z;
        }
    }
    const float range = zmax - zmin;
    const float q = range > 0.0f ? (float)(WENV_BG_FIELD_ONE - 1) / range : 0.0f;
    for (int gy = 0; gy < grid_h_; ++gy) {
        for (int gx = 0; gx < grid_w_; ++gx) {
            const float z = field_eval(f, ((float)(gx * zw) - half_w) * k, (half_h - (float)(gy * zh)) * k);
            int v = (int)lroundf((z - zmin) * q);
            v = std::max(0, std::min(v, (int)WENV_BG_FIELD_ONE - 1));
            grid_[gy * grid_w_ + gx] = (uint16_t)v;
        }
    }

    // Bayer density per band: band 0 -> level 0 (all lo), top band -> 16 (all hi).
    const int top = f.bands - 1;
    for (int b = 0; b < f.bands; ++b) {
        levels_[b] = (uint8_t)((b * GFX_BAYER4_LEVELS + top / 2) / top);
    }
    ESP_LOGI(TAG, "field: %ux%u corners, zones %dx%d, %u bands, z %.3f..%.3f",
             grid_w_, grid_h_, zw, zh, f.bands, (double)zmin, (double)zmax);
}

esp_err_t WenvBackground::resolve_curves()
{
    curve_n_ = 0;
    esp_err_t err = ESP_OK;
    for (uint8_t i = 0; i < cfg_.curve_count; ++i) {
        const BgCurveCfg& c = cfg_.curves[i];
        ResolvedCurve r;
        r.type = c.type;
        r.radius = c.radius;
        memcpy(r.p, c.p, sizeof(r.p));
        switch (c.type) {
            case BgCurveType::Line:
            case BgCurveType::QuadBezier:
            case BgCurveType::Circle:
            case BgCurveType::Arc:
                break;
            case BgCurveType::Parabola:
                // Exact: a parabola is a quadratic Bezier.
                if (!gfx_parabola_to_bezier(&c.parabola, r.p)) {
                    ESP_LOGE(TAG, "curve %u: parabola conversion failed, skipped", i);
                    err = ESP_ERR_INVALID_ARG;
                    continue;
                }
                r.type = BgCurveType::QuadBezier;
                break;
            case BgCurveType::count:
            default:
                ESP_LOGE(TAG, "curve %u: unknown type %d, skipped", i, (int)c.type);
                err = ESP_ERR_INVALID_ARG;
                continue;
        }
        curves_[curve_n_++] = r;
    }
    return err;
}

// ---------------------------------------------------------------------------
// Drawing (compositor task, per exposed rect)
// ---------------------------------------------------------------------------

esp_err_t WenvBackground::draw_rect(const WenvRect& req, const BgPalette* palette_override)
{
    if (!framebuffer) return ESP_ERR_INVALID_STATE;
    const WenvRect r = wenv_rect_intersect(req, wenv_rect_screen());
    if (wenv_rect_empty(r)) return ESP_OK;
    const BgPalette& pal = palette_override ? *palette_override : pal_;

    // Mode dispatch: one function per mode.
    switch (cfg_.mode) {
        case BgMode::Solid: draw_solid(r, pal); break;
        case BgMode::Tiled: draw_tiled(r, pal); break;
        case BgMode::Field: draw_field(r, pal); break;
        case BgMode::count:
        default:
            ESP_LOGE(TAG, "draw_rect: unknown mode %d", (int)cfg_.mode);
            return ESP_ERR_INVALID_STATE;
    }
    draw_curves(r, pal);
    fb_mark_rect_dirty(r.x, r.y, r.x + r.w - 1, r.y + r.h - 1);
    return ESP_OK;
}

void WenvBackground::draw_solid(const WenvRect& r, const BgPalette& pal)
{
    const uint16_t c = lcd_color(pal.lo);
    for (int y = r.y; y < r.y + r.h; ++y) {
        uint16_t* row = framebuffer + (size_t)y * SCREEN_W + r.x;
        std::fill(row, row + r.w, c);
    }
}

void WenvBackground::draw_tiled(const WenvRect& r, const BgPalette& pal)
{
    PsramBackgroundTile* t = nullptr;
    if (&pal == &pal_) {
        t = tile_.get();
    } else if (alt_tile_ && alt_tile_->allocated) {
        // A panel's palette: re-bake the alternate tile only when it changed.
        if (!alt_valid_ || !palette_equal(alt_pal_, pal)) {
            bake_tile(*alt_tile_, pal);
            alt_pal_ = pal;
            alt_valid_ = true;
        }
        t = alt_tile_.get();
    }
    if (!t || !t->allocated) {
        draw_solid(r, pal);   // tile allocation failed at setup
        return;
    }
    // Tiles sit on a fixed grid from (0, 0), so any rect shows the same
    // pixels as a full repaint.
    if (t->row_run_valid()) {
        // One memcpy per screen row from the pre-built row run.
        esp_err_t err = t->blit_row_run(framebuffer, r.x, r.y, r.x + r.w - 1, r.y + r.h - 1);
        if (err == ESP_OK) return;
        ESP_LOGW(TAG, "row run blit: %s, using per-tile blits", esp_err_to_name(err));
    }
    // Fallback: only tiles that overlap r are blitted.
    const int TW = t->pbt_cfg.tileSize_x;
    const int TH = t->pbt_cfg.tileSize_y;
    const int tx0 = (r.x / TW) * TW;
    const int ty0 = (r.y / TH) * TH;
    for (int ty = ty0; ty < r.y + r.h; ty += TH) {
        for (int tx = tx0; tx < r.x + r.w; tx += TW) {
            blit_tile_clipped(tx, ty, r.x, r.y, r.w, r.h,
                              framebuffer, t->pseudoframebuffer, TW, TH);
        }
    }
}

/* Band index for pixels x0..x1 (inclusive) of row y. Integer bilinear
   interpolation of the zone-corner grid, stepped incrementally across each
   zone: one add, one multiply and two shifts per pixel. The value at a pixel
   is the same no matter where the run starts, because the start of each
   zone segment is computed directly from the corners. */
void WenvBackground::field_band_row(int y, int x0, int x1, uint8_t* out) const
{
    const int lw = cfg_.field.zone_w_log2;
    const int lh = cfg_.field.zone_h_log2;
    const int zw = 1 << lw;
    const int zh = 1 << lh;
    const int shift = lw + lh;
    const int32_t bands = cfg_.field.bands;

    const int zy = y >> lh;
    const int32_t fy = y & (zh - 1);
    const uint16_t* r0 = &grid_[zy * grid_w_];   // corners above
    const uint16_t* r1 = r0 + grid_w_;            // corners below

    int x = x0;
    while (x <= x1) {
        const int zx = x >> lw;
        const int seg_end = std::min(x1, ((zx + 1) << lw) - 1);
        const int32_t fx = x & (zw - 1);
        const int32_t L = (int32_t)r0[zx]     * (zh - fy) + (int32_t)r1[zx]     * fy;
        const int32_t R = (int32_t)r0[zx + 1] * (zh - fy) + (int32_t)r1[zx + 1] * fy;
        int32_t num = L * (zw - fx) + R * fx;     // z * zw * zh
        const int32_t step = R - L;
        for (; x <= seg_end; ++x) {
            const int32_t z = num >> shift;       // Q12, 0..4095
            *out++ = (uint8_t)((z * bands) >> WENV_BG_FIELD_SHIFT);
            num += step;
        }
    }
}

void WenvBackground::draw_field(const WenvRect& r, const BgPalette& pal)
{
    const uint16_t c_lo   = lcd_color(pal.lo);
    const uint16_t c_hi   = lcd_color(pal.hi);
    const uint16_t c_edge = lcd_color(pal.edge);
    const bool edges  = cfg_.field.contour_edges;
    const bool dither = cfg_.field.dither_fill;

    // One pixel of margin to the right and below, for the contour test.
    // At the screen edge the margin repeats the last pixel, so no line is
    // drawn there; that holds for every rect, so repaints stay exact.
    const int x0 = r.x, x1 = r.x + r.w - 1;
    const int xm = std::min(x1 + 1, (int)SCREEN_W - 1);
    const int w  = r.w;
    uint8_t* a = band_a_;
    uint8_t* b = band_b_;

    field_band_row(r.y, x0, xm, a);
    if (xm == x1) a[w] = a[w - 1];
    for (int y = r.y; y < r.y + r.h; ++y) {
        const int yn = y + 1;
        if (yn < (int)SCREEN_H) {
            field_band_row(yn, x0, xm, b);
            if (xm == x1) b[w] = b[w - 1];
        } else {
            memcpy(b, a, (size_t)w + 1);
        }
        uint16_t* row = framebuffer + (size_t)y * SCREEN_W;
        for (int i = 0; i < w; ++i) {
            const int x = x0 + i;
            const uint8_t band = a[i];
            uint16_t c;
            if (edges && (band != a[i + 1] || band != b[i])) c = c_edge;
            else if (dither && gfx_bayer4_on((int16_t)x, (int16_t)y, levels_[band])) c = c_hi;
            else c = c_lo;
            row[x] = c;
        }
        std::swap(a, b);
    }
}

struct BgPlotCtx {
    uint16_t color;   // panel order
};

static void bg_plot(int16_t x, int16_t y, void* user)
{
    // The plotter's clip is the rect, already clipped to the screen.
    framebuffer[(size_t)y * SCREEN_W + x] = static_cast<const BgPlotCtx*>(user)->color;
}

void WenvBackground::draw_curves(const WenvRect& r, const BgPalette& pal)
{
    if (curve_n_ == 0) return;
    BgPlotCtx ctx{ lcd_color(pal.overlay) };
    gfx_plotter_t p;
    p.plot = bg_plot;
    p.user = &ctx;
    p.clip = gfx_clip16_t{ r.x, r.y, (int16_t)(r.x + r.w), (int16_t)(r.y + r.h) };

    for (uint8_t i = 0; i < curve_n_; ++i) {
        const ResolvedCurve& c = curves_[i];
        switch (c.type) {
            case BgCurveType::Line:
                gfx_line_i16(&p, c.p[0].x, c.p[0].y, c.p[1].x, c.p[1].y);
                break;
            case BgCurveType::QuadBezier:
                gfx_quad_bezier_i16(&p, c.p[0].x, c.p[0].y, c.p[1].x, c.p[1].y, c.p[2].x, c.p[2].y);
                break;
            case BgCurveType::Circle:
                gfx_circle_i16(&p, c.p[0].x, c.p[0].y, c.radius);
                break;
            case BgCurveType::Arc:
                gfx_arc_i16(&p, c.p[0].x, c.p[0].y, c.radius, c.p[1], c.p[2]);
                break;
            case BgCurveType::Parabola:   // converted to QuadBezier in resolve_curves()
            case BgCurveType::count:
            default:
                ESP_LOGE(TAG, "draw_curves: unexpected type %d", (int)c.type);
                break;
        }
    }
}

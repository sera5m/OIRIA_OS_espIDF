#pragma once
#include <stdint.h>

#include "PsramBackgroundTile.hpp"   /* BgFillType */
#include "enums_wenv_background.h"   /* BgMode, BgCurveType */
#include "ui/ui_style_role.h"        /* ui_style_role_t */
#include "code_stuff/precomputed_math/gfx_raster_i16.h"   /* gfx_pt16_t, gfx_parabola_cfg_t */

/* Config structs for the window environment. */

/* Tile edge in pixels for the background surface. Same size as the window
   background tiles, because PsramBackgroundTile::generate_pattern() draws
   the waves pattern for a 32x32 tile. */
constexpr uint16_t WENV_BG_TILE_SIZE = 32;

/* Fixed capacities of BackgroundCfg. The config is copied by value between
   tasks, so the arrays are fixed-size and there is no heap. */
constexpr uint8_t WENV_BG_MAX_BLOBS  = 8;   /* enough for a few hills and pits */
constexpr uint8_t WENV_BG_MAX_WAVES  = 4;   /* sin*cos warp terms; more is noise on 240x280 */
constexpr uint8_t WENV_BG_MAX_CURVES = 8;   /* overlay arcs/lines; each costs one rasterizer pass per dirty rect */

/* Field zones are powers of two so the bilinear divide is a shift.
   16 px (log2 4) is the smallest: the corner grid then has 16x19 entries
   (608 bytes) and lives inside WenvBackground. 64 px (log2 6) is the
   largest that still follows a contour on a 240-px-wide screen. */
constexpr uint8_t WENV_BG_ZONE_LOG2_MIN = 4;
constexpr uint8_t WENV_BG_ZONE_LOG2_MAX = 6;

/* Band count limits. 2 is the least that gives one contour. 32 bands on a
   280-px-tall screen is about 9 px per band before the field's own slope,
   below that the contour lines start to merge. */
constexpr uint8_t WENV_BG_MIN_BANDS = 2;
constexpr uint8_t WENV_BG_MAX_BANDS = 32;

/* Which theme roles the background uses. The roles are resolved against
   the active ui_style_t when the background or the theme is set, so render
   code never holds a fixed RGB565 value. */
struct BgRampRoles {
    /* Solid fill, tile primary, field band 0. bg: the default background
       stays the theme's background color (black in ui_style_dark). */
    ui_style_role_t lo      = UI_ROLE_BG;
    /* Tile secondary, top field band. border: the dim blue in
       ui_style_dark, so a dithered field reads as faint texture. */
    ui_style_role_t hi      = UI_ROLE_BORDER;
    /* Field contour lines. accent: one clear color for the iso lines. */
    ui_style_role_t edge    = UI_ROLE_ACCENT;
    /* Overlay curves. accent, same reason as edge. */
    ui_style_role_t overlay = UI_ROLE_ACCENT;
};

/* A ramp resolved to real colors (host order; the renderer swaps for the
   panel). Produced by wenv_bg_palette(). A transparent panel can pass its
   own palette to WindowManager::draw_background_rect() to re-render the
   background inside its rect in different colors. */
struct BgPalette {
    uint16_t lo      = 0;
    uint16_t hi      = 0;
    uint16_t edge    = 0;
    uint16_t overlay = 0;
};

/* One circular Gaussian of the field, in field coordinates:
     z += weight * exp(-((x - cx)^2 + (y - cy)^2) / spread)
   Defaults: a unit hill at the center. */
struct BgBlobCfg {
    float cx     = 0.0f;
    float cy     = 0.0f;
    float spread = 1.0f;   /* > 0; the divisor of the squared distance */
    float weight = 1.0f;   /* negative weight makes a pit */
};

/* One warp term of the field:
     z += weight * sin(fx * x + phase_x) * cos(fy * y + phase_y)
   Defaults: weight 0, so a term that is counted but not filled in adds nothing. */
struct BgWaveCfg {
    float fx      = 1.0f;
    float fy      = 1.0f;
    float phase_x = 0.0f;
    float phase_y = 0.0f;
    float weight  = 0.0f;
};

/* Procedural field for BgMode::Field.
   Screen pixel (px, py) maps to normalized (u, v) with the screen center at
   (0, 0) and u = -1..1 across the width; v uses the same scale, so circles
   stay round on the 240x280 panel. Field coordinates are (u, v) * uv_scale.
   The field is evaluated (float) only at zone corners, once, when the
   background is set. Per pixel it is integer bilinear interpolation. */
struct BgFieldCfg {
    /* 3: the topography formula this was designed with uses x = 3u, y = 3v. */
    float   uv_scale    = 3.0f;
    /* 16x16 zones: 256 px, 512 bytes of RGB565 per zone. Small enough that
       bilinear interpolation follows the contours of a few blobs. */
    uint8_t zone_w_log2 = 4;
    uint8_t zone_h_log2 = 4;
    /* 10 bands: about one contour line per tenth of the field's height
       range, so lines stay several pixels apart for a field of a few blobs. */
    uint8_t bands       = 10;
    /* Draw iso lines (band edges) in the ramp's edge role. */
    bool    contour_edges = true;
    /* Dither band fill from lo (band 0) to hi (top band). false: every band
       is filled with lo, and only the contour lines show. */
    bool    dither_fill = true;
    BgBlobCfg blobs[WENV_BG_MAX_BLOBS];
    uint8_t   blob_count = 0;
    BgWaveCfg waves[WENV_BG_MAX_WAVES];
    uint8_t   wave_count = 0;
};

/* One overlay curve. Which fields are read depends on `type`
   (see BgCurveType in enums_wenv_background.h). Screen pixels. */
struct BgCurveCfg {
    BgCurveType        type   = BgCurveType::Line;
    gfx_pt16_t         p[3]   = {{0, 0}, {0, 0}, {0, 0}};
    int16_t            radius = 0;   /* Circle, Arc */
    gfx_parabola_cfg_t parabola = {}; /* Parabola only; zero = rejected by set_background() */
};

/* Content of the system background surface (WindowManager::set_background).
   The surface covers the whole screen, sits below every window, and cannot
   be hit-tested. It is not a window. It is repainted only where pixels are
   exposed (see wenv_background.hpp). */
struct BackgroundCfg {
    /* Solid is the default: with ramp.lo = bg it reproduces the plain black
       screen the window manager produced before this surface existed. */
    BgMode      mode = BgMode::Solid;
    BgRampRoles ramp;
    /* BgMode::Tiled only. Any BgFillType except Transparent and count.
       Checkerboard: the simplest two-color pattern. */
    BgFillType  tile_pattern = BgFillType::Checkerboard;
    /* BgMode::Field only. */
    BgFieldCfg  field;
    /* Drawn on top in every mode. */
    BgCurveCfg  curves[WENV_BG_MAX_CURVES];
    uint8_t     curve_count = 0;
};

/* Window drawing settings (Window::paint). The defaults are the values the
   draw code had inline before they moved here. */
struct WinDrawCfg {
    int16_t  top_bar_height         = 24;  /* name bar (WIN_OPT_SHOW_TOP_BAR_MENU / ShowNameAtTopOfWindow) */
    int16_t  top_bar_text_dx        = 6;   /* name text offset from the bar's left edge */
    int16_t  top_bar_text_dy        = 4;   /* and from its top */
    int16_t  top_bar_text_margin    = 40;  /* the name wraps at bar width minus this */
    int16_t  text_pad               = 2;   /* logical padding around window text */
    int16_t  text_line_gap          = 2;   /* pixels between text lines */
    uint8_t  text_size_max          = 16;  /* largest <size=> tag accepted */
    uint8_t  highlight_thickness    = 2;   /* focused window: dashed border width */
    uint8_t  highlight_dash_px      = 8;   /* dash length */
    uint8_t  highlight_blink_frames = 10;  /* frames between dash color swaps */
    uint16_t bg_tile_px             = 32;  /* window background tile edge (generate_pattern draws waves for 32) */
};
inline constexpr WinDrawCfg win_draw_cfg_default{};

/* Window manager frame settings (WindowManager::UpdateAll). */
struct WmFrameCfg {
    uint32_t min_frame_interval_ms = 33;  /* about 30 FPS cap for frames that are not forced */
    uint8_t  yield_every_windows   = 4;   /* vTaskDelay(1) after this many painted windows */
};
inline constexpr WmFrameCfg wm_frame_cfg_default{};

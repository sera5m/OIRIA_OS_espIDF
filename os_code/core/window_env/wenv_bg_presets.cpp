#include "wenv_bg_presets.hpp"

#include "hardware/drivers/lcd/st7789v2/lcDriver.h"   // SCREEN_W, SCREEN_H

/* Screen mapping for the overlay parabola: the field uses x = 3u with
   u = -1..1 across 240 px, so one field unit is 240 / 2 / 3 = 40 px, and
   the center of the screen is field (0, 0). Using the same mapping puts the
   curve in the same coordinates as the blobs. */
static constexpr float kFieldUvScale   = 3.0f;                              // x = 3u, from the formula
static constexpr float kScreenCenterX  = 0.5f * (float)SCREEN_W;            // field (0, 0)
static constexpr float kScreenCenterY  = 0.5f * (float)SCREEN_H;
static constexpr float kPxPerFieldUnit = kScreenCenterX / kFieldUvScale;    // 40 px on a 240-px panel

BackgroundCfg wenv_bg_preset_solid()
{
    return BackgroundCfg{};   // Solid, lo = bg role
}

static void add_topography_field(BgFieldCfg& f)
{
    f.uv_scale = kFieldUvScale;
    f.blob_count = 3;
    f.blobs[0] = BgBlobCfg{  1.0f,  1.0f, 1.0f,  1.0f };   // e^-((x-1)^2+(y-1)^2)
    f.blobs[1] = BgBlobCfg{ -1.2f, -0.8f, 0.8f,  0.8f };   // 0.8 e^-(...)/0.8
    f.blobs[2] = BgBlobCfg{  0.5f, -1.5f, 0.6f, -0.7f };   // -0.7 e^-(...)/0.6 (a pit)
    f.wave_count = 1;
    f.waves[0] = BgWaveCfg{ 1.0f, 1.0f, 0.0f, 0.0f, 0.5f }; // 0.5 sin(x) cos(y)
}

static void add_topography_curves(BackgroundCfg& c)
{
    c.curve_count = 3;

    // (x - 2.7)cos(-0.43) + (y + 0.65)sin(-0.43) = -0.33(-(x - 2.7)sin(-0.43) + (y + 0.65)cos(-0.43))^2,
    // restricted to s > -3.3; s1 = 3.3 makes it symmetric about the axis.
    BgCurveCfg& p = c.curves[0];
    p.type = BgCurveType::Parabola;
    p.parabola.a         = -0.33f;
    p.parabola.s0        = -3.3f;
    p.parabola.s1        =  3.3f;
    p.parabola.theta     = -0.43f;
    p.parabola.origin_x  =  2.7f;
    p.parabola.origin_y  = -0.65f;
    p.parabola.scale_x   =  kPxPerFieldUnit;
    p.parabola.scale_y   = -kPxPerFieldUnit;   // field y grows upward
    p.parabola.screen_ox =  kScreenCenterX;
    p.parabola.screen_oy =  kScreenCenterY;

    // A wide arc low on the screen, from up-left to up-right through "up".
    BgCurveCfg& a0 = c.curves[1];
    a0.type   = BgCurveType::Arc;
    a0.p[0]   = gfx_pt16_t{ 120, 330 };   // center below the screen
    a0.p[1]   = gfx_pt16_t{ -1, -1 };     // from: up-left
    a0.p[2]   = gfx_pt16_t{  1, -1 };     // to: up-right
    a0.radius = 150;

    // A quarter arc in the top-left corner.
    BgCurveCfg& a1 = c.curves[2];
    a1.type   = BgCurveType::Arc;
    a1.p[0]   = gfx_pt16_t{ 0, 0 };
    a1.p[1]   = gfx_pt16_t{ 1, 0 };       // from: right
    a1.p[2]   = gfx_pt16_t{ 0, 1 };       // to: down
    a1.radius = 70;
}

BackgroundCfg wenv_bg_preset_topography()
{
    BackgroundCfg c;
    c.mode = BgMode::Field;
    add_topography_field(c.field);
    c.field.bands = 10;            // see BgFieldCfg::bands
    c.field.contour_edges = true;
    c.field.dither_fill = true;
    add_topography_curves(c);
    return c;
}

BackgroundCfg wenv_bg_preset_contours()
{
    BackgroundCfg c;
    c.mode = BgMode::Field;
    add_topography_field(c.field);
    c.field.bands = 12;            // more lines, since there is no fill to read
    c.field.contour_edges = true;
    c.field.dither_fill = false;
    return c;
}

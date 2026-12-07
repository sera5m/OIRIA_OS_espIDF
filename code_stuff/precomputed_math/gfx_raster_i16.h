#pragma once
// =============================================================================
// Integer raster math: lines, circles/arcs, quadratic Beziers, adaptive
// piecewise-linear curves, 4x4 Bayer dither.
// =============================================================================
// Lives next to the sin LUTs (unit_circle_i16.h) because the graphing
// calculator will reuse it. Pure C, no window_env / driver dependency: pixels
// leave through a plot callback, clipped to a rect first, so the caller can
// restrict drawing to one dirty rect.
//
// Coordinates are i16. Intermediates are i32, or i64 where a product of two
// coordinate differences is squared or scaled again. To keep every i64 in
// range, inputs are clamped to +/-GFX_COORD_LIMIT (see below).
//
// Rasterizers follow A. Zingl, "A Rasterizing Algorithm for Drawing Curves"
// (2012), https://zingl.github.io/Bresenham.pdf  (Bresenham-style error
// stepping; the quadratic Bezier is split where its gradient changes sign,
// as in the paper, and every split is computed in exact integer rationals).
// =============================================================================

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Largest |coordinate| accepted. 2^14 - 1: a difference of two coordinates
   then fits 15 bits, its square 30 bits, and the Bezier error terms
   (about 4 * cur * dx, i.e. 2^2 * 2^31 * 2^15) stay below 2^63.
   The screen is 240x280, so this leaves room for off-screen geometry. */
#define GFX_COORD_LIMIT 16383

typedef struct {
    int16_t x;
    int16_t y;
} gfx_pt16_t;

/* Clip rect, inclusive-exclusive: x0 <= x < x1, y0 <= y < y1. */
typedef struct {
    int16_t x0;
    int16_t y0;
    int16_t x1;
    int16_t y1;
} gfx_clip16_t;

typedef void (*gfx_plot_fn)(int16_t x, int16_t y, void* user);

/* Where pixels go. Every rasterizer below tests `clip` before calling
   `plot`, and skips the whole shape when its bounding box misses `clip`. */
typedef struct {
    gfx_plot_fn  plot;
    void*        user;
    gfx_clip16_t clip;
} gfx_plotter_t;

/* ---- primitives --------------------------------------------------------- */

void gfx_line_i16(const gfx_plotter_t* p, int16_t x0, int16_t y0, int16_t x1, int16_t y1);

/* Full circle, center (xm, ym), radius r >= 0. */
void gfx_circle_i16(const gfx_plotter_t* p, int16_t xm, int16_t ym, int16_t r);

/* Arc of the circle above. The arc runs from direction `from` to direction
   `to`, turning the way the angle grows in screen space (x right, y down,
   so clockwise as seen on the panel). Directions are vectors from the
   center, any length (they are only used in cross products). `from == to`
   or a zero vector draws the full circle. No trig: the sector test is two
   integer cross products per pixel. */
void gfx_arc_i16(const gfx_plotter_t* p, int16_t xm, int16_t ym, int16_t r,
                 gfx_pt16_t from, gfx_pt16_t to);

/* Quadratic Bezier P0, P1 (control), P2. Any control points: the curve is
   split where x or y changes direction, and each monotone piece is drawn
   with Zingl's integer segment algorithm. */
void gfx_quad_bezier_i16(const gfx_plotter_t* p,
                         int16_t x0, int16_t y0,
                         int16_t x1, int16_t y1,
                         int16_t x2, int16_t y2);

/* ---- parabola -> quadratic Bezier (setup time, float) ------------------- */

/* Parabola t = a * s^2 for s in [s0, s1], in a local frame (s, t) placed in
   world space as
       world = origin + t * (cos theta, sin theta) + s * (-sin theta, cos theta)
   which is the form (x-ox)cos(th) + (y-oy)sin(th) = a(-(x-ox)sin(th) + (y-oy)cos(th))^2.
   Then screen = screen_origin + world * (scale_x, scale_y). Use a negative
   scale_y for a y-up graph. */
typedef struct {
    float a;
    float s0;
    float s1;
    float theta;       /* radians */
    float origin_x;
    float origin_y;
    float scale_x;     /* pixels per world unit */
    float scale_y;     /* pixels per world unit; negative = y up */
    float screen_ox;   /* screen position of world (0, 0) */
    float screen_oy;
} gfx_parabola_cfg_t;

/* Writes the three Bezier control points in screen pixels. A parabola is
   exactly a quadratic Bezier, so there is no approximation error beyond
   rounding to whole pixels:
       P0 = (s0, a s0^2), P1 = ((s0+s1)/2, a s0 s1), P2 = (s1, a s1^2)
   in the local frame, then rotated, translated and scaled. Returns false
   (and writes nothing) if s0 == s1 or a scale is zero. */
bool gfx_parabola_to_bezier(const gfx_parabola_cfg_t* cfg, gfx_pt16_t out[3]);

/* ---- adaptive piecewise-linear approximation ---------------------------- */

/* Curve parameter t is Q16: 0 = start, GFX_PLA_T_ONE = end. */
#define GFX_PLA_T_ONE 65536u
/* Hard cap on recursion depth: 2^16 segments at most, which also matches the
   Q16 resolution of t. The work stack is sized from this, on the C stack. */
#define GFX_PLA_MAX_DEPTH 16

typedef void (*gfx_curve_eval_fn)(uint32_t t_q16, void* user, gfx_pt16_t* out);
typedef void (*gfx_segment_fn)(gfx_pt16_t a, gfx_pt16_t b, void* user);

typedef struct {
    /* Max distance in pixels between the curve midpoint of a segment and its
       chord. 1 is right for a 1-pixel line. */
    uint16_t eps_px;
    /* Always split at least this deep, so an S-curve whose midpoint happens
       to sit on the chord is not taken as flat. 2 = four segments minimum. */
    uint8_t  min_depth;
    /* Stop splitting here even if the segment is not flat yet.
       Clamped to GFX_PLA_MAX_DEPTH. */
    uint8_t  max_depth;
} gfx_pla_cfg_t;

/* Defaults: eps 1 px, min depth 2, max depth 10 (at most 1024 segments). */
gfx_pla_cfg_t gfx_pla_default_cfg(void);

/* Recursive midpoint subdivision, run iteratively with a fixed stack (no
   heap). A segment [A, B] with midpoint M is flat when
       cross(B - A, M - A)^2 <= eps^2 * |B - A|^2      (all i64)
   and when A == B it is flat when |M - A|^2 <= eps^2. Segments are emitted
   in order of t. Returns the number of segments emitted. Points from `eval`
   are clamped to +/-GFX_COORD_LIMIT. */
uint32_t gfx_pla_flatten(const gfx_pla_cfg_t* cfg, gfx_curve_eval_fn eval, void* eval_user,
                         gfx_segment_fn emit, void* emit_user);

/* gfx_pla_flatten() with each segment drawn by gfx_line_i16(). */
uint32_t gfx_pla_draw(const gfx_plotter_t* p, const gfx_pla_cfg_t* cfg,
                      gfx_curve_eval_fn eval, void* eval_user);

/* ---- ordered dither ----------------------------------------------------- */

/* Number of threshold levels in the 4x4 Bayer matrix. */
#define GFX_BAYER4_LEVELS 16

/* Classic 4x4 Bayer matrix, values 0..15. */
extern const uint8_t gfx_bayer4[4][4];

/* True when a pixel at (x, y) is "on" for density level 0..16:
   level 0 is never on, level 16 is always on. Depends only on the position,
   so any rect redraws exactly like the full screen. */
static inline bool gfx_bayer4_on(int16_t x, int16_t y, uint8_t level)
{
    return level > gfx_bayer4[y & 3][x & 3];
}

#ifdef __cplusplus
}
#endif

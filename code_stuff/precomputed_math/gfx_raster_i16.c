// Integer raster math. See gfx_raster_i16.h and precomputed_math_notes.md.
#include "gfx_raster_i16.h"

#include <math.h>
#include <stddef.h>

const uint8_t gfx_bayer4[4][4] = {
    {  0,  8,  2, 10 },
    { 12,  4, 14,  6 },
    {  3, 11,  1,  9 },
    { 15,  7, 13,  5 },
};

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------

static inline int32_t clamp_coord(int32_t v)
{
    if (v >  GFX_COORD_LIMIT) return  GFX_COORD_LIMIT;
    if (v < -GFX_COORD_LIMIT) return -GFX_COORD_LIMIT;
    return v;
}

static inline int32_t min3(int32_t a, int32_t b, int32_t c)
{
    int32_t m = a < b ? a : b;
    return m < c ? m : c;
}

static inline int32_t max3(int32_t a, int32_t b, int32_t c)
{
    int32_t m = a > b ? a : b;
    return m > c ? m : c;
}

static inline int64_t abs64(int64_t v) { return v < 0 ? -v : v; }

static inline void put(const gfx_plotter_t* p, int32_t x, int32_t y)
{
    if (x < p->clip.x0 || x >= p->clip.x1 || y < p->clip.y0 || y >= p->clip.y1) return;
    p->plot((int16_t)x, (int16_t)y, p->user);
}

/* True when the box [minx, maxx] x [miny, maxy] (inclusive) misses the clip. */
static inline bool box_misses(const gfx_plotter_t* p,
                              int32_t minx, int32_t miny, int32_t maxx, int32_t maxy)
{
    return maxx < p->clip.x0 || minx >= p->clip.x1 ||
           maxy < p->clip.y0 || miny >= p->clip.y1;
}

/* floor(n / d) for any sign of n and d != 0. */
static inline int64_t floor_div64(int64_t n, int64_t d)
{
    if (d < 0) { n = -n; d = -d; }
    int64_t q = n / d;
    if ((n % d) != 0 && n < 0) q--;
    return q;
}

/* Nearest integer to n / d, halves rounded up: floor(n/d + 1/2). */
static inline int32_t round_div64(int64_t n, int64_t d)
{
    if (d < 0) { n = -n; d = -d; }
    return (int32_t)floor_div64(2 * n + d, 2 * d);
}

// ---------------------------------------------------------------------------
// Line (Zingl listing 1)
// ---------------------------------------------------------------------------

static void line_core(const gfx_plotter_t* p, int32_t x0, int32_t y0, int32_t x1, int32_t y1)
{
    const int32_t dx =  (x1 > x0 ? x1 - x0 : x0 - x1);
    const int32_t sx =  x0 < x1 ? 1 : -1;
    const int32_t dy = -(y1 > y0 ? y1 - y0 : y0 - y1);
    const int32_t sy =  y0 < y1 ? 1 : -1;
    int32_t err = dx + dy;

    for (;;) {
        put(p, x0, y0);
        if (x0 == x1 && y0 == y1) break;
        const int32_t e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void gfx_line_i16(const gfx_plotter_t* p, int16_t x0, int16_t y0, int16_t x1, int16_t y1)
{
    if (!p || !p->plot) return;
    const int32_t ax = clamp_coord(x0), ay = clamp_coord(y0);
    const int32_t bx = clamp_coord(x1), by = clamp_coord(y1);
    if (box_misses(p, ax < bx ? ax : bx, ay < by ? ay : by,
                      ax > bx ? ax : bx, ay > by ? ay : by)) return;
    line_core(p, ax, ay, bx, by);
}

// ---------------------------------------------------------------------------
// Circle (Zingl listing 2) and arc
// ---------------------------------------------------------------------------

static void circle_core(const gfx_plotter_t* p, int32_t xm, int32_t ym, int32_t r)
{
    int32_t x = -r, y = 0, err = 2 - 2 * r;   // II. quadrant
    do {
        put(p, xm - x, ym + y);   // I.   quadrant
        put(p, xm - y, ym - x);   // II.  quadrant
        put(p, xm + x, ym - y);   // III. quadrant
        put(p, xm + y, ym + x);   // IV.  quadrant
        r = err;
        if (r <= y) err += ++y * 2 + 1;              // y step
        if (r > x || err > y) err += ++x * 2 + 1;    // x step
    } while (x < 0);
}

void gfx_circle_i16(const gfx_plotter_t* p, int16_t xm, int16_t ym, int16_t r)
{
    if (!p || !p->plot || r < 0) return;
    const int32_t cx = clamp_coord(xm), cy = clamp_coord(ym);
    if (box_misses(p, cx - r, cy - r, cx + r, cy + r)) return;
    circle_core(p, cx, cy, r);
}

typedef struct {
    const gfx_plotter_t* outer;
    int32_t xm, ym;
    int64_t ax, ay;     // direction `from`
    int64_t bx, by;     // direction `to`
    int64_t cross_ab;
    int64_t dot_ab;
} arc_ctx_t;

static inline int64_t cross64(int64_t ax, int64_t ay, int64_t bx, int64_t by)
{
    return ax * by - ay * bx;
}

/* Sector test with cross products only. Angle grows with cross > 0
   (clockwise on a y-down screen). */
static bool arc_contains(const arc_ctx_t* c, int64_t dx, int64_t dy)
{
    const int64_t a_d = cross64(c->ax, c->ay, dx, dy);   // >= 0: d is at or past `from`
    const int64_t d_b = cross64(dx, dy, c->bx, c->by);   // >= 0: d is at or before `to`
    if (c->cross_ab > 0) return a_d >= 0 && d_b >= 0;    // sweep < 180 degrees
    if (c->cross_ab < 0) return a_d >= 0 || d_b >= 0;    // sweep > 180 degrees
    if (c->dot_ab > 0) return true;                      // same direction: full circle
    return a_d >= 0;                                     // opposite: exactly 180 degrees
}

static void arc_plot(int16_t x, int16_t y, void* user)
{
    const arc_ctx_t* c = (const arc_ctx_t*)user;
    if (!arc_contains(c, (int64_t)x - c->xm, (int64_t)y - c->ym)) return;
    c->outer->plot(x, y, c->outer->user);
}

void gfx_arc_i16(const gfx_plotter_t* p, int16_t xm, int16_t ym, int16_t r,
                 gfx_pt16_t from, gfx_pt16_t to)
{
    if (!p || !p->plot || r < 0) return;
    const bool from_zero = (from.x == 0 && from.y == 0);
    const bool to_zero   = (to.x == 0 && to.y == 0);
    if (from_zero || to_zero || (from.x == to.x && from.y == to.y)) {
        gfx_circle_i16(p, xm, ym, r);
        return;
    }
    arc_ctx_t c;
    c.outer = p;
    c.xm = clamp_coord(xm);
    c.ym = clamp_coord(ym);
    c.ax = from.x; c.ay = from.y;
    c.bx = to.x;   c.by = to.y;
    c.cross_ab = cross64(c.ax, c.ay, c.bx, c.by);
    c.dot_ab   = c.ax * c.bx + c.ay * c.by;
    if (box_misses(p, c.xm - r, c.ym - r, c.xm + r, c.ym + r)) return;

    gfx_plotter_t inner;
    inner.plot = arc_plot;
    inner.user = &c;
    inner.clip = p->clip;
    circle_core(&inner, c.xm, c.ym, r);
}

// ---------------------------------------------------------------------------
// Quadratic Bezier (Zingl listings 5 and 6, all-integer)
// ---------------------------------------------------------------------------

/* One segment whose gradient does not change sign
   ((x0-x1)*(x2-x1) <= 0 and (y0-y1)*(y2-y1) <= 0). */
static void quad_seg(const gfx_plotter_t* p,
                     int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t x2, int32_t y2)
{
    int32_t sx = x2 - x1, sy = y2 - y1;
    int64_t xx = x0 - x1, yy = y0 - y1, xy;
    int64_t dx, dy, err, cur = xx * sy - yy * sx;   // curvature

    if ((int64_t)sx * sx + (int64_t)sy * sy > xx * xx + yy * yy) {
        // Begin with the longer part: swap P0 and P2.
        x2 = x0; x0 = sx + x1; y2 = y0; y0 = sy + y1; cur = -cur;
    }
    if (cur != 0) {
        xx += sx; sx = x0 < x2 ? 1 : -1; xx *= sx;   // x step direction
        yy += sy; sy = y0 < y2 ? 1 : -1; yy *= sy;   // y step direction
        xy = 2 * xx * yy; xx *= xx; yy *= yy;         // differences 2nd degree
        if (cur * sx * sy < 0) {                       // negated curvature
            xx = -xx; yy = -yy; xy = -xy; cur = -cur;
        }
        dx = 4 * (int64_t)sy * cur * (x1 - x0) + xx - xy;   // differences 1st degree
        dy = 4 * (int64_t)sx * cur * (y0 - y1) + yy - xy;
        xx += xx; yy += yy; err = dx + dy + xy;             // error 1st step
        do {
            put(p, x0, y0);
            if (x0 == x2 && y0 == y2) return;               // last pixel: curve finished
            const bool step_y = 2 * err < dx;               // save value for test of y step
            if (2 * err > dy) { x0 += sx; dx -= xy; err += dy += yy; }   // x step
            if (step_y)       { y0 += sy; dy -= xy; err += dx += xx; }   // y step
        } while (dy < dx);   // gradient negates: algorithm fails, finish with a line
    }
    line_core(p, x0, y0, x2, y2);   // rest of the curve is straight
}

void gfx_quad_bezier_i16(const gfx_plotter_t* p,
                         int16_t px0, int16_t py0,
                         int16_t px1, int16_t py1,
                         int16_t px2, int16_t py2)
{
    if (!p || !p->plot) return;
    int32_t x0 = clamp_coord(px0), y0 = clamp_coord(py0);
    int32_t x1 = clamp_coord(px1), y1 = clamp_coord(py1);
    int32_t x2 = clamp_coord(px2), y2 = clamp_coord(py2);

    // The curve lies inside the hull of its control points.
    if (box_misses(p, min3(x0, x1, x2), min3(y0, y1, y2),
                      max3(x0, x1, x2), max3(y0, y1, y2))) return;

    // Horizontal cut: x changes direction inside the curve.
    {
        const int64_t x = x0 - x1, y = y0 - y1;
        const int64_t den = (int64_t)x0 - 2 * x1 + x2;   // != 0 when the test below passes
        if (x * (x2 - x1) > 0) {
            if (y * (y2 - y1) > 0) {
                // Both directions change: cut first where the curve gets there first.
                // Paper: fabs((y0-2*y1+y2)/t*x) > abs(y), with t = den.
                const int64_t ty = (int64_t)y0 - 2 * y1 + y2;
                if (abs64(ty * x) > abs64(y) * abs64(den)) {
                    x0 = x2; x2 = (int32_t)(x + x1); y0 = y2; y2 = (int32_t)(y + y1);
                }
            }
            // Parameter of the cut: t = a / den. Swapping P0/P2 keeps den.
            const int64_t a   = (int64_t)x0 - x1;
            const int64_t dma = den - a;
            const int64_t n   = (int64_t)x0 * x2 - (int64_t)x1 * x1;   // cut x = n / den
            const int32_t xs  = round_div64(n, den);
            const int32_t ys  = round_div64(dma * dma * y0 + 2 * a * dma * y1 + a * a * y2, den * den);
            // New control point on P0-P1 at x = n/den, and on P1-P2.
            const int32_t r1 = round_div64((int64_t)(y1 - y0) * (n - (int64_t)x0 * den) +
                                           (int64_t)y0 * den * (x1 - x0),
                                           den * (x1 - x0));
            quad_seg(p, x0, y0, xs, r1, xs, ys);
            const int32_t r2 = round_div64((int64_t)(y1 - y2) * (n - (int64_t)x2 * den) +
                                           (int64_t)y2 * den * (x1 - x2),
                                           den * (x1 - x2));
            x0 = x1 = xs; y0 = ys; y1 = r2;
        }
    }

    // Vertical cut: y changes direction inside the rest of the curve.
    if ((int64_t)(y0 - y1) * (y2 - y1) > 0) {
        const int64_t den = (int64_t)y0 - 2 * y1 + y2;
        const int64_t a   = (int64_t)y0 - y1;
        const int64_t dma = den - a;
        const int64_t n   = (int64_t)y0 * y2 - (int64_t)y1 * y1;      // cut y = n / den
        const int32_t ys  = round_div64(n, den);
        const int32_t xs  = round_div64(dma * dma * x0 + 2 * a * dma * x1 + a * a * x2, den * den);
        const int32_t r1 = round_div64((int64_t)(x1 - x0) * (n - (int64_t)y0 * den) +
                                       (int64_t)x0 * den * (y1 - y0),
                                       den * (y1 - y0));
        quad_seg(p, x0, y0, r1, ys, xs, ys);
        const int32_t r2 = round_div64((int64_t)(x1 - x2) * (n - (int64_t)y2 * den) +
                                       (int64_t)x2 * den * (y1 - y2),
                                       den * (y1 - y2));
        x0 = xs; x1 = r2; y0 = y1 = ys;
    }

    quad_seg(p, x0, y0, x1, y1, x2, y2);   // remaining part
}

// ---------------------------------------------------------------------------
// Parabola -> quadratic Bezier
// ---------------------------------------------------------------------------

static gfx_pt16_t local_to_screen(const gfx_parabola_cfg_t* c, float cs, float sn, float s, float t)
{
    const float wx = c->origin_x + t * cs - s * sn;
    const float wy = c->origin_y + t * sn + s * cs;
    const float px = c->screen_ox + wx * c->scale_x;
    const float py = c->screen_oy + wy * c->scale_y;
    gfx_pt16_t out;
    out.x = (int16_t)clamp_coord((int32_t)lroundf(fmaxf(fminf(px, (float)GFX_COORD_LIMIT), -(float)GFX_COORD_LIMIT)));
    out.y = (int16_t)clamp_coord((int32_t)lroundf(fmaxf(fminf(py, (float)GFX_COORD_LIMIT), -(float)GFX_COORD_LIMIT)));
    return out;
}

bool gfx_parabola_to_bezier(const gfx_parabola_cfg_t* cfg, gfx_pt16_t out[3])
{
    if (!cfg || !out) return false;
    if (cfg->s0 == cfg->s1 || cfg->scale_x == 0.0f || cfg->scale_y == 0.0f) return false;
    const float cs = cosf(cfg->theta);
    const float sn = sinf(cfg->theta);
    const float a = cfg->a, s0 = cfg->s0, s1 = cfg->s1;
    out[0] = local_to_screen(cfg, cs, sn, s0,               a * s0 * s0);
    out[1] = local_to_screen(cfg, cs, sn, 0.5f * (s0 + s1), a * s0 * s1);
    out[2] = local_to_screen(cfg, cs, sn, s1,               a * s1 * s1);
    return true;
}

// ---------------------------------------------------------------------------
// Adaptive piecewise-linear approximation
// ---------------------------------------------------------------------------

gfx_pla_cfg_t gfx_pla_default_cfg(void)
{
    gfx_pla_cfg_t c;
    c.eps_px    = 1;    // one pixel: invisible on a 1-pixel line
    c.min_depth = 2;    // at least four segments, catches S-curves
    c.max_depth = 10;   // at most 1024 segments
    return c;
}

static gfx_pt16_t eval_clamped(gfx_curve_eval_fn eval, void* user, uint32_t t)
{
    gfx_pt16_t q = { 0, 0 };
    eval(t, user, &q);
    q.x = (int16_t)clamp_coord(q.x);
    q.y = (int16_t)clamp_coord(q.y);
    return q;
}

static bool segment_is_flat(gfx_pt16_t a, gfx_pt16_t b, gfx_pt16_t m, int64_t eps2)
{
    const int64_t cx = (int64_t)b.x - a.x, cy = (int64_t)b.y - a.y;
    const int64_t mx = (int64_t)m.x - a.x, my = (int64_t)m.y - a.y;
    const int64_t len2 = cx * cx + cy * cy;
    if (len2 == 0) return mx * mx + my * my <= eps2;   // closed loop or a point
    const int64_t cr = cx * my - cy * mx;              // |cr| <= 2^31 with GFX_COORD_LIMIT
    return cr * cr <= eps2 * len2;                     // dist(M, chord) <= eps
}

typedef struct {
    uint32_t   ta, tb;
    gfx_pt16_t pa, pb;
    uint8_t    depth;
} pla_item_t;

uint32_t gfx_pla_flatten(const gfx_pla_cfg_t* cfg, gfx_curve_eval_fn eval, void* eval_user,
                         gfx_segment_fn emit, void* emit_user)
{
    if (!cfg || !eval || !emit) return 0;
    const uint8_t max_depth = cfg->max_depth > GFX_PLA_MAX_DEPTH ? GFX_PLA_MAX_DEPTH : cfg->max_depth;
    const uint8_t min_depth = cfg->min_depth > max_depth ? max_depth : cfg->min_depth;
    const int64_t eps2 = (int64_t)cfg->eps_px * cfg->eps_px;

    // Depth-first, left half on top: each split pops one item and pushes two,
    // so the stack never holds more than max_depth + 1 items.
    pla_item_t stack[GFX_PLA_MAX_DEPTH + 1];
    size_t sp = 0;
    uint32_t emitted = 0;

    stack[sp].ta = 0;
    stack[sp].tb = GFX_PLA_T_ONE;
    stack[sp].pa = eval_clamped(eval, eval_user, 0);
    stack[sp].pb = eval_clamped(eval, eval_user, GFX_PLA_T_ONE);
    stack[sp].depth = 0;
    sp++;

    while (sp > 0) {
        const pla_item_t it = stack[--sp];
        const bool can_split = it.depth < max_depth && (it.tb - it.ta) >= 2;
        if (!can_split) {
            emit(it.pa, it.pb, emit_user);
            emitted++;
            continue;
        }
        const uint32_t tm = it.ta + (it.tb - it.ta) / 2;
        const gfx_pt16_t pm = eval_clamped(eval, eval_user, tm);
        if (it.depth >= min_depth && segment_is_flat(it.pa, it.pb, pm, eps2)) {
            emit(it.pa, it.pb, emit_user);
            emitted++;
            continue;
        }
        const uint8_t d = (uint8_t)(it.depth + 1);
        stack[sp].ta = tm;    stack[sp].tb = it.tb; stack[sp].pa = pm;    stack[sp].pb = it.pb; stack[sp].depth = d; sp++;
        stack[sp].ta = it.ta; stack[sp].tb = tm;    stack[sp].pa = it.pa; stack[sp].pb = pm;    stack[sp].depth = d; sp++;
    }
    return emitted;
}

static void pla_draw_segment(gfx_pt16_t a, gfx_pt16_t b, void* user)
{
    gfx_line_i16((const gfx_plotter_t*)user, a.x, a.y, b.x, b.y);
}

uint32_t gfx_pla_draw(const gfx_plotter_t* p, const gfx_pla_cfg_t* cfg,
                      gfx_curve_eval_fn eval, void* eval_user)
{
    if (!p || !p->plot) return 0;
    return gfx_pla_flatten(cfg, eval, eval_user, pla_draw_segment, (void*)p);
}

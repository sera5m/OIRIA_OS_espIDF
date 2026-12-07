// Host unit test for gfx_raster_i16.c. Not part of the firmware build.
//   cc -std=c11 -O1 -Wall -I. test_gfx_raster_i16.c gfx_raster_i16.c -lm && ./a.out
// Exit code 0 when every check passes.
#include "gfx_raster_i16.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAXPIX 200000
typedef struct { int n; int16_t x[MAXPIX], y[MAXPIX]; } pixlist_t;
static pixlist_t A, B;
static int failures = 0;

#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void rec(int16_t x, int16_t y, void* u)
{
    pixlist_t* l = (pixlist_t*)u;
    if (l->n < MAXPIX) { l->x[l->n] = x; l->y[l->n] = y; l->n++; }
}

static gfx_plotter_t plotter(pixlist_t* l, int x0, int y0, int x1, int y1)
{
    l->n = 0;
    gfx_plotter_t p = { rec, l, { (int16_t)x0, (int16_t)y0, (int16_t)x1, (int16_t)y1 } };
    return p;
}

static gfx_plotter_t open_plotter(pixlist_t* l) { return plotter(l, -GFX_COORD_LIMIT, -GFX_COORD_LIMIT, GFX_COORD_LIMIT, GFX_COORD_LIMIT); }

static int has(const pixlist_t* l, int x, int y)
{
    for (int i = 0; i < l->n; i++) if (l->x[i] == x && l->y[i] == y) return 1;
    return 0;
}

static double bez(double a, double b, double c, double t) { return (1-t)*(1-t)*a + 2*t*(1-t)*b + t*t*c; }

static void test_line(void)
{
    srand(1);
    for (int k = 0; k < 2000; k++) {
        int x0 = rand() % 400 - 100, y0 = rand() % 400 - 100, x1 = rand() % 400 - 100, y1 = rand() % 400 - 100;
        gfx_plotter_t p = open_plotter(&A);
        gfx_line_i16(&p, x0, y0, x1, y1);
        int dx = abs(x1 - x0), dy = abs(y1 - y0);
        CHECK(A.n == (dx > dy ? dx : dy) + 1, "line count %d", A.n);
        CHECK(A.x[0] == x0 && A.y[0] == y0 && A.x[A.n-1] == x1 && A.y[A.n-1] == y1, "line ends");
        double len = sqrt((double)dx*dx + (double)dy*dy);
        for (int i = 0; i < A.n; i++) {
            if (i) CHECK(abs(A.x[i]-A.x[i-1]) <= 1 && abs(A.y[i]-A.y[i-1]) <= 1, "line gap");
            if (len > 0) {
                double d = fabs((double)(x1-x0)*(A.y[i]-y0) - (double)(y1-y0)*(A.x[i]-x0)) / len;
                CHECK(d <= 0.72, "line dist %f", d);   // <= 0.5 along the minor axis
            }
        }
    }
}

static void test_circle_arc(void)
{
    for (int r = 0; r < 120; r++) {
        gfx_plotter_t p = open_plotter(&A);
        gfx_circle_i16(&p, 50, 60, r);
        for (int i = 0; i < A.n; i++) {
            double d = hypot(A.x[i] - 50, A.y[i] - 60);
            CHECK(fabs(d - r) <= 0.75, "circle r=%d dist %f", r, d);
        }
        if (r > 0) {
            for (int deg = 0; deg < 360; deg += 3) {   // coverage: every angle has a pixel nearby
                double ex = 50 + r * cos(deg * M_PI / 180), ey = 60 + r * sin(deg * M_PI / 180);
                int ok = 0;
                for (int i = 0; i < A.n && !ok; i++) ok = fabs(A.x[i]-ex) <= 1.0 && fabs(A.y[i]-ey) <= 1.0;
                CHECK(ok, "circle r=%d hole at %d deg", r, deg);
            }
        }
    }
    // Arc from 0 deg (+x) clockwise on screen to 90 deg (+y): only the x>=0, y>=0 quadrant.
    gfx_plotter_t p = open_plotter(&A);
    gfx_pt16_t f = { 10, 0 }, t = { 0, 10 };
    gfx_arc_i16(&p, 0, 0, 40, f, t);
    CHECK(A.n > 0, "arc empty");
    for (int i = 0; i < A.n; i++) CHECK(A.x[i] >= 0 && A.y[i] >= 0, "arc pixel outside sector (%d,%d)", A.x[i], A.y[i]);
    CHECK(has(&A, 40, 0) && has(&A, 0, 40), "arc ends missing");
    // Reflex arc: 90 deg -> 0 deg covers three quadrants.
    p = open_plotter(&B);
    gfx_arc_i16(&p, 0, 0, 40, t, f);
    for (int i = 0; i < B.n; i++) CHECK(!(B.x[i] > 0 && B.y[i] > 0), "reflex arc pixel in excluded quadrant");
    CHECK(B.n > 2 * A.n, "reflex arc too short %d vs %d", B.n, A.n);
}

static void test_bezier(void)
{
    srand(7);
    for (int k = 0; k < 3000; k++) {
        int x0 = rand() % 300 - 30, y0 = rand() % 330 - 30;
        int x1 = rand() % 300 - 30, y1 = rand() % 330 - 30;
        int x2 = rand() % 300 - 30, y2 = rand() % 330 - 30;
        gfx_plotter_t p = open_plotter(&A);
        gfx_quad_bezier_i16(&p, x0, y0, x1, y1, x2, y2);
        CHECK(has(&A, x0, y0) && has(&A, x2, y2), "bezier ends missing k=%d", k);
        // Every pixel is close to the curve.
        const int S = 4000;
        static double cx[4001], cy[4001];
        for (int s = 0; s <= S; s++) { double t = (double)s / S; cx[s] = bez(x0,x1,x2,t); cy[s] = bez(y0,y1,y2,t); }
        double worst = 0;
        for (int i = 0; i < A.n; i++) {
            double best = 1e9;
            for (int s = 0; s <= S; s++) { double d = hypot(A.x[i]-cx[s], A.y[i]-cy[s]); if (d < best) best = d; }
            if (best > worst) worst = best;
        }
        // 1.75: Zingl's reference (double) version gives the same pixels and the
        // same worst case; it comes from rounding the control points at a cut.
        CHECK(worst <= 1.75, "bezier pixel off curve by %f, k=%d (%d,%d)(%d,%d)(%d,%d)", worst, k, x0,y0,x1,y1,x2,y2);
        // Every curve point has a pixel within one step (no holes).
        for (int s = 0; s <= S; s += 20) {
            int ok = 0;
            for (int i = 0; i < A.n && !ok; i++) ok = fabs(A.x[i]-cx[s]) <= 1.5 && fabs(A.y[i]-cy[s]) <= 1.5;
            CHECK(ok, "bezier hole k=%d t=%f", k, (double)s / S);
            if (!ok) break;
        }
    }
}

static void test_clip_is_exact(void)
{
    // Clipped output must be exactly the full output inside the rect, so a
    // dirty-rect repaint matches a full repaint.
    gfx_plotter_t pf = open_plotter(&A);
    gfx_quad_bezier_i16(&pf, -20, 250, 120, -90, 260, 200);
    gfx_line_i16(&pf, 0, 0, 239, 279);
    gfx_circle_i16(&pf, 120, 140, 70);
    gfx_plotter_t pc = plotter(&B, 40, 50, 100, 130);
    gfx_quad_bezier_i16(&pc, -20, 250, 120, -90, 260, 200);
    gfx_line_i16(&pc, 0, 0, 239, 279);
    gfx_circle_i16(&pc, 120, 140, 70);
    int expect = 0;
    for (int i = 0; i < A.n; i++) if (A.x[i] >= 40 && A.x[i] < 100 && A.y[i] >= 50 && A.y[i] < 130) expect++;
    CHECK(B.n == expect, "clip count %d vs %d", B.n, expect);
    for (int i = 0; i < B.n; i++) {
        CHECK(B.x[i] >= 40 && B.x[i] < 100 && B.y[i] >= 50 && B.y[i] < 130, "clip escaped");
        CHECK(has(&A, B.x[i], B.y[i]), "clip invented a pixel");
    }
    // A shape fully outside the clip plots nothing.
    pc = plotter(&B, 0, 0, 10, 10);
    gfx_circle_i16(&pc, 200, 200, 5);
    CHECK(B.n == 0, "offscreen circle plotted");
}

static void test_parabola(void)
{
    gfx_parabola_cfg_t c = { -0.33f, -3.3f, 2.5f, -0.43f, 2.7f, -0.65f, 1.0f, 1.0f, 0.0f, 0.0f };
    // Unit scale would round away the curve; use 40 px per unit.
    c.scale_x = 40.0f; c.scale_y = 40.0f;
    gfx_pt16_t P[3];
    CHECK(gfx_parabola_to_bezier(&c, P), "parabola rejected");
    // Bezier points, mapped back to the local frame, satisfy t = a s^2.
    double cs = cos(c.theta), sn = sin(c.theta), worst = 0;
    for (int k = 0; k <= 100; k++) {
        double t = k / 100.0;
        double px = bez(P[0].x, P[1].x, P[2].x, t) / c.scale_x - c.origin_x;
        double py = bez(P[0].y, P[1].y, P[2].y, t) / c.scale_y - c.origin_y;
        double lt =  px * cs + py * sn;
        double ls = -px * sn + py * cs;
        double err = fabs(lt - c.a * ls * ls) * c.scale_x;   // in pixels
        if (err > worst) worst = err;
    }
    CHECK(worst < 1.5, "parabola error %f px", worst);
    gfx_parabola_cfg_t bad = c; bad.s1 = bad.s0;
    CHECK(!gfx_parabola_to_bezier(&bad, P), "degenerate parabola accepted");
}

static void circle_eval(uint32_t t, void* u, gfx_pt16_t* out)
{
    (void)u;
    double a = 2 * M_PI * t / (double)GFX_PLA_T_ONE;
    out->x = (int16_t)lround(120 + 100 * cos(a));
    out->y = (int16_t)lround(140 + 100 * sin(3 * a) * 0.8);
}

typedef struct { int n; gfx_pt16_t a[4096], b[4096]; } seglist_t;
static seglist_t SEG;
static void seg_rec(gfx_pt16_t a, gfx_pt16_t b, void* u) { seglist_t* s = (seglist_t*)u; if (s->n < 4096) { s->a[s->n] = a; s->b[s->n] = b; s->n++; } }

static void test_pla(void)
{
    gfx_pla_cfg_t cfg = gfx_pla_default_cfg();
    SEG.n = 0;
    uint32_t n = gfx_pla_flatten(&cfg, circle_eval, NULL, seg_rec, &SEG);
    CHECK(n == (uint32_t)SEG.n && n >= 4 && n <= 1024, "pla count %u", n);
    for (int i = 1; i < SEG.n; i++) CHECK(SEG.a[i].x == SEG.b[i-1].x && SEG.a[i].y == SEG.b[i-1].y, "pla not contiguous");
    // Each curve sample is close to the polyline.
    double worst = 0;
    for (int k = 0; k <= 2000; k++) {
        gfx_pt16_t q; circle_eval((uint32_t)((uint64_t)k * GFX_PLA_T_ONE / 2000), NULL, &q);
        double best = 1e9;
        for (int i = 0; i < SEG.n; i++) {
            double ax = SEG.a[i].x, ay = SEG.a[i].y, bx = SEG.b[i].x, by = SEG.b[i].y;
            double vx = bx-ax, vy = by-ay, l2 = vx*vx + vy*vy, u = l2 > 0 ? ((q.x-ax)*vx + (q.y-ay)*vy) / l2 : 0;
            if (u < 0) u = 0;
            if (u > 1) u = 1;
            double d = hypot(q.x - (ax + u*vx), q.y - (ay + u*vy));
            if (d < best) best = d;
        }
        if (best > worst) worst = best;
    }
    CHECK(worst <= 2.0, "pla deviation %f", worst);
    // Drawing goes through the line rasterizer and stays inside the clip.
    gfx_plotter_t p = plotter(&A, 0, 0, 240, 280);
    gfx_pla_draw(&p, &cfg, circle_eval, NULL);
    CHECK(A.n > 300, "pla draw plotted %d", A.n);
    printf("pla: %d segments, max deviation %.2f px\n", SEG.n, worst);
}

static void test_bayer(void)
{
    for (int level = 0; level <= GFX_BAYER4_LEVELS; level++) {
        int on = 0;
        for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) on += gfx_bayer4_on(x, y, level);
        CHECK(on == level, "bayer level %d gives %d", level, on);
        // Position-stable: the same answer 4 pixels over, including negatives.
        CHECK(gfx_bayer4_on(1, 2, level) == gfx_bayer4_on(5, -2, level), "bayer not periodic");
    }
}

int main(void)
{
    test_line();
    test_circle_arc();
    test_bezier();
    test_clip_is_exact();
    test_parabola();
    test_pla();
    test_bayer();
    printf(failures ? "%d FAILURES\n" : "all gfx_raster_i16 tests passed\n", failures);
    return failures ? 1 : 0;
}

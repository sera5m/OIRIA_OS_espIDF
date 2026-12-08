// Host test for the window manager's occlusion (wenv_compose), the
// framebuffer clip region (fb_draw.c) and the rotated window tile grid
// (wenv_rotate). Not part of the firmware build.
// From the repo root (C and C++ compiled separately, then linked):
//   S=hardware/drivers/lcd/fb/host_test/stubs
//   F="-O1 -g -Wall -Wextra -fsanitize=address,undefined,alignment -fno-sanitize-recover=all -I$S -I."
//   for f in fb_core fb_draw lcd_color; do cc -std=gnu11 $F -c hardware/drivers/lcd/fb/$f.c -o /tmp/ct_$f.o; done
//   c++ -std=gnu++20 $F os_code/core/window_env/host_test/test_compose_host.cpp
//      os_code/core/window_env/wenv_compose.cpp os_code/core/window_env/wenv_rect.cpp
//      os_code/core/window_env/wenv_rotate.cpp os_code/core/window_env/PsramBackgroundTile.cpp
//      /tmp/ct_fb_core.o /tmp/ct_fb_draw.o /tmp/ct_lcd_color.o -o /tmp/compose_test && /tmp/compose_test
// Exit code 0 when every check passes. Single-threaded stubs: this checks
// pixels and counts, not timing or locking.
#include "os_code/core/window_env/wenv_compose.hpp"
#include "os_code/core/window_env/wenv_rotate.hpp"
#include "os_code/core/window_env/PsramBackgroundTile.hpp"
#include "hardware/drivers/lcd/fb/fb_core.h"
#include "hardware/drivers/lcd/fb/fb_draw.h"
#include "hardware/drivers/lcd/fb/lcd_color.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <vector>

int host_log_errors = 0;
int host_fail_alloc_at = 0;
int host_alloc_calls = 0;
static int failures = 0;

#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static const size_t NPIX = (size_t)SCREEN_W * SCREEN_H;

static int rnd_range(int lo, int hi) { return lo + rand() % (hi - lo + 1); }

static esp_err_t null_sink(const uint16_t*, const fb_run_t*, uint16_t) { return ESP_OK; }

// ---------------------------------------------------------------------------
// Simulated windows and painters
// ---------------------------------------------------------------------------

struct SimWin {
    WenvRect rect;
    bool opaque = true;
    bool halted = false;
    bool hidden = false;
    uint32_t seed = 1;          // content
    bool redraw = true;
    std::vector<uint16_t> snap; // its screen pixels when it was halted
};

/* The pixels a halted window keeps: its on-screen rect at halt time. */
static void snapshot(SimWin& w, const uint16_t* screen)
{
    const WenvRect r = wenv_rect_intersect(w.rect, wenv_rect_screen());
    w.snap.assign((size_t)std::max(0, (int)r.w) * std::max(0, (int)r.h), 0);
    for (int y = 0; y < r.h; ++y)
        memcpy(&w.snap[(size_t)y * r.w], &screen[(size_t)(r.y + y) * SCREEN_W + r.x], (size_t)r.w * 2);
}

static uint16_t col(uint32_t seed, uint32_t k) { return (uint16_t)((seed * 2654435761u + k * 40503u) >> 8); }

/* Draws inside w.rect only (the caller's clip box is the rect). Opaque
   windows fill every pixel; transparent ones draw outlines and lines only. */
static void paint_win(const SimWin& w, uint32_t seed)
{
    const int x = w.rect.x, y = w.rect.y, ww = w.rect.w, hh = w.rect.h;
    const int x1 = x + ww - 1, y1 = y + hh - 1;
    if (w.opaque) {
        fb_rect(true, 2, x, y, ww, hh, col(seed, 1), col(seed, 2));
        const int r = std::min(ww, hh) / 2 - 1;
        if (r > 0) fb_circle(x + ww / 2, y + hh / 2, r, plain, col(seed, 3), col(seed, 4));
        uint16_t bmp[6 * 4];
        for (int i = 0; i < 24; ++i) bmp[i] = col(seed, 10 + i);
        if (ww >= 6 && hh >= 4) fb_draw_bitmap(x + (ww - 6) / 3, y + (hh - 4) / 3, 6, 4, bmp);
    } else {
        fb_rect(false, 1, x, y, ww, hh, col(seed, 1), col(seed, 2));
    }
    fb_line(x, y, x1, y1, col(seed, 5));
    fb_line(x1, y, x, y1, col(seed, 6));
    fb_rect_border(false, 1, x + 1, y + 1, ww - 2, hh - 2, col(seed, 7), col(seed, 8), 3);
    if (ww > 4 && hh > 4)
        fb_triangle(x + 2, y1 - 2, x1 - 2, y1 - 2, x + ww / 2, y + 2, border_only, 0, col(seed, 9));
}

static uint32_t g_bg_seed = 7;
static uint16_t bg_px(int x, int y) { return (uint16_t)(x * 7 + y * 131 + g_bg_seed * 977); }

static esp_err_t bg_rect_cb(int x0, int y0, int x1, int y1, void*)
{
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) framebuffer[(size_t)y * SCREEN_W + x] = bg_px(x, y);
    return ESP_OK;
}

static void set_rect_clip(const WenvRect& r)
{
    fb_clip_t c{r.x, r.y, (int16_t)(r.x + r.w - 1), (int16_t)(r.y + r.h - 1), nullptr};
    fb_clip_set(&c);
}

/* Painter's algorithm, full screen: background, then every shown window. */
static void naive_render(const std::vector<SimWin>& wins, uint64_t* written)
{
    fb_clip_reset();
    bg_rect_cb(0, 0, SCREEN_W - 1, SCREEN_H - 1, nullptr);
    *written += NPIX;
    for (const SimWin& w : wins) {
        if (w.hidden) continue;
        const WenvRect r = wenv_rect_intersect(w.rect, wenv_rect_screen());
        if (wenv_rect_empty(r)) continue;
        if (w.halted) {
            // Halted: its last pixels, whatever was under them then.
            for (int y = 0; y < r.h; ++y)
                memcpy(&framebuffer[(size_t)(r.y + y) * SCREEN_W + r.x], &w.snap[(size_t)y * r.w], (size_t)r.w * 2);
        } else {
            set_rect_clip(w.rect);
            paint_win(w, w.seed);
            fb_clip_reset();
        }
        *written += (uint64_t)r.w * r.h;
    }
}

/* One compositor frame over the persistent screen. */
static void compose(WenvCompositor& comp, std::vector<SimWin>& wins,
                    const std::vector<WenvRect>& damage, bool full, uint64_t* written)
{
    std::vector<WenvComposeLayer> layers;
    std::vector<size_t> idx;
    for (size_t i = 0; i < wins.size(); ++i) {
        if (wins[i].hidden) continue;
        WenvComposeLayer L;
        L.rect = wins[i].rect;
        L.opaque = wins[i].opaque;
        L.halted = wins[i].halted;
        L.redraw = wins[i].redraw && !wins[i].halted;
        layers.push_back(L);
        idx.push_back(i);
    }
    CHECK(comp.plan(layers.data(), layers.size(), damage.data(), damage.size(), full) == ESP_OK);
    fb_clip_t clip;
    uint32_t px = 0;
    CHECK(comp.layer_clip(WENV_COMPOSE_BACKGROUND, &clip, &px) == ESP_OK);
    if (px) {
        fb_clip_set(&clip);
        CHECK(fb_clip_for_each_rect(0, 0, SCREEN_W - 1, SCREEN_H - 1, bg_rect_cb, nullptr) == ESP_OK);
        fb_clip_reset();
    }
    *written += px;
    for (size_t k = 0; k < layers.size(); ++k) {
        CHECK(comp.layer_clip((int)k, &clip, &px) == ESP_OK);
        SimWin& w = wins[idx[k]];
        if (w.halted) CHECK(px == 0);
        if (px) {
            fb_clip_set(&clip);
            paint_win(w, w.seed);
            fb_clip_reset();
        }
        *written += px;
        if (!w.halted) w.redraw = false;
    }
}

static WenvRect rnd_rect(void)
{
    WenvRect r;
    r.x = (int16_t)rnd_range(-12, SCREEN_W - 8);
    r.y = (int16_t)rnd_range(-12, SCREEN_H - 8);
    r.w = (int16_t)rnd_range(3, 150);
    r.h = (int16_t)rnd_range(3, 170);
    // Window rects come from screen_rect(): clamped to x, y >= 0.
    if (r.x < 0) r.x = 0;
    if (r.y < 0) r.y = 0;
    return r;
}

static bool overlaps_halted_above_or_any(const std::vector<SimWin>& wins, size_t i, const WenvRect& r)
{
    // True if r meets a halted window that is above window i, or window i
    // is itself halted. Changes there would need the halted pixels redrawn.
    for (size_t j = 0; j < wins.size(); ++j) {
        if (!wins[j].halted || wins[j].hidden) continue;
        if (j == i) return true;
        if (wenv_rect_overlaps(wins[j].rect, r)) return true;
    }
    return false;
}

/* Random stacks, random changes. Every frame the incremental screen must equal
   a full painter's-algorithm render. halts: also halt windows (changes that
   would have to repaint a halted window's pixels are not generated: there is
   no copy of them to repaint from). */
static void random_stacks(bool halts, int runs, int frames, uint64_t* comp_px, uint64_t* naive_px,
                          int* frames_checked)
{
    WenvCompositor comp;
    CHECK(comp.init() == ESP_OK);
    static uint16_t screen[SCREEN_W * SCREEN_H];
    for (int run = 0; run < runs; ++run) {
        std::vector<SimWin> wins((size_t)rnd_range(2, 14));
        for (size_t i = 0; i < wins.size(); ++i) {
            wins[i].rect = rnd_rect();
            wins[i].opaque = rnd_range(0, 3) != 0;
            wins[i].seed = (uint32_t)rand();
        }
        g_bg_seed = (uint32_t)rand();
        // First frame: full damage, everything paints.
        std::vector<WenvRect> damage;
        memset(framebuffer, 0, NPIX * sizeof(uint16_t));
        uint64_t dummy = 0;
        compose(comp, wins, damage, true, &dummy);
        memcpy(screen, framebuffer, sizeof(screen));

        for (int f = 0; f < frames; ++f) {
            damage.clear();
            bool full = false;
            const int nchanges = rnd_range(1, 3);
            for (int c = 0; c < nchanges; ++c) {
                const size_t i = (size_t)rnd_range(0, (int)wins.size() - 1);
                SimWin& w = wins[i];
                const int op = rnd_range(0, halts ? 9 : 7);
                if (getenv("COMPOSE_TRACE") && halts && run == atoi(getenv("COMPOSE_TRACE")))
                    printf("  run %d frame %d: op %d on window %zu (halted=%d opaque=%d hidden=%d rect %d,%d %dx%d)\n",
                           run, f, op, i, (int)w.halted, (int)w.opaque, (int)w.hidden,
                           w.rect.x, w.rect.y, w.rect.w, w.rect.h);
                const bool blocked = halts && overlaps_halted_above_or_any(wins, i, w.rect);
                switch (op) {
                    case 0: {   // content change
                        // A transparent window over a halted one would draw on
                        // top of pixels nothing can restore: not generated.
                        if (halts && !w.opaque && blocked && !w.halted) break;
                        w.seed++;
                        w.redraw = true;
                        break;
                    }
                    case 1: {   // move / resize: old minus new is exposed
                        if (blocked || w.hidden) break;
                        WenvRect nr = rnd_rect();
                        if (halts && overlaps_halted_above_or_any(wins, i, nr)) break;
                        WenvRect parts[4];
                        const uint8_t n = wenv_rect_subtract(w.rect, nr, parts);
                        for (uint8_t k = 0; k < n; ++k) damage.push_back(parts[k]);
                        w.rect = nr;
                        w.redraw = true;
                        break;
                    }
                    case 2: {   // restack: whole rect is damage
                        if (blocked || w.hidden) break;
                        const size_t to = (size_t)rnd_range(0, (int)wins.size() - 1);
                        SimWin moved = w;
                        moved.redraw = true;
                        wins.erase(wins.begin() + (long)i);
                        wins.insert(wins.begin() + (long)std::min(to, wins.size()), moved);
                        damage.push_back(moved.rect);
                        break;
                    }
                    case 3: {   // hide / show
                        if (blocked) break;
                        if (w.hidden) { w.hidden = false; w.redraw = true; }
                        else { w.hidden = true; damage.push_back(w.rect); }
                        break;
                    }
                    case 4: {   // background damage anywhere (also under halted windows)
                        damage.push_back(rnd_rect());
                        break;
                    }
                    case 5: {   // full repaint request
                        if (rnd_range(0, 4) == 0) full = true;
                        break;
                    }
                    case 6: {   // new background pixels + full damage (set_background)
                        if (rnd_range(0, 6) == 0) { g_bg_seed++; full = true; }
                        break;
                    }
                    case 7: {   // opacity flip (transparent <-> opaque) repaints the rect
                        if (blocked || w.hidden) break;
                        // No extra damage: the redraw alone has to bring the
                        // layers below back (they are no longer covered).
                        w.opaque = !w.opaque;
                        w.redraw = true;
                        break;
                    }
                    case 8: {   // halt
                        if (w.halted || w.hidden) break;
                        // Only halt a window nothing transparent sits on.
                        bool ok = true;
                        for (size_t j = i + 1; j < wins.size(); ++j)
                            if (!wins[j].hidden && wenv_rect_overlaps(wins[j].rect, w.rect)) ok = false;
                        if (!ok) break;
                        w.halted = true;
                        w.redraw = false;
                        snapshot(w, screen);
                        break;
                    }
                    case 9: {   // resume
                        if (!w.halted) break;
                        w.halted = false;
                        w.redraw = true;
                        break;
                    }
                    default:
                        printf("unknown op %d\n", op);
                        failures++;
                        break;
                }
            }
            memcpy(framebuffer, screen, sizeof(screen));
            uint64_t cp = 0, np = 0;
            compose(comp, wins, damage, full, &cp);
            memcpy(screen, framebuffer, sizeof(screen));
            naive_render(wins, &np);
            const bool same = memcmp(screen, framebuffer, sizeof(screen)) == 0;
            if (!same) {
                size_t bad = 0, first = 0;
                for (size_t p = 0; p < NPIX; ++p)
                    if (screen[p] != framebuffer[p]) { if (!bad) first = p; bad++; }
                printf("FAIL run %d frame %d (halts=%d): %zu pixels differ, first at (%zu,%zu)\n",
                       run, f, (int)halts, bad, first % SCREEN_W, first / SCREEN_W);
                failures++;
                return;
            }
            *comp_px += cp;
            *naive_px += np;
            (*frames_checked)++;
        }
    }
}

// ---------------------------------------------------------------------------
// HaltDrawing: the halted window keeps its pixels under background damage
// ---------------------------------------------------------------------------

static void halt_preservation(void)
{
    WenvCompositor comp;
    CHECK(comp.init() == ESP_OK);
    // Unaligned edges, so the halted window covers cells in part.
    std::vector<SimWin> wins(3);
    wins[0].rect = WenvRect{13, 21, 101, 77};  wins[0].seed = 11;
    wins[1].rect = WenvRect{51, 45, 93, 119};  wins[1].seed = 22;   // halted, on top of 0
    wins[2].rect = WenvRect{150, 200, 60, 50}; wins[2].seed = 33;
    std::vector<WenvRect> none;
    uint64_t px = 0;
    memset(framebuffer, 0, NPIX * sizeof(uint16_t));
    compose(comp, wins, none, true, &px);
    static uint16_t before[SCREEN_W * SCREEN_H];
    memcpy(before, framebuffer, sizeof(before));

    wins[1].halted = true;
    snapshot(wins[1], before);
    wins[1].seed = 999;          // content changed while halted: must not show
    wins[1].redraw = true;
    wins[0].seed = 12;           // the window below changes
    wins[0].redraw = true;
    g_bg_seed += 5;              // and the whole background
    compose(comp, wins, none, true, &px);

    const WenvRect h = wins[1].rect;
    size_t kept = 0, total = 0, bg_new = 0, bg_total = 0;
    for (int y = 0; y < SCREEN_H; ++y) {
        for (int x = 0; x < SCREEN_W; ++x) {
            const size_t p = (size_t)y * SCREEN_W + x;
            const bool in_h = x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h;
            if (in_h) { total++; if (framebuffer[p] == before[p]) kept++; }
            const bool in_any = in_h ||
                (x >= wins[0].rect.x && x < wins[0].rect.x + wins[0].rect.w &&
                 y >= wins[0].rect.y && y < wins[0].rect.y + wins[0].rect.h) ||
                (x >= wins[2].rect.x && x < wins[2].rect.x + wins[2].rect.w &&
                 y >= wins[2].rect.y && y < wins[2].rect.y + wins[2].rect.h);
            if (!in_any) { bg_total++; if (framebuffer[p] == bg_px(x, y)) bg_new++; }
        }
    }
    CHECK(kept == total);
    CHECK(bg_new == bg_total);
    printf("halt: %zu/%zu halted-window pixels kept under full damage; %zu/%zu uncovered background pixels repainted\n",
           kept, total, bg_new, bg_total);

    // Resume: it paints its current content.
    wins[1].halted = false;
    wins[1].redraw = true;
    compose(comp, wins, none, false, &px);
    static uint16_t got[SCREEN_W * SCREEN_H];
    memcpy(got, framebuffer, sizeof(got));
    uint64_t np = 0;
    naive_render(wins, &np);
    CHECK(memcmp(got, framebuffer, sizeof(got)) == 0);
}

// ---------------------------------------------------------------------------
// Clip region: clipped draw == unclipped draw restricted to the mask
// ---------------------------------------------------------------------------

static void clip_primitives(int iters)
{
    static uint8_t mask[SCREEN_H * FB_CLIP_MASK_STRIDE];
    static uint16_t base[SCREEN_W * SCREEN_H], full[SCREEN_W * SCREEN_H];
    for (int it = 0; it < iters; ++it) {
        for (size_t i = 0; i < sizeof(mask); ++i) mask[i] = (uint8_t)rand();
        if (it % 3 == 0) memset(mask, 0xFF, sizeof(mask));
        fb_clip_t c;
        c.x0 = (int16_t)rnd_range(-5, SCREEN_W - 1);
        c.y0 = (int16_t)rnd_range(-5, SCREEN_H - 1);
        c.x1 = (int16_t)rnd_range(c.x0, SCREEN_W + 5);
        c.y1 = (int16_t)rnd_range(c.y0, SCREEN_H + 5);
        c.mask = (it % 5 == 0) ? nullptr : mask;
        for (size_t p = 0; p < NPIX; ++p) base[p] = (uint16_t)rand();

        const int op = it % 8;
        const int x = rnd_range(-40, SCREEN_W), y = rnd_range(-40, SCREEN_H);
        const int w = rnd_range(1, 120), h = rnd_range(1, 120);
        static uint16_t bmp[120 * 120];
        for (int i = 0; i < w * h; ++i) bmp[i] = (uint16_t)rand();
        auto draw = [&]() {
            switch (op) {
                case 0: fb_rect(true, (uint16_t)rnd_range(0, 4), x, y, w, h, 0x1234, 0xABCD); break;
                case 1: fb_rect_border(true, 2, x, y, w, h, 0x1111, 0x2222, 3); break;
                case 2: fb_line(x, y, x + w, y + h - 60, 0x3333); break;
                case 3: fb_circle(x, y, w / 2, plainAndBorder, 0x4444, 0x5555); break;
                case 4: fb_triangle(x, y, x + w, y + 10, x + 20, y + h, plainAndBorder, 0x6666, 0x7777); break;
                case 5: fb_draw_bitmap(x, y, w, h, bmp); break;
                case 6: fb_ngon(x, y, w / 2, 5, plainAndBorder, 0x8888, 0x9999); break;
                case 7: fb_clear(0xAAAA); break;
                default: printf("bad op\n"); failures++; break;
            }
        };
        // Same random rect for both draws: the lambda reads the fixed values.
        int seed = rand();
        memcpy(framebuffer, base, sizeof(base));
        fb_clip_reset();
        srand((unsigned)seed); draw();
        memcpy(full, framebuffer, sizeof(full));
        memcpy(framebuffer, base, sizeof(base));
        CHECK(fb_clip_set(&c) == ESP_OK);
        srand((unsigned)seed); draw();
        fb_clip_reset();
        size_t bad = 0;
        for (int py = 0; py < SCREEN_H; ++py) {
            for (int px = 0; px < SCREEN_W; ++px) {
                const bool in = px >= c.x0 && px <= c.x1 && py >= c.y0 && py <= c.y1 &&
                    (!c.mask || ((c.mask[(size_t)py * FB_CLIP_MASK_STRIDE + (px >> 3)] >> (px & 7)) & 1));
                const size_t p = (size_t)py * SCREEN_W + px;
                const uint16_t want = in ? full[p] : base[p];
                if (framebuffer[p] != want) bad++;
            }
        }
        if (bad) { printf("FAIL clip op %d iter %d: %zu pixels\n", op, it, bad); failures++; }
    }
}

static int g_rect_cover[SCREEN_W * SCREEN_H];
static esp_err_t count_cb(int x0, int y0, int x1, int y1, void*)
{
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) g_rect_cover[(size_t)y * SCREEN_W + x]++;
    return ESP_OK;
}

static void clip_rects(int iters)
{
    static uint8_t mask[SCREEN_H * FB_CLIP_MASK_STRIDE];
    for (int it = 0; it < iters; ++it) {
        // Blocky masks, so rows repeat and merge.
        for (int y = 0; y < SCREEN_H; ++y) {
            const int src = (rand() % 4 == 0 || y == 0) ? y : y - 1;
            for (int b = 0; b < FB_CLIP_MASK_STRIDE; ++b)
                mask[(size_t)y * FB_CLIP_MASK_STRIDE + b] = (src == y) ? (uint8_t)rand()
                    : mask[(size_t)src * FB_CLIP_MASK_STRIDE + b];
        }
        fb_clip_t c{(int16_t)rnd_range(0, 100), (int16_t)rnd_range(0, 100),
                    (int16_t)rnd_range(100, SCREEN_W - 1), (int16_t)rnd_range(100, SCREEN_H - 1), mask};
        fb_clip_set(&c);
        memset(g_rect_cover, 0, sizeof(g_rect_cover));
        const int qx0 = rnd_range(0, SCREEN_W - 1), qy0 = rnd_range(0, SCREEN_H - 1);
        const int qx1 = rnd_range(qx0, SCREEN_W - 1), qy1 = rnd_range(qy0, SCREEN_H - 1);
        CHECK(fb_clip_for_each_rect(qx0, qy0, qx1, qy1, count_cb, nullptr) == ESP_OK);
        fb_clip_reset();
        size_t bad = 0;
        for (int y = 0; y < SCREEN_H; ++y)
            for (int x = 0; x < SCREEN_W; ++x) {
                const bool in = x >= std::max(qx0, (int)c.x0) && x <= std::min(qx1, (int)c.x1) &&
                                y >= std::max(qy0, (int)c.y0) && y <= std::min(qy1, (int)c.y1) &&
                                ((mask[(size_t)y * FB_CLIP_MASK_STRIDE + (x >> 3)] >> (x & 7)) & 1);
                if (g_rect_cover[(size_t)y * SCREEN_W + x] != (in ? 1 : 0)) bad++;
            }
        if (bad) { printf("FAIL clip rects iter %d: %zu pixels\n", it, bad); failures++; }
    }
}

// ---------------------------------------------------------------------------
// Rotated window tile grid
// ---------------------------------------------------------------------------

static void rotated_tiles(void)
{
    const int sizes[][2] = {{32, 32}, {8, 5}, {7, 12}};
    int checked = 0;
    for (const auto& sz : sizes) {
        const int TW = sz[0], TH = sz[1];
        std::vector<uint16_t> tile((size_t)TW * TH), scratch((size_t)TW * TH), rot_tile;
        for (int rot = 0; rot < 4; ++rot) {
            for (int trial = 0; trial < 20; ++trial) {
                for (int i = 0; i < TW * TH; ++i) tile[(size_t)i] = (uint16_t)(i * 3 + 1);
                rot_tile = tile;
                int RW = 0, RH = 0;
                CHECK(wenv_rotate_tile(rot_tile.data(), TW, TH, rot, scratch.data(), &RW, &RH) == ESP_OK);
                const int rawW = rnd_range(1, 140), rawH = rnd_range(1, 140);
                const int physW = (rot & 1) ? rawH : rawW, physH = (rot & 1) ? rawW : rawH;
                const int px = rnd_range(0, SCREEN_W - 1), py = rnd_range(0, SCREEN_H - 1);
                memset(framebuffer, 0, NPIX * sizeof(uint16_t));
                int sx0 = 0, sy0 = 0;
                wenv_tile_grid_start(px, py, rawW, rawH, rot, TW, TH, &sx0, &sy0);
                CHECK(sx0 <= px && sy0 <= py && sx0 > px - RW && sy0 > py - RH);
                for (int sy = sy0; sy < py + physH; sy += RH)
                    for (int sx = sx0; sx < px + physW; sx += RW)
                        blit_tile_clipped(sx, sy, px, py, physW, physH, framebuffer, rot_tile.data(), RW, RH);
                // Reference: tile the logical window, rotate every pixel.
                size_t bad = 0;
                for (int ly = 0; ly < rawH; ++ly)
                    for (int lx = 0; lx < rawW; ++lx) {
                        int rx, ry;
                        wenv_rot_point(lx, ly, rawW, rawH, rot, rx, ry);
                        const int X = px + rx, Y = py + ry;
                        if (X >= SCREEN_W || Y >= SCREEN_H) continue;
                        if (framebuffer[(size_t)Y * SCREEN_W + X] != tile[(size_t)(ly % TH) * TW + (lx % TW)]) bad++;
                    }
                if (bad) { printf("FAIL rot %d tile %dx%d win %dx%d: %zu pixels\n", rot, TW, TH, rawW, rawH, bad); failures++; }
                checked++;
            }
        }
    }
    printf("rotation: %d tiled windows (4 rotations, 3 tile sizes) match the rotated logical tiling\n", checked);
}

int main(void)
{
    srand(12345);
    CHECK(framebuffer_alloc() == ESP_OK);
    CHECK(fb_set_sink(null_sink) == ESP_OK);

    clip_primitives(400);
    clip_rects(200);
    printf("clip: 400 primitive draws and 200 rect splits checked against the mask\n");
    rotated_tiles();
    halt_preservation();

    uint64_t cp = 0, np = 0;
    int frames = 0;
    random_stacks(false, 150, 40, &cp, &np, &frames);
    printf("random stacks: %d frames identical to the painter's algorithm; pixels written %llu vs %llu (%.1f%%)\n",
           frames, (unsigned long long)cp, (unsigned long long)np, np ? 100.0 * (double)cp / (double)np : 0.0);
    uint64_t cph = 0, nph = 0;
    int framesh = 0;
    random_stacks(true, 150, 40, &cph, &nph, &framesh);
    printf("random stacks with halted windows: %d frames identical; pixels written %llu vs %llu (%.1f%%)\n",
           framesh, (unsigned long long)cph, (unsigned long long)nph, nph ? 100.0 * (double)cph / (double)nph : 0.0);

    CHECK(framebuffer_delete() == ESP_OK);
    printf("%s (%d failures)\n", failures ? "FAILED" : "all passed", failures);
    return failures ? 1 : 0;
}

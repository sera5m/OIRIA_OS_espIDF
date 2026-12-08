// Host test for the tile blits in PsramBackgroundTile.cpp. Not part of the
// firmware build. Compares blit_tile_clipped(), blit_tile() and the row run
// against a naive per-pixel reference over random rects, including negative
// and partly offscreen positions, both framebuffer byte orders.
// From the repo root (the blits read the framebuffer clip from fb_draw.c, so
// the C files are compiled with cc first and linked in):
//   S=hardware/drivers/lcd/fb/host_test/stubs
//   F="-O2 -g -Wall -Wextra -fsanitize=address,undefined,alignment -fno-sanitize-recover=all -I$S -I."
//   for f in fb_core fb_draw lcd_color; do cc -std=gnu11 $F -c hardware/drivers/lcd/fb/$f.c -o /tmp/tt_$f.o; done
//   c++ -std=gnu++20 $F os_code/core/window_env/host_test/test_tile_blit_host.cpp
//      os_code/core/window_env/PsramBackgroundTile.cpp /tmp/tt_fb_core.o /tmp/tt_fb_draw.o
//      /tmp/tt_lcd_color.o -o /tmp/tile_test && /tmp/tile_test
// Add -DTILE_BENCH to print a host-only timing comparison (not representative of the S3).
#include "os_code/core/window_env/PsramBackgroundTile.hpp"
#include "hardware/drivers/lcd/fb/lcd_color.h"
#include "hardware/drivers/lcd/fb/fb_core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#ifdef TILE_BENCH
#include <time.h>
#endif

int host_log_errors = 0;
int host_fail_alloc_at = 0;
int host_alloc_calls = 0;
static int failures = 0;
static int cases = 0;

#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static fb_run_t g_runs[FB_MAX_RUNS];
static uint16_t g_n = 0;

static esp_err_t cap_sink(const uint16_t* front, const fb_run_t* runs, uint16_t n)
{
    (void)front;
    memcpy(g_runs, runs, n * sizeof(fb_run_t));
    g_n = n;
    return ESP_OK;
}

static bool covered(int x, int y)
{
    for (int i = 0; i < g_n; i++)
        if (x >= g_runs[i].x0 && x <= g_runs[i].x1 && y >= g_runs[i].y0 && y <= g_runs[i].y1) return true;
    return false;
}

/* Send and collect the dirty runs. */
static void flush_dirty(void)
{
    g_n = 0;
    fb_present_sync();
}

static uint16_t rnd16(void) { return (uint16_t)(rand() & 0xFFFF); }
static int rnd_range(int lo, int hi) { return lo + rand() % (hi - lo + 1); }

/* Naive reference: per pixel, clip against the tile rect, the clip rect and
   the screen. Signed coordinates. */
static void ref_blit(int tx, int ty, int cx, int cy, int cw, int ch,
                     uint16_t* fb, const uint16_t* tile, int tw, int th, bool swap)
{
    for (int y = 0; y < SCREEN_H; y++) {
        for (int x = 0; x < SCREEN_W; x++) {
            if (x < tx || x >= tx + tw || y < ty || y >= ty + th) continue;
            if (x < cx || x >= cx + cw || y < cy || y >= cy + ch) continue;
            uint16_t c = tile[(y - ty) * tw + (x - tx)];
            fb[y * SCREEN_W + x] = swap ? __builtin_bswap16(c) : c;
        }
    }
}

static bool ref_visible(int tx, int ty, int cx, int cy, int cw, int ch, int tw, int th,
                        int* l, int* t, int* r, int* b)
{
    *l = std::max({tx, cx, 0});
    *t = std::max({ty, cy, 0});
    *r = std::min({tx + tw, cx + cw, (int)SCREEN_W});
    *b = std::min({ty + th, cy + ch, (int)SCREEN_H});
    return *l < *r && *t < *b;
}

static uint16_t* g_ref;
static uint16_t* g_tile;
enum { TILE_MAX = 48, GUARD = 8 };
static const uint16_t GUARD_VAL = 0xA55A;

static void fill_random(uint16_t* p, size_t n) { for (size_t i = 0; i < n; i++) p[i] = rnd16(); }

/* Every changed pixel must be inside the dirty runs. */
static void check_dirty_covers_changes(const uint16_t* before, const uint16_t* after)
{
    for (int y = 0; y < SCREEN_H; y++)
        for (int x = 0; x < SCREEN_W; x++)
            if (before[y * SCREEN_W + x] != after[y * SCREEN_W + x] && !covered(x, y)) {
                failures++;
                printf("FAIL changed pixel %d,%d not marked dirty\n", x, y);
                return;
            }
}

static void test_clipped(int iters)
{
    const size_t fbn = (size_t)SCREEN_W * SCREEN_H;
    // Separate destination buffers with one spare pixel, so the destination
    // can start at an odd (2-byte) alignment.
    uint16_t* dst_base = (uint16_t*)malloc((fbn + 1) * sizeof(uint16_t));
    uint16_t* ref_base = (uint16_t*)malloc((fbn + 1) * sizeof(uint16_t));
    uint16_t* before   = (uint16_t*)malloc(fbn * sizeof(uint16_t));
    for (int it = 0; it < iters; it++) {
        const int tw = rnd_range(1, TILE_MAX), th = rnd_range(1, TILE_MAX);
        const int tx = rnd_range(-TILE_MAX - 4, SCREEN_W + 4);
        const int ty = rnd_range(-TILE_MAX - 4, SCREEN_H + 4);
        const int cx = rnd_range(-20, SCREEN_W + 4), cy = rnd_range(-20, SCREEN_H + 4);
        const int cw = rnd_range(0, SCREEN_W + 20), ch = rnd_range(0, SCREEN_H + 20);
        const bool panel_swaps = (rand() & 1) != 0;
        const tile_src_order_t order = (rand() & 1) ? TILE_SRC_HOST_ORDER : TILE_SRC_FB_ORDER;
        const int src_off = rand() & 1;
        const int dst_off = rand() & 1;
        lcd_set_byteswap(panel_swaps);
        uint16_t* dst = dst_base + dst_off;
        uint16_t* ref = ref_base + dst_off;

        fill_random(dst, fbn);
        memcpy(ref, dst, fbn * sizeof(uint16_t));
        memcpy(before, dst, fbn * sizeof(uint16_t));
        fill_random(g_tile, (size_t)TILE_MAX * TILE_MAX + GUARD);
        flush_dirty();

        const bool swap = (order == TILE_SRC_HOST_ORDER) && panel_swaps;
        ref_blit(tx, ty, cx, cy, cw, ch, ref, g_tile + src_off, tw, th, swap);
        esp_err_t err = blit_tile_clipped(tx, ty, cx, cy, cw, ch, dst,
                                          g_tile + src_off, tw, th, order);
        cases++;
        CHECK(err == ESP_OK);
        if (memcmp(ref, dst, fbn * sizeof(uint16_t)) != 0) {
            failures++;
            printf("FAIL pixels: tile %dx%d at %d,%d clip %d,%d %dx%d swap %d order %d off %d/%d\n",
                   tw, th, tx, ty, cx, cy, cw, ch, panel_swaps, order, src_off, dst_off);
        }
        flush_dirty();
        check_dirty_covers_changes(before, dst);

        int l, t, r, b;
        if (!ref_visible(tx, ty, cx, cy, cw, ch, tw, th, &l, &t, &r, &b)) {
            CHECK(g_n == 0);   // fully clipped: nothing marked
        }
    }
    free(dst_base);
    free(ref_base);
    free(before);
}

static void test_unclipped(int iters)
{
    const size_t fbn = (size_t)SCREEN_W * SCREEN_H;
    for (int it = 0; it < iters; it++) {
        const int tw = rnd_range(1, TILE_MAX), th = rnd_range(1, TILE_MAX);
        const int tx = rnd_range(-TILE_MAX - 4, SCREEN_W + 4);
        const int ty = rnd_range(-TILE_MAX - 4, SCREEN_H + 4);
        lcd_set_byteswap((rand() & 1) != 0);
        fill_random(framebuffer, fbn);
        memcpy(g_ref, framebuffer, fbn * sizeof(uint16_t));
        fill_random(g_tile, (size_t)TILE_MAX * TILE_MAX);
        ref_blit(tx, ty, 0, 0, SCREEN_W, SCREEN_H, g_ref, g_tile, tw, th, false);
        CHECK(blit_tile(tx, ty, framebuffer, g_tile, tw, th) == ESP_OK);
        cases++;
        CHECK(memcmp(g_ref, framebuffer, fbn * sizeof(uint16_t)) == 0);
    }
}

static void test_errors(void)
{
    CHECK(blit_tile_clipped(0, 0, 0, 0, 10, 10, nullptr, g_tile, 4, 4) == ESP_ERR_INVALID_ARG);
    CHECK(blit_tile_clipped(0, 0, 0, 0, 10, 10, framebuffer, nullptr, 4, 4) == ESP_ERR_INVALID_ARG);
    CHECK(blit_tile_clipped(0, 0, 0, 0, 10, 10, framebuffer, g_tile, 4, 4,
                            (tile_src_order_t)TILE_SRC_ORDER_COUNT) == ESP_ERR_INVALID_ARG);
    CHECK(blit_tile_clipped(0, 0, 0, 0, 10, 10, framebuffer, g_tile, 0, 4) == ESP_OK);
}

/* Row run: same pixels as repeating the tile from (0, 0). */
static void test_row_run(int iters)
{
    const size_t fbn = (size_t)SCREEN_W * SCREEN_H;
    uint16_t* before = (uint16_t*)malloc(fbn * sizeof(uint16_t));
    for (int it = 0; it < iters; it++) {
        const int sizes[] = {32, 32, 16, 24, 7, 40};
        const int tw = sizes[rand() % 6], th = sizes[rand() % 6];
        lcd_set_byteswap((rand() & 1) != 0);
        PsramBackgroundTile tile((uint16_t)tw, (uint16_t)th);
        CHECK(tile.allocated);
        fill_random(tile.pseudoframebuffer, (size_t)tw * th);
        CHECK(tile.build_row_run() == ESP_OK);
        CHECK(tile.row_run_valid());

        const int x0 = rnd_range(-10, SCREEN_W + 5), y0 = rnd_range(-10, SCREEN_H + 5);
        const int x1 = x0 + rnd_range(0, SCREEN_W), y1 = y0 + rnd_range(0, SCREEN_H);
        fill_random(framebuffer, fbn);
        memcpy(g_ref, framebuffer, fbn * sizeof(uint16_t));
        memcpy(before, framebuffer, fbn * sizeof(uint16_t));
        flush_dirty();

        for (int y = std::max(y0, 0); y <= std::min(y1, SCREEN_H - 1); y++)
            for (int x = std::max(x0, 0); x <= std::min(x1, SCREEN_W - 1); x++)
                g_ref[y * SCREEN_W + x] = tile.pseudoframebuffer[(y % th) * tw + (x % tw)];
        CHECK(tile.blit_row_run(framebuffer, x0, y0, x1, y1) == ESP_OK);
        cases++;
        if (memcmp(g_ref, framebuffer, fbn * sizeof(uint16_t)) != 0) {
            failures++;
            printf("FAIL row run: tile %dx%d rect %d,%d..%d,%d\n", tw, th, x0, y0, x1, y1);
        }
        flush_dirty();
        check_dirty_covers_changes(before, framebuffer);

        // byte order change invalidates the row run
        lcd_set_byteswap(!lcd_byteswap);
        CHECK(!tile.row_run_valid());
        CHECK(tile.blit_row_run(framebuffer, 0, 0, 5, 5) == ESP_ERR_INVALID_STATE);
        CHECK(tile.build_row_run() == ESP_OK);
        CHECK(tile.row_run_valid());
    }
    free(before);
}

#ifdef TILE_BENCH
static double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

/* Old per-pixel blit (from before this change), for timing only. */
static void old_blit_tile_clipped(uint16_t targetX, uint16_t targetY,
                                  uint16_t clipX, uint16_t clipY, uint16_t clipW, uint16_t clipH,
                                  uint16_t* fb, uint16_t* tile, uint16_t tileW, uint16_t tileH)
{
    int left   = std::max((int)targetX, (int)clipX);
    int top    = std::max((int)targetY, (int)clipY);
    int right  = std::min((int)targetX + tileW, (int)clipX + clipW);
    int bottom = std::min((int)targetY + tileH, (int)clipY + clipH);
    if (left >= right || top >= bottom) return;
    uint16_t src_x = left - targetX, src_y = top - targetY;
    uint16_t copy_w = right - left, copy_h = bottom - top;
    for (uint16_t dy = 0; dy < copy_h; ++dy)
        for (uint16_t dx = 0; dx < copy_w; ++dx) {
            int sx = left + dx, sy = top + dy;
            if (sx < 0 || sy < 0 || sx >= SCREEN_W || sy >= SCREEN_H) continue;
            fb[sy * SCREEN_W + sx] = tile[(src_y + dy) * tileW + (src_x + dx)];
        }
}

static void bench(void)
{
    const int TW = 32, TH = 32, REPS = 2000;
    PsramBackgroundTile tile(TW, TH);
    fill_random(tile.pseudoframebuffer, TW * TH);
    tile.build_row_run();
    volatile uint16_t sink = 0;
    double t0, t_old = 0, t_new = 0, t_run = 0;

    t0 = now_s();
    for (int k = 0; k < REPS; k++)
        for (int ty = 0; ty < SCREEN_H; ty += TH)
            for (int tx = 0; tx < SCREEN_W; tx += TW)
                old_blit_tile_clipped(tx, ty, 0, 0, SCREEN_W, SCREEN_H, framebuffer,
                                      tile.pseudoframebuffer, TW, TH);
    t_old = now_s() - t0;

    t0 = now_s();
    for (int k = 0; k < REPS; k++)
        for (int ty = 0; ty < SCREEN_H; ty += TH)
            for (int tx = 0; tx < SCREEN_W; tx += TW)
                blit_tile_clipped(tx, ty, 0, 0, SCREEN_W, SCREEN_H, framebuffer,
                                  tile.pseudoframebuffer, TW, TH);
    t_new = now_s() - t0;

    t0 = now_s();
    for (int k = 0; k < REPS; k++)
        tile.blit_row_run(framebuffer, 0, 0, SCREEN_W - 1, SCREEN_H - 1);
    t_run = now_s() - t0;
    sink = framebuffer[0];
    (void)sink;
    printf("HOST-ONLY timing, full %dx%d tiled background x%d (not representative of the S3):\n",
           SCREEN_W, SCREEN_H, REPS);
    printf("  old per-pixel per-tile : %.3f s\n", t_old);
    printf("  new row-memcpy per-tile: %.3f s (%.1fx)\n", t_new, t_old / t_new);
    printf("  row run, 1 memcpy/row  : %.3f s (%.1fx)\n", t_run, t_old / t_run);
}
#endif

int main(void)
{
    srand(12345);
    const size_t fbn = (size_t)SCREEN_W * SCREEN_H;
    CHECK(framebuffer_alloc() == ESP_OK);
    fb_set_sink(cap_sink);
    g_ref  = (uint16_t*)malloc((fbn + 2) * sizeof(uint16_t));
    g_tile = (uint16_t*)malloc(((size_t)TILE_MAX * TILE_MAX + GUARD) * sizeof(uint16_t));

    test_clipped(20000);
    test_unclipped(2000);
    test_errors();
    test_row_run(500);
#ifdef TILE_BENCH
    bench();
#endif
    printf("%d cases, %s (%d failures)\n", cases, failures ? "FAILED" : "all passed", failures);
    return failures ? 1 : 0;
}

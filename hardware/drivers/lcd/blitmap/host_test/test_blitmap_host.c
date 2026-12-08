// Host test for the blitmap format and the text renderer (fb_text.c).
// Not part of the firmware build. From the repo root:
//   S=hardware/drivers/lcd/fb/host_test/stubs
//   F="-O1 -g -Wall -Wextra -fsanitize=address,undefined,alignment -fno-sanitize-recover=all -I$S -I."
//   cc -std=gnu11 $F hardware/drivers/lcd/blitmap/host_test/test_blitmap_host.c
//      hardware/drivers/lcd/blitmap/blitmap.c hardware/drivers/lcd/fb/fb_core.c
//      hardware/drivers/lcd/fb/fb_draw.c hardware/drivers/lcd/fb/fb_text*.c
//      hardware/drivers/lcd/fb/lcd_color.c hardware/drivers/lcd/fonts/blitmaps/bm_*.c
//      hardware/drivers/lcd/blitmap/host_test/data/*.c -o /tmp/blitmap_test && /tmp/blitmap_test
// Run from the repo root (it reads the golden samples by relative path).
//
// What it checks:
//   - every font passes blitmap_font_check;
//   - each font's sample string, drawn by fb_draw_text at angle 0 size 1,
//     equals the golden .ppm that desktop/blitmap.sh rendered from its own
//     unpacked glyphs (fonts/blitmaps/preview/*_sample.ppm);
//   - the same string at all 4 angles, sizes 1-3 and partly off screen equals
//     the golden transformed by this file (subpixel fonts: panel orders
//     RGB, BGR, NONE);
//   - a hand-built 4-subpixel glyph against absolute stripe positions, with
//     colored ink on a colored background (only the stripe's channel
//     changes); full-pixel fallback for NONE and unknown orders; measuring;
//   - with a random clip box and mask, output = expected AND clip, nothing
//     outside the clip is written;
//   - every changed pixel is inside the dirty runs (fb_present_sync sink);
//   - background blocks; blitmap images at 1/2/4 bpp against their source
//     PBM/PGM; the UTF-8 decoder; lookup and fallback;
//   - text step 2: line breaking (word, char, none, '\n', box height, line
//     limit, size), and multi-line / aligned / colored / icon text drawn by
//     fb_draw_text_box against the same pieces drawn one by one with the
//     single-line calls checked above (all 4 angles, sizes 1-2).
#include "hardware/drivers/lcd/fb/fb_core.h"
#include "hardware/drivers/lcd/fb/fb_draw.h"
#include "hardware/drivers/lcd/blitmap/blitmap.h"
#include "hardware/drivers/abstraction_layers/enums_subpixel.h"
#include "hardware/drivers/lcd/fonts/blitmaps/bm_avr_classic_6x8.h"
#include "hardware/drivers/lcd/fonts/blitmaps/bm_avr_classic_8x16.h"
#include "hardware/drivers/lcd/fonts/blitmaps/bm_digits_8x8.h"
#include "hardware/drivers/lcd/fonts/blitmaps/bm_mono_10x16.h"
#include "hardware/drivers/lcd/fonts/blitmaps/bm_dejavu_mono_12.h"
#include "hardware/drivers/lcd/fonts/blitmaps/bm_dejavu_mono_16.h"
#include "hardware/drivers/lcd/fonts/blitmaps/bm_ter_8x16.h"
#include "hardware/drivers/lcd/fonts/blitmaps/bm_micro_sp_5x9.h"
#include "hardware/drivers/lcd/blitmap/host_test/data/bm_test_dejavu_aa_12.h"
#include "hardware/drivers/lcd/blitmap/host_test/data/bmi_test_arrow.h"
#include "hardware/drivers/lcd/blitmap/host_test/data/bmi_test_ramp4.h"
#include "hardware/drivers/lcd/blitmap/host_test/data/bmi_test_ramp2.h"
#include "hardware/drivers/lcd/blitmap/host_test/data/bmis_test.h"
#include "hardware/drivers/lcd/blitmap/host_test/data/bmis_test_aa.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Stands in for al_scr's screen_get_subpixel_order(): the order the
   "selected panel" reports. al_scr itself is not linked here. */
static subpixel_order_t host_screen_order = SUBPIXEL_ORDER_RGB;
subpixel_order_t screen_get_subpixel_order(void)
{
    return host_screen_order;
}

int host_log_errors = 0;
int host_fail_alloc_at = 0;
int host_alloc_calls = 0;
static int failures = 0;
static long checks = 0;

#define CHECK(c) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

/* fb_draw_text with the checks' argument order (angle first, style fields
   as arguments), so the expectations below read as before text step 2. */
static esp_err_t draw_text_at(uint8_t angle, int x, int y, const char* s, uint16_t color,
                              uint8_t size, bool bg_on, uint16_t bg, fontdata fd)
{
    fb_text_style_t st = fb_text_style(fd, color);
    st.angle = angle;
    st.size = size;
    st.draw_bg = bg_on;
    st.bg_color = bg;
    return fb_draw_text(x, y, s, &st);
}

#define PREVIEW_DIR "hardware/drivers/lcd/fonts/blitmaps/preview/"
#define DATA_DIR    "hardware/drivers/lcd/blitmap/host_test/data/"
#define MAX_TEXT 256
#define WHITE 0xFFFFu
#define R5 0xF800u
#define G6 0x07E0u
#define B5 0x001Fu

typedef struct {
    const fontdata* fd;
    const char* golden;   /* file name in PREVIEW_DIR or DATA_DIR */
    const char* dir;
} font_case_t;

static const font_case_t k_fonts[] = {
    { &ft_AVR_classic_6x8,   "bm_avr_classic_6x8_sample.ppm",   PREVIEW_DIR },
    { &ft_avr_classic_8x16,  "bm_avr_classic_8x16_sample.ppm",  PREVIEW_DIR },
    { &ft_digits_8x8,        "bm_digits_8x8_sample.ppm",        PREVIEW_DIR },
    { &ft_mono_10x16,        "bm_mono_10x16_sample.ppm",        PREVIEW_DIR },
    { &ft_dejavu_mono_12,    "bm_dejavu_mono_12_sample.ppm",    PREVIEW_DIR },
    { &ft_dejavu_mono_16,    "bm_dejavu_mono_16_sample.ppm",    PREVIEW_DIR },
    { &ft_ter_8x16,          "bm_ter_8x16_sample.ppm",          PREVIEW_DIR },
    { &ft_micro_sp_5x9,      "bm_micro_sp_5x9_sample.ppm",      PREVIEW_DIR },
    { &ft_test_dejavu_aa_12, "bm_test_dejavu_aa_12_sample.ppm", DATA_DIR "preview/" },
};
#define FONT_CASES ((int)(sizeof(k_fonts) / sizeof(k_fonts[0])))

// ---------------------------------------------------------------------------
// Golden sample (.ppm written by blitmap.sh)
// ---------------------------------------------------------------------------

typedef struct {
    int w, h;          /* pixels */
    int ox, oy;        /* pen origin inside the image */
    uint8_t* rgb;      /* w*h*3 */
    char text[MAX_TEXT];
} golden_t;

static int hexval(char c)
{
    return (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : -1;
}

static void parse_comment(golden_t* g, const char* line)
{
    const char* key = "# blitmap-sample-hex ";
    if (strncmp(line, key, strlen(key)) == 0) {
        const char* p = line + strlen(key);
        size_t n = 0;
        while (hexval(p[0]) >= 0 && hexval(p[1]) >= 0 && n + 1 < MAX_TEXT) {
            g->text[n++] = (char)(hexval(p[0]) * 16 + hexval(p[1]));
            p += 2;
        }
        g->text[n] = 0;
    }
    sscanf(line, "# blitmap-origin %d %d", &g->ox, &g->oy);
}

static int golden_load(golden_t* g, const char* dir, const char* name)
{
    char path[512];
    snprintf(path, sizeof(path), "%s%s", dir, name);
    FILE* f = fopen(path, "rb");
    if (!f) { printf("cannot open %s\n", path); return 0; }
    memset(g, 0, sizeof(*g));
    char line[1024];
    int got = 0, maxv = 0;
    if (!fgets(line, sizeof(line), f) || strncmp(line, "P6", 2) != 0) { fclose(f); return 0; }
    while (got < 2 && fgets(line, sizeof(line), f)) {
        if (line[0] == '#') { parse_comment(g, line); continue; }
        if (got == 0 && sscanf(line, "%d %d", &g->w, &g->h) == 2) { got = 1; continue; }
        if (got == 1 && sscanf(line, "%d", &maxv) == 1) got = 2;
    }
    size_t n = (size_t)g->w * g->h * 3;
    g->rgb = malloc(n ? n : 1);
    int ok = got == 2 && maxv == 255 && fread(g->rgb, 1, n, f) == n;
    fclose(f);
    return ok;
}

// ---------------------------------------------------------------------------
// Expected screen from the golden
// ---------------------------------------------------------------------------

static uint16_t expected[SCREEN_W * SCREEN_H];

static void exp_clear(void) { memset(expected, 0, sizeof(expected)); }

static void exp_or(int x, int y, uint16_t m)
{
    if (x >= 0 && x < SCREEN_W && y >= 0 && y < SCREEN_H) expected[y * SCREEN_W + x] |= m;
}

static void exp_set(int x, int y, uint16_t c)
{
    if (x >= 0 && x < SCREEN_W && y >= 0 && y < SCREEN_H) expected[y * SCREEN_W + x] = c;
}

/* Coverage of golden pixel -> host color drawn white over black. */
static uint16_t gray_to_color(int gray, int bpp)
{
    const unsigned levels = (1u << bpp) - 1u;
    const unsigned v = (unsigned)((gray * (int)levels + 127) / 255);
    const unsigned r = (31u * v + levels / 2) / levels, gg = (63u * v + levels / 2) / levels;
    return (uint16_t)((r << 11) | (gg << 5) | r);
}

/* One text-space unit (font pixel) at (g, r) relative to the pen, as
   whole pixels: size x size block along the axes. */
static void exp_unit_px(int x0, int y0, uint8_t angle, int size, int g, int r, uint16_t c)
{
    const fb_text_axes_t a = fb_text_axes(angle);
    for (int s = 0; s < size; ++s)
        for (int t = 0; t < size; ++t) {
            const int gg = g * size + s, uu = r * size + t;
            exp_set(x0 + gg * a.ax + uu * a.ux, y0 + gg * a.ay + uu * a.uy, c);
        }
}

static int fdiv(int a, int b) { int q = a / b; if ((a % b) && ((a < 0) != (b < 0))) q--; return q; }
static int fmod3(int a) { int m = a % 3; return m < 0 ? m + 3 : m; }

/* One subpixel unit u (relative to the pen) on row r, angle 0/180. */
static void exp_unit_sp(int x0, int y0, uint8_t angle, int size, int u, int r, subpixel_order_t order)
{
    /* Stripe lit at screen position 0, 1, 2 of a pixel (left to right).
       Same as fb_text.c k_stripe_mask, written out separately here. */
    static const uint16_t stripes[SUBPIXEL_ORDER_COUNT][3] = {
        [SUBPIXEL_ORDER_NONE] = { 0, 0, 0 },
        [SUBPIXEL_ORDER_RGB]  = { R5, G6, B5 },
        [SUBPIXEL_ORDER_BGR]  = { B5, G6, R5 },
    };
    const fb_text_axes_t a = fb_text_axes(angle);
    const int dir = a.ax > 0 ? 1 : -1;
    for (int k = 0; k < size; ++k)
        for (int t = 0; t < size; ++t) {
            const int s = 3 * x0 + (dir > 0 ? 0 : 2) + dir * (u * size + k);
            exp_or(fdiv(s, 3), y0 + a.uy * (r * size + t), stripes[order][fmod3(s)]);
        }
}

static bool is_subpixel(const fontdata* fd) { return (fd->bm->flags & BLITMAP_FLAG_SUBPIXEL) != 0; }

/* Expected screen for the golden drawn at origin (x0, y0). */
static void exp_from_golden(const golden_t* g, const fontdata* fd, int x0, int y0,
                            uint8_t angle, int size, subpixel_order_t order)
{
    exp_clear();
    const bool sp = is_subpixel(fd);
    /* Stripes only when the panel has them and the text runs along x. */
    const bool across = fb_text_axes(angle).ax != 0 &&
                        (order == SUBPIXEL_ORDER_RGB || order == SUBPIXEL_ORDER_BGR);
    for (int y = 0; y < g->h; ++y)
        for (int x = 0; x < g->w; ++x) {
            const uint8_t* p = &g->rgb[((size_t)y * g->w + x) * 3];
            if (!sp) {
                if (p[0]) exp_unit_px(x0, y0, angle, size, x - g->ox, y - g->oy, gray_to_color(p[0], fd->bm->bpp));
                continue;
            }
            for (int c = 0; c < 3; ++c) {
                if (!p[c]) continue;
                const int u = 3 * (x - g->ox) + c;   /* subpixel unit from the pen */
                if (across) exp_unit_sp(x0, y0, angle, size, u, y - g->oy, order);
                else       exp_unit_px(x0, y0, angle, size, u, y - g->oy, WHITE);
            }
        }
}

// ---------------------------------------------------------------------------
// Framebuffer helpers
// ---------------------------------------------------------------------------

static fb_run_t g_runs[FB_MAX_RUNS];
static uint16_t g_n = 0;

static esp_err_t cap_sink(const uint16_t* front, const fb_run_t* runs, uint16_t n)
{
    (void)front;
    memcpy(g_runs, runs, n * sizeof(fb_run_t));
    g_n = n;
    return ESP_OK;
}

static int covered(int x, int y)
{
    for (int i = 0; i < g_n; i++)
        if (x >= g_runs[i].x0 && x <= g_runs[i].x1 && y >= g_runs[i].y0 && y <= g_runs[i].y1) return 1;
    return 0;
}

static void fb_reset(void)
{
    memset(framebuffer, 0, SCREEN_W * SCREEN_H * 2);
    fb_present_sync();
    g_n = 0;
}

static uint16_t px_host(int x, int y) { return lcd_color(framebuffer[y * SCREEN_W + x]); }

/* Count of pixels where framebuffer != expected. Prints the first. */
static int diff_count(const char* what)
{
    int n = 0;
    for (int y = 0; y < SCREEN_H; ++y)
        for (int x = 0; x < SCREEN_W; ++x)
            if (px_host(x, y) != expected[y * SCREEN_W + x]) {
                if (n == 0) printf("  %s: first diff at (%d,%d): got %04x want %04x\n",
                                   what, x, y, px_host(x, y), expected[y * SCREEN_W + x]);
                n++;
            }
    return n;
}

/* Every pixel that is not 0 must be inside the dirty runs. */
static int dirty_ok(void)
{
    fb_present_sync();
    for (int y = 0; y < SCREEN_H; ++y)
        for (int x = 0; x < SCREEN_W; ++x)
            if (framebuffer[y * SCREEN_W + x] && !covered(x, y)) return 0;
    return 1;
}

static uint32_t rng = 12345u;
static uint32_t rnd(void) { rng = rng * 1664525u + 1013904223u; return rng >> 8; }

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

static void test_golden_angle0(const font_case_t* fc, const golden_t* g)
{
    CHECK(blitmap_font_check(fc->fd->bm) == ESP_OK);
    fb_reset();
    const int x0 = 4 + g->ox, y0 = 10 + g->oy;
    CHECK(draw_text_at(0, x0, y0, g->text, WHITE, 1, false, 0, *fc->fd) == ESP_OK);
    exp_from_golden(g, fc->fd, x0, y0, 0, 1, SUBPIXEL_ORDER_RGB);
    CHECK(diff_count(fc->fd->bm->name) == 0);
    CHECK(dirty_ok());
}

static void one_transform(const font_case_t* fc, const golden_t* g, uint8_t angle, int size,
                          int x0, int y0, subpixel_order_t order)
{
    fb_reset();
    CHECK(draw_text_at(angle, x0, y0, g->text, WHITE, (uint8_t)size, false, 0, *fc->fd) == ESP_OK);
    exp_from_golden(g, fc->fd, x0, y0, angle, size, order);
    char what[96];
    snprintf(what, sizeof(what), "%s angle %d size %d at (%d,%d) order %d",
             fc->fd->bm->name, angle, size, x0, y0, order);
    CHECK(diff_count(what) == 0);
    CHECK(dirty_ok());
}

/* Orders the panel can report. */
static const subpixel_order_t k_orders[] = {
    SUBPIXEL_ORDER_RGB, SUBPIXEL_ORDER_BGR, SUBPIXEL_ORDER_NONE,
};
#define ORDER_CASES ((int)(sizeof(k_orders) / sizeof(k_orders[0])))

static void test_transforms(const font_case_t* fc, const golden_t* g)
{
    static const uint8_t angles[4] = { 0, 4, 8, 12 };
    const int orders = is_subpixel(fc->fd) ? ORDER_CASES : 1;
    for (int o = 0; o < orders; ++o) {
        host_screen_order = k_orders[o];
        for (int ai = 0; ai < 4; ++ai)
            for (int size = 1; size <= 3; ++size) {
                one_transform(fc, g, angles[ai], size, 120, 140, k_orders[o]);
                /* random origins, often partly off screen */
                for (int k = 0; k < 3; ++k)
                    one_transform(fc, g, angles[ai], size, (int)(rnd() % 300) - 30,
                                  (int)(rnd() % 340) - 30, k_orders[o]);
            }
    }
    host_screen_order = SUBPIXEL_ORDER_RGB;
}

static uint8_t clip_mask[SCREEN_H * FB_CLIP_MASK_STRIDE];

static void random_clip(fb_clip_t* c)
{
    for (size_t i = 0; i < sizeof(clip_mask); ++i) clip_mask[i] = (uint8_t)rnd();
    c->x0 = (int16_t)(rnd() % 120); c->x1 = (int16_t)(c->x0 + rnd() % 160);
    c->y0 = (int16_t)(rnd() % 140); c->y1 = (int16_t)(c->y0 + rnd() % 180);
    if (c->x1 >= SCREEN_W) c->x1 = SCREEN_W - 1;
    if (c->y1 >= SCREEN_H) c->y1 = SCREEN_H - 1;
    c->mask = (rnd() & 1) ? clip_mask : NULL;
}

static bool in_clip(const fb_clip_t* c, int x, int y)
{
    if (x < c->x0 || x > c->x1 || y < c->y0 || y > c->y1) return false;
    return !c->mask || ((c->mask[y * FB_CLIP_MASK_STRIDE + (x >> 3)] >> (x & 7)) & 1);
}

static void test_clip(const font_case_t* fc, const golden_t* g, subpixel_order_t order)
{
    static const uint8_t angles[4] = { 0, 4, 8, 12 };
    host_screen_order = order;
    for (int k = 0; k < 8; ++k) {
        fb_clip_t c;
        random_clip(&c);
        const uint8_t angle = angles[k % 4];
        const int size = 1 + (int)(k / 4);
        const int x0 = (int)(rnd() % 200) + 10, y0 = (int)(rnd() % 240) + 10;
        fb_reset();
        CHECK(fb_clip_set(&c) == ESP_OK);
        draw_text_at(angle, x0, y0, g->text, WHITE, (uint8_t)size, false, 0, *fc->fd);
        fb_clip_reset();
        exp_from_golden(g, fc->fd, x0, y0, angle, size, order);
        for (int y = 0; y < SCREEN_H; ++y)
            for (int x = 0; x < SCREEN_W; ++x)
                if (!in_clip(&c, x, y)) expected[y * SCREEN_W + x] = 0;
        CHECK(diff_count("clip") == 0);
        CHECK(dirty_ok());
    }
}

/* Background blocks: inside the run box every pixel is ink or the block
   color (angle 0, size 1). */
static void test_blocks(const font_case_t* fc, const golden_t* g)
{
    const uint16_t bg = 0x1234;
    fb_reset();
    const int x0 = 4 + g->ox, y0 = 20;
    CHECK(draw_text_at(0, x0, y0, g->text, WHITE, 1, true, bg, *fc->fd) == ESP_OK);
    exp_from_golden(g, fc->fd, x0, y0, 0, 1, SUBPIXEL_ORDER_RGB);
    const int w = fb_text_width(*fc->fd, 0, g->text, strlen(g->text));
    const int h = fb_font_line_h(*fc->fd);
    int bad = 0;
    for (int y = y0; y < y0 + h; ++y)
        for (int x = x0; x < x0 + w && x < SCREEN_W; ++x) {
            const uint16_t e = expected[y * SCREEN_W + x], got = px_host(x, y);
            if (e == 0 && got != bg) bad++;
            /* 1 bpp ink replaces the block color. Subpixel ink replaces it
               channel by channel and AA ink blends with it, so those
               pixels are not compared here. */
            if (e != 0 && fc->fd->bm->bpp == 1 && !is_subpixel(fc->fd) && got != e) bad++;
        }
    CHECK(bad == 0);
    CHECK(dirty_ok());
}

static void test_fonts(void)
{
    for (int i = 0; i < FONT_CASES; ++i) {
        golden_t g;
        CHECK(golden_load(&g, k_fonts[i].dir, k_fonts[i].golden));
        if (!g.rgb) continue;
        test_golden_angle0(&k_fonts[i], &g);
        test_transforms(&k_fonts[i], &g);
        const int orders = is_subpixel(k_fonts[i].fd) ? ORDER_CASES : 1;
        for (int o = 0; o < orders; ++o) test_clip(&k_fonts[i], &g, k_orders[o]);
        host_screen_order = SUBPIXEL_ORDER_RGB;
        test_blocks(&k_fonts[i], &g);
        printf("font %-20s sample \"%s\" (%dx%d px): checked\n", k_fonts[i].fd->bm->name, g.text, g.w, g.h);
        free(g.rgb);
    }
}

// ---------------------------------------------------------------------------
// Images
// ---------------------------------------------------------------------------

/* Plain PBM (P1) or PGM (P2): values 0..255 coverage (PBM 1 -> 255). */
static int pnm_load(const char* path, int* w, int* h, int** px)
{
    FILE* f = fopen(path, "r");
    if (!f) return 0;
    char magic[3] = { 0 };
    int maxv = 1, ok = fscanf(f, "%2s", magic) == 1;
    int c;
    while ((c = fgetc(f)) != EOF && (c == ' ' || c == '\n' || c == '#'))
        if (c == '#') while ((c = fgetc(f)) != EOF && c != '\n') {}
    ungetc(c, f);
    ok = ok && fscanf(f, "%d %d", w, h) == 2;
    if (ok && strcmp(magic, "P2") == 0) ok = fscanf(f, "%d", &maxv) == 1;
    *px = malloc(sizeof(int) * (size_t)(*w) * (*h));
    for (int i = 0; ok && i < (*w) * (*h); ++i) {
        int v = 0;
        ok = fscanf(f, "%d", &v) == 1;
        (*px)[i] = strcmp(magic, "P1") == 0 ? (v ? 255 : 0) : v * 255 / maxv;
    }
    fclose(f);
    return ok;
}

static void test_image(const blitmap_image_t* img, const char* src)
{
    int w = 0, h = 0, *px = NULL;
    CHECK(pnm_load(src, &w, &h, &px));
    CHECK(blitmap_image_check(img) == ESP_OK && img->w == w && img->h == h);
    static const uint8_t angles[4] = { 0, 4, 8, 12 };
    for (int ai = 0; ai < 4; ++ai)
        for (int size = 1; size <= 3; ++size) {
            const int x0 = 100, y0 = 120;
            fb_reset();
            CHECK(fb_draw_blitmap_image(x0, y0, img, WHITE, (uint8_t)size, angles[ai]) == ESP_OK);
            exp_clear();
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                    if (px[y * w + x] && gray_to_color(px[y * w + x], img->bpp))
                        exp_unit_px(x0, y0, angles[ai], size, x, y, gray_to_color(px[y * w + x], img->bpp));
            CHECK(diff_count(img->name) == 0);
            CHECK(dirty_ok());
        }
    free(px);
}

// ---------------------------------------------------------------------------
// Format pieces
// ---------------------------------------------------------------------------

static void test_utf8(void)
{
    struct { const char* s; size_t n; uint32_t cp[4]; int count; } cases[] = {
        { "A", 1, { 'A' }, 1 },
        { "\xC3\xA4", 2, { 0xE4 }, 1 },                       /* a umlaut */
        { "\xE2\x94\x8C", 3, { 0x250C }, 1 },                 /* box corner */
        { "\xF0\x9F\x98\x80", 4, { 0x1F600 }, 1 },
        { "\xC0\xAF", 2, { 0xFFFD, 0xFFFD }, 2 },             /* overlong */
        { "\xED\xA0\x80", 3, { 0xFFFD, 0xFFFD, 0xFFFD }, 3 }, /* surrogate */
        { "\xE2\x94", 2, { 0xFFFD, 0xFFFD }, 2 },             /* truncated */
        { "\x80" "B", 2, { 0xFFFD, 'B' }, 2 },                /* stray continuation */
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        const char* p = cases[i].s;
        const char* end = p + cases[i].n;
        int k = 0;
        while (p < end && k < 4) {
            const uint32_t cp = blitmap_utf8_next(&p, end);
            CHECK(cp == cases[i].cp[k]);
            k++;
        }
        CHECK(k == cases[i].count && p == end);
    }
}

static void test_lookup(void)
{
    uint16_t gi = 0;
    CHECK(blitmap_glyph_find(&bm_ter_8x16, 'A', &gi) == ESP_OK && gi == 'A' - 0x20);
    CHECK(blitmap_glyph_find(&bm_ter_8x16, 0x250C, &gi) == ESP_OK);
    CHECK(blitmap_glyph_find(&bm_ter_8x16, 0x4E00, &gi) == ESP_ERR_NOT_FOUND);
    CHECK(blitmap_glyph_find(&bm_digits_8x8, 'A', &gi) == ESP_ERR_NOT_FOUND);
    /* every codepoint of every range resolves to its own glyph */
    const blitmap_font_t* f = &bm_mono_10x16;
    for (uint16_t r = 0; r < f->range_count; ++r)
        for (uint32_t k = 0; k < f->ranges[r].count; ++k)
            CHECK(blitmap_glyph_find(f, f->ranges[r].first + k, &gi) == ESP_OK && gi == f->ranges[r].glyph + k);
    /* missing codepoint: fallback '?' is drawn (same pixels as "?") */
    fb_reset();
    draw_text_at(0, 10, 10, "\xE4\xB8\x80", WHITE, 1, false, 0, ft_ter_8x16);   /* U+4E00 */
    static uint16_t a[SCREEN_W * SCREEN_H];
    memcpy(a, framebuffer, sizeof(a));
    fb_reset();
    draw_text_at(0, 10, 10, "?", WHITE, 1, false, 0, ft_ter_8x16);
    CHECK(memcmp(a, framebuffer, sizeof(a)) == 0);
    /* no fallback: missing and control characters only advance */
    CHECK(fb_text_width(ft_digits_8x8, 0, "1A\n2", 4) == 2 * 8);   /* widest line */
    CHECK(fb_text_width(ft_micro_sp_5x9, 0, "abc", 3) == 5);    /* 15 subpixels */
    CHECK(fb_text_width(ft_micro_sp_5x9, 4, "abc", 3) == 15);
    /* bad arguments */
    CHECK(draw_text_at(0, 0, 0, NULL, WHITE, 1, false, 0, ft_ter_8x16) == ESP_ERR_INVALID_ARG);
    CHECK(draw_text_at(0, 0, 0, "x", WHITE, 0, false, 0, ft_ter_8x16) == ESP_ERR_INVALID_ARG);
    blitmap_font_t bad = bm_ter_8x16;
    bad.version = 99;
    CHECK(draw_text_at(0, 0, 0, "x", WHITE, 1, false, 0, (fontdata){ &bad, false }) == ESP_ERR_INVALID_VERSION);
    bad = bm_ter_8x16;
    bad.bitmap_size -= 1;
    CHECK(blitmap_font_check(&bad) == ESP_ERR_INVALID_SIZE);
}

// ---------------------------------------------------------------------------
// Subpixel font: absolute stripe placement, colored ink, colored background,
// measuring, and an unknown order from the panel.
// ---------------------------------------------------------------------------

/* 4 subpixel columns x 2 rows, cells, one glyph 'A' (0x41):
     row 0: # . # #
     row 1: . # . .
   Bit x is bit x of the byte (LSB first). */
static const uint8_t k_bar_bits[] = { 0x0D, 0x02 };
static const blitmap_range_t k_bar_ranges[] = { { 0x41, 1, 0 } };
static const blitmap_font_t k_bar_font = {
    .version = BLITMAP_FORMAT_VERSION,
    .bpp = BLITMAP_BPP_1,
    .flags = BLITMAP_FLAG_CELLS | BLITMAP_FLAG_SUBPIXEL | BLITMAP_FLAG_FIXED,
    .cell_w = 4, .cell_h = 2, .line_h = 2, .baseline = 2,
    .glyph_count = 1, .range_count = 1, .fallback = 0,
    .bitmap_size = sizeof(k_bar_bits),
    .ranges = k_bar_ranges, .glyphs = NULL, .bitmap = k_bar_bits,
    .name = "test_bar_sp",
};

static const uint16_t k_stripes[SUBPIXEL_ORDER_COUNT][3] = {
    [SUBPIXEL_ORDER_NONE] = { 0, 0, 0 },
    [SUBPIXEL_ORDER_RGB]  = { R5, G6, B5 },
    [SUBPIXEL_ORDER_BGR]  = { B5, G6, R5 },
};

/* Stripe S (absolute, from the screen's left edge) takes the ink's value
   in its channel; the other two channels keep what was there. */
static void exp_stripe(int S, int y, subpixel_order_t order, uint16_t fg)
{
    const int x = fdiv(S, 3);
    if (x < 0 || x >= SCREEN_W || y < 0 || y >= SCREEN_H) return;
    const uint16_t m = k_stripes[order][fmod3(S)];
    uint16_t* e = &expected[y * SCREEN_W + x];
    *e = (uint16_t)((*e & ~m) | (fg & m));
}

static void fill_host(uint16_t host)
{
    for (int i = 0; i < SCREEN_W * SCREEN_H; ++i) framebuffer[i] = lcd_color(host);
    for (int i = 0; i < SCREEN_W * SCREEN_H; ++i) expected[i] = host;
}

/* Glyph rows of k_bar_font, as subpixel columns 0..3. */
static const int k_bar_ink[2][4] = { { 1, 0, 1, 1 }, { 0, 1, 0, 0 } };

static void test_subpixel_absolute(void)
{
    static const uint8_t angles[2] = { 0, 8 };
    static const int sizes[3] = { 1, 2, 3 };
    static const int origins[4] = { 60, 61, 62, 63 };   /* all three stripe phases, and +3 */
    static const subpixel_order_t orders[2] = { SUBPIXEL_ORDER_RGB, SUBPIXEL_ORDER_BGR };
    const uint16_t bg = 0x39E7;   /* gray */
    const uint16_t fg = 0xF81F;   /* magenta: red + blue, no green */
    const fontdata fd = { &k_bar_font, false };
    for (int o = 0; o < 2; ++o)
        for (int ai = 0; ai < 2; ++ai)
            for (int si = 0; si < 3; ++si)
                for (int oi = 0; oi < 4; ++oi) {
                    const int size = sizes[si], x0 = origins[oi], y0 = 50;
                    host_screen_order = orders[o];
                    fb_reset();
                    fill_host(bg);
                    CHECK(draw_text_at(angles[ai], x0, y0, "A", fg, (uint8_t)size, false, 0, fd) == ESP_OK);
                    const int dir = angles[ai] == 0 ? 1 : -1;
                    for (int r = 0; r < 2; ++r)
                        for (int u = 0; u < 4; ++u) {
                            if (!k_bar_ink[r][u]) continue;
                            for (int k = 0; k < size; ++k)
                                for (int t = 0; t < size; ++t) {
                                    const int S = 3 * x0 + (dir > 0 ? 0 : 2) + dir * (u * size + k);
                                    const int sy = angles[ai] == 0 ? y0 + r * size + t
                                                                   : y0 - (r * size + t);
                                    exp_stripe(S, sy, orders[o], fg);
                                }
                        }
                    char what[80];
                    snprintf(what, sizeof(what), "bar order %d angle %d size %d x %d", orders[o], angles[ai], size, x0);
                    CHECK(diff_count(what) == 0);
                }
    host_screen_order = SUBPIXEL_ORDER_RGB;
}

/* NONE and an unknown order value: one full pixel per subpixel, all
   channels of the ink color. Same pixels at 90/270 for every order. */
static void test_subpixel_full_pixel(void)
{
    static const subpixel_order_t orders[4] = {
        SUBPIXEL_ORDER_NONE, (subpixel_order_t)9, SUBPIXEL_ORDER_RGB, SUBPIXEL_ORDER_BGR,
    };
    static const uint8_t angles[4] = { 0, 4, 8, 12 };
    const uint16_t fg = 0xF81F;
    const fontdata fd = { &k_bar_font, false };
    for (int o = 0; o < 4; ++o)
        for (int ai = 0; ai < 4; ++ai) {
            const bool stripes = (orders[o] == SUBPIXEL_ORDER_RGB || orders[o] == SUBPIXEL_ORDER_BGR) &&
                                 fb_text_axes(angles[ai]).ax != 0;
            host_screen_order = orders[o];
            fb_reset();
            exp_clear();
            CHECK(draw_text_at(angles[ai], 60, 50, "A", fg, 1, false, 0, fd) == ESP_OK);
            const fb_text_axes_t a = fb_text_axes(angles[ai]);
            for (int r = 0; r < 2; ++r)
                for (int u = 0; u < 4; ++u) {
                    if (!k_bar_ink[r][u]) continue;
                    if (stripes) {
                        const int dir = a.ax > 0 ? 1 : -1;
                        exp_stripe(3 * 60 + (dir > 0 ? 0 : 2) + dir * u, 50 + a.uy * r, orders[o], fg);
                    } else {
                        exp_set(60 + u * a.ax + r * a.ux, 50 + u * a.ay + r * a.uy, fg);
                    }
                }
            CHECK(diff_count("bar full pixel") == 0);
        }
    host_screen_order = SUBPIXEL_ORDER_RGB;
}

static void test_subpixel_measure(void)
{
    const fontdata fd = { &k_bar_font, false };
    host_screen_order = SUBPIXEL_ORDER_RGB;
    CHECK(fb_text_width(fd, 0, "AAA", 3) == 4);     /* 12 subpixels */
    CHECK(fb_text_width(fd, 8, "AAA", 3) == 4);
    CHECK(fb_text_width(fd, 4, "AAA", 3) == 12);
    CHECK(fb_font_cell_w(fd, 0) == 2);              /* 4 subpixels, rounded up */
    host_screen_order = SUBPIXEL_ORDER_NONE;
    CHECK(fb_text_width(fd, 0, "AAA", 3) == 12);
    CHECK(fb_font_cell_w(fd, 0) == 4);
    host_screen_order = SUBPIXEL_ORDER_RGB;
}

// ---------------------------------------------------------------------------
// Text step 2: layout, alignment, color spans, inline icons.
// The references are the single-line draw and fb_draw_blitmap_image, which
// the tests above check against the golden samples and the source images.
// ---------------------------------------------------------------------------

#define RED   0xF800u
#define GREEN 0x07E0u
#define ICON_ARROW BMIS_TEST_TEST_ARROW   /* 13x11 */
#define ICON_DOT   BMIS_TEST_TEST_DOT     /* 3x3 */
#define ICON_RAMP  BMIS_TEST_AA_TEST_RAMP /* 17x5, 4 bpp */

/* expected = what the framebuffer holds now (host order). */
static void snap_expected(void)
{
    for (int i = 0; i < SCREEN_W * SCREEN_H; ++i) expected[i] = lcd_color(framebuffer[i]);
}

/* Screen point of text-space (gx, gy) (pixels at size 1) from origin (x, y). */
static void text_pt(uint8_t angle, int x, int y, int gx, int gy, int size, int* sx, int* sy)
{
    const fb_text_axes_t a = fb_text_axes(angle);
    *sx = x + (gx * a.ax + gy * a.ux) * size;
    *sy = y + (gx * a.ay + gy * a.uy) * size;
}

/* Single-line reference draw of bytes [b, e) of s at text-space (gx, gy). */
static void ref_piece(uint8_t angle, int x, int y, int size, int gx, int gy, const char* s,
                      size_t b, size_t e, uint16_t color, fontdata fd)
{
    char buf[64];
    const size_t n = e - b;
    if (n == 0 || n >= sizeof(buf)) return;
    memcpy(buf, s + b, n);
    buf[n] = 0;
    int sx, sy;
    text_pt(angle, x, y, gx, gy, size, &sx, &sy);
    draw_text_at(angle, sx, sy, buf, color, (uint8_t)size, false, 0, fd);
}

static void ref_image(uint8_t angle, int x, int y, int size, int gx, int gy,
                      const blitmap_image_t* img, uint16_t color)
{
    int sx, sy;
    text_pt(angle, x, y, gx, gy, size, &sx, &sy);
    fb_draw_blitmap_image(sx, sy, img, color, (uint8_t)size, angle);
}

static bool line_is(const fb_text_layout_t* l, int i, uint32_t start, uint32_t end, int32_t width, int top)
{
    if (i >= l->n_lines) return false;
    const fb_text_line_t* ln = &l->lines[i];
    if (ln->start == start && ln->end == end && ln->width == width && ln->top == top) return true;
    printf("  line %d: [%u,%u) w %d top %d, want [%u,%u) w %d top %d\n", i, (unsigned)ln->start,
           (unsigned)ln->end, (int)ln->width, ln->top, (unsigned)start, (unsigned)end, (int)width, top);
    return false;
}

static void test_layout_lines(void)
{
    host_screen_order = SUBPIXEL_ORDER_RGB;
    fb_text_style_t st = fb_text_style(ft_ter_8x16, WHITE);   /* cells 8 x 16, baseline 12 */
    fb_text_layout_t l;
    const char* t = "aaa bbb ccc";

    CHECK(fb_text_layout(&st, t, strlen(t), 56, 0, &l) == ESP_OK);
    CHECK(l.n_lines == 2 && !l.truncated);
    CHECK(line_is(&l, 0, 0, 7, 56, 0));
    CHECK(line_is(&l, 1, 8, 11, 24, 16));
    CHECK(l.lines[0].ascent == 12 && l.lines[0].height == 16);
    CHECK(l.width == 56 && l.w_px == 56 && l.h_px == 32 && l.box_w == 56);

    CHECK(fb_text_layout(&st, t, strlen(t), 40, 0, &l) == ESP_OK);
    CHECK(l.n_lines == 3);
    CHECK(line_is(&l, 0, 0, 3, 24, 0) && line_is(&l, 1, 4, 7, 24, 16) && line_is(&l, 2, 8, 11, 24, 32));

    /* a word wider than the box breaks between characters */
    CHECK(fb_text_layout(&st, "ab abcdefghij", 13, 32, 0, &l) == ESP_OK);
    CHECK(l.n_lines == 4);
    CHECK(line_is(&l, 0, 0, 2, 16, 0) && line_is(&l, 1, 3, 7, 32, 16) &&
          line_is(&l, 2, 7, 11, 32, 32) && line_is(&l, 3, 11, 13, 16, 48));

    st.wrap = FB_TEXT_WRAP_CHAR;
    CHECK(fb_text_layout(&st, "aaa bbb", 7, 40, 0, &l) == ESP_OK);
    CHECK(l.n_lines == 2 && line_is(&l, 0, 0, 5, 40, 0) && line_is(&l, 1, 5, 7, 16, 16));

    st.wrap = FB_TEXT_WRAP_NONE;
    CHECK(fb_text_layout(&st, t, strlen(t), 40, 0, &l) == ESP_OK);
    CHECK(l.n_lines == 1 && line_is(&l, 0, 0, 11, 88, 0));
    st.wrap = FB_TEXT_WRAP_WORD;

    /* hard breaks, no box; a trailing '\n' starts an empty line */
    CHECK(fb_text_layout(&st, "ab\ncd\n", 6, 0, 0, &l) == ESP_OK);
    CHECK(l.n_lines == 3 && line_is(&l, 0, 0, 2, 16, 0) && line_is(&l, 1, 3, 5, 16, 16) &&
          line_is(&l, 2, 6, 6, 0, 32));

    st.line_gap = 3;
    CHECK(fb_text_layout(&st, "a\nb", 3, 0, 0, &l) == ESP_OK);
    CHECK(l.n_lines == 2 && l.lines[1].top == 19 && l.h_px == 35);
    st.line_gap = 0;

    /* box height: the third line would end at 48 > 40 */
    CHECK(fb_text_layout(&st, "a\nb\nc", 5, 0, 40, &l) == ESP_OK);
    CHECK(l.n_lines == 2 && l.truncated);

    char many[40];
    memset(many, '\n', sizeof(many));
    CHECK(fb_text_layout(&st, many, sizeof(many), 0, 0, &l) == ESP_OK);
    CHECK(l.n_lines == FB_TEXT_MAX_LINES && l.truncated);

    /* box in screen pixels: 112 at size 2 is 56 font pixels */
    st.size = 2;
    CHECK(fb_text_layout(&st, t, strlen(t), 112, 0, &l) == ESP_OK);
    CHECK(l.n_lines == 2 && l.box_w == 56 && l.w_px == 112 && l.h_px == 64);
    st.size = 1;

    /* subpixel font: units are subpixels at angle 0, pixels at 90 */
    fb_text_style_t sp = fb_text_style(ft_micro_sp_5x9, WHITE);
    CHECK(fb_text_layout(&sp, "abc abc", 7, 10, 0, &l) == ESP_OK);   /* 10 px = 30 subpixels */
    CHECK(l.units_per_px == 3 && l.box_w == 30 && l.n_lines == 2 && line_is(&l, 0, 0, 3, 15, 0));
    sp.angle = FB_TEXT_ANGLE_90;
    CHECK(fb_text_layout(&sp, "abc abc", 7, 10, 0, &l) == ESP_OK);
    CHECK(l.units_per_px == 1 && l.n_lines == 4);   /* 5 px per character, 2 per line */

    /* errors */
    CHECK(fb_text_layout(NULL, t, 1, 0, 0, &l) == ESP_ERR_INVALID_ARG);
    CHECK(fb_text_layout(&st, NULL, 1, 0, 0, &l) == ESP_ERR_INVALID_ARG);
    st.align = FB_TEXT_ALIGN_COUNT;
    CHECK(fb_text_layout(&st, t, 1, 0, 0, &l) == ESP_ERR_INVALID_ARG);
    st.align = FB_TEXT_ALIGN_LEFT;
    st.size = 0;
    CHECK(fb_text_layout(&st, t, 1, 0, 0, &l) == ESP_ERR_INVALID_ARG);
    CHECK(fb_text_layout(&st, t, 1, -1, 0, &l) == ESP_ERR_INVALID_ARG);
}

/* Wrapped, aligned text in a box = each line drawn alone at its place. */
static void test_layout_draw(void)
{
    static const uint8_t angles[4] = { 0, 4, 8, 12 };
    static const fontdata* fonts[2] = { &ft_ter_8x16, &ft_dejavu_mono_12 };
    const char* t = "aaa bbb cc dddd e";
    const int box = 100;
    host_screen_order = SUBPIXEL_ORDER_RGB;
    for (int fi = 0; fi < 2; ++fi)
        for (int ai = 0; ai < 4; ++ai)
            for (int size = 1; size <= 2; ++size)
                for (int al = 0; al < FB_TEXT_ALIGN_COUNT; ++al)
                    for (int bg = 0; bg < 2; ++bg) {
                        fb_text_style_t st = fb_text_style(*fonts[fi], WHITE);
                        st.angle = angles[ai];
                        st.size = (uint8_t)size;
                        st.align = (uint8_t)al;
                        st.draw_bg = bg != 0;
                        st.bg_color = 0x1234;
                        fb_text_layout_t l;
                        CHECK(fb_text_layout(&st, t, strlen(t), box * size, 0, &l) == ESP_OK);
                        CHECK(l.n_lines >= 2);
                        fb_reset();
                        for (int i = 0; i < l.n_lines; ++i) {
                            const fb_text_line_t* ln = &l.lines[i];
                            const int room = box - ln->width;
                            const int ox = al == FB_TEXT_ALIGN_LEFT ? 0 : al == FB_TEXT_ALIGN_CENTER ? room / 2 : room;
                            char buf[64];
                            memcpy(buf, t + ln->start, ln->end - ln->start);
                            buf[ln->end - ln->start] = 0;
                            int sx, sy;
                            text_pt(st.angle, 120, 120, ox, ln->top, size, &sx, &sy);
                            draw_text_at(st.angle, sx, sy, buf, WHITE, (uint8_t)size, bg != 0, 0x1234, *fonts[fi]);
                        }
                        snap_expected();
                        fb_reset();
                        CHECK(fb_draw_text_box(120, 120, box * size, 0, t, strlen(t), &st) == ESP_OK);
                        char what[96];
                        snprintf(what, sizeof(what), "box font %d angle %d size %d align %d bg %d",
                                 fi, angles[ai], size, al, bg);
                        CHECK(diff_count(what) == 0);
                        CHECK(dirty_ok());
                    }

    /* subpixel font, left aligned, two lines: same as the single-line draws */
    for (int ai = 0; ai < 4; ++ai) {
        fb_text_style_t st = fb_text_style(ft_micro_sp_5x9, WHITE);
        st.angle = angles[ai];
        fb_text_layout_t l;
        CHECK(fb_text_layout(&st, "abc\nde f", 8, 0, 0, &l) == ESP_OK);
        fb_reset();
        for (int i = 0; i < l.n_lines; ++i)
            ref_piece(st.angle, 120, 120, 1, 0, l.lines[i].top, "abc\nde f", l.lines[i].start, l.lines[i].end,
                      WHITE, ft_micro_sp_5x9);
        snap_expected();
        fb_reset();
        CHECK(fb_text_draw_layout(&l, 120, 120) == ESP_OK);
        CHECK(diff_count("subpixel lines") == 0);
    }
}

static void test_color_spans(void)
{
    static const uint8_t angles[4] = { 0, 4, 8, 12 };
    host_screen_order = SUBPIXEL_ORDER_RGB;
    const fontdata fd = ft_ter_8x16;
    for (int ai = 0; ai < 4; ++ai) {
        const uint8_t an = angles[ai];
        fb_text_style_t st = fb_text_style(fd, WHITE);
        st.angle = an;
        const char* t = "ab" FB_TXT_COLOR("F800") "cd" FB_TXT_RESET "ef";
        fb_reset();
        ref_piece(an, 100, 100, 1, 0, 0, "ab", 0, 2, WHITE, fd);
        ref_piece(an, 100, 100, 1, 16, 0, "cd", 0, 2, RED, fd);
        ref_piece(an, 100, 100, 1, 32, 0, "ef", 0, 2, WHITE, fd);
        snap_expected();
        fb_reset();
        CHECK(fb_draw_text(100, 100, t, &st) == ESP_OK);
        CHECK(diff_count("color span") == 0);
        CHECK(dirty_ok());

        /* the color carries over the wrap */
        const char* w = "aa " FB_TXT_COLOR("07E0") "bb cc";
        fb_text_layout_t l;
        CHECK(fb_text_layout(&st, w, strlen(w), 40, 0, &l) == ESP_OK);
        CHECK(l.n_lines == 2 && l.lines[0].color == WHITE && l.lines[1].color == GREEN);
        fb_reset();
        ref_piece(an, 100, 100, 1, 0, 0, "aa ", 0, 3, WHITE, fd);
        ref_piece(an, 100, 100, 1, 24, 0, "bb", 0, 2, GREEN, fd);
        ref_piece(an, 100, 100, 1, 0, 16, "cc", 0, 2, GREEN, fd);
        snap_expected();
        fb_reset();
        CHECK(fb_text_draw_layout(&l, 100, 100) == ESP_OK);
        CHECK(diff_count("color over wrap") == 0);
    }

    fb_text_style_t st = fb_text_style(fd, WHITE);
    /* not markup: the ESC is skipped (zero width), the rest is text */
    fb_reset();
    draw_text_at(0, 50, 50, "zab", WHITE, 1, false, 0, fd);
    snap_expected();
    fb_reset();
    CHECK(fb_draw_text(50, 50, "\x1B" "zab", &st) == ESP_OK);
    CHECK(diff_count("bad escape") == 0);
    fb_reset();
    draw_text_at(0, 50, 50, "c12", WHITE, 1, false, 0, fd);
    snap_expected();
    fb_reset();
    CHECK(fb_draw_text(50, 50, "\x1B" "c12", &st) == ESP_OK);   /* cut short */
    CHECK(diff_count("short escape") == 0);
    /* markup off: ESC is a control character (one cell) */
    st.markup = false;
    fb_reset();
    draw_text_at(0, 58, 50, "rx", WHITE, 1, false, 0, fd);
    snap_expected();
    fb_reset();
    CHECK(fb_draw_text(50, 50, FB_TXT_RESET "x", &st) == ESP_OK);
    CHECK(diff_count("markup off") == 0);
    /* the macros put ESC then the letter */
    CHECK(strcmp(FB_TXT_COLOR("1234"), "\x1B" "c1234") == 0 && strlen(FB_TXT_RESET) == 2);
}

static void test_icons(void)
{
    static const uint8_t angles[4] = { 0, 4, 8, 12 };
    const blitmap_image_t* arrow = bmis_test.icons[0];
    host_screen_order = SUBPIXEL_ORDER_RGB;
    CHECK(blitmap_icon_set_check(&bmis_test) == ESP_OK);
    CHECK(blitmap_icon_set_check(&bmis_test_aa) == ESP_OK);
    const blitmap_icon_set_t bad = { 0x41, 1, bmis_test.icons, "bad" };
    CHECK(blitmap_icon_set_check(&bad) == ESP_ERR_INVALID_ARG);
    const blitmap_image_t* img = NULL;
    CHECK(blitmap_icon_find(&bmis_test, 0xE001, &img) == ESP_OK && img == bmis_test.icons[1]);
    CHECK(blitmap_icon_find(&bmis_test, 0xE002, &img) == ESP_ERR_NOT_FOUND);
    CHECK(blitmap_icon_find(NULL, 0xE000, &img) == ESP_ERR_NOT_FOUND);

    for (int ai = 0; ai < 4; ++ai)
        for (int size = 1; size <= 2; ++size) {
            const uint8_t an = angles[ai];
            /* ter: baseline 12, the 11 px arrow fits above it */
            fb_text_style_t st = fb_text_style(ft_ter_8x16, WHITE);
            st.angle = an;
            st.size = (uint8_t)size;
            st.icons = &bmis_test;
            const char* t = "a" ICON_ARROW "b" FB_TXT_COLOR("F800") ICON_DOT;
            fb_text_layout_t l;
            CHECK(fb_text_layout(&st, t, strlen(t), 0, 0, &l) == ESP_OK);
            CHECK(l.n_lines == 1 && l.lines[0].ascent == 12 && l.lines[0].width == 8 + 14 + 8 + 4);
            fb_reset();
            ref_piece(an, 120, 120, size, 0, 0, "a", 0, 1, WHITE, ft_ter_8x16);
            ref_image(an, 120, 120, size, 8, 12 - 11, arrow, WHITE);
            ref_piece(an, 120, 120, size, 22, 0, "b", 0, 1, WHITE, ft_ter_8x16);
            ref_image(an, 120, 120, size, 30, 12 - 3, bmis_test.icons[1], RED);
            snap_expected();
            fb_reset();
            CHECK(fb_text_draw_layout(&l, 120, 120) == ESP_OK);
            char what[48];
            snprintf(what, sizeof(what), "icons angle %d size %d", an, size);
            CHECK(diff_count(what) == 0);
            CHECK(dirty_ok());

            /* digits: baseline 8, the arrow pushes the baseline to 11 */
            fb_text_style_t dg = fb_text_style(ft_digits_8x8, WHITE);
            dg.angle = an;
            dg.size = (uint8_t)size;
            dg.icons = &bmis_test;
            const char* d = "1" ICON_ARROW "2\n3";
            CHECK(fb_text_layout(&dg, d, strlen(d), 0, 0, &l) == ESP_OK);
            CHECK(l.n_lines == 2 && l.lines[0].ascent == 11 && l.lines[0].height == 11 &&
                  l.lines[1].top == 11 && l.lines[1].ascent == 8);
            fb_reset();
            ref_piece(an, 120, 120, size, 0, 3, "1", 0, 1, WHITE, ft_digits_8x8);
            ref_image(an, 120, 120, size, 8, 0, arrow, WHITE);
            ref_piece(an, 120, 120, size, 22, 3, "2", 0, 1, WHITE, ft_digits_8x8);
            ref_piece(an, 120, 120, size, 0, 11, "3", 0, 1, WHITE, ft_digits_8x8);
            snap_expected();
            fb_reset();
            CHECK(fb_text_draw_layout(&l, 120, 120) == ESP_OK);
            snprintf(what, sizeof(what), "tall icon angle %d size %d", an, size);
            CHECK(diff_count(what) == 0);
        }

    /* a 4 bpp icon in a 1 bpp line is blended (its own mode) */
    fb_text_style_t st = fb_text_style(ft_ter_8x16, GREEN);
    st.icons = &bmis_test_aa;
    fb_reset();
    draw_text_at(0, 40, 40, "x", GREEN, 1, false, 0, ft_ter_8x16);
    fb_draw_blitmap_image(40 + 8, 40 + 12 - 5, bmis_test_aa.icons[0], GREEN, 1, 0);
    snap_expected();
    fb_reset();
    CHECK(fb_draw_text(40, 40, "x" ICON_RAMP, &st) == ESP_OK);
    CHECK(diff_count("aa icon") == 0);

    /* without a set, a private use codepoint is a font codepoint (fallback '?') */
    st.icons = NULL;
    fb_reset();
    draw_text_at(0, 40, 40, "?", GREEN, 1, false, 0, ft_ter_8x16);
    snap_expected();
    fb_reset();
    CHECK(fb_draw_text(40, 40, ICON_ARROW, &st) == ESP_OK);
    CHECK(diff_count("no icon set") == 0);

    /* subpixel line: the icon starts on the next whole pixel. "a" is 5
       subpixels, so the arrow is at pixel 2 and "b" at 2 + 14 = 16. The
       arrow (11) is taller than the baseline (7): glyphs move down 4. */
    for (int o = 0; o < 2; ++o) {
        host_screen_order = o ? SUBPIXEL_ORDER_BGR : SUBPIXEL_ORDER_RGB;
        fb_text_style_t sp = fb_text_style(ft_micro_sp_5x9, WHITE);
        sp.icons = &bmis_test;
        fb_reset();
        draw_text_at(0, 30, 30 + 4, "a", WHITE, 1, false, 0, ft_micro_sp_5x9);
        fb_draw_blitmap_image(30 + 2, 30, arrow, WHITE, 1, 0);
        draw_text_at(0, 30 + 16, 30 + 4, "b", WHITE, 1, false, 0, ft_micro_sp_5x9);
        snap_expected();
        fb_reset();
        CHECK(fb_draw_text(30, 30, "a" ICON_ARROW "b", &sp) == ESP_OK);
        CHECK(diff_count("icon in subpixel line") == 0);
    }
    host_screen_order = SUBPIXEL_ORDER_RGB;
}

/* A clip box cuts box text like single-line text. */
static void test_layout_clip(void)
{
    host_screen_order = SUBPIXEL_ORDER_RGB;
    fb_text_style_t st = fb_text_style(ft_dejavu_mono_12, WHITE);
    st.align = FB_TEXT_ALIGN_CENTER;
    st.icons = &bmis_test;
    const char* t = "clip " ICON_ARROW " me " FB_TXT_COLOR("F800") "please now";
    for (int k = 0; k < 8; ++k) {
        fb_clip_t c;
        random_clip(&c);
        st.angle = (uint8_t)(4 * (k % 4));
        fb_reset();
        CHECK(fb_draw_text_box(120, 120, 60, 0, t, strlen(t), &st) == ESP_OK);
        snap_expected();
        for (int y = 0; y < SCREEN_H; ++y)
            for (int x = 0; x < SCREEN_W; ++x)
                if (!in_clip(&c, x, y)) expected[y * SCREEN_W + x] = 0;
        fb_reset();
        CHECK(fb_clip_set(&c) == ESP_OK);
        CHECK(fb_draw_text_box(120, 120, 60, 0, t, strlen(t), &st) == ESP_OK);
        fb_clip_reset();
        CHECK(diff_count("box clip") == 0);
        CHECK(dirty_ok());
    }
}

int main(void)
{
    CHECK(framebuffer_alloc() == ESP_OK);
    fb_set_sink(cap_sink);
    const bool swaps[2] = { true, false };
    for (int s = 0; s < 2; ++s) {
        lcd_set_byteswap(swaps[s]);
        test_fonts();
        test_image(&bmi_test_arrow, DATA_DIR "test_arrow.pbm");
        test_image(&bmi_test_ramp4, DATA_DIR "test_ramp.pgm");
        test_image(&bmi_test_ramp2, DATA_DIR "test_ramp.pgm");
    }
    test_utf8();
    test_lookup();
    test_subpixel_absolute();
    test_subpixel_full_pixel();
    test_subpixel_measure();
    test_layout_lines();
    test_layout_draw();
    test_color_spans();
    test_icons();
    test_layout_clip();
    printf("%ld checks, %s (%d failures)\n", checks, failures ? "FAILED" : "all passed", failures);
    return failures ? 1 : 0;
}

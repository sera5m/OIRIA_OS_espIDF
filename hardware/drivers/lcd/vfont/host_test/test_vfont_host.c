// Host test for the vector fonts (vfont.c) and the vf_display source.
// Not part of the firmware build. From the repo root, with nanosvg checked
// out (git submodule update --init third_party/nanosvg):
//   S=hardware/drivers/lcd/fb/host_test/stubs
//   F="-O1 -g -Wall -Wextra -fsanitize=address,undefined,alignment -fno-sanitize-recover=all -I$S -I. -Ithird_party/nanosvg/src"
//   cc -std=gnu11 $F hardware/drivers/lcd/vfont/host_test/test_vfont_host.c
//      hardware/drivers/lcd/vfont/vfont.c components/nanosvg/nanosvg_impl.c
//      hardware/drivers/lcd/fonts/vector/vf_display.c hardware/drivers/lcd/blitmap/blitmap.c
//      hardware/drivers/lcd/fb/fb_core.c hardware/drivers/lcd/fb/fb_draw.c hardware/drivers/lcd/fb/fb_text*.c
//      hardware/drivers/lcd/fb/lcd_color.c hardware/drivers/lcd/fb/host_test/stubs/al_scr_host_stub.c
//      -lm -o /tmp/vfont_test && /tmp/vfont_test
// Run from the repo root (it reads the golden by relative path).
//
// What it checks:
//   - a hand-built square glyph rasterizes to exactly its pixels (box,
//     offsets, full coverage, 1/2/4 bpp), and a partly covered column
//     quantizes with rounding;
//   - vf_display at 24 px, drawn through the normal text path, against
//     FreeType's own render of the same string (fonts/vector/preview/
//     vf_display_golden_24.pgm, written by desktop/blitmap.sh vector): ink
//     total, mean difference and no misplaced glyphs (tolerances below,
//     because nanosvg and FreeType antialias differently);
//   - metrics, subsets (chars + fallback, ranges), many sizes and bpp
//     pass blitmap_font_check, the same build twice is identical;
//   - errors: bad config, bad version, unsorted or out-of-range source,
//     a path nanosvg cannot parse, a size too large for the glyph fields,
//     each allocation failing;
//     nothing stays allocated after an error.
#include "hardware/drivers/lcd/vfont/vfont.h"
#include "hardware/drivers/lcd/fonts/vector/vf_display.h"
#include "hardware/drivers/lcd/fb/fb_core.h"
#include "hardware/drivers/lcd/fb/fb_draw.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int host_log_errors = 0;
int host_fail_alloc_at = 0;
int host_alloc_calls = 0;
static int failures = 0;
static long checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

#define GOLDEN "hardware/drivers/lcd/fonts/vector/preview/vf_display_golden_24.pgm"
#define WHITE 0xFFFFu

/* Tolerances against the FreeType golden (coverage 0..255). Measured
   2026-12-08 (ink 0.9 %, mean 4.71, far 0 %; 1 px off gives mean
   about 60 and far about 22 %): see vfont_notes.md. */
#define TOL_INK_RATIO_PCT   3     /* total ink within 3 % */
#define TOL_MEAN_DIFF       12    /* mean |diff| over pixels inked in either */
#define TOL_FAR_PCT         2     /* pixels off by more than half scale, % of inked */

static esp_err_t sink(const uint16_t* front, const fb_run_t* runs, uint16_t n)
{
    (void)front; (void)runs; (void)n;
    return ESP_OK;
}

/* A one-glyph source: 'A' is a 500 x 500 unit square sitting on the
   baseline, advance 600; upem 1000. */
static const char k_sq_paths[] = "M0 -500L500 -500L500 0L0 0Z";
static const vfont_glyph_src_t k_sq_glyphs[] = { { 0x41, 0, sizeof(k_sq_paths) - 1, 600, 0, -500, 500, 0 } };
static vfont_src_t k_sq = { VFONT_SRC_VERSION, { 0, 0, 0 }, 1000, 800, -200, 0, 1,
                            VFONT_NO_GLYPH, k_sq_glyphs, k_sq_paths, "square" };

/* 530 units wide: at 20 px the last column is 0.6 covered (alpha about
   153), which pins the coverage rounding: 2 bpp rounds 1.8 to 2 and
   1 bpp passes the default threshold of 128. */
static const char k_part_paths[] = "M0 -500L530 -500L530 0L0 0Z";
static const vfont_glyph_src_t k_part_glyphs[] = { { 0x41, 0, sizeof(k_part_paths) - 1, 600, 0, -500, 530, 0 } };
static vfont_src_t k_part = { VFONT_SRC_VERSION, { 0, 0, 0 }, 1000, 800, -200, 0, 1,
                              VFONT_NO_GLYPH, k_part_glyphs, k_part_paths, "part" };

static void test_square(void)
{
    static const uint8_t bpps[3] = { 1, 2, 4 };
    for (int b = 0; b < 3; ++b) {
        vfont_cfg_t cfg = VFONT_CFG_DEFAULT;
        cfg.size_px = 20;
        cfg.bpp = bpps[b];
        vfont_t vf;
        CHECK(vfont_build(&k_sq, &cfg, &vf) == ESP_OK);
        const blitmap_font_t* f = &vf.font;
        CHECK(f->baseline == 16 && f->line_h == 20);     /* 800 / 200 units at 20/1000 */
        CHECK(f->glyph_count == 1 && f->range_count == 1 && f->fallback == BLITMAP_NO_GLYPH);
        blitmap_view_t v;
        CHECK(blitmap_glyph_view(f, 0, &v) == ESP_OK);
        CHECK(v.w == 10 && v.h == 10 && v.x_off == 0 && v.y_off == 16 - 10 && v.advance == 12);
        const unsigned full = (1u << bpps[b]) - 1u;
        int bad = 0;
        for (int y = 0; y < v.h; ++y)
            for (int x = 0; x < v.w; ++x)
                if (blitmap_px(v.bits + y * v.row_bytes, (uint16_t)x, v.bpp) != full) bad++;
        CHECK(bad == 0);
        vfont_free(&vf);
        CHECK(vf.mem == NULL && vfont_fontdata(&vf).bm == NULL);
    }
}

static void test_partial(void)
{
    static const uint8_t bpps[3] = { 1, 2, 4 };
    static const unsigned edge[3] = { 1, 2, 9 };   /* 153 at 1, 2, 4 bpp */
    for (int b = 0; b < 3; ++b) {
        vfont_cfg_t cfg = VFONT_CFG_DEFAULT;
        cfg.size_px = 20;
        cfg.bpp = bpps[b];
        vfont_t vf;
        CHECK(vfont_build(&k_part, &cfg, &vf) == ESP_OK);
        blitmap_view_t v;
        CHECK(blitmap_glyph_view(&vf.font, 0, &v) == ESP_OK);
        CHECK(v.w == 11 && v.h == 10);
        for (int y = 0; y < v.h; ++y) {
            const unsigned e = blitmap_px(v.bits + y * v.row_bytes, 10, v.bpp);
            CHECK(e == edge[b]);
            if (e != edge[b]) printf("  bpp %u row %d edge %u\n", bpps[b], y, e);
        }
        vfont_free(&vf);
    }
}

typedef struct {
    int w, h, ox, oy, size;
    unsigned char* px;
} golden_t;

static int golden_load(golden_t* g)
{
    FILE* fp = fopen(GOLDEN, "r");
    if (!fp) return -1;
    char line[512];
    int maxv = 0;
    memset(g, 0, sizeof(*g));
    if (!fgets(line, sizeof(line), fp) || strncmp(line, "P2", 2) != 0) { fclose(fp); return -1; }
    while (fgets(line, sizeof(line), fp)) {
        if (line[0] == '#') {
            sscanf(line, "# vfont-golden size %d", &g->size);
            sscanf(line, "# vfont-origin %d %d", &g->ox, &g->oy);
            continue;
        }
        if (sscanf(line, "%d %d", &g->w, &g->h) == 2) break;
    }
    if (fscanf(fp, "%d", &maxv) != 1 || g->w <= 0 || g->h <= 0) { fclose(fp); return -1; }
    g->px = malloc((size_t)g->w * g->h);
    for (int i = 0; i < g->w * g->h; ++i) {
        int v = 0;
        if (fscanf(fp, "%d", &v) != 1) { fclose(fp); return -1; }
        g->px[i] = (unsigned char)(v * 255 / maxv);
    }
    fclose(fp);
    return 0;
}

/* Coverage 0..255 of a framebuffer pixel after white ink over black. */
static int coverage_at(int x, int y)
{
    const uint16_t c = lcd_color(framebuffer[y * SCREEN_W + x]);
    return ((c >> 5) & 0x3F) * 255 / 63;
}

/* Draws the golden text with the built font at the golden origin (moved
   by dx, dy) and compares: total ink of both, mean |diff| x 100 over the
   pixels inked in either, and the % x 100 of those off by over half. */
static void compare_golden(const golden_t* g, const char* text, fontdata fd, int dx, int dy,
                           long* ink_got, long* ink_want, long* mean_x100, long* far_pct_x100)
{
    memset(framebuffer, 0, SCREEN_W * SCREEN_H * 2);
    const int x0 = 10, y0 = 40;
    const fb_text_style_t st = fb_text_style(fd, WHITE);
    CHECK(fb_draw_text(x0 + g->ox + dx, y0 + g->oy + dy, text, &st) == ESP_OK);
    long sum = 0, n = 0, far = 0;
    *ink_got = *ink_want = 0;
    for (int y = 0; y < g->h; ++y)
        for (int x = 0; x < g->w; ++x) {
            const int want = g->px[y * g->w + x];
            const int got = coverage_at(x0 + x, y0 + y);
            *ink_got += got;
            *ink_want += want;
            if (!want && !got) continue;
            n++;
            const int d = abs(got - want);
            sum += d;
            if (d > 128) far++;
        }
    *mean_x100 = n ? sum * 100 / n : 0;
    *far_pct_x100 = n ? far * 10000 / n : 0;
}

static void test_golden(void)
{
    golden_t g;
    CHECK(golden_load(&g) == 0);
    if (!g.px) return;
    const char* text = "OIRIA 12:34 Ag?";
    vfont_cfg_t cfg = VFONT_CFG_DEFAULT;
    cfg.size_px = (uint16_t)g.size;
    vfont_t vf;
    CHECK(vfont_build(&vf_display, &cfg, &vf) == ESP_OK);
    long got, want, mean, far;
    compare_golden(&g, text, vfont_fontdata(&vf), 0, 0, &got, &want, &mean, &far);
    printf("golden %d px: ink %ld vs %ld, mean |diff| %ld.%02ld, far %ld.%02ld %%\n", g.size, got, want,
           mean / 100, mean % 100, far / 100, far % 100);
    CHECK(labs(got - want) * 100 <= want * TOL_INK_RATIO_PCT);
    CHECK(mean <= TOL_MEAN_DIFF * 100);
    CHECK(far <= TOL_FAR_PCT * 100);
    /* The comparison has teeth: one pixel off in x or y fails it. */
    for (int k = 0; k < 2; ++k) {
        compare_golden(&g, text, vfont_fontdata(&vf), k == 0, k == 1, &got, &want, &mean, &far);
        printf("  shifted 1 px in %c: mean |diff| %ld.%02ld, far %ld.%02ld %%\n", k ? 'y' : 'x',
               mean / 100, mean % 100, far / 100, far % 100);
        CHECK(mean > TOL_MEAN_DIFF * 100 || far > TOL_FAR_PCT * 100);
    }
    vfont_free(&vf);
    free(g.px);
}

static void test_builds(void)
{
    static const uint16_t sizes[] = { 8, 12, 16, 24, 40, 64, 100 };
    static const uint8_t bpps[3] = { 1, 2, 4 };
    for (size_t s = 0; s < sizeof(sizes) / sizeof(sizes[0]); ++s)
        for (int b = 0; b < 3; ++b) {
            vfont_cfg_t cfg = VFONT_CFG_DEFAULT;
            cfg.size_px = sizes[s];
            cfg.bpp = bpps[b];
            vfont_t vf;
            CHECK(vfont_build(&vf_display, &cfg, &vf) == ESP_OK);
            CHECK(blitmap_font_check(&vf.font) == ESP_OK);
            CHECK(vf.font.glyph_count == vf_display.glyph_count);
            const int base = (vf_display.ascender * sizes[s] + 999) / 1000;
            CHECK(vf.font.baseline == base);
            /* advance of 'A' = round(units * size / upem) */
            const vfont_glyph_src_t* a = &vf_display.glyphs[vfont_src_find(&vf_display, 'A')];
            CHECK(fb_text_width(vfont_fontdata(&vf), 0, "A", 1) == (a->advance * sizes[s] + 500) / 1000);
            vfont_free(&vf);
        }

    /* the same build twice is identical */
    vfont_cfg_t cfg = VFONT_CFG_DEFAULT;
    vfont_t a, b;
    CHECK(vfont_build(&vf_display, &cfg, &a) == ESP_OK && vfont_build(&vf_display, &cfg, &b) == ESP_OK);
    CHECK(a.mem_size == b.mem_size && memcmp(a.mem, b.mem, a.mem_size) == 0);
    vfont_free(&a);
    vfont_free(&b);

    /* subset: digits and ':' are one range (0x30..0x3A), the fallback '?' a second */
    cfg.chars = "12:34 0987656";
    vfont_t d;
    CHECK(vfont_build(&vf_display, &cfg, &d) == ESP_OK);
    CHECK(d.font.glyph_count == 13 && d.font.range_count == 3);   /* ' ', '0'..':', '?' */
    uint16_t gi = 0;
    CHECK(blitmap_glyph_find(&d.font, 'A', &gi) == ESP_ERR_NOT_FOUND);
    CHECK(blitmap_glyph_find(&d.font, '?', &gi) == ESP_OK && d.font.fallback == gi);
    /* a missing character draws the fallback: same width as '?' */
    CHECK(fb_text_width(vfont_fontdata(&d), 0, "A", 1) == fb_text_width(vfont_fontdata(&d), 0, "?", 1));
    vfont_free(&d);
    vfont_free(&d);   /* twice is fine */
    vfont_free(NULL);
}

static void test_errors(void)
{
    vfont_t vf;
    vfont_cfg_t cfg = VFONT_CFG_DEFAULT;
    CHECK(vfont_build(NULL, &cfg, &vf) == ESP_ERR_INVALID_ARG);
    CHECK(vfont_build(&vf_display, &cfg, NULL) == ESP_ERR_INVALID_ARG);
    cfg.bpp = 3;
    CHECK(vfont_build(&vf_display, &cfg, &vf) == ESP_ERR_INVALID_ARG && vf.mem == NULL);
    cfg.bpp = 4;
    cfg.size_px = 0;
    CHECK(vfont_build(&vf_display, &cfg, &vf) == ESP_ERR_INVALID_ARG);
    cfg.size_px = 250;   /* line height over 255 px */
    CHECK(vfont_build(&vf_display, &cfg, &vf) == ESP_ERR_INVALID_SIZE && vf.mem == NULL);
    cfg.size_px = 32;
    cfg.chars = "\xE4\xB8\x80";   /* nothing from the font (the fallback alone still builds) */
    CHECK(vfont_build(&vf_display, &cfg, &vf) == ESP_OK && vf.font.glyph_count == 1);
    vfont_free(&vf);
    cfg.chars = NULL;

    vfont_src_t bad = vf_display;
    bad.version = 9;
    CHECK(vfont_build(&bad, &cfg, &vf) == ESP_ERR_INVALID_VERSION);
    bad = vf_display;
    bad.fallback = 5000;
    CHECK(vfont_build(&bad, &cfg, &vf) == ESP_ERR_INVALID_ARG);

    vfont_glyph_src_t g2[2] = { k_sq_glyphs[0], k_sq_glyphs[0] };   /* same codepoint twice */
    vfont_src_t dup = k_sq;
    dup.glyphs = g2;
    dup.glyph_count = 2;
    CHECK(vfont_build(&dup, &cfg, &vf) == ESP_ERR_INVALID_ARG);
    vfont_glyph_src_t past = k_sq_glyphs[0];
    past.path_len = 200;   /* beyond the path data */
    vfont_src_t pst = k_sq;
    pst.glyphs = &past;
    CHECK(vfont_build(&pst, &cfg, &vf) == ESP_ERR_INVALID_ARG);

    static const char junk[] = "this is not a path";
    vfont_glyph_src_t jg = k_sq_glyphs[0];
    jg.path_len = sizeof(junk) - 1;
    vfont_src_t js = k_sq;
    js.glyphs = &jg;
    js.paths = junk;
    CHECK(vfont_build(&js, &cfg, &vf) == ESP_FAIL && vf.mem == NULL);

    /* Each of the five heap_caps allocations failing in turn (selection,
       plan, font block, SVG text, RGBA). ASan reports anything left
       allocated. nanosvg's own malloc calls are not covered. */
    for (int k = 1; k <= 5; ++k) {
        host_alloc_calls = 0;
        host_fail_alloc_at = k;
        CHECK(vfont_build(&k_sq, &cfg, &vf) == ESP_ERR_NO_MEM && vf.mem == NULL);
        host_fail_alloc_at = 0;
    }
    host_alloc_calls = 0;
    host_fail_alloc_at = 6;   /* past the last one: builds */
    CHECK(vfont_build(&k_sq, &cfg, &vf) == ESP_OK);
    host_fail_alloc_at = 0;
    vfont_free(&vf);
}

int main(void)
{
    CHECK(framebuffer_alloc() == ESP_OK);
    fb_set_sink(sink);
    test_square();
    test_partial();
    test_golden();
    test_builds();
    test_errors();
    printf("%ld checks, %s (%d failures)\n", checks, failures ? "FAILED" : "all passed", failures);
    return failures ? 1 : 0;
}

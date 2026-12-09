// Host unit test for fb_core.c + fb_draw.c + fb_text*.c. Not part of the firmware build.
// From the repo root:
//   (one line) cc -std=gnu11 -O1 -g -Wall -Wextra -fsanitize=address,undefined,alignment
//      -fno-sanitize-recover=all -Ihardware/drivers/lcd/fb/host_test/stubs -I.
//      hardware/drivers/lcd/fb/host_test/test_fb_host.c hardware/drivers/lcd/fb/host_test/stubs/al_scr_host_stub.c hardware/drivers/lcd/fb/fb_core.c
//      hardware/drivers/lcd/fb/fb_draw.c hardware/drivers/lcd/fb/fb_text*.c
//      hardware/drivers/lcd/fb/lcd_color.c hardware/drivers/lcd/blitmap/blitmap.c -o /tmp/fb_test && /tmp/fb_test
// Exit code 0 when every check passes. The FreeRTOS/IDF headers are
// single-threaded stubs (host_test/stubs), so this checks logic, not timing.
#include "hardware/drivers/lcd/fb/fb_core.h"
#include "hardware/drivers/lcd/fb/fb_draw.h"

#include <stdio.h>
#include <string.h>

int host_log_errors = 0;
int host_fail_alloc_at = 0;
int host_alloc_calls = 0;
static int failures = 0;

#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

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

static fb_run_t g_runs[FB_MAX_RUNS];
static uint16_t g_n = 0;
static int g_calls = 0;
static esp_err_t g_ret = ESP_OK;

static esp_err_t cap_sink(const uint16_t* front, const fb_run_t* runs, uint16_t n)
{
    (void)front;
    memcpy(g_runs, runs, n * sizeof(fb_run_t));
    g_n = n;
    g_calls++;
    return g_ret;
}

/* Does the run list cover pixel (x, y)? */
static int covered(int x, int y)
{
    for (int i = 0; i < g_n; i++)
        if (x >= g_runs[i].x0 && x <= g_runs[i].x1 && y >= g_runs[i].y0 && y <= g_runs[i].y1) return 1;
    return 0;
}

/* Bounding box of pixels != bg. Returns 0 if none. */
static int pix_bbox(uint16_t bg, int* x0, int* y0, int* x1, int* y1)
{
    int f = 0;
    *x0 = SCREEN_W; *y0 = SCREEN_H; *x1 = -1; *y1 = -1;
    for (int y = 0; y < SCREEN_H; y++)
        for (int x = 0; x < SCREEN_W; x++)
            if (framebuffer[y * SCREEN_W + x] != bg) {
                f = 1;
                if (x < *x0) *x0 = x;
                if (x > *x1) *x1 = x;
                if (y < *y0) *y0 = y;
                if (y > *y1) *y1 = y;
            }
    return f;
}

/* Every changed pixel must be inside the marked runs. */
static int all_changed_covered(uint16_t bg)
{
    for (int y = 0; y < SCREEN_H; y++)
        for (int x = 0; x < SCREEN_W; x++)
            if (framebuffer[y * SCREEN_W + x] != bg && !covered(x, y)) return 0;
    return 1;
}

static void reset_frame(void)
{
    memset(framebuffer, 0, SCREEN_W * SCREEN_H * 2);
    fb_present_sync();   /* drain marks */
    g_n = 0;
}

/* 95 solid 6x8 cells from ' ' (blitmap CELLS layout, 1 byte per row). */
static const uint8_t solid_bits[95 * 8] = { [0 ... 95 * 8 - 1] = 0x3F };
static const blitmap_range_t solid_ranges[] = { { 0x20, 95, 0 } };
static const blitmap_font_t solid_bm = {
    .version = BLITMAP_FORMAT_VERSION, .bpp = BLITMAP_BPP_1,
    .flags = BLITMAP_FLAG_CELLS | BLITMAP_FLAG_FIXED,
    .cell_w = 6, .cell_h = 8, .line_h = 8, .baseline = 7,
    .glyph_count = 95, .range_count = 1, .fallback = BLITMAP_NO_GLYPH,
    .bitmap_size = sizeof(solid_bits), .ranges = solid_ranges, .glyphs = NULL,
    .bitmap = solid_bits, .name = "solid",
};

int main(void)
{
    /* --- allocation failure leaves nothing behind, primitives are safe --- */
    host_fail_alloc_at = 2; host_alloc_calls = 0;
    CHECK(framebuffer_alloc() == ESP_ERR_NO_MEM);
    CHECK(framebuffer == NULL && framebuffer_front == NULL);
    CHECK(!fb_ready());
    fb_clear(0xFFFF); fb_rect(true, 1, 0, 0, 10, 10, 1, 2); fb_circle(5, 5, 3, plain, 1, 2);
    draw_text_at(0, 0, 0, "x", 1, 1, false, 0, (fontdata){&solid_bm, false});
    CHECK(fb_present() == ESP_ERR_INVALID_STATE);
    host_fail_alloc_at = 0;

    CHECK(framebuffer_alloc() == ESP_OK);
    CHECK(framebuffer && framebuffer_front);
    CHECK(((uintptr_t)framebuffer & 15) == 0 && ((uintptr_t)framebuffer_front & 15) == 0);
    CHECK(framebuffer_alloc() == ESP_OK);   /* idempotent */

    /* --- no sink: marks are kept --- */
    CHECK(fb_present_sync() == ESP_ERR_INVALID_STATE);
    fb_set_sink(cap_sink);
    CHECK(fb_present_sync() == ESP_OK);
    CHECK(g_n == 1 && g_runs[0].x0 == 0 && g_runs[0].y0 == 0 &&
          g_runs[0].x1 == SCREEN_W - 1 && g_runs[0].y1 == SCREEN_H - 1);
    g_calls = 0;
    CHECK(fb_present_sync() == ESP_OK && g_calls == 0);   /* nothing dirty */

    /* --- rect: color contract, dirty rect, front copy --- */
    lcd_set_byteswap(true);
    fb_rect(true, 0, 10, 10, 5, 5, 0xF800, 0);
    CHECK(framebuffer[10 * SCREEN_W + 10] == 0x00F8);
    CHECK(fb_present_sync() == ESP_OK);
    CHECK(g_n == 1 && g_runs[0].x0 == 8 && g_runs[0].x1 == 15 && g_runs[0].y0 == 10 && g_runs[0].y1 == 14);
    CHECK(framebuffer_front[12 * SCREEN_W + 12] == 0x00F8);
    CHECK(framebuffer_front[12 * SCREEN_W + 9] == 0);

    /* --- odd x / odd width fill touches nothing outside (alignment path) --- */
    reset_frame();
    for (int x = 0; x < 4; x++) for (int w = 1; w < 6; w++) {
        memset(framebuffer, 0, SCREEN_W * SCREEN_H * 2);
        fb_rect(true, 0, 21 + x, 3, w, 1, 0x1234, 0);
        int a, b, c, d;
        CHECK(pix_bbox(0, &a, &b, &c, &d) && a == 21 + x && c == 21 + x + w - 1 && b == 3 && d == 3);
    }
    /* Widths around the 128-bit threshold, every alignment of the row start. */
    for (int x = 0; x < 16; x++) for (int w = 31; w <= 40; w++) {
        memset(framebuffer, 0, SCREEN_W * SCREEN_H * 2);
        fb_rect(true, 0, x, 4, w, 1, 0x1234, 0);
        int a, b, c, d;
        CHECK(pix_bbox(0, &a, &b, &c, &d) && a == x && c == x + w - 1 && b == 4 && d == 4);
        CHECK(framebuffer[4 * SCREEN_W + x] == framebuffer[4 * SCREEN_W + x + w / 2]);
        CHECK(framebuffer[4 * SCREEN_W + x] == framebuffer[4 * SCREEN_W + x + w - 1]);
        if (x > 0) CHECK(framebuffer[4 * SCREEN_W + x - 1] == 0);
        CHECK(framebuffer[4 * SCREEN_W + x + w] == 0);
    }
    reset_frame();

    /* --- dashed border has a bottom edge --- */
    fb_rect_border(false, 2, 30, 30, 40, 20, 0xFFFF, 0x0001, 4);
    CHECK(framebuffer[(30 + 20 - 1) * SCREEN_W + 31] != 0);
    CHECK(framebuffer[(30 + 20 - 2) * SCREEN_W + 31] != 0);
    CHECK(framebuffer[(30 + 10) * SCREEN_W + 50] == 0);   /* hollow */
    fb_present_sync();
    CHECK(all_changed_covered(0));
    reset_frame();

    /* --- async present / push service / token --- */
    fb_rect(true, 0, 100, 100, 3, 3, 0xFFFF, 0);
    g_calls = 0;
    CHECK(fb_present() == ESP_OK);
    CHECK(g_calls == 0);                                 /* not sent yet */
    fb_rect(true, 0, 0, 0, 3, 3, 0xFFFF, 0);
    CHECK(fb_present() == ESP_ERR_TIMEOUT);              /* previous push still pending */
    CHECK(fb_push_service(10) == ESP_OK && g_calls == 1);
    CHECK(g_n == 1 && g_runs[0].y0 == 100);
    CHECK(fb_push_service(10) == ESP_ERR_TIMEOUT);       /* nothing pending */
    CHECK(fb_present() == ESP_OK);                       /* the mark that timed out is still there */
    CHECK(fb_push_service(10) == ESP_OK && g_n == 1 && g_runs[0].y0 == 0);

    /* --- sink error re-marks the runs --- */
    fb_rect(true, 0, 50, 60, 2, 2, 0xFFFF, 0);
    g_ret = ESP_FAIL;
    CHECK(fb_present_sync() == ESP_FAIL);
    g_ret = ESP_OK;
    CHECK(fb_present_sync() == ESP_OK && g_n == 1 && g_runs[0].y0 == 60 && g_runs[0].y1 == 61);

    /* --- front acquire blocks presents --- */
    fb_rect(true, 0, 1, 1, 1, 1, 0xFFFF, 0);
    CHECK(fb_front_acquire(10) == ESP_OK);
    CHECK(fb_present_sync() == ESP_ERR_TIMEOUT);
    fb_front_release();
    CHECK(fb_present_sync() == ESP_OK);
    reset_frame();

    /* --- far-apart rects on the same rows: two bands, one run per row block --- */
    fb_mark_rect_dirty(0, 5, 3, 9);
    fb_mark_rect_dirty(230, 5, 239, 9);
    fb_present_sync();
    CHECK(g_n == 1 && g_runs[0].x0 == 0 && g_runs[0].x1 == SCREEN_W - 1);   /* one row's union per run */
    fb_mark_rect_dirty(0, 20, 7, 20);
    fb_mark_rect_dirty(200, 21, 239, 40);
    fb_present_sync();
    CHECK(g_n == 2);                                      /* merging would waste > slack */

    /* --- rotated text: exact AABB, everything drawn is marked --- */
    const fontdata fd = { &solid_bm, false };
    const uint8_t angles[4] = {0, 4, 8, 12};
    for (int i = 0; i < 4; i++) {
        reset_frame();
        draw_text_at(angles[i], 120, 140, "AB\n", 0xFFFF, 2, false, 0, fd);
        int a, b, c, d, e, f, g, h;
        CHECK(pix_bbox(0, &a, &b, &c, &d));
        /* 2 glyphs drawn; the '\n' only starts an empty second line */
        CHECK(fb_text_rect_aabb(angles[i], 120, 140, 0, 0, 2 * 6, 8, 2, &e, &f, &g, &h));
        CHECK(a == e && b == f && c == g && d == h);
        fb_present_sync();
        CHECK(all_changed_covered(0));
    }

    /* --- circle --- */
    reset_frame();
    fb_circle(100, 100, 10, plain, 0xFFFF, 0);
    { int a, b, c, d; CHECK(pix_bbox(0, &a, &b, &c, &d) && a == 90 && c == 110 && b == 90 && d == 110); }
    CHECK(framebuffer[100 * SCREEN_W + 100] != 0);
    fb_present_sync(); CHECK(all_changed_covered(0));
    reset_frame();
    fb_circle(100, 100, 10, border_only, 0, 0xFFFF);
    CHECK(framebuffer[100 * SCREEN_W + 100] == 0 && framebuffer[100 * SCREEN_W + 110] != 0);
    fb_present_sync(); CHECK(all_changed_covered(0));
    reset_frame();
    fb_circle(0, 0, 300, plainAndBorder, 0x1111, 0x2222);   /* clipped, covers screen */
    CHECK(framebuffer[0] == lcd_color(0x1111));   /* center pixel is fill */
    fb_present_sync();
    reset_frame();
    int errs = host_log_errors;
    fb_circle(50, 50, 5, dots, 1, 1);
    CHECK(host_log_errors == errs + 1);
    { int a, b, c, d; CHECK(!pix_bbox(0, &a, &b, &c, &d)); }

    /* --- triangle --- */
    reset_frame();
    fb_triangle(10, 10, 60, 20, 30, 70, plain, 0xFFFF, 0);
    { int a, b, c, d; CHECK(pix_bbox(0, &a, &b, &c, &d) && a == 10 && c == 60 && b == 10 && d == 70); }
    CHECK(framebuffer[30 * SCREEN_W + 33] != 0);   /* interior */
    fb_present_sync(); CHECK(all_changed_covered(0));
    reset_frame();
    fb_triangle(-5000, -5000, 50000, 10, 10, 50000, plainAndBorder, 0xFFFF, 0x1);   /* clamps, no overflow */
    fb_present_sync();
    reset_frame();
    fb_triangle(5, 5, 5, 5, 5, 5, plain, 0xFFFF, 0);
    CHECK(framebuffer[5 * SCREEN_W + 5] != 0);

    /* --- n-gon --- */
    for (int s = 3; s <= 12; s++) {
        reset_frame();
        fb_ngon(120, 140, 40, (uint8_t)s, plainAndBorder, 0xFFFF, 0x0001);
        int a, b, c, d;
        CHECK(pix_bbox(0, &a, &b, &c, &d));
        CHECK(a >= 80 && c <= 160 && b >= 100 && d <= 180);
        CHECK(b == 100);                               /* first vertex points up */
        CHECK(framebuffer[140 * SCREEN_W + 120] != 0); /* center filled */
        fb_present_sync(); CHECK(all_changed_covered(0));
    }
    errs = host_log_errors;
    reset_frame();
    fb_ngon(120, 140, 40, 2, plain, 0xFFFF, 0);
    CHECK(host_log_errors == errs + 1);

    /* --- line clipping --- */
    reset_frame();
    fb_line(-1000, -1000, 1000, 1000, 0xFFFF);
    CHECK(framebuffer[50 * SCREEN_W + 50] != 0);
    fb_present_sync(); CHECK(all_changed_covered(0));

    /* --- bitmap contract: host order in, swapped when lcd_byteswap --- */
    reset_frame();
    uint16_t bmp[4] = {0xF800, 0x07E0, 0x001F, 0xFFFF};
    fb_draw_bitmap(-1, 0, 2, 2, bmp);   /* left column clipped */
    CHECK(framebuffer[0] == 0xE007 && framebuffer[SCREEN_W] == 0xFFFF);
    lcd_set_byteswap(false);
    fb_draw_bitmap(0, 0, 2, 2, bmp);
    CHECK(framebuffer[0] == 0xF800);
    lcd_set_byteswap(true);

    /* --- delete --- */
    CHECK(framebuffer_delete() == ESP_OK);
    CHECK(framebuffer == NULL && framebuffer_front == NULL);
    CHECK(framebuffer_delete() == ESP_ERR_INVALID_STATE);
    fb_rect(true, 0, 0, 0, 5, 5, 1, 1);
    fb_draw_bitmap(0, 0, 2, 2, bmp);
    CHECK(framebuffer_alloc() == ESP_OK);
    CHECK(framebuffer_delete() == ESP_OK);

    printf("%s (%d failures)\n", failures ? "FAILED" : "all passed", failures);
    return failures ? 1 : 0;
}

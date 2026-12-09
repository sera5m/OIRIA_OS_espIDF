/*
 * fb_draw.c - generic drawing primitives (moved out of the old single-file
 * st7789v2 driver; renames in st7789v2/st7789v2_notes.md). Integer only. Writes `framebuffer` (the back buffer)
 * and marks the bounding box of every shape dirty. See fb_notes.md.
 */
#include "fb_draw.h"
#include "fb_draw_internal.h"

#include <string.h>
#include <stdlib.h>
#include "esp_log.h"
#include "code_stuff/precomputed_math/unit_circle_i16.h"
#ifndef M_PI
#define M_PI 3.141592653589 //JPL uses exactly 15 decimal places of pi. fuck i need more than 12 for?
#endif

static const char* TAG = "fb_draw";

/* Coordinates are clamped to this before products are formed, so
   (dx * dy) fits int32 in the triangle edge interpolation. */
#define FB_COORD_LIMIT 16383
/* Phase of the first n-gon vertex: 3/4 turn, where sin = -1 (straight up
   on screen, y grows down). */
#define FB_NGON_PHASE_TOP 0xC0000000u
#define FB_NGON_MIN_SIDES 3
/* Q15 fixed point: multiply by Q15, add half, shift back. */
#define FB_Q15_SHIFT 15

/* Same-type alias so a 32-bit store into a uint16_t buffer is not a strict
   aliasing violation. */
typedef uint32_t __attribute__((may_alias)) fb_u32_alias_t;

static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }
static inline int iclamp(int v) { return v < -FB_COORD_LIMIT ? -FB_COORD_LIMIT : (v > FB_COORD_LIMIT ? FB_COORD_LIMIT : v); }

// ===================================================================
// FAST FILL HELPER
// ===================================================================

/* Pixels in one row fill. At or above this, fill_row uses 128-bit stores.
   Under it, the alignment peel costs more than the wider store saves.
   32 px is four 16-byte stores. Not timed on the panel. */
static const int net_speedup_min_fillThreshold = 32;

/* Aligned fill: one 16-bit store if dst is not 4-byte aligned, then 32-bit
   stores, then one 16-bit tail store. `color` is already in framebuffer
   order. */
static void fill_row32(uint16_t* dst, int width, uint16_t color)
{
    if (width <= 0) return;
    if ((uintptr_t)dst & 2u) {
        *dst++ = color;
        if (--width == 0) return;
    }
    const uint32_t c32 = ((uint32_t)color << 16) | color;
    fb_u32_alias_t* d32 = (fb_u32_alias_t*)(void*)dst;
    const int words = width / 2;
    for (int i = 0; i < words; i++) {
        d32[i] = c32;
    }
    if (width & 1) {
        dst[width - 1] = color;
    }
}

#if defined(CONFIG_IDF_TARGET_ESP32S3)
/* 16-byte stores. dst is 16-byte aligned, n128 > 0, each step is 8 pixels.
   The S3 enables the PIE coprocessor on the first of these in a task.
   q0 is not a clobber: the compiler does not know the Q registers, and it
   does not use them either. */
static void fill_row128_body(uint16_t* dst, int n128, uint32_t c32)
{
    uint32_t pat[4] __attribute__((aligned(16)));
    pat[0] = pat[1] = pat[2] = pat[3] = c32;
    uint8_t* d = (uint8_t*)dst;
    const uint32_t* patp = pat;
    __asm__ __volatile__(
        "ee.vld.128.ip q0, %[pat], 0\n"
        "1:\n"
        "ee.vst.128.ip q0, %[dst], 16\n"
        "addi %[n], %[n], -1\n"
        "bnez %[n], 1b\n"
        : [dst] "+r"(d), [n] "+r"(n128)
        : [pat] "r"(patp)
        : "memory"
    );
}
#elif defined(__SIZEOF_INT128__)
typedef unsigned __int128 __attribute__((may_alias)) fb_u128_alias_t;

static void fill_row128_body(uint16_t* dst, int n128, uint32_t c32)
{
    const fb_u128_alias_t chunk =
        (fb_u128_alias_t)c32
        | ((fb_u128_alias_t)c32 << 32)
        | ((fb_u128_alias_t)c32 << 64)
        | ((fb_u128_alias_t)c32 << 96);
    fb_u128_alias_t* d = (fb_u128_alias_t*)(void*)dst;
    for (int i = 0; i < n128; i++) d[i] = chunk;
}
#else
static void fill_row128_body(uint16_t* dst, int n128, uint32_t c32)
{
    fb_u32_alias_t* d = (fb_u32_alias_t*)(void*)dst;
    const int words = n128 * 4;
    for (int i = 0; i < words; i++) d[i] = c32;
}
#endif

/* Peel to 16 bytes, 128-bit body, scalar tail. Same pixels as fill_row32. */
static void fill_row128(uint16_t* dst, int width, uint16_t color)
{
    if (width <= 0) return;
    const uint32_t c32 = ((uint32_t)color << 16) | color;
    while (((uintptr_t)dst & 15u) && width > 0) {
        *dst++ = color;
        width--;
    }
    const int n128 = width / 8;
    if (n128 > 0) {
        fill_row128_body(dst, n128, c32);
#if defined(CONFIG_IDF_TARGET_ESP32S3)
        /* One line in idf.py monitor the first time a 128-bit fill returns.
           No line means it died in the store. */
        static int announced;
        if (!announced) {
            announced = 1;
            ESP_LOGI(TAG, "128-bit fill returned");
        }
#endif
        dst += n128 * 8;
        width -= n128 * 8;
    }
    if (width > 0) fill_row32(dst, width, color);
}

static inline void fill_row(uint16_t* dst, int width, uint16_t color)
{
    if (width >= net_speedup_min_fillThreshold) fill_row128(dst, width, color);
    else fill_row32(dst, width, color);
}

// ===================================================================
// CLIP REGION
// ===================================================================

/* The whole screen, no mask. Inclusive box. */
static fb_clip_t s_clip = { 0, 0, SCREEN_W - 1, SCREEN_H - 1, NULL };

esp_err_t fb_clip_set(const fb_clip_t* clip)
{
    if (!clip) return ESP_ERR_INVALID_ARG;
    fb_clip_t c = *clip;
    if (c.x0 < 0) c.x0 = 0;
    if (c.y0 < 0) c.y0 = 0;
    if (c.x1 > SCREEN_W - 1) c.x1 = SCREEN_W - 1;
    if (c.y1 > SCREEN_H - 1) c.y1 = SCREEN_H - 1;
    s_clip = c;   /* x0 > x1 or y0 > y1 is an empty clip: nothing draws */
    return ESP_OK;
}

void fb_clip_reset(void)
{
    s_clip.x0 = 0;
    s_clip.y0 = 0;
    s_clip.x1 = SCREEN_W - 1;
    s_clip.y1 = SCREEN_H - 1;
    s_clip.mask = NULL;
}

fb_clip_t fb_clip_get(void)
{
    return s_clip;
}

static inline bool clip_test(int x, int y)
{
    if (x < s_clip.x0 || x > s_clip.x1 || y < s_clip.y0 || y > s_clip.y1) return false;
    if (!s_clip.mask) return true;
    return (s_clip.mask[(size_t)y * FB_CLIP_MASK_STRIDE + (x >> 3)] >> (x & 7)) & 1u;
}

bool fb_clip_test(int x, int y)
{
    return clip_test(x, y);
}

int fb_clip_next_run(int y, int x, int x1, int* run_end)
{
    const int none = x1 + 1;
    if (y < s_clip.y0 || y > s_clip.y1) return none;
    if (x < s_clip.x0) x = s_clip.x0;
    const int xe = x1 < s_clip.x1 ? x1 : s_clip.x1;
    if (x > xe) return none;
    if (!s_clip.mask) {
        *run_end = xe;
        return x;
    }
    const uint8_t* row = s_clip.mask + (size_t)y * FB_CLIP_MASK_STRIDE;
    /* First set bit at or after x. */
    while (x <= xe) {
        const unsigned b = (unsigned)row[x >> 3] >> (x & 7);
        if (b == 0) { x = (x | 7) + 1; continue; }
        x += __builtin_ctz(b);
        break;
    }
    if (x > xe) return none;
    /* First clear bit after it. */
    int p = x + 1;
    while (p <= xe) {
        const unsigned b = ((unsigned)~row[p >> 3] & 0xFFu) >> (p & 7);
        if (b == 0) { p = (p | 7) + 1; continue; }
        p += __builtin_ctz(b);
        break;
    }
    *run_end = (p - 1 < xe) ? p - 1 : xe;
    return x;
}

void fb_clip_mark_dirty(int x0, int y0, int x1, int y1)
{
    if (x0 < s_clip.x0) x0 = s_clip.x0;
    if (y0 < s_clip.y0) y0 = s_clip.y0;
    if (x1 > s_clip.x1) x1 = s_clip.x1;
    if (y1 > s_clip.y1) y1 = s_clip.y1;
    if (x0 > x1 || y0 > y1) return;
    fb_mark_rect_dirty(x0, y0, x1, y1);
}

/* Most writable runs one row can have: every other pixel. */
#define FB_CLIP_MAX_RUNS ((SCREEN_W + 1) / 2)

typedef struct {
    int16_t x0, x1;
} clip_run_t;

/* Runs of row y in x0..x1. Returns the count. */
static int row_runs(int y, int x0, int x1, clip_run_t* out)
{
    int n = 0;
    int e = 0;
    for (int s = fb_clip_next_run(y, x0, x1, &e); s <= x1; s = fb_clip_next_run(y, e + 1, x1, &e)) {
        out[n].x0 = (int16_t)s;
        out[n].x1 = (int16_t)e;
        n++;
        if (e >= x1) break;
    }
    return n;
}

esp_err_t fb_clip_for_each_rect(int x0, int y0, int x1, int y1,
                                fb_clip_rect_fn fn, void* ctx)
{
    if (!fn) return ESP_ERR_INVALID_ARG;
    if (y0 < s_clip.y0) y0 = s_clip.y0;
    if (y1 > s_clip.y1) y1 = s_clip.y1;
    if (x0 > x1 || y0 > y1) return ESP_OK;

    /* Two run lists, swapped per row. Static: the clip is state of the one
       drawing task, so this is not re-entered (fn must not call it). */
    static clip_run_t runs_a[FB_CLIP_MAX_RUNS];
    static clip_run_t runs_b[FB_CLIP_MAX_RUNS];
    static bool busy = false;
    if (busy) {
        ESP_LOGE(TAG, "fb_clip_for_each_rect: re-entered from its callback");
        return ESP_ERR_INVALID_STATE;
    }
    busy = true;

    clip_run_t* prev = runs_a;
    clip_run_t* cur  = runs_b;
    int prev_n = 0;
    int start_y = y0;   /* first row of the pending rects in prev */
    esp_err_t err = ESP_OK;

    for (int y = y0; y <= y1 + 1 && err == ESP_OK; ++y) {
        const int n = (y <= y1) ? row_runs(y, x0, x1, cur) : 0;
        bool same = (y <= y1) && (n == prev_n);
        for (int i = 0; same && i < n; ++i) {
            same = cur[i].x0 == prev[i].x0 && cur[i].x1 == prev[i].x1;
        }
        if (same) continue;
        /* Flush the rects that ended on row y - 1. */
        for (int i = 0; i < prev_n && err == ESP_OK; ++i) {
            err = fn(prev[i].x0, start_y, prev[i].x1, y - 1, ctx);
        }
        clip_run_t* t = prev; prev = cur; cur = t;
        prev_n = n;
        start_y = y;
    }
    busy = false;
    return err;
}

/* fb_mark_rect_dirty cut to the clip box. */
static inline void mark_clipped(int x0, int y0, int x1, int y1)
{
    fb_clip_mark_dirty(x0, y0, x1, y1);
}

/* Clipped horizontal span x0..x1 (inclusive) on row y. No dirty mark. */
static inline void hspan(int x0, int x1, int y, uint16_t c)
{
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    int e = 0;
    for (int s = fb_clip_next_run(y, x0, x1, &e); s <= x1; s = fb_clip_next_run(y, e + 1, x1, &e)) {
        fill_row(&framebuffer[(size_t)y * SCREEN_W + s], e - s + 1, c);
        if (e >= x1) break;
    }
}

/* Clipped filled box, inclusive. No dirty mark. */
static void fill_box(int x0, int y0, int x1, int y1, uint16_t c)
{
    if (x0 > x1 || y0 > y1) return;
    if (y0 < s_clip.y0) y0 = s_clip.y0;
    if (y1 > s_clip.y1) y1 = s_clip.y1;
    for (int y = y0; y <= y1; ++y) hspan(x0, x1, y, c);
}

void fb_internal_fill_row(uint16_t* dst, int width, uint16_t fb_color)
{
    fill_row(dst, width, fb_color);
}

void fb_internal_fill_box(int x0, int y0, int x1, int y1, uint16_t fb_color)
{
    fill_box(x0, y0, x1, y1, fb_color);
}

static inline void put_px(int x, int y, uint16_t c)
{
    if (clip_test(x, y))
        framebuffer[(size_t)y * SCREEN_W + x] = c;
}

/* Bresenham line, clipped per pixel, no dirty mark. */
static void line_raw(int x0, int y0, int x1, int y1, uint16_t color)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    while (1) {
        put_px(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

/* Mode dispatch: which parts of a shape to draw. */
typedef struct {
    bool fill;
    bool border;
} shape_parts_t;

static esp_err_t shape_parts(shapefillpattern mode, shape_parts_t* out)
{
    switch (mode) {
        case plain:          out->fill = true;  out->border = false; return ESP_OK;
        case border_only:    out->fill = false; out->border = true;  return ESP_OK;
        case plainAndBorder: out->fill = true;  out->border = true;  return ESP_OK;
        default:
            ESP_LOGE(TAG, "fill pattern %d not implemented", (int)mode);
            return ESP_ERR_NOT_SUPPORTED;
    }
}

// ===================================================================
// CLEAR / RECT / LINE / BITMAP
// ===================================================================

void fb_clear(uint16_t color)
{
    if (!framebuffer) return;
    color = lcd_color(color);
    if (!s_clip.mask && s_clip.x0 == 0 && s_clip.y0 == 0 &&
        s_clip.x1 == SCREEN_W - 1 && s_clip.y1 == SCREEN_H - 1) {
        fill_row(framebuffer, SCREEN_W * SCREEN_H, color);
        fb_mark_all_dirty();
        return;
    }
    fill_box(s_clip.x0, s_clip.y0, s_clip.x1, s_clip.y1, color);
    mark_clipped(s_clip.x0, s_clip.y0, s_clip.x1, s_clip.y1);
}

/* Rect geometry: clamp the size so x + w cannot overflow, and the border
   thickness to half the smaller side. Returns false for an empty rect. */
static bool rect_geom(int* x, int* y, int* w, int* h, int* bt)
{
    if (*w <= 0 || *h <= 0) return false;
    *x = iclamp(*x);
    *y = iclamp(*y);
    *w = imin(*w, 2 * FB_COORD_LIMIT);
    *h = imin(*h, 2 * FB_COORD_LIMIT);
    if (*bt * 2 > *w) *bt = *w / 2;
    if (*bt * 2 > *h) *bt = *h / 2;
    return true;
}

void fb_rect(bool isfilled, uint16_t borderThickness,
    int x, int y, int w, int h,
    uint16_t color, uint16_t secondarycolor)
{
    if (!framebuffer) return;
    int bt = borderThickness;
    if (!rect_geom(&x, &y, &w, &h, &bt)) return;
    color = lcd_color(color);
    secondarycolor = lcd_color(secondarycolor);
    const int x1 = x + w - 1, y1 = y + h - 1;

    // Border: top, bottom, then the left/right sides between them.
    // Placed on the rect as given and clipped after, so an off-screen edge
    // is not redrawn at the screen edge.
    if (bt > 0) {
        fill_box(x, y, x1, y + bt - 1, secondarycolor);
        fill_box(x, y1 - bt + 1, x1, y1, secondarycolor);
        fill_box(x, y + bt, x + bt - 1, y1 - bt, secondarycolor);
        fill_box(x1 - bt + 1, y + bt, x1, y1 - bt, secondarycolor);
    }
    // Fill
    // (the esp_task_wdt_reset() that was in the fill loop moved to the task
    //  loops; a draw primitive should not feed the watchdog)
    if (isfilled) {
        fill_box(x + bt, y + bt, x1 - bt, y1 - bt, color);
    }
    mark_clipped(x, y, x1, y1);
}

/* Dashed horizontal row y, x0..x1, phase counted from xorigin. */
static void dash_row(int y, int x0, int x1, int xorigin, int period, int seg,
                     uint16_t a, uint16_t b)
{
    int e = 0;
    for (int s = fb_clip_next_run(y, x0, x1, &e); s <= x1; s = fb_clip_next_run(y, e + 1, x1, &e)) {
        uint16_t* dst = &framebuffer[(size_t)y * SCREEN_W];
        for (int px = s; px <= e; ++px) {
            dst[px] = (((px - xorigin) % period) >= seg) ? b : a;
        }
        if (e >= x1) break;
    }
}

void fb_rect_border(bool isfilled, uint16_t borderThickness,
                    int x, int y, int w, int h,
                    uint16_t colorA, uint16_t colorB, uint8_t segment_len)
{
    if (!framebuffer) return;
    int bt = borderThickness;
    if (!rect_geom(&x, &y, &w, &h, &bt)) return;
    colorA = lcd_color(colorA);
    colorB = lcd_color(colorB);
    if (segment_len < 1) segment_len = 1;
    const int seg = segment_len;
    const int period = seg * 2;
    const int x1 = x + w - 1, y1 = y + h - 1;

    // Top & Bottom: dash phase runs along x from the rect's left edge.
    for (int py = imax(y, s_clip.y0); py <= imin(y + bt - 1, s_clip.y1); py++)
        dash_row(py, x, x1, x, period, seg, colorA, colorB);
    for (int py = imax(y1 - bt + 1, s_clip.y0); py <= imin(y1, s_clip.y1); py++)
        dash_row(py, x, x1, x, period, seg, colorA, colorB);

    // Left & Right: dash phase runs along y from the rect's top edge.
    for (int py = imax(y + bt, s_clip.y0); py <= imin(y1 - bt, s_clip.y1); py++) {
        const uint16_t c = (((py - y) % period) >= seg) ? colorB : colorA;
        hspan(x, x + bt - 1, py, c);
        hspan(x1 - bt + 1, x1, py, c);
    }

    // Fill
    if (isfilled) {
        fill_box(x + bt, y + bt, x1 - bt, y1 - bt, colorA);
    }
    mark_clipped(x, y, x1, y1);
}

void fb_line(int x0, int y0, int x1, int y1, uint16_t color)
{
    if (!framebuffer) return;
    color = lcd_color(color);
    x0 = iclamp(x0); y0 = iclamp(y0); x1 = iclamp(x1); y1 = iclamp(y1);
    line_raw(x0, y0, x1, y1, color);
    mark_clipped(imin(x0, x1), imin(y0, y1), imax(x0, x1), imax(y0, y1));
}

void fb_draw_bitmap(int dst_x, int dst_y, int w, int h, const uint16_t* bitmap)
{
    if (!framebuffer || !bitmap || w <= 0 || h <= 0) return;
    dst_x = iclamp(dst_x);
    dst_y = iclamp(dst_y);

    const int x1 = dst_x + w - 1;
    const int ys = imax(dst_y, s_clip.y0);
    const int ye = imin(dst_y + h - 1, s_clip.y1);
    for (int y = ys; y <= ye; y++) {
        const uint16_t* srow = &bitmap[(size_t)(y - dst_y) * w];
        int e = 0;
        for (int s = fb_clip_next_run(y, dst_x, x1, &e); s <= x1; s = fb_clip_next_run(y, e + 1, x1, &e)) {
            uint16_t* dst = &framebuffer[(size_t)y * SCREEN_W + s];
            const uint16_t* src = srow + (s - dst_x);
            const int n = e - s + 1;
            if (lcd_byteswap) {
                for (int i = 0; i < n; ++i) dst[i] = lcd_color(src[i]);
            } else {
                memcpy(dst, src, (size_t)n * sizeof(uint16_t));
            }
            if (e >= x1) break;
        }
    }
    mark_clipped(dst_x, dst_y, x1, dst_y + h - 1);
}

// ===================================================================
// CIRCLE (midpoint), TRIANGLE (scanline), N-GON (triangle fan)
// ===================================================================

static void circle_fill(int cx, int cy, int r, uint16_t c)
{
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
        hspan(cx - x, cx + x, cy + y, c);
        hspan(cx - x, cx + x, cy - y, c);
        hspan(cx - y, cx + y, cy + x, c);
        hspan(cx - y, cx + y, cy - x, c);
        y++;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

static void circle_outline(int cx, int cy, int r, uint16_t c)
{
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
        put_px(cx + x, cy + y, c); put_px(cx - x, cy + y, c);
        put_px(cx + x, cy - y, c); put_px(cx - x, cy - y, c);
        put_px(cx + y, cy + x, c); put_px(cx - y, cy + x, c);
        put_px(cx + y, cy - x, c); put_px(cx - y, cy - x, c);
        y++;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

void fb_circle(int cx, int cy, int r, shapefillpattern mode,
               uint16_t fillColor, uint16_t borderColor)
{
    if (!framebuffer || r < 0) return;
    shape_parts_t parts;
    if (shape_parts(mode, &parts) != ESP_OK) return;
    cx = iclamp(cx); cy = iclamp(cy);
    r = imin(r, FB_COORD_LIMIT);
    if (parts.fill)   circle_fill(cx, cy, r, lcd_color(fillColor));
    if (parts.border) circle_outline(cx, cy, r, lcd_color(borderColor));
    mark_clipped(cx - r, cy - r, cx + r, cy + r);
}

/* Scanline fill. Rows outside the screen are skipped, so the cost is the
   clipped height. Edge x is interpolated per row in integers. */
static void triangle_fill(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c)
{
    int t;
    if (y0 > y1) { t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }
    if (y1 > y2) { t = y1; y1 = y2; y2 = t; t = x1; x1 = x2; x2 = t; }
    if (y0 > y1) { t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }

    if (y0 == y2) {
        hspan(imin(x0, imin(x1, x2)), imax(x0, imax(x1, x2)), y0, c);
        return;
    }
    const int ys = imax(y0, s_clip.y0);
    const int ye = imin(y2, s_clip.y1);
    for (int y = ys; y <= ye; ++y) {
        const int xa = x0 + (x2 - x0) * (y - y0) / (y2 - y0);
        int xb;
        if (y < y1) {
            xb = x0 + (x1 - x0) * (y - y0) / (y1 - y0);
        } else if (y2 == y1) {
            xb = x1;
        } else {
            xb = x1 + (x2 - x1) * (y - y1) / (y2 - y1);
        }
        hspan(xa, xb, y, c);
    }
}

void fb_triangle(int x0, int y0, int x1, int y1, int x2, int y2,
                 shapefillpattern mode, uint16_t fillColor, uint16_t borderColor)
{
    if (!framebuffer) return;
    shape_parts_t parts;
    if (shape_parts(mode, &parts) != ESP_OK) return;
    x0 = iclamp(x0); y0 = iclamp(y0);
    x1 = iclamp(x1); y1 = iclamp(y1);
    x2 = iclamp(x2); y2 = iclamp(y2);
    if (parts.fill) triangle_fill(x0, y0, x1, y1, x2, y2, lcd_color(fillColor));
    if (parts.border) {
        const uint16_t bc = lcd_color(borderColor);
        line_raw(x0, y0, x1, y1, bc);
        line_raw(x1, y1, x2, y2, bc);
        line_raw(x2, y2, x0, y0, bc);
    }
    mark_clipped(imin(x0, imin(x1, x2)), imin(y0, imin(y1, y2)),
                       imax(x0, imax(x1, x2)), imax(y0, imax(y1, y2)));
}

/* Vertex k of a regular n-gon, from the Q15 sin/cos LUT (lerped). */
static void ngon_vertex(int cx, int cy, int r, uint8_t sides, uint32_t k, int* vx, int* vy)
{
    const uint32_t phase = (uint32_t)(((uint64_t)k << 32) / sides) + FB_NGON_PHASE_TOP;
    const int32_t half = 1 << (FB_Q15_SHIFT - 1);
    *vx = cx + (int)(((int32_t)r * pcm_cos_i16_lerp(phase) + half) >> FB_Q15_SHIFT);
    *vy = cy + (int)(((int32_t)r * pcm_sin_i16_lerp(phase) + half) >> FB_Q15_SHIFT);
}

void fb_ngon(int cx, int cy, int r, uint8_t sides,
             shapefillpattern mode, uint16_t fillColor, uint16_t borderColor)
{
    if (!framebuffer || r < 0) return;
    if (sides < FB_NGON_MIN_SIDES) {
        ESP_LOGE(TAG, "fb_ngon: %u sides, need at least %d", (unsigned)sides, FB_NGON_MIN_SIDES);
        return;
    }
    shape_parts_t parts;
    if (shape_parts(mode, &parts) != ESP_OK) return;
    cx = iclamp(cx); cy = iclamp(cy);
    r = imin(r, FB_COORD_LIMIT);
    const uint16_t fc = lcd_color(fillColor);
    const uint16_t bc = lcd_color(borderColor);

    int px, py, fx, fy;
    ngon_vertex(cx, cy, r, sides, 0, &fx, &fy);
    px = fx; py = fy;
    int bx0 = fx, by0 = fy, bx1 = fx, by1 = fy;
    for (uint32_t k = 1; k <= sides; ++k) {
        int nx, ny;
        if (k == sides) { nx = fx; ny = fy; }
        else ngon_vertex(cx, cy, r, sides, k, &nx, &ny);
        if (parts.fill) triangle_fill(cx, cy, px, py, nx, ny, fc);
        bx0 = imin(bx0, nx); by0 = imin(by0, ny);
        bx1 = imax(bx1, nx); by1 = imax(by1, ny);
        px = nx; py = ny;
    }
    if (parts.border) {
        ngon_vertex(cx, cy, r, sides, 0, &px, &py);
        for (uint32_t k = 1; k <= sides; ++k) {
            int nx, ny;
            if (k == sides) { nx = fx; ny = fy; }
            else ngon_vertex(cx, cy, r, sides, k, &nx, &ny);
            line_raw(px, py, nx, ny, bc);
            px = nx; py = ny;
        }
    }
    mark_clipped(bx0, by0, bx1, by1);
}

/* Text (fb_draw_text, fb_text_axes, ...) is in fb_text*.c (fb_text_internal.h). */

/*
 * fb_draw.c - generic drawing primitives (moved out of the old single-file
 * st7789v2 driver; renames in st7789v2/st7789v2_notes.md). Integer only. Writes `framebuffer` (the back buffer)
 * and marks the bounding box of every shape dirty. See fb_notes.md.
 */
#include "fb_draw.h"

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

/* Aligned fill: one 16-bit store if dst is not 4-byte aligned, then 32-bit
   stores, then one 16-bit tail store. `color` is already in framebuffer
   order. */
static inline void fill_row32(uint16_t* dst, int width, uint16_t color)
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

/* Clipped horizontal span x0..x1 (inclusive) on row y. No dirty mark. */
static inline void hspan(int x0, int x1, int y, uint16_t c)
{
    if (y < 0 || y >= SCREEN_H) return;
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    x0 = imax(x0, 0);
    x1 = imin(x1, SCREEN_W - 1);
    if (x0 > x1) return;
    fill_row32(&framebuffer[(size_t)y * SCREEN_W + x0], x1 - x0 + 1, c);
}

static inline void put_px(int x, int y, uint16_t c)
{
    if (x >= 0 && x < SCREEN_W && y >= 0 && y < SCREEN_H)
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
    fill_row32(framebuffer, SCREEN_W * SCREEN_H, color);
    fb_mark_all_dirty();
}

void fb_rect(bool isfilled, uint16_t borderThickness,
    int x, int y, int w, int h,
    uint16_t color, uint16_t secondarycolor)
{
if (!framebuffer) return;
color = lcd_color(color);
secondarycolor = lcd_color(secondarycolor);
if (x < 0) { w += x; x = 0; }
if (y < 0) { h += y; y = 0; }
if (x + w > SCREEN_W) w = SCREEN_W - x;
if (y + h > SCREEN_H) h = SCREEN_H - y;
if (w <= 0 || h <= 0) return;

if (borderThickness * 2 > w) borderThickness = w / 2;
if (borderThickness * 2 > h) borderThickness = h / 2;

// Border
if (borderThickness > 0) {
for (int py = y; py < y + borderThickness; py++) {
   fill_row32(&framebuffer[py * SCREEN_W + x], w, secondarycolor);
}
// ... same for bottom border ...
for (int py = y + h - borderThickness; py < y + h; py++) {
   fill_row32(&framebuffer[py * SCREEN_W + x], w, secondarycolor);
}

// left/right sides (simplified)
for (int py = y + borderThickness; py < y + h - borderThickness; py++) {
   uint16_t* row = &framebuffer[py * SCREEN_W];
   for (int i = 0; i < borderThickness; i++) {
       row[x + i] = secondarycolor;
       row[x + w - borderThickness + i] = secondarycolor;
   }
}
}

// Fill
if (isfilled) {
int fx = x + borderThickness;
int fy = y + borderThickness;
int fw = w - borderThickness * 2;
int fh = h - borderThickness * 2;
if (fw > 0 && fh > 0) {
   for (int py = fy; py < fy + fh; py++) {
       fill_row32(&framebuffer[py * SCREEN_W + fx], fw, color);
       // ← This prevents WDT  // yield every 8 lines  (the esp_task_wdt_reset() that was here moved
       //   to the task loops; a draw primitive should not feed the watchdog)
   }
}
}

fb_mark_rect_dirty(x, y, x + w - 1, y + h - 1);
}

void fb_rect_border(bool isfilled, uint16_t borderThickness,
                    int x, int y, int w, int h,
                    uint16_t colorA, uint16_t colorB, uint8_t segment_len)
{
    if (!framebuffer) return;
    colorA = lcd_color(colorA);
    colorB = lcd_color(colorB);
    if (segment_len < 1) segment_len = 1;

    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SCREEN_W) w = SCREEN_W - x;
    if (y + h > SCREEN_H) h = SCREEN_H - y;
    if (w <= 0 || h <= 0) return;

    if (borderThickness * 2 > w) borderThickness = w / 2;
    if (borderThickness * 2 > h) borderThickness = h / 2;

    int period = segment_len * 2;

    // Top & Bottom
    for (int py = y; py < y + borderThickness; py++) {
        uint16_t *dst = &framebuffer[py * SCREEN_W + x];
        for (int px = 0; px < w; px++) {
            bool toggle = ((px % period) >= segment_len);
            dst[px] = toggle ? colorB : colorA;
        }
    }
    for (int py = y + h - borderThickness; py < y + h; py++) {
        uint16_t *dst = &framebuffer[py * SCREEN_W + x];
        for (int px = 0; px < w; px++) {
            bool toggle = ((px % period) >= segment_len);
            dst[px] = toggle ? colorB : colorA;
        }
    }

    // Left & Right
    for (int py = y + borderThickness; py < y + h - borderThickness; py++) {
        bool toggle = (((py - y) % period) >= segment_len);
        uint16_t *row = &framebuffer[py * SCREEN_W];
        for (int i = 0; i < borderThickness; i++) {
            row[x + i] = toggle ? colorB : colorA;
            row[x + w - borderThickness + i] = toggle ? colorB : colorA;
        }
    }

    // Fill
    if (isfilled) {
        int fx = x + borderThickness;
        int fy = y + borderThickness;
        int fw = w - borderThickness * 2;
        int fh = h - borderThickness * 2;
        if (fw > 0 && fh > 0) {
            for (int py = fy; py < fy + fh; py++)
                fill_row32(&framebuffer[py * SCREEN_W + fx], fw, colorA);
        }
    }

    fb_mark_rect_dirty(x, y, x + w - 1, y + h - 1);
}

void fb_line(int x0, int y0, int x1, int y1, uint16_t color)
{
    if (!framebuffer) return;
    color = lcd_color(color);
    x0 = iclamp(x0); y0 = iclamp(y0); x1 = iclamp(x1); y1 = iclamp(y1);
    line_raw(x0, y0, x1, y1, color);
    fb_mark_rect_dirty(imin(x0, x1), imin(y0, y1), imax(x0, x1), imax(y0, y1));
}

void fb_draw_bitmap(int dst_x, int dst_y, int w, int h, const uint16_t* bitmap)
{
    if (!framebuffer || !bitmap || w <= 0 || h <= 0) return;

    int start_x = dst_x < 0 ? 0 : dst_x;
    int start_y = dst_y < 0 ? 0 : dst_y;
    int end_x   = (dst_x + w > SCREEN_W) ? SCREEN_W : dst_x + w;
    int end_y   = (dst_y + h > SCREEN_H) ? SCREEN_H : dst_y + h;

    if (start_x >= end_x || start_y >= end_y) return;

    const int n = end_x - start_x;
    for (int y = start_y; y < end_y; y++) {
        int sy = y - dst_y;
        uint16_t* dst = &framebuffer[y * SCREEN_W + start_x];
        const uint16_t* src = &bitmap[sy * w + (start_x - dst_x)];
        if (lcd_byteswap) {
            for (int i = 0; i < n; ++i) dst[i] = lcd_color(src[i]);
        } else {
            memcpy(dst, src, (size_t)n * sizeof(uint16_t));
        }
    }
    fb_mark_rect_dirty(start_x, start_y, end_x - 1, end_y - 1);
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
    fb_mark_rect_dirty(cx - r, cy - r, cx + r, cy + r);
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
    const int ys = imax(y0, 0);
    const int ye = imin(y2, SCREEN_H - 1);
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
    fb_mark_rect_dirty(imin(x0, imin(x1, x2)), imin(y0, imin(y1, y2)),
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
    fb_mark_rect_dirty(bx0, by0, bx1, by1);
}

// ===================================================================
// TEXT
// ===================================================================

fb_text_axes_t fb_text_axes(uint8_t angle)
{
    fb_text_axes_t a;
    switch ((fb_text_angle_t)(angle & FB_TEXT_ANGLE_MASK)) {
        case FB_TEXT_ANGLE_0:   a.ax = 1;  a.ay = 0;  a.ux = 0;  a.uy = 1;  break;
        case FB_TEXT_ANGLE_90:  a.ax = 0;  a.ay = 1;  a.ux = -1; a.uy = 0;  break;
        case FB_TEXT_ANGLE_180: a.ax = -1; a.ay = 0;  a.ux = 0;  a.uy = -1; break;
        case FB_TEXT_ANGLE_270: a.ax = 0;  a.ay = -1; a.ux = 1;  a.uy = 0;  break;
        default:                a.ax = 1;  a.ay = 0;  a.ux = 0;  a.uy = 1;  break;  /* any other value draws unrotated */
    }
    return a;
}

bool fb_text_aabb(uint8_t angle, int x, int y, int nchars,
                  fontcharsize fcs, uint8_t size,
                  int* x0, int* y0, int* x1, int* y1)
{
    if (nchars <= 0 || size == 0 || fcs.x == 0 || fcs.y == 0) return false;
    const int run_w = nchars * fcs.x * size;   /* along the text direction */
    const int run_h = fcs.y * size;            /* along the glyph rows */
    const fb_text_axes_t a = fb_text_axes(angle);
    /* Pixel = (x, y) + g*(ax, ay) + u*(ux, uy), g in [0, run_w), u in [0, run_h).
       Each axis vector is a unit vector on one screen axis, so the box is
       the two ranges added. */
    const int gx0 = a.ax < 0 ? -(run_w - 1) : 0, gx1 = a.ax > 0 ? run_w - 1 : 0;
    const int gy0 = a.ay < 0 ? -(run_w - 1) : 0, gy1 = a.ay > 0 ? run_w - 1 : 0;
    const int ux0 = a.ux < 0 ? -(run_h - 1) : 0, ux1 = a.ux > 0 ? run_h - 1 : 0;
    const int uy0 = a.uy < 0 ? -(run_h - 1) : 0, uy1 = a.uy > 0 ? run_h - 1 : 0;
    *x0 = x + gx0 + ux0;
    *x1 = x + gx1 + ux1;
    *y0 = y + gy0 + uy0;
    *y1 = y + gy1 + uy1;
    return true;
}

void fb_draw_text(uint8_t angle, int x, int y, const char* str,
                  uint16_t color, uint8_t size,
                  uint8_t transparency, bool drawblocksforbackground,
                  uint16_t blockBackground_color,
                  uint16_t maxTLenBeforeAutoWrapToNextLine,
                  fontdata fdat)
{
    color = lcd_color(color);
    blockBackground_color = lcd_color(blockBackground_color);
    (void)transparency; (void)drawblocksforbackground; (void)blockBackground_color;
    (void)maxTLenBeforeAutoWrapToNextLine;
    
    if (!str || !framebuffer || !fdat.fontRef) return;

    const fb_text_axes_t axes = fb_text_axes(angle);
    const int ax = axes.ax, ay = axes.ay, ux = axes.ux, uy = axes.uy;

    int cursor = 0;

    while (*str) {
        char c = *str++;
        if (c < ' ' || c > '~') {
            cursor++;
            continue;
        }

        const uint8_t* glyph = &fdat.fontRef[(c - ' ') * fdat.fcs.x];

        for (int col = 0; col < fdat.fcs.x; col++) {
            uint8_t bits = glyph[col];
            int row = 0;

            while (row < fdat.fcs.y) {
                if (!(bits & (1 << row))) {
                    row++;
                    continue;
                }

                int start = row;
                while (row < fdat.fcs.y && (bits & (1 << row)))
                    row++;

                int span_len = (row - start) * size;

                int gx = (cursor * fdat.fcs.x + col) * size;
                int gy = start * size;

                int px = x + gx * ax + gy * ux;
                int py = y + gx * ay + gy * uy;

                for (int s = 0; s < span_len; s++) {
                    for (int t = 0; t < size; t++) {
                        int sx = px + s * ux + t * ax;
                        int sy = py + s * uy + t * ay;

                        if (sx >= 0 && sx < SCREEN_W && sy >= 0 && sy < SCREEN_H) {
                            framebuffer[sy * SCREEN_W + sx] = color;
                        }
                    }
                }
            }
        }
        cursor++;
    }
// Approximate full extent of the string we just drew. WARNING EXPEREMENTALw
    /* (was commented out; now live, through fb_text_aabb(), which computes
       the same boxes as the block below for every angle)
   int nchars = 0;
    for (const char* p = str; *p; ++p) nchars++;
    int run_w = nchars * fdat.fcs.x * size;
    int run_h = fdat.fcs.y * size;
    int x0, y0, x1, y1;
    // inline the same AABB logic (or call a C version)
    switch (angle & 0x1F) {
        case 4:  x0 = x - run_h; y0 = y;         x1 = x;         y1 = y + run_w; break;
        case 8:  x0 = x - run_w; y0 = y - run_h; x1 = x;         y1 = y;         break;
        case 12: x0 = x;         y0 = y - run_w; x1 = x + run_h; y1 = y;         break;
        default: x0 = x;         y0 = y;         x1 = x + run_w; y1 = y + run_h; break;
    }
    mark_rows_dirty(y0 - 1, y1 + 1); */
    int x0, y0, x1, y1;
    if (fb_text_aabb(angle, x, y, cursor, fdat.fcs, size, &x0, &y0, &x1, &y1))
        fb_mark_rect_dirty(x0, y0, x1, y1);
//
}

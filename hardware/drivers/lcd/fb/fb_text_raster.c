/* fb_text_raster.c - pixels of the text renderer: the draw context, the
 * glyph modes (mono word/runs, antialiased, subpixel) and the clip/dirty
 * bookkeeping. Positions come in from fb_text.c already laid out; nothing
 * here knows about strings. Split out of fb_text.c (text step 2, see
 * fb_notes.md). */
#include "fb_draw.h"
#include "fb_draw_internal.h"
#include "fb_text_internal.h"

#include <string.h>
#include "esp_log.h"

static const char* TAG = "fb_text";

/* RGB565 channel masks, host order. */
#define RGB565_R_MASK 0xF800u
#define RGB565_G_MASK 0x07E0u
#define RGB565_B_MASK 0x001Fu
/* Bits in the word the fast row path works on. */
#define FB_TEXT_WORD_BITS 64
/* fast_row_max_w must leave room for the 0..7 bit shift. */
#define FB_TEXT_FAST_ROW_LIMIT (FB_TEXT_WORD_BITS - 8)

static fb_text_cfg_t s_cfg = FB_TEXT_CFG_DEFAULT;

/* Channel lit by each stripe position (left to right), per stripe order. */
/* Indexed by subpixel_order_t. NONE has no stripes; it never gets here
   because fbt_pick_mode() draws subpixel fonts as full pixels then. */
static const uint16_t k_stripe_mask[SUBPIXEL_ORDER_COUNT][FB_TEXT_SUBPIXELS] = {
    [SUBPIXEL_ORDER_NONE] = { 0, 0, 0 },
    [SUBPIXEL_ORDER_RGB]  = { RGB565_R_MASK, RGB565_G_MASK, RGB565_B_MASK },
    [SUBPIXEL_ORDER_BGR]  = { RGB565_B_MASK, RGB565_G_MASK, RGB565_R_MASK },
};
_Static_assert(sizeof(k_stripe_mask) / sizeof(k_stripe_mask[0]) == SUBPIXEL_ORDER_COUNT,
               "one stripe table per subpixel_order_t");


// ===================================================================
// CONFIG
// ===================================================================

esp_err_t fb_text_set_cfg(const fb_text_cfg_t* cfg)
{
    if (!cfg) return ESP_ERR_INVALID_ARG;
    if (cfg->fast_row_max_w > FB_TEXT_FAST_ROW_LIMIT) {
        ESP_LOGE(TAG, "fast_row_max_w %u > %d", (unsigned)cfg->fast_row_max_w, FB_TEXT_FAST_ROW_LIMIT);
        return ESP_ERR_INVALID_ARG;
    }
    s_cfg = *cfg;
    return ESP_OK;
}

fb_text_cfg_t fb_text_get_cfg(void)
{
    return s_cfg;
}

// ===================================================================
// GEOMETRY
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

/* Range of a * t for t in [lo, hi], a in {-1, 0, 1}. */
static inline void axis_range(int a, int lo, int hi, int* mn, int* mx)
{
    if (a > 0)      { *mn = lo;  *mx = hi; }
    else if (a < 0) { *mn = -hi; *mx = -lo; }
    else            { *mn = 0;   *mx = 0; }
}

bool fb_text_rect_aabb(uint8_t angle, int x, int y, int gx, int gy, int gw, int gh,
                       uint8_t size, int* x0, int* y0, int* x1, int* y1)
{
    if (gw <= 0 || gh <= 0 || size == 0) return false;
    const fb_text_axes_t a = fb_text_axes(angle);
    /* Pixel = (x, y) + g*(ax, ay) + u*(ux, uy), g in [g0, g1], u in [u0, u1].
       Each axis is a unit vector on one screen axis, so the box is the two
       ranges added. */
    const int g0 = gx * size, g1 = (gx + gw) * size - 1;
    const int u0 = gy * size, u1 = (gy + gh) * size - 1;
    int amn, amx, bmn, bmx;
    axis_range(a.ax, g0, g1, &amn, &amx);
    axis_range(a.ux, u0, u1, &bmn, &bmx);
    *x0 = x + amn + bmn;
    *x1 = x + amx + bmx;
    axis_range(a.ay, g0, g1, &amn, &amx);
    axis_range(a.uy, u0, u1, &bmn, &bmx);
    *y0 = y + amn + bmn;
    *y1 = y + amx + bmx;
    return true;
}

// ===================================================================
// DRAW CONTEXT
// ===================================================================


/* True when subpixel data can be laid across the panel's stripes: the
   panel has stripes in a known order and the text runs along screen x.
   At 90/270 the text runs along y, across the stripes instead of along
   them, and the stripes cannot be split that way. */
static bool subpixel_across(subpixel_order_t order, uint8_t angle)
{
    switch (order) {
        case SUBPIXEL_ORDER_RGB:
        case SUBPIXEL_ORDER_BGR:
            return fb_text_axes(angle).ax != 0;
        case SUBPIXEL_ORDER_NONE:
            return false;
        default:
            ESP_LOGE(TAG, "subpixel order %d not known", (int)order);
            return false;
    }
}

esp_err_t fbt_pick_mode(subpixel_order_t order, uint8_t angle, uint8_t bpp, uint8_t flags,
                        fb_glyph_mode_t* out)
{
    if (flags & BLITMAP_FLAG_SUBPIXEL) {
        /* Otherwise every subpixel is drawn as one whole pixel. */
        *out = subpixel_across(order, angle) ? FB_GLYPH_MODE_SUBPIXEL : FB_GLYPH_MODE_MONO;
        return ESP_OK;
    }
    switch ((blitmap_bpp_t)bpp) {
        case BLITMAP_BPP_1:
            *out = FB_GLYPH_MODE_MONO;
            return ESP_OK;
        case BLITMAP_BPP_2:
        case BLITMAP_BPP_4:
            *out = FB_GLYPH_MODE_AA;
            return ESP_OK;
        default:
            ESP_LOGE(TAG, "bpp %u not supported", (unsigned)bpp);
            return ESP_ERR_INVALID_ARG;
    }
}

int fbt_units_per_px(fb_glyph_mode_t mode)
{
    return mode == FB_GLYPH_MODE_SUBPIXEL ? FB_TEXT_SUBPIXELS : 1;
}

void fbt_ctx_init(fbt_ctx_t* c, uint8_t angle, int x, int y, uint8_t size,
                  uint16_t color, subpixel_order_t order, fb_glyph_mode_t mode)
{
    memset(c, 0, sizeof(*c));
    c->x = x;
    c->y = y;
    c->angle = angle;
    c->size = size;
    c->ax = fb_text_axes(angle);
    c->color_host = color;
    c->color_fb = lcd_color(color);
    c->order = order;
    c->mode = mode;
}

void fbt_ctx_set_color(fbt_ctx_t* c, uint16_t color)
{
    c->color_host = color;
    c->color_fb = lcd_color(color);
}

/* Screen box of the text-space rect [gx, gx + gw) x [gy, gy + gh). In
   SUBPIXEL mode gx/gw are subpixels: the box covers every pixel that holds
   one of them. */
static bool unit_box(const fbt_ctx_t* c, int gx, int gy, int gw, int gh,
                     int* x0, int* y0, int* x1, int* y1)
{
    if (!fb_text_rect_aabb(c->angle, c->x, c->y, gx, gy, gw, gh, c->size, x0, y0, x1, y1))
        return false;
    if (c->mode == FB_GLYPH_MODE_SUBPIXEL) {
        const int s_lo = gx * c->size, s_hi = (gx + gw) * c->size - 1;
        int s0, s1;
        if (c->ax.ax > 0) {
            s0 = FB_TEXT_SUBPIXELS * c->x + s_lo;
            s1 = FB_TEXT_SUBPIXELS * c->x + s_hi;
        } else {
            s0 = FB_TEXT_SUBPIXELS * c->x + (FB_TEXT_SUBPIXELS - 1) - s_hi;
            s1 = FB_TEXT_SUBPIXELS * c->x + (FB_TEXT_SUBPIXELS - 1) - s_lo;
        }
        *x0 = fbt_floor_div(s0, FB_TEXT_SUBPIXELS);
        *x1 = fbt_floor_div(s1, FB_TEXT_SUBPIXELS);
    }
    return true;
}

static void ctx_add_box(fbt_ctx_t* c, int x0, int y0, int x1, int y1)
{
    if (!c->any) {
        c->bx0 = x0; c->by0 = y0; c->bx1 = x1; c->by1 = y1;
        c->any = true;
        return;
    }
    if (x0 < c->bx0) c->bx0 = x0;
    if (y0 < c->by0) c->by0 = y0;
    if (x1 > c->bx1) c->bx1 = x1;
    if (y1 > c->by1) c->by1 = y1;
}

void fbt_ctx_merge(fbt_ctx_t* c, const fbt_ctx_t* other)
{
    if (other->any) ctx_add_box(c, other->bx0, other->by0, other->bx1, other->by1);
}

void fbt_ctx_finish(const fbt_ctx_t* c)
{
    if (c->any) fb_clip_mark_dirty(c->bx0, c->by0, c->bx1, c->by1);
}

/* Does the box touch the clip box at all? */
static bool box_visible(const fb_clip_t* clip, int x0, int y0, int x1, int y1)
{
    return !(x1 < clip->x0 || x0 > clip->x1 || y1 < clip->y0 || y0 > clip->y1);
}

// ===================================================================
// GLYPH DRAWING (mode dispatch: draw_view picks one of the draw_* below)
// ===================================================================

/* First x >= from in [0, w) whose 1 bpp bit equals `set`; w if none. */
static int next_bit(const uint8_t* row, int w, int from, bool set)
{
    int x = from;
    while (x < w) {
        unsigned b = row[x >> 3];
        if (!set) b = ~b & 0xFFu;
        b >>= (x & 7);
        if (b) {
            x += __builtin_ctz(b);
            return x < w ? x : w;
        }
        x = (x | 7) + 1;
    }
    return w;
}

/* 1 bpp, angle 0, size 1, w <= s_cfg.fast_row_max_w. Each row is loaded
   into one 64-bit word, shifted onto the screen's 8-pixel byte grid and
   ANDed with the clip box and the clip mask bytes of that row. Runs of set
   bits are then filled with fb_internal_fill_row.
   (Here a 128-bit PIE version would expand each byte of `bits` to 8 pixels
   with a select instead of finding runs.) */
static void draw_mono_fast(const fbt_ctx_t* c, const blitmap_view_t* v, int sx0, int sy0)
{
    const fb_clip_t clip = fb_clip_get();
    const int base = sx0 - fbt_floor_mod(sx0, FB_CLIP_MASK_BITS);   /* multiple of 8 */
    const int shift = sx0 - base;                                 /* 0..7 */
    int lo = clip.x0 - base, hi = clip.x1 - base;
    if (hi < 0 || lo > FB_TEXT_WORD_BITS - 1) return;
    if (lo < 0) lo = 0;
    if (hi > FB_TEXT_WORD_BITS - 1) hi = FB_TEXT_WORD_BITS - 1;
    const uint64_t box = (hi == FB_TEXT_WORD_BITS - 1 ? ~0ull : ((1ull << (hi + 1)) - 1ull)) & (~0ull << lo);
    const uint64_t wmask = (1ull << v->w) - 1ull;   /* w <= 56 */
    const int byte0 = base / FB_CLIP_MASK_BITS;     /* exact: base is a multiple of 8 */

    for (int r = 0; r < v->h; ++r) {
        const int sy = sy0 + r;
        if (sy < clip.y0 || sy > clip.y1) continue;
        const uint8_t* row = v->bits + (size_t)r * v->row_bytes;
        uint64_t bits = 0;
        for (int i = 0; i < v->row_bytes; ++i) bits |= (uint64_t)row[i] << (8 * i);
        bits = ((bits & wmask) << shift) & box;
        if (bits && clip.mask) {
            const uint8_t* mrow = clip.mask + (size_t)sy * FB_CLIP_MASK_STRIDE;
            uint64_t m = 0;
            for (int i = 0; i < FB_TEXT_WORD_BITS / 8; ++i) {
                const int bi = byte0 + i;
                if (bi >= 0 && bi < FB_CLIP_MASK_STRIDE) m |= (uint64_t)mrow[bi] << (8 * i);
            }
            bits &= m;
        }
        const size_t row_base = (size_t)sy * SCREEN_W;
        while (bits) {
            const int a = __builtin_ctzll(bits);
            const uint64_t rest = ~(bits >> a);
            const int len = rest ? __builtin_ctzll(rest) : FB_TEXT_WORD_BITS - a;
            /* base + a >= clip.x0 >= 0, so the index is inside the row. */
            fb_internal_fill_row(&framebuffer[row_base + (size_t)(base + a)], len, c->color_fb);
            bits = (a + len >= FB_TEXT_WORD_BITS) ? 0 : (bits & (~0ull << (a + len)));
        }
    }
}

/* 1 bpp, any angle and size: every run of set pixels in a glyph row is one
   text-space rect, filled as one clipped screen box. */
static void draw_mono_runs(const fbt_ctx_t* c, const blitmap_view_t* v, int gx, int gy)
{
    for (int r = 0; r < v->h; ++r) {
        const uint8_t* row = v->bits + (size_t)r * v->row_bytes;
        int a = next_bit(row, v->w, 0, true);
        while (a < v->w) {
            const int b = next_bit(row, v->w, a, false);
            int x0, y0, x1, y1;
            if (fb_text_rect_aabb(c->angle, c->x, c->y, gx + a, gy + r, b - a, 1, c->size, &x0, &y0, &x1, &y1))
                fb_internal_fill_box(x0, y0, x1, y1, c->color_fb);
            a = next_bit(row, v->w, b, true);
        }
    }
}

/* Blend host-order fg over the framebuffer pixel by coverage v of levels. */
static inline void blend_px(uint16_t* p, uint16_t fg, unsigned v, unsigned levels)
{
    const uint16_t bg = lcd_color(*p);   /* the swap is its own inverse */
    const unsigned inv = levels - v, half = levels / 2;
    const unsigned r = (((fg >> 11) & 0x1Fu) * v + ((bg >> 11) & 0x1Fu) * inv + half) / levels;
    const unsigned g = (((fg >> 5) & 0x3Fu) * v + ((bg >> 5) & 0x3Fu) * inv + half) / levels;
    const unsigned b = ((fg & 0x1Fu) * v + (bg & 0x1Fu) * inv + half) / levels;
    *p = lcd_color((uint16_t)((r << 11) | (g << 5) | b));
}

/* 2/4 bpp: each font pixel is a size x size block blended by coverage. */
static void draw_aa(const fbt_ctx_t* c, const blitmap_view_t* v, int gx, int gy)
{
    const unsigned levels = (1u << v->bpp) - 1u;
    for (int r = 0; r < v->h; ++r) {
        const uint8_t* row = v->bits + (size_t)r * v->row_bytes;
        for (int col = 0; col < v->w; ++col) {
            const unsigned cov = blitmap_px(row, (uint16_t)col, v->bpp);
            if (!cov) continue;
            int x0, y0, x1, y1;
            if (!fb_text_rect_aabb(c->angle, c->x, c->y, gx + col, gy + r, 1, 1, c->size, &x0, &y0, &x1, &y1))
                continue;
            for (int sy = y0; sy <= y1; ++sy)
                for (int sx = x0; sx <= x1; ++sx)
                    if (fb_clip_test(sx, sy))
                        blend_px(&framebuffer[(size_t)sy * SCREEN_W + sx], c->color_host, cov, levels);
        }
    }
}

/* Subpixel data, text along screen x (angle 0 or 180). Font unit u of the
   glyph covers stripes S = 3*x + u*size + k (angle 0) or
   S = 3*x + 2 - (u*size + k) (angle 180), k in [0, size). Stripe S is in
   pixel floor(S / 3) at position S mod 3, which lights the channel the
   configured stripe order puts there. */
static void draw_subpixel(const fbt_ctx_t* c, const blitmap_view_t* v, int gu, int gy)
{
    const uint16_t* stripe = k_stripe_mask[c->order];
    const int dir = c->ax.ax > 0 ? 1 : -1;
    const int s_origin = FB_TEXT_SUBPIXELS * c->x + (dir > 0 ? 0 : FB_TEXT_SUBPIXELS - 1);
    for (int r = 0; r < v->h; ++r) {
        const uint8_t* row = v->bits + (size_t)r * v->row_bytes;
        for (int t = 0; t < c->size; ++t) {
            const int sy = c->y + c->ax.uy * ((gy + r) * c->size + t);
            int a = next_bit(row, v->w, 0, true);
            while (a < v->w) {
                for (int k = 0; k < c->size; ++k) {
                    const int s = s_origin + dir * ((gu + a) * c->size + k);
                    const int px = fbt_floor_div(s, FB_TEXT_SUBPIXELS);
                    if (!fb_clip_test(px, sy)) continue;
                    const uint16_t m = stripe[fbt_floor_mod(s, FB_TEXT_SUBPIXELS)];
                    uint16_t* p = &framebuffer[(size_t)sy * SCREEN_W + px];
                    const uint16_t host = lcd_color(*p);
                    *p = lcd_color((uint16_t)((host & ~m) | (c->color_host & m)));
                }
                a = next_bit(row, v->w, a + 1, true);
            }
        }
    }
}

esp_err_t fbt_draw_view(fbt_ctx_t* c, const blitmap_view_t* v, int gx, int gy)
{
    if (v->w == 0 || v->h == 0) return ESP_OK;
    int x0, y0, x1, y1;
    if (!unit_box(c, gx, gy, v->w, v->h, &x0, &y0, &x1, &y1)) return ESP_OK;
    const fb_clip_t clip = fb_clip_get();
    if (!box_visible(&clip, x0, y0, x1, y1)) return ESP_OK;
    ctx_add_box(c, x0, y0, x1, y1);
    const bool fast = c->ax.ax > 0 && c->ax.uy > 0 && c->size == 1 && v->w <= s_cfg.fast_row_max_w;
    switch (c->mode) {
        case FB_GLYPH_MODE_MONO:
            if (fast) draw_mono_fast(c, v, c->x + gx, c->y + gy);
            else      draw_mono_runs(c, v, gx, gy);
            return ESP_OK;
        case FB_GLYPH_MODE_AA:
            draw_aa(c, v, gx, gy);
            return ESP_OK;
        case FB_GLYPH_MODE_SUBPIXEL:
            draw_subpixel(c, v, gx, gy);
            return ESP_OK;
        default:
            ESP_LOGE(TAG, "glyph mode %d not known", (int)c->mode);
            return ESP_ERR_INVALID_STATE;
    }
}

void fbt_fill_rect(fbt_ctx_t* c, int gx, int gy, int gw, int gh, uint16_t fb_color)
{
    int x0, y0, x1, y1;
    if (!unit_box(c, gx, gy, gw, gh, &x0, &y0, &x1, &y1)) return;
    const fb_clip_t clip = fb_clip_get();
    if (!box_visible(&clip, x0, y0, x1, y1)) return;
    fb_internal_fill_box(x0, y0, x1, y1, fb_color);
    ctx_add_box(c, x0, y0, x1, y1);
}


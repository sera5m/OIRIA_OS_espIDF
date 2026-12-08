/* vfont.c - vector font source -> blitmap font (vfont.h, vfont_notes.md).
 *
 * Two passes over the selected glyphs:
 *   plan:       pixel box, advance and bitmap offset of each glyph from the
 *               control box the tool stored (no parsing), the line
 *               metrics, the ranges; then one allocation of exactly the
 *               right size;
 *   rasterize:  each glyph's path wrapped in a one-element SVG, parsed and
 *               rasterized by nanosvg into an RGBA scratch, the alpha
 *               (coverage) quantized to bpp and packed into its rows. */
#include "vfont.h"

#include <math.h>
#include <string.h>
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "nanosvg.h"
#include "nanosvgrast.h"

static const char* TAG = "vfont";

/* One glyph path becomes this SVG document. The 1 x 1 viewBox keeps the
   path coordinates as they are: without a viewBox, nanosvg moves the shape
   so its bounds start at (0, 0), and the glyph would lose its position
   relative to the pen and baseline. */
#define VFONT_SVG_HEAD "<svg width=\"1\" height=\"1\" viewBox=\"0 0 1 1\"><path d=\""
#define VFONT_SVG_TAIL "\"/></svg>"
/* nanosvg units and dpi: path numbers are taken as they are. */
#define VFONT_SVG_UNITS "px"
#define VFONT_SVG_DPI   96.0f
/* nanosvg rasterizes to 8-bit RGBA; the alpha byte is the coverage. */
#define VFONT_RGBA_BYTES 4
#define VFONT_ALPHA_BYTE 3
#define VFONT_COVERAGE_MAX 255u
/* blitmap_glyph_t field limits. */
#define VFONT_GLYPH_OFFSET_LIMIT (1u << 24)
#define VFONT_U8_MAX  255
#define VFONT_I8_MIN  (-128)
#define VFONT_I8_MAX  127

/* Where one selected glyph goes. */
typedef struct {
    uint16_t src;         /* index in the source */
    int16_t  x0, y0;      /* pixel box top left: x from the pen, y from the baseline */
    uint16_t w, h;
    uint16_t advance;     /* pixels */
    uint32_t offset;      /* byte offset in the bitmap */
} vfont_plan_t;

typedef struct {
    int16_t baseline, line_h;
} vfont_metrics_t;

// ===================================================================
// CHECKS
// ===================================================================

static esp_err_t check_cfg(const vfont_cfg_t* cfg)
{
    if (cfg->size_px == 0) {
        ESP_LOGE(TAG, "size_px is 0");
        return ESP_ERR_INVALID_ARG;
    }
    switch ((blitmap_bpp_t)cfg->bpp) {
        case BLITMAP_BPP_1:
        case BLITMAP_BPP_2:
        case BLITMAP_BPP_4:
            return ESP_OK;
        default:
            ESP_LOGE(TAG, "bpp %u not supported (1, 2, 4)", (unsigned)cfg->bpp);
            return ESP_ERR_INVALID_ARG;
    }
}

static esp_err_t check_src(const vfont_src_t* src)
{
    if (!src->glyphs || !src->paths || src->glyph_count == 0 || src->units_per_em == 0) {
        ESP_LOGE(TAG, "source '%s': empty or NULL tables", src->name ? src->name : "?");
        return ESP_ERR_INVALID_ARG;
    }
    if (src->version != VFONT_SRC_VERSION) {
        ESP_LOGE(TAG, "source '%s': version %u, expected %u", src->name ? src->name : "?",
                 (unsigned)src->version, (unsigned)VFONT_SRC_VERSION);
        return ESP_ERR_INVALID_VERSION;
    }
    const size_t paths_len = strlen(src->paths);
    for (uint16_t i = 0; i < src->glyph_count; ++i) {
        const vfont_glyph_src_t* g = &src->glyphs[i];
        if ((i > 0 && g->cp <= src->glyphs[i - 1].cp) ||
            (size_t)g->path + g->path_len > paths_len ||
            g->x_min > g->x_max || g->y_min > g->y_max) {
            ESP_LOGE(TAG, "source '%s': glyph %u (U+%04X) is out of order or out of range",
                     src->name ? src->name : "?", (unsigned)i, (unsigned)g->cp);
            return ESP_ERR_INVALID_ARG;
        }
    }
    if (src->fallback != VFONT_NO_GLYPH && src->fallback >= src->glyph_count) {
        ESP_LOGE(TAG, "source '%s': fallback %u out of range", src->name ? src->name : "?",
                 (unsigned)src->fallback);
        return ESP_ERR_INVALID_ARG;
    }
    return ESP_OK;
}

uint16_t vfont_src_find(const vfont_src_t* src, uint32_t cp)
{
    if (!src || !src->glyphs) return VFONT_NO_GLYPH;
    int lo = 0, hi = (int)src->glyph_count - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        const uint32_t c = src->glyphs[mid].cp;
        if (c == cp) return (uint16_t)mid;
        if (c < cp) lo = mid + 1;
        else        hi = mid - 1;
    }
    return VFONT_NO_GLYPH;
}

// ===================================================================
// PLAN
// ===================================================================

/* Marks the source glyphs to build; returns how many. */
static uint16_t select_glyphs(const vfont_src_t* src, const char* chars, bool* sel)
{
    if (!chars) {
        memset(sel, 1, src->glyph_count);
        return src->glyph_count;
    }
    uint16_t n = 0;
    const char* p = chars;
    const char* end = chars + strlen(chars);
    while (p < end) {
        const uint16_t i = vfont_src_find(src, blitmap_utf8_next(&p, end));
        if (i != VFONT_NO_GLYPH && !sel[i]) {
            sel[i] = true;
            n++;
        }
    }
    /* The fallback goes with any subset, so missing characters show. */
    if (src->fallback != VFONT_NO_GLYPH && !sel[src->fallback]) {
        sel[src->fallback] = true;
        n++;
    }
    return n;
}

/* Font units -> pixels, rounding down / up / nearest. */
static int units_floor(int v, const vfont_src_t* src, unsigned size)
{
    return (int)floorf((float)v * (float)size / (float)src->units_per_em);
}

static int units_ceil(int v, const vfont_src_t* src, unsigned size)
{
    return (int)ceilf((float)v * (float)size / (float)src->units_per_em);
}

static int units_round(int v, const vfont_src_t* src, unsigned size)
{
    return (int)floorf((float)v * (float)size / (float)src->units_per_em + 0.5f);
}

static esp_err_t plan_metrics(const vfont_src_t* src, unsigned size, vfont_metrics_t* m)
{
    const int asc = units_ceil(src->ascender, src, size);
    const int desc = units_ceil(-src->descender, src, size);
    const int gap = units_round(src->line_gap, src, size);
    if (asc < 0 || desc < 0 || gap < 0 || asc + desc + gap > VFONT_U8_MAX) {
        ESP_LOGE(TAG, "'%s' at %u px: line %d px does not fit the blitmap line fields",
                 src->name ? src->name : "?", size, asc + desc + gap);
        return ESP_ERR_INVALID_SIZE;
    }
    m->baseline = (int16_t)asc;
    m->line_h = (int16_t)(asc + desc + gap);
    return ESP_OK;
}

static esp_err_t plan_glyph(const vfont_src_t* src, const vfont_cfg_t* cfg, const vfont_metrics_t* m,
                            uint16_t i, uint32_t offset, vfont_plan_t* pl)
{
    const vfont_glyph_src_t* g = &src->glyphs[i];
    const unsigned size = cfg->size_px;
    pl->src = i;
    pl->offset = offset;
    const int adv = units_round(g->advance, src, size);
    int x0 = 0, y0 = 0, w = 0, h = 0;
    if (g->path_len > 0) {
        x0 = units_floor(g->x_min, src, size);
        y0 = units_floor(g->y_min, src, size);
        w = units_ceil(g->x_max, src, size) - x0;
        h = units_ceil(g->y_max, src, size) - y0;
    }
    const int y_off = m->baseline + y0;
    if (adv < 0 || adv > VFONT_U8_MAX || w > VFONT_U8_MAX || h > VFONT_U8_MAX ||
        x0 < VFONT_I8_MIN || x0 > VFONT_I8_MAX || y_off < VFONT_I8_MIN || y_off > VFONT_I8_MAX) {
        ESP_LOGE(TAG, "'%s' U+%04X at %u px does not fit the blitmap glyph fields",
                 src->name ? src->name : "?", (unsigned)g->cp, size);
        return ESP_ERR_INVALID_SIZE;
    }
    pl->x0 = (int16_t)x0;
    pl->y0 = (int16_t)y0;
    pl->w = (uint16_t)w;
    pl->h = (uint16_t)h;
    pl->advance = (uint16_t)adv;
    return ESP_OK;
}

/* Plans every selected glyph; *bitmap_size, *ranges and the scratch sizes
   come out. */
static esp_err_t plan_all(const vfont_src_t* src, const vfont_cfg_t* cfg, const vfont_metrics_t* m,
                          const bool* sel, vfont_plan_t* plan, uint32_t* bitmap_size,
                          uint16_t* range_count, size_t* max_px, size_t* max_path)
{
    uint32_t off = 0;
    uint16_t n = 0, ranges = 0;
    uint32_t prev_cp = 0;
    *max_px = 0;
    *max_path = 0;
    for (uint16_t i = 0; i < src->glyph_count; ++i) {
        if (!sel[i]) continue;
        vfont_plan_t* pl = &plan[n];
        esp_err_t err = plan_glyph(src, cfg, m, i, off, pl);
        if (err != ESP_OK) return err;
        off += (uint32_t)blitmap_row_bytes(pl->w, cfg->bpp) * pl->h;
        if (off >= VFONT_GLYPH_OFFSET_LIMIT) {
            ESP_LOGE(TAG, "'%s' at %u px: bitmap over 16 MB", src->name ? src->name : "?",
                     (unsigned)cfg->size_px);
            return ESP_ERR_INVALID_SIZE;
        }
        const uint32_t cp = src->glyphs[i].cp;
        if (n == 0 || cp != prev_cp + 1) ranges++;
        prev_cp = cp;
        if ((size_t)pl->w * pl->h > *max_px) *max_px = (size_t)pl->w * pl->h;
        if (src->glyphs[i].path_len > *max_path) *max_path = src->glyphs[i].path_len;
        n++;
    }
    *bitmap_size = off;
    *range_count = ranges;
    return ESP_OK;
}

// ===================================================================
// BUILD
// ===================================================================

/* Coverage 0..255 -> a blitmap pixel value at bpp. */
static uint8_t quantize(unsigned a, const vfont_cfg_t* cfg)
{
    if (cfg->bpp == BLITMAP_BPP_1) return a >= cfg->threshold ? 1u : 0u;
    const unsigned levels = (1u << cfg->bpp) - 1u;
    return (uint8_t)((a * levels + VFONT_COVERAGE_MAX / 2) / VFONT_COVERAGE_MAX);
}

static void pack_rows(const uint8_t* rgba, const vfont_plan_t* pl, const vfont_cfg_t* cfg, uint8_t* out)
{
    const uint16_t rb = blitmap_row_bytes(pl->w, cfg->bpp);
    memset(out, 0, (size_t)rb * pl->h);
    for (int y = 0; y < pl->h; ++y)
        for (int x = 0; x < pl->w; ++x) {
            const uint8_t v = quantize(rgba[((size_t)y * pl->w + x) * VFONT_RGBA_BYTES + VFONT_ALPHA_BYTE], cfg);
            const uint32_t bit = (uint32_t)x * cfg->bpp;
            out[(size_t)y * rb + (bit >> 3)] |= (uint8_t)(v << (bit & 7u));
        }
}

/* Parses and rasterizes one glyph into its rows. */
static esp_err_t raster_glyph(const vfont_src_t* src, const vfont_cfg_t* cfg, const vfont_plan_t* pl,
                              NSVGrasterizer* rast, char* svg, uint8_t* rgba, uint8_t* bitmap)
{
    const vfont_glyph_src_t* g = &src->glyphs[pl->src];
    if (g->path_len == 0 || pl->w == 0 || pl->h == 0) return ESP_OK;
    const size_t head = sizeof(VFONT_SVG_HEAD) - 1, tail = sizeof(VFONT_SVG_TAIL);
    memcpy(svg, VFONT_SVG_HEAD, head);
    memcpy(svg + head, src->paths + g->path, g->path_len);
    memcpy(svg + head + g->path_len, VFONT_SVG_TAIL, tail);   /* with the terminator */
    NSVGimage* img = nsvgParse(svg, VFONT_SVG_UNITS, VFONT_SVG_DPI);   /* edits svg in place */
    if (!img || !img->shapes) {
        ESP_LOGE(TAG, "'%s' U+%04X: nanosvg could not parse the path", src->name ? src->name : "?",
                 (unsigned)g->cp);
        if (img) nsvgDelete(img);
        return ESP_FAIL;
    }
    memset(rgba, 0, (size_t)pl->w * pl->h * VFONT_RGBA_BYTES);
    const float scale = (float)cfg->size_px / (float)src->units_per_em;
    nsvgRasterize(rast, img, (float)-pl->x0, (float)-pl->y0, scale, rgba, pl->w, pl->h,
                  pl->w * VFONT_RGBA_BYTES);
    nsvgDelete(img);
    pack_rows(rgba, pl, cfg, bitmap + pl->offset);
    return ESP_OK;
}

/* Glyph table, ranges and header of the built font. */
static void fill_font(const vfont_src_t* src, const vfont_cfg_t* cfg, const vfont_metrics_t* m,
                      const vfont_plan_t* plan, uint16_t n, uint16_t range_count, uint32_t bitmap_size,
                      blitmap_range_t* ranges, blitmap_glyph_t* glyphs, uint8_t* bitmap, blitmap_font_t* f)
{
    uint16_t r = 0, cell_w = 0, cell_h = 0, fallback = BLITMAP_NO_GLYPH;
    for (uint16_t k = 0; k < n; ++k) {
        const vfont_plan_t* pl = &plan[k];
        const uint32_t cp = src->glyphs[pl->src].cp;
        if (k == 0 || cp != ranges[r - 1].first + ranges[r - 1].count) {
            ranges[r].first = cp;
            ranges[r].count = 0;
            ranges[r].glyph = k;
            r++;
        }
        ranges[r - 1].count++;
        glyphs[k].offset = pl->offset;
        glyphs[k].advance = pl->advance;
        glyphs[k].w = (uint8_t)pl->w;
        glyphs[k].h = (uint8_t)pl->h;
        glyphs[k].x_off = (int8_t)pl->x0;
        glyphs[k].y_off = (int8_t)(m->baseline + pl->y0);
        if (pl->advance > cell_w) cell_w = pl->advance;
        if (pl->h > cell_h) cell_h = pl->h;
        if (pl->src == src->fallback) fallback = k;
    }
    memset(f, 0, sizeof(*f));
    f->version = BLITMAP_FORMAT_VERSION;
    f->bpp = cfg->bpp;
    f->flags = BLITMAP_FLAG_NONE;
    f->cell_w = (uint8_t)cell_w;
    f->cell_h = (uint8_t)cell_h;
    f->line_h = (uint8_t)m->line_h;
    f->baseline = (uint8_t)m->baseline;
    f->glyph_count = n;
    f->range_count = range_count;
    f->fallback = fallback;
    f->bitmap_size = bitmap_size;
    f->ranges = ranges;
    f->glyphs = glyphs;
    f->bitmap = bitmap;
    f->name = src->name;
}

/* Temporary buffers of one build. */
typedef struct {
    bool* sel;
    vfont_plan_t* plan;
    char* svg;
    uint8_t* rgba;
    NSVGrasterizer* rast;
} vfont_scratch_t;

static void scratch_free(vfont_scratch_t* s)
{
    heap_caps_free(s->sel);
    heap_caps_free(s->plan);
    heap_caps_free(s->svg);
    heap_caps_free(s->rgba);
    if (s->rast) nsvgDeleteRasterizer(s->rast);
    memset(s, 0, sizeof(*s));
}

static esp_err_t build(const vfont_src_t* src, const vfont_cfg_t* cfg, vfont_t* out, vfont_scratch_t* s)
{
    vfont_metrics_t m;
    esp_err_t err = plan_metrics(src, cfg->size_px, &m);
    if (err != ESP_OK) return err;

    s->sel = heap_caps_malloc(src->glyph_count, cfg->alloc_caps);
    if (!s->sel) return ESP_ERR_NO_MEM;
    memset(s->sel, 0, src->glyph_count);
    const uint16_t n = select_glyphs(src, cfg->chars, s->sel);
    if (n == 0) {
        ESP_LOGE(TAG, "'%s': none of the requested characters are in the font", src->name ? src->name : "?");
        return ESP_ERR_INVALID_ARG;
    }
    s->plan = heap_caps_malloc(sizeof(vfont_plan_t) * n, cfg->alloc_caps);
    if (!s->plan) return ESP_ERR_NO_MEM;
    uint32_t bitmap_size = 0;
    uint16_t range_count = 0;
    size_t max_px = 0, max_path = 0;
    err = plan_all(src, cfg, &m, s->sel, s->plan, &bitmap_size, &range_count, &max_px, &max_path);
    if (err != ESP_OK) return err;

    const size_t ranges_bytes = sizeof(blitmap_range_t) * range_count;
    const size_t glyphs_bytes = sizeof(blitmap_glyph_t) * n;
    /* At least one bitmap byte, so the pointer is valid with no ink. */
    out->mem_size = ranges_bytes + glyphs_bytes + (bitmap_size ? bitmap_size : 1);
    out->mem = heap_caps_malloc(out->mem_size, cfg->alloc_caps);
    s->svg = heap_caps_malloc(sizeof(VFONT_SVG_HEAD) + max_path + sizeof(VFONT_SVG_TAIL), cfg->alloc_caps);
    s->rgba = heap_caps_malloc(max_px ? max_px * VFONT_RGBA_BYTES : 1, cfg->alloc_caps);
    s->rast = nsvgCreateRasterizer();
    if (!out->mem || !s->svg || !s->rgba || !s->rast) return ESP_ERR_NO_MEM;

    blitmap_range_t* ranges = (blitmap_range_t*)out->mem;
    blitmap_glyph_t* glyphs = (blitmap_glyph_t*)((uint8_t*)out->mem + ranges_bytes);
    uint8_t* bitmap = (uint8_t*)out->mem + ranges_bytes + glyphs_bytes;
    memset(bitmap, 0, bitmap_size ? bitmap_size : 1);
    for (uint16_t k = 0; k < n; ++k) {
        err = raster_glyph(src, cfg, &s->plan[k], s->rast, s->svg, s->rgba, bitmap);
        if (err != ESP_OK) return err;
    }
    fill_font(src, cfg, &m, s->plan, n, range_count, bitmap_size, ranges, glyphs, bitmap, &out->font);
    return blitmap_font_check(&out->font);
}

esp_err_t vfont_build(const vfont_src_t* src, const vfont_cfg_t* cfg, vfont_t* out)
{
    if (!src || !out) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    const vfont_cfg_t def = VFONT_CFG_DEFAULT;
    if (!cfg) cfg = &def;
    esp_err_t err = check_cfg(cfg);
    if (err == ESP_OK) err = check_src(src);
    if (err != ESP_OK) return err;

    vfont_scratch_t s;
    memset(&s, 0, sizeof(s));
    err = build(src, cfg, out, &s);
    scratch_free(&s);
    if (err != ESP_OK) {
        vfont_free(out);
        return err;
    }
    ESP_LOGI(TAG, "'%s' at %u px, %u bpp: %u glyphs, %u B", src->name ? src->name : "?",
             (unsigned)cfg->size_px, (unsigned)cfg->bpp, (unsigned)out->font.glyph_count,
             (unsigned)out->mem_size);
    return ESP_OK;
}

void vfont_free(vfont_t* vf)
{
    if (!vf) return;
    heap_caps_free(vf->mem);
    memset(vf, 0, sizeof(*vf));
}

fontdata vfont_fontdata(const vfont_t* vf)
{
    const fontdata fd = { vf && vf->mem ? &vf->font : NULL, false };
    return fd;
}

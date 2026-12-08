/* blitmap.c - lookup and checks for the blitmap format (blitmap.h). */
#include "hardware/drivers/lcd/blitmap/blitmap.h"
#include "esp_log.h"

static const char* TAG = "blitmap";

/* UTF-8 lead byte classes. */
#define UTF8_CONT_MASK   0xC0u
#define UTF8_CONT_BITS   0x80u
#define UTF8_2_MASK      0xE0u
#define UTF8_2_BITS      0xC0u
#define UTF8_3_MASK      0xF0u
#define UTF8_3_BITS      0xE0u
#define UTF8_4_MASK      0xF8u
#define UTF8_4_BITS      0xF0u
#define UTF8_CP_MAX      0x10FFFFu
#define UTF8_SURR_FIRST  0xD800u
#define UTF8_SURR_LAST   0xDFFFu

static esp_err_t check_bpp(uint8_t bpp)
{
    switch ((blitmap_bpp_t)bpp) {
        case BLITMAP_BPP_1:
        case BLITMAP_BPP_2:
        case BLITMAP_BPP_4:
            return ESP_OK;
        default:
            ESP_LOGE(TAG, "bpp %u not supported", (unsigned)bpp);
            return ESP_ERR_INVALID_ARG;
    }
}

static esp_err_t check_common(uint8_t version, uint8_t bpp, uint8_t flags, const char* name)
{
    if (version != BLITMAP_FORMAT_VERSION) {
        ESP_LOGE(TAG, "%s: format version %u, expected %u", name ? name : "?",
                 (unsigned)version, (unsigned)BLITMAP_FORMAT_VERSION);
        return ESP_ERR_INVALID_VERSION;
    }
    esp_err_t err = check_bpp(bpp);
    if (err != ESP_OK) return err;
    if (flags & ~(unsigned)BLITMAP_FLAGS_KNOWN) {
        ESP_LOGE(TAG, "%s: unknown flags 0x%02x", name ? name : "?", (unsigned)flags);
        return ESP_ERR_INVALID_ARG;
    }
    if ((flags & BLITMAP_FLAG_SUBPIXEL) && bpp != BLITMAP_BPP_1) {
        ESP_LOGE(TAG, "%s: subpixel data must be 1 bpp", name ? name : "?");
        return ESP_ERR_INVALID_ARG;
    }
    return ESP_OK;
}

esp_err_t blitmap_glyph_view(const blitmap_font_t* font, uint16_t index, blitmap_view_t* out)
{
    if (!font || !out || index >= font->glyph_count) return ESP_ERR_INVALID_ARG;
    out->bpp = font->bpp;
    out->flags = font->flags;
    if (font->flags & BLITMAP_FLAG_CELLS) {
        out->w = font->cell_w;
        out->h = font->cell_h;
        out->row_bytes = blitmap_row_bytes(font->cell_w, font->bpp);
        out->bits = font->bitmap + (size_t)index * font->cell_h * out->row_bytes;
        out->x_off = 0;
        out->y_off = 0;
        out->advance = font->cell_w;
        return ESP_OK;
    }
    if (!font->glyphs) return ESP_ERR_INVALID_ARG;
    const blitmap_glyph_t* g = &font->glyphs[index];
    out->w = g->w;
    out->h = g->h;
    out->row_bytes = blitmap_row_bytes(g->w, font->bpp);
    out->bits = font->bitmap + g->offset;
    out->x_off = g->x_off;
    out->y_off = g->y_off;
    out->advance = (uint16_t)g->advance;
    return ESP_OK;
}

esp_err_t blitmap_font_header_check(const blitmap_font_t* font)
{
    if (!font || !font->ranges || !font->bitmap || font->range_count == 0) return ESP_ERR_INVALID_ARG;
    esp_err_t err = check_common(font->version, font->bpp, font->flags, font->name);
    if (err != ESP_OK) return err;
    if (!(font->flags & BLITMAP_FLAG_CELLS) && !font->glyphs) {
        ESP_LOGE(TAG, "%s: no glyph table and no CELLS flag", font->name);
        return ESP_ERR_INVALID_ARG;
    }
    return ESP_OK;
}

esp_err_t blitmap_font_check(const blitmap_font_t* font)
{
    esp_err_t err = blitmap_font_header_check(font);
    if (err != ESP_OK) return err;
    if (font->fallback != BLITMAP_NO_GLYPH && font->fallback >= font->glyph_count) {
        ESP_LOGE(TAG, "%s: fallback %u out of range", font->name, (unsigned)font->fallback);
        return ESP_ERR_INVALID_SIZE;
    }
    /* Ranges: sorted, not overlapping, inside the glyph table. */
    for (uint16_t i = 0; i < font->range_count; ++i) {
        const blitmap_range_t* r = &font->ranges[i];
        if ((uint32_t)r->glyph + r->count > font->glyph_count) {
            ESP_LOGE(TAG, "%s: range %u past the glyph table", font->name, (unsigned)i);
            return ESP_ERR_INVALID_SIZE;
        }
        if (i > 0) {
            const blitmap_range_t* p = &font->ranges[i - 1];
            if (r->first < p->first + p->count) {
                ESP_LOGE(TAG, "%s: range %u not sorted", font->name, (unsigned)i);
                return ESP_ERR_INVALID_ARG;
            }
        }
    }
    /* Every glyph inside the bitmap. */
    for (uint16_t i = 0; i < font->glyph_count; ++i) {
        blitmap_view_t v;
        err = blitmap_glyph_view(font, i, &v);
        if (err != ESP_OK) return err;
        const size_t end = (size_t)(v.bits - font->bitmap) + (size_t)v.row_bytes * v.h;
        if (end > font->bitmap_size) {
            ESP_LOGE(TAG, "%s: glyph %u past the bitmap", font->name, (unsigned)i);
            return ESP_ERR_INVALID_SIZE;
        }
    }
    return ESP_OK;
}

esp_err_t blitmap_image_check(const blitmap_image_t* img)
{
    if (!img || !img->bitmap) return ESP_ERR_INVALID_ARG;
    esp_err_t err = check_common(img->version, img->bpp, img->flags, img->name);
    if (err != ESP_OK) return err;
    if (img->flags & (BLITMAP_FLAG_CELLS | BLITMAP_FLAG_FIXED)) {
        ESP_LOGE(TAG, "%s: font flags on an image", img->name);
        return ESP_ERR_INVALID_ARG;
    }
    if (img->row_bytes < blitmap_row_bytes(img->w, img->bpp) ||
        (size_t)img->row_bytes * img->h > img->bitmap_size) {
        ESP_LOGE(TAG, "%s: rows do not fit the bitmap", img->name);
        return ESP_ERR_INVALID_SIZE;
    }
    return ESP_OK;
}

esp_err_t blitmap_glyph_find(const blitmap_font_t* font, uint32_t cp, uint16_t* index)
{
    if (!font || !index || font->range_count == 0) return ESP_ERR_INVALID_ARG;
    /* Range 0 (ASCII) directly. */
    const blitmap_range_t* r = &font->ranges[0];
    if (cp - r->first < r->count) {   /* unsigned: also false for cp < first */
        *index = (uint16_t)(r->glyph + (cp - r->first));
        return ESP_OK;
    }
    /* Binary search over the rest. */
    int lo = 1, hi = (int)font->range_count - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        r = &font->ranges[mid];
        if (cp < r->first) {
            hi = mid - 1;
        } else if (cp - r->first >= r->count) {
            lo = mid + 1;
        } else {
            *index = (uint16_t)(r->glyph + (cp - r->first));
            return ESP_OK;
        }
    }
    return ESP_ERR_NOT_FOUND;
}

esp_err_t blitmap_image_view(const blitmap_image_t* img, blitmap_view_t* out)
{
    if (!img || !out || !img->bitmap) return ESP_ERR_INVALID_ARG;
    out->bits = img->bitmap;
    out->w = img->w;
    out->h = img->h;
    out->row_bytes = img->row_bytes;
    out->x_off = 0;
    out->y_off = 0;
    out->advance = img->w;
    out->bpp = img->bpp;
    out->flags = img->flags;
    return ESP_OK;
}

esp_err_t blitmap_icon_set_check(const blitmap_icon_set_t* set)
{
    if (!set || !set->icons || set->count == 0) {
        ESP_LOGE(TAG, "icon set: NULL or empty");
        return ESP_ERR_INVALID_ARG;
    }
    if (set->first_cp < BLITMAP_ICON_CP_FIRST ||
        set->first_cp + set->count - 1u > BLITMAP_ICON_CP_LAST) {
        ESP_LOGE(TAG, "icon set '%s': U+%04X + %u is outside the private use area",
                 set->name ? set->name : "?", (unsigned)set->first_cp, (unsigned)set->count);
        return ESP_ERR_INVALID_ARG;
    }
    for (uint16_t i = 0; i < set->count; ++i) {
        const esp_err_t err = blitmap_image_check(set->icons[i]);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "icon set '%s': icon %u fails the image check",
                     set->name ? set->name : "?", (unsigned)i);
            return err;
        }
    }
    return ESP_OK;
}

esp_err_t blitmap_icon_find(const blitmap_icon_set_t* set, uint32_t cp, const blitmap_image_t** out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    if (!set || !set->icons || cp < set->first_cp || cp - set->first_cp >= set->count)
        return ESP_ERR_NOT_FOUND;
    *out = set->icons[cp - set->first_cp];
    return *out ? ESP_OK : ESP_ERR_NOT_FOUND;
}

uint32_t blitmap_utf8_next(const char** p, const char* end)
{
    const uint8_t* s = (const uint8_t*)*p;
    const uint8_t b0 = s[0];
    int n;
    uint32_t cp;
    uint32_t min;
    if (b0 < 0x80u) {
        *p += 1;
        return b0;
    } else if ((b0 & UTF8_2_MASK) == UTF8_2_BITS) {
        n = 2; cp = b0 & 0x1Fu; min = 0x80u;
    } else if ((b0 & UTF8_3_MASK) == UTF8_3_BITS) {
        n = 3; cp = b0 & 0x0Fu; min = 0x800u;
    } else if ((b0 & UTF8_4_MASK) == UTF8_4_BITS) {
        n = 4; cp = b0 & 0x07u; min = 0x10000u;
    } else {
        *p += 1;
        return BLITMAP_CP_REPLACEMENT;
    }
    if ((const char*)s + n > end) {
        *p += 1;
        return BLITMAP_CP_REPLACEMENT;
    }
    for (int i = 1; i < n; ++i) {
        if ((s[i] & UTF8_CONT_MASK) != UTF8_CONT_BITS) {
            *p += 1;
            return BLITMAP_CP_REPLACEMENT;
        }
        cp = (cp << 6) | (s[i] & 0x3Fu);
    }
    /* Overlong forms, surrogates and values past U+10FFFF are invalid. */
    if (cp < min || cp > UTF8_CP_MAX || (cp >= UTF8_SURR_FIRST && cp <= UTF8_SURR_LAST)) {
        *p += 1;
        return BLITMAP_CP_REPLACEMENT;
    }
    *p += n;
    return cp;
}

/* desktop/blitmap.sh prints flash sizes with these struct sizes, and the
   glyph table is meant to be 8 bytes per glyph. */
_Static_assert(sizeof(blitmap_glyph_t) == 8, "blitmap_glyph_t must stay 8 bytes");
_Static_assert(sizeof(blitmap_range_t) == 8, "blitmap_range_t must stay 8 bytes");
#if UINTPTR_MAX == 0xFFFFFFFFu
_Static_assert(sizeof(blitmap_font_t) == 36, "blitmap_font_t size changed: update blitmap.sh");
_Static_assert(sizeof(blitmap_image_t) == 24, "blitmap_image_t size changed: update blitmap.sh");
#endif

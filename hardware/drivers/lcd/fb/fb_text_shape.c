/* fb_text_shape.c - the shaper: walks a UTF-8 string once and yields
 * items (glyph, space, icon, line break, skip) with their advance in
 * line units. Layout and raster both read the string only through this,
 * so they cannot disagree about widths. ESC is a control character.
 */
#include "fb_text_internal.h"

#include "esp_log.h"

static const char* TAG = "fb_text";

/* Codepoints below this, and DEL, are control characters. */
#define FB_TEXT_CP_FIRST_PRINTABLE 0x20u
#define FB_TEXT_CP_DEL             0x7Fu
#define FB_TEXT_CP_NEWLINE         0x0Au
#define FB_TEXT_CP_SPACE           0x20u

void fbt_shaper_init(fbt_shaper_t* sh, const fb_text_style_t* st, fb_glyph_mode_t mode,
                     subpixel_order_t order, const char* str, uint32_t start, uint32_t end)
{
    sh->f = st->font.bm;
    sh->icons = st->icons;
    sh->base = str;
    sh->p = str + start;
    sh->end = str + end;
    sh->mode = mode;
    sh->order = order;
    sh->angle = st->angle;
    sh->icon_gap = st->icon_gap;
}

void fbt_shaper_init_layout(fbt_shaper_t* sh, const fb_text_layout_t* lay, uint32_t start, uint32_t end)
{
    fbt_shaper_init(sh, &lay->style, (fb_glyph_mode_t)lay->mode, (subpixel_order_t)lay->order,
                    lay->str, start, end);
}

static bool shape_icon(fbt_shaper_t* sh, uint32_t cp, fbt_item_t* it, esp_err_t* err)
{
    const blitmap_image_t* img = NULL;
    if (blitmap_icon_find(sh->icons, cp, &img) != ESP_OK) return false;
    fb_glyph_mode_t im;
    esp_err_t e = fbt_pick_mode(sh->order, sh->angle, img->bpp, img->flags, &im);
    if (e == ESP_OK) e = blitmap_image_view(img, &it->view);
    if (e != ESP_OK) {
        *err = e;
        return true;
    }
    const int img_upp = fbt_units_per_px(im);
    const int w_px = fbt_ceil_div(it->view.w, img_upp);
    it->kind = FB_TEXT_ITEM_ICON;
    it->icon_mode = im;
    it->adv = (int32_t)(w_px + sh->icon_gap) * fbt_units_per_px(sh->mode);
    it->ascent = (int16_t)it->view.h;
    it->view.y_off = (int16_t)-it->view.h;   /* bottom on the baseline */
    return true;
}

static esp_err_t shape_glyph(fbt_shaper_t* sh, uint32_t cp, fbt_item_t* it)
{
    const blitmap_font_t* f = sh->f;
    uint16_t gi = 0;
    esp_err_t e = blitmap_glyph_find(f, cp, &gi);
    if (e == ESP_ERR_NOT_FOUND) {
        if (f->fallback == BLITMAP_NO_GLYPH) {
            it->kind = FB_TEXT_ITEM_SKIP;
            it->adv = f->cell_w;
            return ESP_OK;
        }
        gi = f->fallback;
    } else if (e != ESP_OK) {
        return e;
    }
    e = blitmap_glyph_view(f, gi, &it->view);
    if (e != ESP_OK) return e;
    it->kind = (cp == FB_TEXT_CP_SPACE) ? FB_TEXT_ITEM_SPACE : FB_TEXT_ITEM_GLYPH;
    it->adv = it->view.advance;
    it->ascent = f->baseline;
    it->view.y_off = (int16_t)(it->view.y_off - f->baseline);   /* relative to the baseline */
    return ESP_OK;
}

bool fbt_shaper_next(fbt_shaper_t* sh, fbt_item_t* it, esp_err_t* err)
{
    *err = ESP_OK;
    if (sh->p >= sh->end) return false;
    it->start = (uint32_t)(sh->p - sh->base);
    it->adv = 0;
    it->ascent = 0;
    const uint32_t cp = blitmap_utf8_next(&sh->p, sh->end);

    if (cp == FB_TEXT_CP_NEWLINE) {
        it->kind = FB_TEXT_ITEM_NEWLINE;
    } else if (cp < FB_TEXT_CP_FIRST_PRINTABLE || cp == FB_TEXT_CP_DEL) {
        it->kind = FB_TEXT_ITEM_SKIP;
        it->adv = sh->f->cell_w;
    } else if (!shape_icon(sh, cp, it, err)) {
        *err = shape_glyph(sh, cp, it);
    }
    it->end = (uint32_t)(sh->p - sh->base);
    if (*err != ESP_OK) {
        ESP_LOGE(TAG, "shaping U+%04X at byte %u: %s", (unsigned)cp, (unsigned)it->start,
                 esp_err_to_name(*err));
        return false;
    }
    return true;
}

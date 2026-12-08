/* fb_text_shape.c - the shaper: walks a UTF-8 string once and yields
 * items (glyph, space, icon, line break, color change, skip) with their
 * advance in line units. Layout and raster both read the string only
 * through this, so they cannot disagree about widths.
 *
 * Markup (style.markup, fb_text.h): ESC 'c' HHHH sets the ink to RGB565
 * 0xHHHH, ESC 'r' sets it back to the style color. Any other byte after
 * ESC makes the ESC a zero-width skip and the bytes after it draw as
 * text. */
#include "fb_text_internal.h"

#include "esp_log.h"

static const char* TAG = "fb_text";

/* Codepoints below this, and DEL, are control characters. */
#define FB_TEXT_CP_FIRST_PRINTABLE 0x20u
#define FB_TEXT_CP_DEL             0x7Fu
#define FB_TEXT_CP_NEWLINE         0x0Au
#define FB_TEXT_CP_SPACE           0x20u
/* Markup bytes. */
#define FB_TEXT_ESC                0x1B
#define FB_TEXT_ESC_COLOR          'c'
#define FB_TEXT_ESC_RESET          'r'
#define FB_TEXT_ESC_COLOR_DIGITS   4

void fbt_shaper_init(fbt_shaper_t* sh, const fb_text_style_t* st, fb_glyph_mode_t mode,
                     subpixel_order_t order, const char* str, uint32_t start, uint32_t end)
{
    sh->f = st->font.bm;
    sh->icons = st->icons;
    sh->base = str;
    sh->p = str + start;
    sh->end = str + end;
    sh->markup = st->markup;
    sh->reset_color = st->color;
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

static int hex_digit(char ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

/* Markup after an ESC at sh->p - 1. true with a COLOR item when the escape
   is complete and valid (and sh->p moved past it); false leaves sh->p
   where it was. */
static bool parse_escape(fbt_shaper_t* sh, fbt_item_t* it)
{
    const char* q = sh->p;
    if (q >= sh->end) return false;
    switch (*q) {
        case FB_TEXT_ESC_RESET:
            it->color = sh->reset_color;
            sh->p = q + 1;
            return true;
        case FB_TEXT_ESC_COLOR: {
            if (sh->end - (q + 1) < FB_TEXT_ESC_COLOR_DIGITS) return false;
            unsigned v = 0;
            for (int i = 1; i <= FB_TEXT_ESC_COLOR_DIGITS; ++i) {
                const int d = hex_digit(q[i]);
                if (d < 0) return false;
                v = (v << 4) | (unsigned)d;
            }
            it->color = (uint16_t)v;
            sh->p = q + 1 + FB_TEXT_ESC_COLOR_DIGITS;
            return true;
        }
        default:
            /* Not markup: the ESC is skipped and the rest drawn as text.
               Not logged: this runs every frame. */
            return false;
    }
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
    } else if (cp == FB_TEXT_ESC && sh->markup) {
        it->kind = parse_escape(sh, it) ? FB_TEXT_ITEM_COLOR : FB_TEXT_ITEM_SKIP;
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

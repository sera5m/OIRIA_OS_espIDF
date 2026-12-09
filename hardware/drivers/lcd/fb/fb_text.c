/* fb_text.c - public text calls (fb_text.h): style, layout draw, the
 * one-call draws, measuring and blitmap images. The work is in
 * fb_text_shape.c (string -> items), fb_text_layout.c (items -> lines) and
 * fb_text_raster.c (pixels). See fb_notes.md and
 * hardware/drivers/lcd/blitmap/blitmap_notes.md. */
#include "fb_draw.h"
#include "fb_text_internal.h"
#include "hardware/drivers/abstraction_layers/al_scr.h"

#include <string.h>
#include "esp_log.h"

static const char* TAG = "fb_text";

fb_text_style_t fb_text_style(fontdata font, uint16_t color)
{
    const fb_text_style_t st = FB_TEXT_STYLE_DEFAULT;
    fb_text_style_t out = st;
    out.font = font;
    out.color = color;
    return out;
}

// ===================================================================
// DRAWING A LAYOUT
// ===================================================================

/* Pass 1 with draw_bg: each line's advance x height box in bg_color, so
   no box covers ink of a neighbouring line. */
static void draw_line_backgrounds(fbt_ctx_t* c, const fb_text_layout_t* lay)
{
    const uint16_t bg = lcd_color(lay->style.bg_color);
    for (uint16_t i = 0; i < lay->n_lines; ++i) {
        const fb_text_line_t* ln = &lay->lines[i];
        fbt_fill_rect(c, fbt_line_x(lay, i), ln->top, ln->width, ln->height, bg);
    }
}

/* An icon draws in its own mode (an AA icon in a mono line, a pixel icon
   in a subpixel line), at the whole pixel at or after pen. */
static esp_err_t draw_icon(fbt_ctx_t* c, const fb_text_layout_t* lay, const fbt_item_t* it,
                           int32_t pen, int gy)
{
    const int upp = lay->units_per_px;
    const int px = (int)(fbt_icon_pen(pen, upp) / upp);
    fbt_ctx_t ic = *c;
    ic.mode = it->icon_mode;
    ic.any = false;
    const esp_err_t err = fbt_draw_view(&ic, &it->view, px * fbt_units_per_px(it->icon_mode), gy);
    fbt_ctx_merge(c, &ic);
    return err;
}

/* Pass 2: the items of line i. */
static esp_err_t draw_line(fbt_ctx_t* c, const fb_text_layout_t* lay, uint16_t i)
{
    const fb_text_line_t* ln = &lay->lines[i];
    const int baseline = ln->top + ln->ascent;
    int32_t pen = fbt_line_x(lay, i);
    fbt_ctx_set_color(c, ln->color);
    fbt_shaper_t sh;
    fbt_shaper_init_layout(&sh, lay, ln->start, ln->end);
    fbt_item_t it;
    esp_err_t err = ESP_OK;
    while (fbt_shaper_next(&sh, &it, &err)) {
        switch (it.kind) {
            case FB_TEXT_ITEM_GLYPH:
            case FB_TEXT_ITEM_SPACE:
                err = fbt_draw_view(c, &it.view, pen + it.view.x_off, baseline + it.view.y_off);
                pen += it.adv;
                break;
            case FB_TEXT_ITEM_ICON:
                err = draw_icon(c, lay, &it, pen, baseline + it.view.y_off);
                pen = fbt_icon_pen(pen, lay->units_per_px) + it.adv;
                break;
            case FB_TEXT_ITEM_SKIP:
                pen += it.adv;
                break;
            case FB_TEXT_ITEM_COLOR:
                fbt_ctx_set_color(c, it.color);
                break;
            case FB_TEXT_ITEM_NEWLINE:
                /* Line ranges end before their '\n'; one here is a layout bug. */
                ESP_LOGE(TAG, "line %u holds a line break", (unsigned)i);
                return ESP_ERR_INVALID_STATE;
            default:
                ESP_LOGE(TAG, "draw: item kind %d not known", (int)it.kind);
                return ESP_ERR_INVALID_STATE;
        }
        if (err != ESP_OK) return err;
    }
    return err;
}

esp_err_t fb_text_draw_layout(const fb_text_layout_t* lay, int x, int y)
{
    if (!framebuffer) return ESP_ERR_INVALID_STATE;
    if (!lay || !lay->str || !lay->style.font.bm || lay->style.size == 0) return ESP_ERR_INVALID_ARG;
    if (lay->order >= SUBPIXEL_ORDER_COUNT || lay->mode >= FB_GLYPH_MODE_COUNT) return ESP_ERR_INVALID_ARG;
    const fb_text_style_t* st = &lay->style;
    fbt_ctx_t c;
    fbt_ctx_init(&c, st->angle, x, y, st->size, st->color,
                 (subpixel_order_t)lay->order, (fb_glyph_mode_t)lay->mode);
    if (st->draw_bg) draw_line_backgrounds(&c, lay);
    esp_err_t err = ESP_OK;
    for (uint16_t i = 0; i < lay->n_lines && err == ESP_OK; ++i)
        err = draw_line(&c, lay, i);
    /* Underline and strike. Bold (bit 2) and italic (bit 3) are ignored. */
    if (err == ESP_OK && (st->decor & 3) && lay->units_per_px == 1) {
        const uint16_t ink = lcd_color(st->color);
        for (uint16_t i = 0; i < lay->n_lines; ++i) {
            const fb_text_line_t* ln = &lay->lines[i];
            if (st->decor & 1)
                fbt_fill_rect(&c, fbt_line_x(lay, i), ln->top + ln->ascent - 1, ln->width, 1, ink);
            if (st->decor & 2)
                fbt_fill_rect(&c, fbt_line_x(lay, i), ln->top + ln->ascent / 2, ln->width, 1, ink);
        }
    }
    /* Whatever was drawn before an error is marked too. */
    fbt_ctx_finish(&c);
    return err;
}

// ===================================================================
// ONE-CALL DRAWS
// ===================================================================

esp_err_t fb_draw_text_box(int x, int y, int w, int h, const char* str, size_t len,
                           const fb_text_style_t* st)
{
    if (!framebuffer) return ESP_ERR_INVALID_STATE;
    fb_text_layout_t lay;
    esp_err_t err = fb_text_layout(st, str, len, w, h, &lay);
    if (err != ESP_OK) return err;
    return fb_text_draw_layout(&lay, x, y);
}

esp_err_t fb_draw_text_n(int x, int y, const char* str, size_t len, const fb_text_style_t* st)
{
    return fb_draw_text_box(x, y, 0, 0, str, len, st);
}

esp_err_t fb_draw_text(int x, int y, const char* str, const fb_text_style_t* st)
{
    if (!str) return ESP_ERR_INVALID_ARG;
    return fb_draw_text_box(x, y, 0, 0, str, strlen(str), st);
}

esp_err_t fb_draw_blitmap_image(int x, int y, const blitmap_image_t* img,
                                uint16_t color, uint8_t size, uint8_t angle)
{
    if (!framebuffer) return ESP_ERR_INVALID_STATE;
    if (!img || size == 0) return ESP_ERR_INVALID_ARG;
    esp_err_t err = blitmap_image_check(img);
    if (err != ESP_OK) return err;
    const subpixel_order_t order = screen_get_subpixel_order();
    fb_glyph_mode_t mode;
    err = fbt_pick_mode(order, angle, img->bpp, img->flags, &mode);
    if (err != ESP_OK) return err;
    fbt_ctx_t c;
    fbt_ctx_init(&c, angle, x, y, size, color, order, mode);
    blitmap_view_t v;
    err = blitmap_image_view(img, &v);
    if (err != ESP_OK) return err;
    err = fbt_draw_view(&c, &v, 0, 0);
    fbt_ctx_finish(&c);
    return err;
}

// ===================================================================
// MEASURING
// ===================================================================

int fb_text_width(fontdata fdat, uint8_t angle, const char* str, size_t len)
{
    if (!fdat.bm || !str || blitmap_font_header_check(fdat.bm) != ESP_OK) return 0;
    fb_text_style_t st = fb_text_style(fdat, 0);
    st.angle = angle;
    st.markup = false;   /* measures the bytes as written */
    const subpixel_order_t order = screen_get_subpixel_order();
    fb_glyph_mode_t mode;
    if (fbt_pick_mode(order, angle, fdat.bm->bpp, fdat.bm->flags, &mode) != ESP_OK) return 0;
    const int upp = fbt_units_per_px(mode);
    fbt_shaper_t sh;
    fbt_shaper_init(&sh, &st, mode, order, str, 0, (uint32_t)len);
    fbt_item_t it;
    esp_err_t err = ESP_OK;
    int32_t pen = 0, widest = 0;
    while (fbt_shaper_next(&sh, &it, &err)) {
        if (it.kind == FB_TEXT_ITEM_NEWLINE) {
            if (pen > widest) widest = pen;
            pen = 0;
            continue;
        }
        pen += it.adv;
    }
    if (pen > widest) widest = pen;
    return fbt_ceil_div((int)widest, upp);
}

int fb_font_line_h(fontdata fdat)
{
    return fdat.bm ? fdat.bm->line_h : 0;
}

int fb_font_cell_w(fontdata fdat, uint8_t angle)
{
    if (!fdat.bm) return 0;
    fb_glyph_mode_t mode;
    if (fbt_pick_mode(screen_get_subpixel_order(), angle, fdat.bm->bpp, fdat.bm->flags, &mode) != ESP_OK)
        return 0;
    return fbt_ceil_div(fdat.bm->cell_w, fbt_units_per_px(mode));
}

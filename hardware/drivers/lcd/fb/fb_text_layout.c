/* fb_text_layout.c - lines from items: hard breaks, word/char wrap in a box
 * width, line metrics (tall icons push the baseline down) and alignment.
 *
 * Greedy and single pass: the last break candidate (a space) is
 * remembered with the line width, metrics and color at that point, and
 * the width since it. When an item does not fit, the line ends at the
 * candidate and the next line already knows its width so far; nothing is
 * measured twice. O(bytes) per layout. */
#include "fb_text_internal.h"
#include "hardware/drivers/abstraction_layers/al_scr.h"

#include <string.h>
#include "esp_log.h"

static const char* TAG = "fb_text";

/* Metrics of a part of a line. */
typedef struct {
    int32_t width;
    int16_t ascent;
} run_t;

typedef struct {
    fb_text_layout_t* lay;
    int16_t font_ascent, font_descent;
    int32_t box_h;           /* pixels at size 1, 0 = none */
    int32_t y;               /* top of the next line */
    bool stop;               /* no more lines fit */

    uint32_t start;          /* current line */
    uint16_t start_color;
    run_t line;

    bool     brk;            /* a break candidate on this line */
    uint32_t brk_end;        /* the line would end here (the space's first byte) */
    uint32_t brk_next;       /* and the next start here (after the space) */
    uint16_t brk_color;      /* ink color after the space */
    run_t    before_brk;     /* the line up to the space */
    run_t    after_brk;      /* the line after the space */
} layout_state_t;

static void begin_line(layout_state_t* s, uint32_t start, uint16_t color, run_t line)
{
    s->start = start;
    s->start_color = color;
    s->line = line;
    s->brk = false;
}

/* Ends the current line at byte `end` with metrics m. Sets s->stop when
   the line does not fit (lines full, or past the box height). */
static void end_line(layout_state_t* s, uint32_t end, run_t m)
{
    fb_text_layout_t* lay = s->lay;
    const int16_t height = (int16_t)(m.ascent + s->font_descent);
    if (lay->n_lines >= FB_TEXT_MAX_LINES ||
        (s->box_h > 0 && s->y + height > s->box_h)) {
        lay->truncated = true;
        s->stop = true;
        return;
    }
    fb_text_line_t* ln = &lay->lines[lay->n_lines++];
    ln->start = s->start;
    ln->end = end;
    ln->width = m.width;
    ln->top = (int16_t)s->y;
    ln->ascent = m.ascent;
    ln->height = height;
    ln->color = s->start_color;
    if (m.width > lay->width) lay->width = m.width;
    s->y += height + lay->style.line_gap;
}

static run_t empty_run(const layout_state_t* s)
{
    const run_t r = { 0, s->font_ascent };
    return r;
}

static void run_add(run_t* r, int32_t adv, int16_t ascent)
{
    r->width += adv;
    if (ascent > r->ascent) r->ascent = ascent;
}

/* Advance of an item placed at pen (icons start on a whole pixel). */
static int32_t item_adv(const fbt_item_t* it, int32_t pen, int upp)
{
    if (it->kind == FB_TEXT_ITEM_ICON) return fbt_icon_pen(pen, upp) - pen + it->adv;
    return it->adv;
}

/* Makes room for an item of advance adv that does not fit the box. */
static void wrap_before(layout_state_t* s, const fbt_item_t* it, uint16_t color)
{
    const fb_text_layout_t* lay = s->lay;
    if (lay->style.wrap == FB_TEXT_WRAP_WORD && s->brk && s->brk_end > s->start) {
        const run_t carried = s->after_brk;
        const uint32_t next = s->brk_next;
        const uint16_t next_color = s->brk_color;
        end_line(s, s->brk_end, s->before_brk);
        if (s->stop) return;
        run_t line = empty_run(s);
        run_add(&line, carried.width, carried.ascent);
        begin_line(s, next, next_color, line);
        /* The word alone is still too wide: break it before this item. */
        const int upp = lay->units_per_px;
        if (s->line.width > 0 && s->line.width + item_adv(it, s->line.width, upp) > lay->box_w) {
            end_line(s, it->start, s->line);
            if (s->stop) return;
            begin_line(s, it->start, color, empty_run(s));
        }
        return;
    }
    end_line(s, it->start, s->line);
    if (s->stop) return;
    begin_line(s, it->start, color, empty_run(s));
}

esp_err_t fb_text_layout(const fb_text_style_t* st, const char* str, size_t len,
                         int box_w, int box_h, fb_text_layout_t* lay)
{
    if (!st || !str || !lay || !st->font.bm || st->size == 0 || box_w < 0 || box_h < 0)
        return ESP_ERR_INVALID_ARG;
    if (st->align >= FB_TEXT_ALIGN_COUNT || st->wrap >= FB_TEXT_WRAP_COUNT) {
        ESP_LOGE(TAG, "style: align %u / wrap %u not known", (unsigned)st->align, (unsigned)st->wrap);
        return ESP_ERR_INVALID_ARG;
    }
    const blitmap_font_t* f = st->font.bm;
    esp_err_t err = blitmap_font_header_check(f);
    if (err != ESP_OK) return err;

    memset(lay, 0, sizeof(*lay) - sizeof(lay->lines));
    lay->str = str;
    lay->len = len;
    lay->style = *st;
    subpixel_order_t order = screen_get_subpixel_order();
    fb_glyph_mode_t mode;
    err = fbt_pick_mode(order, st->angle, f->bpp, f->flags, &mode);
    if (err != ESP_OK) return err;
    /* An unknown order was logged by fbt_pick_mode and draws full pixels,
       like NONE; the layout keeps NONE so icons pick the same. */
    if ((unsigned)order >= SUBPIXEL_ORDER_COUNT) order = SUBPIXEL_ORDER_NONE;
    lay->mode = (uint8_t)mode;
    lay->order = (uint8_t)order;
    const int upp = fbt_units_per_px(mode);
    lay->units_per_px = (uint8_t)upp;
    lay->box_w = (int32_t)(box_w / st->size) * upp;

    layout_state_t s;
    memset(&s, 0, sizeof(s));
    s.lay = lay;
    s.font_ascent = f->baseline;
    s.font_descent = (int16_t)(f->line_h - f->baseline);
    s.box_h = box_h / st->size;
    begin_line(&s, 0, st->color, empty_run(&s));

    const bool wrapping = lay->box_w > 0 && st->wrap != FB_TEXT_WRAP_NONE;
    uint16_t color = st->color;
    fbt_shaper_t sh;
    fbt_shaper_init_layout(&sh, lay, 0, (uint32_t)len);
    fbt_item_t it;
    while (!s.stop && fbt_shaper_next(&sh, &it, &err)) {
        switch (it.kind) {
            case FB_TEXT_ITEM_NEWLINE:
                end_line(&s, it.start, s.line);
                begin_line(&s, it.end, color, empty_run(&s));
                break;
            case FB_TEXT_ITEM_COLOR:
                color = it.color;
                break;
            case FB_TEXT_ITEM_SPACE:
                s.brk = true;
                s.brk_end = it.start;
                s.brk_next = it.end;
                s.brk_color = color;
                s.before_brk = s.line;
                s.after_brk.width = 0;
                s.after_brk.ascent = 0;
                run_add(&s.line, it.adv, it.ascent);
                break;
            case FB_TEXT_ITEM_GLYPH:
            case FB_TEXT_ITEM_ICON:
            case FB_TEXT_ITEM_SKIP: {
                if (wrapping && s.line.width > 0 &&
                    s.line.width + item_adv(&it, s.line.width, upp) > lay->box_w) {
                    wrap_before(&s, &it, color);
                    if (s.stop) break;
                }
                const int32_t adv = item_adv(&it, s.line.width, upp);
                run_add(&s.line, adv, it.ascent);
                run_add(&s.after_brk, adv, it.ascent);
                break;
            }
            default:
                ESP_LOGE(TAG, "layout: item kind %d not known", (int)it.kind);
                return ESP_ERR_INVALID_STATE;
        }
    }
    if (err != ESP_OK) return err;
    if (!s.stop) end_line(&s, (uint32_t)len, s.line);

    lay->w_px = fbt_ceil_div((int)lay->width, upp) * st->size;
    if (lay->n_lines > 0) {
        const fb_text_line_t* last = &lay->lines[lay->n_lines - 1];
        lay->h_px = (last->top + last->height) * st->size;
    }
    return ESP_OK;
}

int32_t fbt_line_x(const fb_text_layout_t* lay, uint16_t i)
{
    const int32_t room = (lay->box_w > 0 ? lay->box_w : lay->width) - lay->lines[i].width;
    if (room <= 0) return 0;
    switch ((fb_text_align_t)lay->style.align) {
        case FB_TEXT_ALIGN_LEFT:   return 0;
        case FB_TEXT_ALIGN_CENTER: return room / 2;
        case FB_TEXT_ALIGN_RIGHT:  return room;
        default:
            ESP_LOGE(TAG, "align %u not known", (unsigned)lay->style.align);
            return 0;
    }
}

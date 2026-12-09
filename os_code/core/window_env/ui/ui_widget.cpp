#include "ui_widget.h"
#include "ui_font.h"
#include "ui_widgets.h"
#include "hardware/drivers/lcd/fb/fb_draw.h"
#include <stdlib.h>
#include <string.h>

static ui_widget_t* alloc_w(ui_wtype_t type)
{
    ui_widget_t* w = (ui_widget_t*)calloc(1, sizeof(ui_widget_t));
    if (!w) return nullptr;
    static uint16_t next_id = 1;
    w->id      = next_id++;
    if (next_id == 0) next_id = 1;
    w->type    = type;
    w->style   = ui_style_dark();
    w->font    = UI_FONT_8;
    w->visible = true;
    w->maxv    = 1;
    if (type == UI_W_FIELD) {
        char* buf = (char*)calloc(32, 1);
        if (!buf) { free(w); return nullptr; }
        w->text = buf;
    }
    return w;
}

ui_widget_t* ui_w_create(ui_wtype_t type, ui_widget_t* parent)
{
    ui_widget_t* w = alloc_w(type);
    if (w && parent) ui_w_add(parent, w);
    return w;
}

void ui_w_add(ui_widget_t* parent, ui_widget_t* child)
{
    if (!parent || !child) return;
    child->parent = parent;
    child->next   = nullptr;
    if (!parent->first_child) {
        parent->first_child = child;
        return;
    }
    ui_widget_t* t = parent->first_child;
    while (t->next) t = t->next;
    t->next = child;
}

ui_widget_t* ui_w_box(ui_widget_t* parent, int w, int h)
{
    ui_widget_t* b = ui_w_create(UI_W_BOX, parent);
    if (!b) return nullptr;
    b->w = (int16_t)w;
    b->h = (int16_t)h;
    return b;
}

ui_widget_t* ui_w_label(ui_widget_t* parent, const char* text)
{
    ui_widget_t* l = ui_w_create(UI_W_LABEL, parent);
    if (!l) return nullptr;
    l->text = text;
    l->w = 120;
    l->h = 10;
    return l;
}

ui_widget_t* ui_w_bar(ui_widget_t* parent, int value, int max)
{
    ui_widget_t* b = ui_w_create(UI_W_BAR, parent);
    if (!b) return nullptr;
    b->value = value;
    b->maxv  = max > 0 ? max : 1;
    b->w = 100;
    b->h = 12;
    return b;
}

ui_widget_t* ui_w_slider(ui_widget_t* parent, int value, int max)
{
    ui_widget_t* s = ui_w_create(UI_W_SLIDER, parent);
    if (!s) return nullptr;
    s->value = value;
    s->maxv  = max > 0 ? max : 1;
    s->w = 100;
    s->h = 14;
    return s;
}

ui_widget_t* ui_w_field(ui_widget_t* parent, const char* text)
{
    ui_widget_t* f = ui_w_create(UI_W_FIELD, parent);
    if (!f) return nullptr;
    f->w = 120;
    f->h = 16;
    if (text && f->text) {
        strncpy((char*)f->text, text, 31);
        ((char*)f->text)[31] = 0;
    }
    return f;
}

ui_widget_t* ui_w_button(ui_widget_t* parent, const char* text)
{
    ui_widget_t* b = ui_w_create(UI_W_BUTTON, parent);
    if (!b) return nullptr;
    b->text = text;
    b->w = 100;
    b->h = 20;
    return b;
}

ui_widget_t* ui_w_arc(ui_widget_t* parent, int value, int max, int r)
{
    ui_widget_t* a = ui_w_create(UI_W_ARC, parent);
    if (!a) return nullptr;
    a->value = value;
    a->maxv  = max > 0 ? max : 1;
    a->w = a->h = (int16_t)(r * 2);
    return a;
}

ui_widget_t* ui_w_title(ui_widget_t* parent, const char* name)
{
    ui_widget_t* t = ui_w_create(UI_W_TITLE, parent);
    if (!t) return nullptr;
    t->text = name;
    t->w = 120;
    t->h = 14;
    return t;
}

ui_widget_t* ui_w_list(ui_widget_t* parent, int count)
{
    ui_widget_t* l = ui_w_create(UI_W_LIST, parent);
    if (!l) return nullptr;
    l->maxv  = count > 0 ? count : 1;
    l->value = 0;
    l->w = 120;
    l->h = 14 * l->maxv;
    return l;
}

void ui_w_layout_v(ui_widget_t* box)
{
    if (!box) return;
    int y = box->style.pad;
    int inner = box->w - 2 * box->style.pad;
    if (inner < 1) inner = 1;
    for (ui_widget_t* c = box->first_child; c; c = c->next) {
        if (!c->visible) continue;
        c->x = box->style.pad;
        c->y = (int16_t)y;
        if (c->w > inner) c->w = (int16_t)inner;
        y += c->h + box->style.pad;
    }
}

// Filled circle. (Was horizontal spans with an inner search loop, O(r^2),
// while fb_circle was a stub; fb_circle is a midpoint fill now.)
static void fill_circle(int cx, int cy, int r, uint16_t color)
{
    fb_circle(cx, cy, r, plain, color, color);
}

// Rounded rect. Uses style.radius. Hard rect if radius is 0.
static void draw_round_rect(int x, int y, int w, int h,
                            uint16_t fill, uint16_t border, uint8_t radius)
{
    if (radius == 0 || radius * 2 >= w || radius * 2 >= h) {
        fb_rect(true, 1, x, y, w, h, fill, border);
        return;
    }
    // Body
    fb_rect(true, 0, x + radius, y, w - 2 * radius, h, fill, 0);
    fb_rect(true, 0, x, y + radius, w, h - 2 * radius, fill, 0);
    // Corners
    fill_circle(x + radius,         y + radius,         radius, fill);
    fill_circle(x + w - 1 - radius, y + radius,         radius, fill);
    fill_circle(x + radius,         y + h - 1 - radius, radius, fill);
    fill_circle(x + w - 1 - radius, y + h - 1 - radius, radius, fill);
    // Border
    if (border) {
        fb_line(x + radius, y,         x + w - 1 - radius, y,         border);
        fb_line(x + radius, y + h - 1, x + w - 1 - radius, y + h - 1, border);
        fb_line(x,         y + radius, x,         y + h - 1 - radius, border);
        fb_line(x + w - 1, y + radius, x + w - 1, y + h - 1 - radius, border);
    }
}

static void draw_one(ui_widget_t* w, int sx, int sy)
{
    const ui_style_t* s = w->focused ? nullptr : &w->style;
    ui_style_t focus;
    if (w->focused) {
        focus = ui_style_focus(&w->style);
        s = &focus;
    }

    switch (w->type) {
    case UI_W_BOX:
        break;
    case UI_W_LABEL:
        if (w->text)
            ui_label(sx, sy, w->text, s, w->font);
        break;
    case UI_W_BAR:
        ui_bar(sx, sy, w->w, w->h, (int)w->value, (int)w->maxv, s);
        break;
    case UI_W_SLIDER:
        ui_slider(sx, sy, w->w, w->h, (int)w->value, (int)w->maxv, s);
        break;
    case UI_W_FIELD:
        ui_field(sx, sy, w->w, w->h, w->text, w->focused, s, w->font);
        break;
    case UI_W_BUTTON:
        draw_round_rect(sx, sy, w->w, w->h, s->bg, s->border, s->radius);
        if (w->text)
            ui_label(sx + s->pad, sy + (w->h - 8) / 2, w->text, s, w->font);
        break;
    case UI_W_ARC:
        ui_arc(sx + w->w / 2, sy + w->h / 2, w->w / 2,
               (int)w->value, (int)w->maxv, s);
        break;
    case UI_W_SPARK:
        if (w->samples && w->sample_n > 1)
            ui_spark(sx, sy, w->w, w->h, w->samples, w->sample_n, s);
        break;
    case UI_W_TITLE:
        draw_round_rect(sx, sy, w->w, w->h, s->bg, s->border, 0);
        if (w->text)
            ui_label(sx + s->pad, sy + 2, w->text, s, w->font);
        break;
    case UI_W_TEXT:
        if (w->node)
            text_node_draw(w->node, sx, sy, w->w, w->h, ui_font(w->font), s, w->align);
        else if (w->text)
            ui_label(sx, sy, w->text, s, w->font);
        break;
    case UI_W_LIST: {
        int row_h = 14;
        int n = (int)w->maxv;
        for (int i = 0; i < n; i++) {
            bool sel = (i == (int)w->value);
            ui_style_t row = sel ? ui_style_focus(s) : *s;
            int ry = sy + i * row_h;
            draw_round_rect(sx, ry, w->w, row_h - 2, row.bg, row.border, row.radius);
            // Text is supplied by the app via children, or we draw the index.
            // If the list has child labels, draw those; else draw the number.
        }
        // Draw child labels into the rows if present.
        int i = 0;
        for (ui_widget_t* c = w->first_child; c && i < n; c = c->next, i++) {
            if (c->type == UI_W_LABEL && c->text) {
                bool sel = (i == (int)w->value);
                ui_style_t row = sel ? ui_style_focus(s) : *s;
                ui_label(sx + row.pad, sy + i * row_h + 2, c->text, &row, c->font);
            }
        }
        break;
    }
    default:
        break;
    }
}

void ui_w_draw(ui_widget_t* w, int ox, int oy)
{
    if (!w || !w->visible) return;
    int sx = ox + w->x;
    int sy = oy + w->y;
    /* Skip a widget that sits fully outside the clip. Children are inside it. */
    fb_clip_t clip = fb_clip_get();
    if (clip.x0 <= clip.x1 && clip.y0 <= clip.y1) {
        if (sx + w->w <= clip.x0 || sy + w->h <= clip.y0 || sx > clip.x1 || sy > clip.y1)
            return;
    }
    draw_one(w, sx, sy);
    w->dirty = false;
    for (ui_widget_t* c = w->first_child; c; c = c->next)
        ui_w_draw(c, sx, sy);
}

void ui_w_list_set(ui_widget_t* list, int index)
{
    if (!list || list->type != UI_W_LIST) return;
    if (index < 0) index = 0;
    if (index >= list->maxv) index = list->maxv - 1;
    list->value = index;
}

int ui_w_list_get(const ui_widget_t* list)
{
    if (!list || list->type != UI_W_LIST) return 0;
    return (int)list->value;
}

void ui_w_slider_set_x(ui_widget_t* w, int local_x)
{
    if (!w || w->type != UI_W_SLIDER) return;
    int max = w->maxv > 0 ? (int)w->maxv : 1;
    int span = w->w > 1 ? w->w - 1 : 1;
    if (local_x < 0) local_x = 0;
    if (local_x > span) local_x = span;
    w->value = (int32_t)local_x * max / span;
    w->dirty = true;
}

int ui_w_field_putc(ui_widget_t* w, int ch)
{
    if (!w || w->type != UI_W_FIELD || !w->text) return 0;
    char* s = (char*)w->text;
    size_t n = strlen(s);
    if (ch == 8 || ch == 127) {
        if (n) s[n - 1] = 0;
    } else if (ch >= 32 && ch < 127 && n < 31) {
        s[n] = (char)ch;
        s[n + 1] = 0;
    } else {
        return 0;
    }
    w->dirty = true;
    return 1;
}

static void clear_focus(ui_widget_t* w)
{
    if (!w) return;
    w->focused = false;
    for (ui_widget_t* c = w->first_child; c; c = c->next) clear_focus(c);
}

void ui_w_set_focus(ui_widget_t* root, ui_widget_t* w)
{
    clear_focus(root);
    if (w) w->focused = true;
}

static ui_widget_t* focused_field_rec(ui_widget_t* w)
{
    if (!w) return nullptr;
    if (w->type == UI_W_FIELD && w->focused) return w;
    for (ui_widget_t* c = w->first_child; c; c = c->next) {
        ui_widget_t* h = focused_field_rec(c);
        if (h) return h;
    }
    return nullptr;
}

ui_widget_t* ui_w_focused_field(ui_widget_t* root)
{
    return focused_field_rec(root);
}

void ui_w_free(ui_widget_t* w)
{
    if (!w) return;
    if (w->type == UI_W_FIELD) free((void*)w->text);
    w->text = nullptr;
    text_node_free(w->node);
    w->node = nullptr;
    ui_widget_t* c = w->first_child;
    while (c) {
        ui_widget_t* n = c->next;
        ui_w_free(c);
        c = n;
    }
    free(w);
}

static ui_widget_t* hit_rec(ui_widget_t* w, int sx, int sy, int ox, int oy)
{
    if (!w || !w->visible) return nullptr;
    int x = ox + w->x, y = oy + w->y;
    ui_widget_t* found = nullptr;
    for (ui_widget_t* c = w->first_child; c; c = c->next) {
        ui_widget_t* h = hit_rec(c, sx, sy, x, y);
        if (h) found = h;
    }
    if (found) return found;
    if (sx >= x && sx < x + w->w && sy >= y && sy < y + w->h) return w;
    return nullptr;
}

ui_widget_t* ui_w_hit(ui_widget_t* root, int sx, int sy)
{
    return hit_rec(root, sx, sy, 0, 0);
}

static ui_widget_t* find_rec(ui_widget_t* w, uint16_t id)
{
    if (!w) return nullptr;
    if (w->id == id) return w;
    for (ui_widget_t* c = w->first_child; c; c = c->next) {
        ui_widget_t* h = find_rec(c, id);
        if (h) return h;
    }
    return nullptr;
}

ui_widget_t* ui_w_find(ui_widget_t* root, uint16_t id)
{
    if (!id) return nullptr;
    return find_rec(root, id);
}

ui_widget_t* ui_w_text(ui_widget_t* parent, int w, int h)
{
    ui_widget_t* t = ui_w_create(UI_W_TEXT, parent);
    if (!t) return nullptr;
    t->w = (int16_t)w;
    t->h = (int16_t)h;
    t->node = text_node_create();
    t->align = 0;
    return t;
}

ui_widget_t* ui_w_paragraph(ui_widget_t* text, uint8_t align)
{
    if (!text) return nullptr;
    int lh = fb_font_line_h(ui_font(text->font));
    if (lh < 1) lh = 8; /* UI_FONT_8 when the font handle is empty */
    ui_widget_t* p = ui_w_text(text, text->w > 0 ? text->w : 1, lh);
    if (!p) return nullptr;
    if (align > 2) align = 0;
    p->align = align;
    return p;
}

void ui_w_set_owner(ui_widget_t* root, void* owner,
                    void (*on_damage)(void* owner, int x, int y, int w, int h))
{
    if (!root) return;
    while (root->parent) root = root->parent;
    root->owner = owner;
    root->on_damage = on_damage;
}

void ui_w_invalidate(ui_widget_t* w, int x, int y, int wdt, int h)
{
    if (!w) return;
    w->dirty = true;
    int ax = x, ay = y;
    for (ui_widget_t* p = w; p; p = p->parent) {
        ax += p->x;
        ay += p->y;
    }
    ui_widget_t* root = w;
    while (root->parent) root = root->parent;
    root->dirty = true;
    if (root->on_damage) root->on_damage(root->owner, ax, ay, wdt, h);
}

void ui_w_poll(ui_widget_t* w, uint32_t now_ms)
{
    if (!w) return;
    if (w->node) {
        int changed = 0;
        text_node_poll(w->node, now_ms, &changed);
        if (changed) ui_w_invalidate(w, 0, 0, w->w, w->h);
    }
    for (ui_widget_t* c = w->first_child; c; c = c->next)
        ui_w_poll(c, now_ms);
}

void ui_w_layout_paragraphs(ui_widget_t* text)
{
    if (!text) return;
    int y = 0;
    int line_h = fb_font_line_h(ui_font(text->font));
    if (line_h < 1) line_h = 8;
    int above = text->style.para_above;
    int below = text->style.para_below_half ? line_h / 2 : text->style.para_below;
    for (ui_widget_t* c = text->first_child; c; c = c->next) {
        if (!c->visible || c->type != UI_W_TEXT) continue;
        y += above;
        c->x = 0;
        c->y = (int16_t)y;
        if (text->w > 0) c->w = text->w;
        y += c->h + below;
    }
}

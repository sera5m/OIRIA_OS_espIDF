/* Text node. The block is walked when it is drawn; slot bytes are plain
   text. Bound slots are read on poll, and only a changed value is dirty.
   See text_markup_spec.md 0.1. */
#include "text_node.h"
#include "hardware/drivers/lcd/fb/fb_block.h"
#include "hardware/drivers/lcd/fb/fb_text.h"
#include "hardware/drivers/lcd/fb/enums_fb_block.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

struct text_node {
    uint8_t* blob;
    size_t   blob_len;
    fb_block_info_t info;
    char*    slot[FB_BLOCK_MAX_SLOTS];
    uint8_t  slot_len[FB_BLOCK_MAX_SLOTS];
    uint8_t  slot_cap[FB_BLOCK_MAX_SLOTS];
    uint8_t  slot_flags[FB_BLOCK_MAX_SLOTS];
    struct {
        uint8_t  used;
        uint8_t  type;          /* FB_SLOT_* or 255 = getter */
        uint8_t  primed;
        const void* ptr;
        text_slot_get_fn get;
        void*    ctx;
        char     fmt[24];
        uint32_t period_ms;
        uint32_t next_ms;
        uint32_t last_bits;
        uint8_t  hold;          /* set_slot wins the next poll */
    } bind[FB_BLOCK_MAX_SLOTS];
    int scroll_line;
    int page_px;
};

text_node_t* text_node_create(void)
{
    text_node_t* n = (text_node_t*)calloc(1, sizeof *n);
    return n;
}

void text_node_free(text_node_t* n)
{
    if (!n) return;
    free(n->blob);
    for (int i = 0; i < FB_BLOCK_MAX_SLOTS; ++i) free(n->slot[i]);
    free(n);
}

static void clear_slots(text_node_t* n)
{
    for (int i = 0; i < FB_BLOCK_MAX_SLOTS; ++i) {
        free(n->slot[i]);
        n->slot[i] = nullptr;
        n->slot_len[i] = 0;
        n->slot_cap[i] = 0;
        n->slot_flags[i] = 0;
        memset(&n->bind[i], 0, sizeof n->bind[i]);
    }
}

esp_err_t text_node_set_blob(text_node_t* n, const uint8_t* blob, size_t len)
{
    if (!n || !blob) return ESP_ERR_INVALID_ARG;
    fb_block_info_t info;
    esp_err_t e = fb_block_validate(blob, len, &info);
    if (e != ESP_OK) return e;
    uint8_t* copy = (uint8_t*)malloc(len);
    if (!copy) return ESP_ERR_NO_MEM;
    memcpy(copy, blob, len);
    free(n->blob);
    n->blob = copy;
    n->blob_len = len;
    n->info = info;
    clear_slots(n);
    for (uint8_t i = 0; i < info.slot_count; ++i) {
        uint8_t id = info.slots[i].id;
        n->slot_cap[id] = info.slots[i].cap;
        n->slot_flags[id] = info.slots[i].flags;
        n->slot[id] = (char*)calloc(1, (size_t)info.slots[i].cap + 1);
        if (!n->slot[id]) return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

static void flatten_newlines(char* s, int multiline)
{
    if (multiline) return;
    for (char* p = s; *p; ++p)
        if (*p == '\n') *p = ' ';
}

esp_err_t text_node_set_slot(text_node_t* n, uint8_t id, const char* utf8, size_t len)
{
    if (!n || id >= FB_BLOCK_MAX_SLOTS || !n->slot[id]) return ESP_ERR_NOT_FOUND;
    if (!utf8 && len) return ESP_ERR_INVALID_ARG;
    size_t cap = n->slot_cap[id];
    size_t ncopy = len;
    esp_err_t rc = ESP_OK;
    if (ncopy > cap) {
        ncopy = cap;
        rc = ESP_ERR_INVALID_SIZE;
        /* cut on a UTF-8 boundary */
        while (ncopy > 0 && (utf8[ncopy] & 0xC0) == 0x80) ncopy--;
    }
    memcpy(n->slot[id], utf8 ? utf8 : "", ncopy);
    n->slot[id][ncopy] = 0;
    flatten_newlines(n->slot[id], n->slot_flags[id] & FB_SLOT_F_MULTILINE);
    n->slot_len[id] = (uint8_t)strlen(n->slot[id]);
    if (n->bind[id].used) n->bind[id].hold = 1;
    return rc;
}

esp_err_t text_node_bind(text_node_t* n, uint8_t id, const void* ptr, int type,
                         const char* fmt, uint32_t period_ms)
{
    if (!n || id >= FB_BLOCK_MAX_SLOTS || !n->slot[id]) return ESP_ERR_NOT_FOUND;
    if (!ptr || !fmt) return ESP_ERR_INVALID_ARG;
    if (type != FB_SLOT_U32 && type != FB_SLOT_I32 && type != FB_SLOT_F32)
        return ESP_ERR_INVALID_ARG;
    if (((uintptr_t)ptr & 3u) != 0) return ESP_ERR_INVALID_ARG;
    if (strlen(fmt) >= sizeof n->bind[id].fmt) return ESP_ERR_INVALID_SIZE;
    auto& b = n->bind[id];
    memset(&b, 0, sizeof b);
    b.used = 1;
    b.type = (uint8_t)type;
    b.ptr = ptr;
    memcpy(b.fmt, fmt, strlen(fmt) + 1);
    b.period_ms = period_ms;
    b.next_ms = 0;
    return ESP_OK;
}

esp_err_t text_node_bind_get(text_node_t* n, uint8_t id, text_slot_get_fn fn, void* ctx,
                             uint32_t period_ms)
{
    if (!n || id >= FB_BLOCK_MAX_SLOTS || !n->slot[id]) return ESP_ERR_NOT_FOUND;
    if (!fn) return ESP_ERR_INVALID_ARG;
    auto& b = n->bind[id];
    memset(&b, 0, sizeof b);
    b.used = 1;
    b.type = 255;
    b.get = fn;
    b.ctx = ctx;
    b.period_ms = period_ms;
    return ESP_OK;
}

void text_node_unbind(text_node_t* n, uint8_t id)
{
    if (!n || id >= FB_BLOCK_MAX_SLOTS) return;
    memset(&n->bind[id], 0, sizeof n->bind[id]);
}

const char* text_node_slot_text(const text_node_t* n, uint8_t id)
{
    if (!n || id >= FB_BLOCK_MAX_SLOTS || !n->slot[id]) return nullptr;
    return n->slot[id];
}

static uint32_t align_next(uint32_t now, uint32_t period)
{
    if (period == 0) return now;
    if (period % 1000u == 0)
        return now - (now % period) + period;
    return now + period;
}

void text_node_poll(text_node_t* n, uint32_t now_ms, int* changed)
{
    if (changed) *changed = 0;
    if (!n) return;
    for (int id = 0; id < FB_BLOCK_MAX_SLOTS; ++id) {
        auto& b = n->bind[id];
        if (!b.used || !n->slot[id]) continue;
        if (b.hold) {
            b.hold = 0;
            continue;
        }
        if (b.primed && b.period_ms && (int32_t)(now_ms - b.next_ms) < 0) continue;
        char tmp[FB_BLOCK_MAX_SLOT_CAP + 1];
        tmp[0] = 0;
        size_t cap = n->slot_cap[id];
        if (b.type == 255) {
            b.get(tmp, cap + 1, b.ctx);
            tmp[cap] = 0;
        } else {
            uint32_t bits;
            memcpy(&bits, b.ptr, 4);   /* aligned scalar; one read */
            if (b.primed && bits == b.last_bits && b.type != FB_SLOT_F32) {
                b.next_ms = align_next(now_ms, b.period_ms);
                continue;
            }
            if (b.type == FB_SLOT_U32)
                snprintf(tmp, cap + 1, b.fmt, bits);
            else if (b.type == FB_SLOT_I32) {
                int32_t s;
                memcpy(&s, &bits, 4);
                snprintf(tmp, cap + 1, b.fmt, s);
            } else {
                float f;
                memcpy(&f, &bits, 4);
                snprintf(tmp, cap + 1, b.fmt, f);
            }
            b.last_bits = bits;
        }
        tmp[cap] = 0;
        flatten_newlines(tmp, n->slot_flags[id] & FB_SLOT_F_MULTILINE);
        b.primed = 1;
        b.next_ms = align_next(now_ms, b.period_ms);
        if (strcmp(tmp, n->slot[id]) == 0) continue;
        memcpy(n->slot[id], tmp, strlen(tmp) + 1);
        n->slot_len[id] = (uint8_t)strlen(n->slot[id]);
        if (changed) *changed = 1;
    }
}

void text_node_set_scroll(text_node_t* n, int line)
{
    if (!n) return;
    if (line < 0) line = 0;
    n->scroll_line = line;
}

void text_node_set_page_px(text_node_t* n, int page_px)
{
    if (!n) return;
    n->page_px = page_px < 0 ? 0 : page_px;
}

struct Run {
    char     s[48];
    uint8_t  n;
    uint16_t color;
    uint8_t  size;
    uint8_t  decor;
};

struct Style {
    uint16_t color;
    uint8_t  size;
    uint8_t  decor;
};

static void flush_piece(Run* runs, int* nr, const Style& st, const char* s, size_t n)
{
    while (n) {
        if (*nr >= 16) return;
        size_t room = 47 - runs[*nr].n;
        if (runs[*nr].n && (runs[*nr].color != st.color || runs[*nr].size != st.size ||
                            runs[*nr].decor != st.decor)) {
            if (*nr + 1 >= 16) return;
            (*nr)++;
            room = 47;
        }
        Run* r = &runs[*nr];
        if (r->n == 0) {
            r->color = st.color;
            r->size = st.size ? st.size : 1;
            r->decor = st.decor;
        }
        size_t take = n < room ? n : room;
        memcpy(r->s + r->n, s, take);
        r->n = (uint8_t)(r->n + take);
        r->s[r->n] = 0;
        s += take;
        n -= take;
        if (n && r->n >= 47 && *nr + 1 < 16) (*nr)++;
    }
}

static void draw_line(int x, int y, int box_w, uint8_t align, fontdata font,
                      Run* runs, int nr)
{
    if (nr <= 0) return;
    int total = 0;
    for (int i = 0; i < nr; ++i) {
        if (!runs[i].n) continue;
        total += fb_text_width(font, 0, runs[i].s, runs[i].n) * runs[i].size;
    }
    int pen = x;
    if (align == 1 && box_w > total) pen += (box_w - total) / 2;
    else if (align == 2 && box_w > total) pen += box_w - total;
    for (int i = 0; i < nr; ++i) {
        if (!runs[i].n) continue;
        fb_text_style_t st = fb_text_style(font, runs[i].color);
        st.size = runs[i].size ? runs[i].size : 1;
        st.markup = false;
        st.decor = runs[i].decor & (FB_FLAG_UNDERLINE | FB_FLAG_STRIKE);
        fb_draw_text(pen, y, runs[i].s, &st);
        pen += fb_text_width(font, 0, runs[i].s, runs[i].n) * st.size;
    }
}

void text_node_draw(text_node_t* n, int x, int y, int box_w, int box_h,
                    fontdata font, const ui_style_t* style, uint8_t align)
{
    if (!n || !n->blob || !style || !font.bm) return;
    if (n->page_px > 0) box_w = n->page_px;
    if (box_w < 1) box_w = 1;
    fb_block_cursor_t cur;
    if (fb_block_open(&cur, n->blob, n->blob_len) != ESP_OK) return;

    Style stack[FB_BLOCK_MAX_STYLE_DEPTH + 1];
    int sp = 0;
    stack[0].color = style->fg;
    stack[0].size = 1;
    stack[0].decor = 0;

    Run runs[16];
    memset(runs, 0, sizeof runs);
    int nr = 0;
    int line = 0;
    int line_h = fb_font_line_h(font);
    if (line_h < 1) line_h = 8; /* empty font handle: the 8 px UI font */
    int drawn_y = y;
    const int vis = (box_h > 0) ? (box_h / line_h) + 1 : 64;
    const int max_line = n->scroll_line + vis;

    auto emit_line = [&]() {
        if (line >= n->scroll_line && drawn_y < y + (box_h > 0 ? box_h : 10000)) {
            draw_line(x, drawn_y, box_w, align, font, runs, nr + (runs[nr].n ? 1 : 0));
            drawn_y += line_h;
        }
        memset(runs, 0, sizeof runs);
        nr = 0;
        line++;
    };

    fb_block_seg_t seg;
    while (line <= max_line) {
        esp_err_t e = fb_block_next(&cur, &seg);
        if (e == ESP_ERR_NOT_FOUND) break;
        if (e != ESP_OK) break;
        Style& st = stack[sp];
        if (seg.is_text) {
            const char* s = (const char*)seg.text;
            size_t left = seg.text_len;
            while (left) {
                const void* nl = memchr(s, '\n', left);
                size_t chunk = nl ? (size_t)((const char*)nl - s) : left;
                flush_piece(runs, &nr, st, s, chunk);
                if (!nl) break;
                emit_line();
                s += chunk + 1;
                left -= chunk + 1;
            }
            continue;
        }
        switch (seg.op) {
        case FB_OP_PUSH:
            if (sp < FB_BLOCK_MAX_STYLE_DEPTH) {
                stack[sp + 1] = st;
                sp++;
                if (seg.args[0] != 0)
                    stack[sp].color = ui_style_text_color(style, seg.args[0]);
            }
            break;
        case FB_OP_POP:
            if (sp > 0) sp--;
            break;
        case FB_OP_COLOR:
            st.color = seg.args[0];
            break;
        case FB_OP_SIZE:
            st.size = (uint8_t)seg.args[0];
            break;
        case FB_OP_FLAGS:
            /* Bold and italic are stored in the block and not drawn. */
            st.decor = (uint8_t)(seg.args[0] & (FB_FLAG_UNDERLINE | FB_FLAG_STRIKE));
            break;
        case FB_OP_BREAK:
            emit_line();
            break;
        case FB_OP_SLOT: {
            uint8_t id = (uint8_t)seg.args[0];
            if (id < FB_BLOCK_MAX_SLOTS && n->slot[id])
                flush_piece(runs, &nr, st, n->slot[id], n->slot_len[id]);
            break;
        }
        case FB_OP_ICON:
            flush_piece(runs, &nr, st, "?", 1);
            break;
        default:
            break;
        }
    }
    if (runs[0].n || (nr > 0 && runs[nr].n))
        emit_line();
}

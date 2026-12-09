/* fb_block.c - CBOR-subset text blocks. See text_markup_spec.md section 3.
   One decoder, no allocation. The builder writes the same bytes the
   validator accepts. */
#include "fb_block.h"

#include <string.h>
#include "esp_log.h"

static const char* TAG = "fb_block";

static int shortest_ok(uint8_t info, uint32_t v)
{
    if (info < 24) return 1;
    if (info == 24) return v >= 24;
    if (info == 25) return v >= 256;
    return 0;
}

/* Read one head. *major is 0..7, *v is the additional value.
   Rejects info > 25 and non-shortest form. */
static esp_err_t rd_head(const uint8_t** p, const uint8_t* end,
                         uint8_t* major, uint32_t* v)
{
    if (*p >= end) return ESP_ERR_INVALID_ARG;
    uint8_t b = *(*p)++;
    uint8_t maj = b >> 5;
    uint8_t info = b & 31;
    uint32_t val;
    if (info < 24) {
        val = info;
    } else if (info == 24) {
        if (*p >= end) return ESP_ERR_INVALID_ARG;
        val = *(*p)++;
    } else if (info == 25) {
        if (*p + 1 >= end) return ESP_ERR_INVALID_ARG;
        val = ((uint32_t)(*p)[0] << 8) | (*p)[1];
        *p += 2;
    } else {
        return ESP_ERR_INVALID_ARG;
    }
    if (!shortest_ok(info, val)) return ESP_ERR_INVALID_ARG;
    *major = maj;
    *v = val;
    return ESP_OK;
}

static esp_err_t wr_head(uint8_t* buf, size_t cap, size_t* len,
                         uint8_t major, uint32_t v)
{
    uint8_t* d;
    size_t n;
    if (v < 24) n = 1;
    else if (v < 256) n = 2;
    else if (v < 65536) n = 3;
    else return ESP_ERR_INVALID_SIZE;
    if (*len + n > cap) return ESP_ERR_NO_MEM;
    d = buf + *len;
    if (n == 1) {
        d[0] = (uint8_t)((major << 5) | v);
    } else if (n == 2) {
        d[0] = (uint8_t)((major << 5) | 24);
        d[1] = (uint8_t)v;
    } else {
        d[0] = (uint8_t)((major << 5) | 25);
        d[1] = (uint8_t)(v >> 8);
        d[2] = (uint8_t)v;
    }
    *len += n;
    return ESP_OK;
}

static int op_arity(uint8_t op, uint8_t* mn, uint8_t* mx)
{
    switch (op) {
    case FB_OP_PUSH:  *mn = 1; *mx = 1; return 1;
    case FB_OP_POP:   *mn = 0; *mx = 0; return 1;
    case FB_OP_COLOR: *mn = 1; *mx = 1; return 1;
    case FB_OP_BG:    *mn = 1; *mx = 1; return 1;
    case FB_OP_SIZE:  *mn = 1; *mx = 1; return 1;
    case FB_OP_FONT:  *mn = 1; *mx = 1; return 1;
    case FB_OP_FLAGS: *mn = 1; *mx = 1; return 1;
    case FB_OP_ICON:  *mn = 1; *mx = 1; return 1;
    case FB_OP_BREAK: *mn = 0; *mx = 0; return 1;
    case FB_OP_SLOT:  *mn = 2; *mx = 3; return 1;
    default:
        if (op >= 128) { *mn = 0; *mx = FB_BLOCK_MAX_ARGS; return 1; }
        return 0;
    }
}

static esp_err_t check_op(uint8_t op, const uint16_t* args, uint8_t n,
                          fb_block_info_t* info, int* depth)
{
    uint8_t mn, mx;
    if (!op_arity(op, &mn, &mx)) return ESP_ERR_INVALID_ARG;
    if (n < mn || n > mx) return ESP_ERR_INVALID_ARG;
    switch (op) {
    case FB_OP_PUSH:
        if (args[0] > 255) return ESP_ERR_INVALID_ARG;
        if (*depth >= FB_BLOCK_MAX_STYLE_DEPTH) return ESP_ERR_INVALID_ARG;
        (*depth)++;
        if (*depth > info->max_depth) info->max_depth = (uint8_t)*depth;
        break;
    case FB_OP_POP:
        if (*depth <= 0) return ESP_ERR_INVALID_ARG;
        (*depth)--;
        break;
    case FB_OP_COLOR:
    case FB_OP_BG:
        break;
    case FB_OP_SIZE:
        if (args[0] < 1 || args[0] > 16) return ESP_ERR_INVALID_ARG;
        break;
    case FB_OP_FONT:
        if (args[0] > 255) return ESP_ERR_INVALID_ARG;
        break;
    case FB_OP_FLAGS:
        break;
    case FB_OP_ICON:
        if (args[0] < 0xE000 || args[0] > 0xF8FF) return ESP_ERR_INVALID_ARG;
        info->uses_icons = 1;
        break;
    case FB_OP_BREAK:
        break;
    case FB_OP_SLOT: {
        uint8_t id = (uint8_t)args[0];
        uint16_t cap = args[1];
        uint16_t flags = n >= 3 ? args[2] : 0;
        if (id >= FB_BLOCK_MAX_SLOTS) return ESP_ERR_INVALID_ARG;
        if (cap < 1 || cap > FB_BLOCK_MAX_SLOT_CAP) return ESP_ERR_INVALID_ARG;
        for (uint8_t i = 0; i < info->slot_count; ++i)
            if (info->slots[i].id == id) return ESP_ERR_INVALID_ARG;
        if (info->slot_count >= FB_BLOCK_MAX_SLOTS) return ESP_ERR_INVALID_ARG;
        info->slots[info->slot_count].id = id;
        info->slots[info->slot_count].cap = (uint8_t)cap;
        info->slots[info->slot_count].flags = (uint8_t)flags;
        info->slot_count++;
        break;
    }
    default:
        break;
    }
    return ESP_OK;
}

esp_err_t fb_block_validate(const uint8_t* blob, size_t len, fb_block_info_t* info)
{
    if (!blob || !info) return ESP_ERR_INVALID_ARG;
    memset(info, 0, sizeof *info);
    if (len < 1 || len > FB_BLOCK_MAX_BYTES) return ESP_ERR_INVALID_ARG;

    const uint8_t* p = blob;
    const uint8_t* end = blob + len;
    /* File form may start with the CBOR self-describe tag. */
    if (len >= 3 && p[0] == 0xD9 && p[1] == 0xD9 && p[2] == 0xF7) p += 3;

    uint8_t major;
    uint32_t count;
    if (rd_head(&p, end, &major, &count) != ESP_OK) return ESP_ERR_INVALID_ARG;
    if (major != 4) return ESP_ERR_INVALID_ARG;
    if (count < 1 || count > FB_BLOCK_MAX_SEGMENTS + 1) return ESP_ERR_INVALID_ARG;

    uint32_t ver;
    if (rd_head(&p, end, &major, &ver) != ESP_OK) return ESP_ERR_INVALID_ARG;
    if (major != 0) return ESP_ERR_INVALID_ARG;
    if (ver != FB_BLOCK_VERSION) return ESP_ERR_INVALID_VERSION;

    int depth = 0;
    for (uint32_t i = 1; i < count; ++i) {
        if (info->segment_count >= FB_BLOCK_MAX_SEGMENTS) return ESP_ERR_INVALID_ARG;
        const uint8_t* seg = p;
        if (rd_head(&p, end, &major, &ver) != ESP_OK) return ESP_ERR_INVALID_ARG;
        if (major == 3) {
            if (ver > 65535) return ESP_ERR_INVALID_ARG;
            if ((size_t)(end - p) < ver) return ESP_ERR_INVALID_ARG;
            p += ver;
            info->text_bytes = (uint16_t)(info->text_bytes + ver);
        } else if (major == 4) {
            if (ver < 1 || ver > (uint32_t)(1 + FB_BLOCK_MAX_ARGS)) return ESP_ERR_INVALID_ARG;
            uint32_t op;
            if (rd_head(&p, end, &major, &op) != ESP_OK) return ESP_ERR_INVALID_ARG;
            if (major != 0 || op > 255) return ESP_ERR_INVALID_ARG;
            uint16_t args[FB_BLOCK_MAX_ARGS];
            uint8_t nargs = (uint8_t)(ver - 1);
            for (uint8_t a = 0; a < nargs; ++a) {
                uint32_t av;
                if (rd_head(&p, end, &major, &av) != ESP_OK) return ESP_ERR_INVALID_ARG;
                if (major != 0 || av > 65535) return ESP_ERR_INVALID_ARG;
                args[a] = (uint16_t)av;
            }
            if (check_op((uint8_t)op, args, nargs, info, &depth) != ESP_OK)
                return ESP_ERR_INVALID_ARG;
        } else {
            return ESP_ERR_INVALID_ARG;
        }
        (void)seg;
        info->segment_count++;
    }
    if (depth != 0) return ESP_ERR_INVALID_ARG;
    if (p != end) return ESP_ERR_INVALID_ARG;
    return ESP_OK;
}

esp_err_t fb_block_open(fb_block_cursor_t* c, const uint8_t* blob, size_t len)
{
    if (!c || !blob || len < 1 || len > FB_BLOCK_MAX_BYTES) return ESP_ERR_INVALID_ARG;
    memset(c, 0, sizeof *c);
    const uint8_t* p = blob;
    const uint8_t* end = blob + len;
    if (len >= 3 && p[0] == 0xD9 && p[1] == 0xD9 && p[2] == 0xF7) p += 3;
    uint8_t major;
    uint32_t count, ver;
    if (rd_head(&p, end, &major, &count) != ESP_OK || major != 4) return ESP_ERR_INVALID_ARG;
    if (rd_head(&p, end, &major, &ver) != ESP_OK || major != 0) return ESP_ERR_INVALID_ARG;
    if (ver != FB_BLOCK_VERSION) return ESP_ERR_INVALID_VERSION;
    if (count < 1) return ESP_ERR_INVALID_ARG;
    c->p = p;
    c->end = end;
    c->block_end = end;
    c->left = (int)count - 1;
    c->opened = 1;
    return ESP_OK;
}

esp_err_t fb_block_next(fb_block_cursor_t* c, fb_block_seg_t* seg)
{
    if (!c || !seg || !c->opened) return ESP_ERR_INVALID_ARG;
    if (c->left <= 0) return ESP_ERR_NOT_FOUND;
    memset(seg, 0, sizeof *seg);
    uint8_t major;
    uint32_t v;
    const uint8_t* p = c->p;
    if (rd_head(&p, c->end, &major, &v) != ESP_OK) {
        c->left = 0;
        return ESP_ERR_INVALID_ARG;
    }
    if (major == 3) {
        if ((size_t)(c->end - p) < v) { c->left = 0; return ESP_ERR_INVALID_ARG; }
        seg->is_text = 1;
        seg->text = p;
        seg->text_len = (uint16_t)v;
        p += v;
    } else if (major == 4) {
        if (v < 1 || v > (uint32_t)(1 + FB_BLOCK_MAX_ARGS)) {
            c->left = 0;
            return ESP_ERR_INVALID_ARG;
        }
        uint32_t op;
        if (rd_head(&p, c->end, &major, &op) != ESP_OK || major != 0 || op > 255) {
            c->left = 0;
            return ESP_ERR_INVALID_ARG;
        }
        seg->op = (uint8_t)op;
        seg->nargs = (uint8_t)(v - 1);
        for (uint8_t a = 0; a < seg->nargs; ++a) {
            uint32_t av;
            if (rd_head(&p, c->end, &major, &av) != ESP_OK || major != 0 || av > 65535) {
                c->left = 0;
                return ESP_ERR_INVALID_ARG;
            }
            seg->args[a] = (uint16_t)av;
        }
    } else {
        c->left = 0;
        return ESP_ERR_INVALID_ARG;
    }
    c->p = p;
    c->left--;
    return ESP_OK;
}

void fb_bb_init(fb_block_builder_t* b, uint8_t* buf, size_t cap)
{
    if (!b) return;
    memset(b, 0, sizeof *b);
    b->buf = buf;
    b->cap = cap;
    b->len = 3; /* reserved for the array head; finish slides it down */
    if (!buf || cap < 4) b->err = ESP_ERR_NO_MEM;
}

static esp_err_t bb_fail(fb_block_builder_t* b, esp_err_t e)
{
    if (b->err == ESP_OK) b->err = e;
    return b->err;
}

static esp_err_t bb_need(fb_block_builder_t* b)
{
    if (!b || b->err) return b ? b->err : ESP_ERR_INVALID_ARG;
    if (b->segments >= FB_BLOCK_MAX_SEGMENTS) return bb_fail(b, ESP_ERR_NO_MEM);
    return ESP_OK;
}

esp_err_t fb_bb_text(fb_block_builder_t* b, const char* s, size_t n)
{
    if (bb_need(b) != ESP_OK) return b->err;
    if (!s && n) return bb_fail(b, ESP_ERR_INVALID_ARG);
    if (n > 65535) return bb_fail(b, ESP_ERR_INVALID_SIZE);
    size_t at = b->len;
    esp_err_t e = wr_head(b->buf, b->cap, &at, 3, (uint32_t)n);
    if (e != ESP_OK) return bb_fail(b, e);
    if (at + n > b->cap) return bb_fail(b, ESP_ERR_NO_MEM);
    if (n) memcpy(b->buf + at, s, n);
    b->len = at + n;
    b->segments++;
    return ESP_OK;
}

esp_err_t fb_bb_op(fb_block_builder_t* b, uint8_t op, const uint16_t* args, uint8_t nargs)
{
    if (bb_need(b) != ESP_OK) return b->err;
    if (nargs > FB_BLOCK_MAX_ARGS) return bb_fail(b, ESP_ERR_INVALID_ARG);
    if (op == FB_OP_PUSH) {
        if (b->depth >= FB_BLOCK_MAX_STYLE_DEPTH) return bb_fail(b, ESP_ERR_INVALID_ARG);
        b->depth++;
    } else if (op == FB_OP_POP) {
        if (b->depth <= 0) return bb_fail(b, ESP_ERR_INVALID_ARG);
        b->depth--;
    }
    size_t at = b->len;
    esp_err_t e = wr_head(b->buf, b->cap, &at, 4, (uint32_t)(1 + nargs));
    if (e != ESP_OK) return bb_fail(b, e);
    e = wr_head(b->buf, b->cap, &at, 0, op);
    if (e != ESP_OK) return bb_fail(b, e);
    for (uint8_t i = 0; i < nargs; ++i) {
        e = wr_head(b->buf, b->cap, &at, 0, args ? args[i] : 0);
        if (e != ESP_OK) return bb_fail(b, e);
    }
    b->len = at;
    b->segments++;
    return ESP_OK;
}

esp_err_t fb_bb_push(fb_block_builder_t* b, uint16_t style_id)
{
    return fb_bb_op(b, FB_OP_PUSH, &style_id, 1);
}
esp_err_t fb_bb_pop(fb_block_builder_t* b)
{
    return fb_bb_op(b, FB_OP_POP, NULL, 0);
}
esp_err_t fb_bb_color(fb_block_builder_t* b, uint16_t rgb565)
{
    return fb_bb_op(b, FB_OP_COLOR, &rgb565, 1);
}
esp_err_t fb_bb_bg(fb_block_builder_t* b, uint16_t rgb565)
{
    return fb_bb_op(b, FB_OP_BG, &rgb565, 1);
}
esp_err_t fb_bb_size(fb_block_builder_t* b, uint16_t n)
{
    return fb_bb_op(b, FB_OP_SIZE, &n, 1);
}
esp_err_t fb_bb_font(fb_block_builder_t* b, uint16_t font_id)
{
    return fb_bb_op(b, FB_OP_FONT, &font_id, 1);
}
esp_err_t fb_bb_flags(fb_block_builder_t* b, uint16_t bits)
{
    return fb_bb_op(b, FB_OP_FLAGS, &bits, 1);
}
esp_err_t fb_bb_icon(fb_block_builder_t* b, uint16_t cp)
{
    return fb_bb_op(b, FB_OP_ICON, &cp, 1);
}
esp_err_t fb_bb_break(fb_block_builder_t* b)
{
    return fb_bb_op(b, FB_OP_BREAK, NULL, 0);
}
esp_err_t fb_bb_slot(fb_block_builder_t* b, uint16_t id, uint16_t cap, uint16_t flags)
{
    uint16_t args[3] = { id, cap, flags };
    return fb_bb_op(b, FB_OP_SLOT, args, flags ? 3 : 2);
}

esp_err_t fb_bb_finish(fb_block_builder_t* b, size_t* out_len)
{
    if (!b || !out_len) return ESP_ERR_INVALID_ARG;
    if (b->err) return b->err;
    while (b->depth > 0) {
        if (fb_bb_pop(b) != ESP_OK) return b->err;
    }
    /* Body was written at offset 3. Encode [version, segments...] */
    uint32_t count = (uint32_t)b->segments + 1; /* + version */
    uint8_t head[8];
    size_t hn = 0;
    esp_err_t e = wr_head(head, sizeof head, &hn, 4, count);
    if (e != ESP_OK) return bb_fail(b, e);
    e = wr_head(head, sizeof head, &hn, 0, FB_BLOCK_VERSION);
    if (e != ESP_OK) return bb_fail(b, e);
    size_t body = b->len - 3;
    if (hn + body > b->cap) return bb_fail(b, ESP_ERR_NO_MEM);
    memmove(b->buf + hn, b->buf + 3, body);
    memcpy(b->buf, head, hn);
    size_t total = hn + body;
    fb_block_info_t info;
    e = fb_block_validate(b->buf, total, &info);
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "finish: builder output failed validation");
        return bb_fail(b, e);
    }
    *out_len = total;
    return ESP_OK;
}

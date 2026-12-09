/* OML parser. Iterative, one explicit stack, no recursion.
   Tokens and attribute values are std::variant. The bytes it writes are
   the same bytes fb_bb_* writes. See text_markup_spec.md section 8. */
#include "fb_oml.h"
#include "fb_block.h"

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <variant>
#include <string_view>

#include "esp_log.h"

static const char* TAG = "fb_oml";

enum class TagId : uint8_t {
    Text = 0,
    Span,
    B,
    I,
    U,
    S,
    Br,
    Icon,
    Slot,
    Bind,
    P,
    Count
};

enum class AKey : uint8_t {
    Id = 0,
    Align,
    Wrap,
    Class,
    Pre,
    Color,
    Bg,
    Size,
    Font,
    Name,
    Cp,
    Cap,
    Multiline,
    Type,
    Fmt,
    Period,
    PeriodMs,
    Count
};

static constexpr uint32_t AF_ID        = 1u << (unsigned)AKey::Id;
static constexpr uint32_t AF_ALIGN     = 1u << (unsigned)AKey::Align;
static constexpr uint32_t AF_WRAP      = 1u << (unsigned)AKey::Wrap;
static constexpr uint32_t AF_CLASS     = 1u << (unsigned)AKey::Class;
static constexpr uint32_t AF_PRE       = 1u << (unsigned)AKey::Pre;
static constexpr uint32_t AF_COLOR     = 1u << (unsigned)AKey::Color;
static constexpr uint32_t AF_BG        = 1u << (unsigned)AKey::Bg;
static constexpr uint32_t AF_SIZE      = 1u << (unsigned)AKey::Size;
static constexpr uint32_t AF_FONT      = 1u << (unsigned)AKey::Font;
static constexpr uint32_t AF_NAME      = 1u << (unsigned)AKey::Name;
static constexpr uint32_t AF_CP        = 1u << (unsigned)AKey::Cp;
static constexpr uint32_t AF_CAP       = 1u << (unsigned)AKey::Cap;
static constexpr uint32_t AF_MULTI     = 1u << (unsigned)AKey::Multiline;
static constexpr uint32_t AF_TYPE      = 1u << (unsigned)AKey::Type;
static constexpr uint32_t AF_FMT       = 1u << (unsigned)AKey::Fmt;
static constexpr uint32_t AF_PERIOD    = 1u << (unsigned)AKey::Period;
static constexpr uint32_t AF_PERIOD_MS = 1u << (unsigned)AKey::PeriodMs;

static constexpr uint32_t AF_SPAN = AF_CLASS | AF_COLOR | AF_BG | AF_SIZE | AF_FONT;

static const struct { const char* name; TagId id; uint32_t attrs; int void_tag; } kTags[] = {
    { "text", TagId::Text, AF_ID | AF_ALIGN | AF_WRAP | AF_CLASS | AF_PRE, 0 },
    { "span", TagId::Span, AF_SPAN, 0 },
    { "b",    TagId::B,    AF_SPAN, 0 },
    { "i",    TagId::I,    AF_SPAN, 0 },
    { "u",    TagId::U,    AF_SPAN, 0 },
    { "s",    TagId::S,    AF_SPAN, 0 },
    { "br",   TagId::Br,   0, 1 },
    { "icon", TagId::Icon, AF_NAME | AF_CP, 1 },
    { "slot", TagId::Slot, AF_ID | AF_CAP | AF_MULTI, 1 },
    { "bind", TagId::Bind, AF_ID | AF_CAP | AF_MULTI | AF_TYPE | AF_FMT | AF_PERIOD | AF_PERIOD_MS, 1 },
    { "p",    TagId::P,    AF_ALIGN, 0 },
};
static_assert(sizeof kTags / sizeof kTags[0] == (size_t)TagId::Count, "tag table");

static const struct { const char* name; AKey key; } kAttrs[] = {
    { "id", AKey::Id },
    { "align", AKey::Align },
    { "wrap", AKey::Wrap },
    { "class", AKey::Class },
    { "pre", AKey::Pre },
    { "color", AKey::Color },
    { "bg", AKey::Bg },
    { "size", AKey::Size },
    { "font", AKey::Font },
    { "name", AKey::Name },
    { "cp", AKey::Cp },
    { "cap", AKey::Cap },
    { "multiline", AKey::Multiline },
    { "type", AKey::Type },
    { "fmt", AKey::Fmt },
    { "period", AKey::Period },
    { "period_ms", AKey::PeriodMs },
};
static_assert(sizeof kAttrs / sizeof kAttrs[0] == (size_t)AKey::Count, "attr table");

static const struct { const char* name; uint16_t id; } kClasses[] = {
    { "fg", FB_STYLE_FG },
    { "accent", FB_STYLE_ACCENT },
    { "dim", FB_STYLE_DIM },
    { "ok", FB_STYLE_OK },
    { "warn", FB_STYLE_WARN },
    { "error", FB_STYLE_ERROR },
    { "bg", FB_STYLE_BG },
    { "accent2", FB_STYLE_ACCENT2 },
    { "bg2", FB_STYLE_BG2 },
};

/* Present with no value, or a string (numbers stay strings; the caller
   parses them so a 6-digit hex color is not silently truncated). */
using AttrVal = std::variant<std::monostate, bool, std::string_view>;

template <class... Ts>
struct Overload : Ts... { using Ts::operator()...; };
template <class... Ts>
Overload(Ts...) -> Overload<Ts...>;

struct Attr {
    AKey key;
    char val[48];
    bool has_val;
};

struct Frame {
    TagId   tag;
    uint8_t flags;
    int     line;
    int     col;
};

struct Parser {
    const char* s;
    size_t      n;
    size_t      i;
    int         line;
    int         col;
    const fb_oml_env_t* env;

    uint8_t* out;
    size_t   cap;
    size_t   used;

    fb_block_builder_t b;
    bool     live;
    bool     emitted;
    bool     explicit_p;
    uint8_t  para_align;
    size_t   para_start;
    uint32_t para_slot_bits;
    bool     at_line_start;
    bool     pending_space;
    char     acc[64];
    size_t   acc_n;

    Frame    stack[FB_OML_MAX_DEPTH];
    int      sp;

    bool     in_text;
    bool     pre;
    uint8_t  text_align;
    uint8_t  wrap;
    bool     has_class;
    uint16_t base_style;
    char     text_id[FB_OML_NAME_LEN];

    struct NameId { char name[FB_OML_NAME_LEN]; uint8_t id; };
    NameId   names[FB_BLOCK_MAX_SLOTS];
    int      name_n;
    uint32_t used_ids;

    fb_oml_para_t paras[FB_OML_MAX_PARAS];
    int      np;
    fb_oml_slot_t slots[FB_BLOCK_MAX_SLOTS];
    int      ns;

    esp_err_t err;
    int       eline;
    int       ecol;
};

static bool is_ws(unsigned char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}

static void bump(Parser* p, char c)
{
    if (c == '\n') { p->line++; p->col = 1; }
    else p->col++;
}

static bool fail(Parser* p, esp_err_t e, const char* msg)
{
    if (p->err != ESP_OK) return false;
    p->err = e;
    p->eline = p->line;
    p->ecol = p->col;
    ESP_LOGE(TAG, "%s at %d:%d", msg, p->line, p->col);
    return false;
}

static bool fail_at(Parser* p, int line, int col, esp_err_t e, const char* msg)
{
    p->line = line;
    p->col = col;
    return fail(p, e, msg);
}

static TagId find_tag(const char* name)
{
    for (const auto& t : kTags)
        if (strcmp(t.name, name) == 0) return t.id;
    return TagId::Count;
}

static AKey find_attr(const char* name)
{
    for (const auto& a : kAttrs)
        if (strcmp(a.name, name) == 0) return a.key;
    return AKey::Count;
}

static AttrVal attr_get(const Attr* a, int n, AKey key)
{
    for (int i = 0; i < n; ++i) {
        if (a[i].key != key) continue;
        if (!a[i].has_val) return true;
        return std::string_view(a[i].val);
    }
    return std::monostate{};
}

static bool parse_long(std::string_view s, long* out)
{
    if (s.empty()) return false;
    size_t i = 0;
    int sign = 1;
    if (s[0] == '-') { sign = -1; i = 1; }
    if (i >= s.size()) return false;
    long v = 0;
    for (; i < s.size(); ++i) {
        if (s[i] < '0' || s[i] > '9') return false;
        v = v * 10 + (s[i] - '0');
        if (v > 1000000) return false;
    }
    *out = sign * v;
    return true;
}

/* RGB565 only: 4 hex digits, optional 0x or #. A 6-digit value is RGB888
   and is rejected (the old <|color=0x00FF00|> bug). Decimal 0..65535 is
   accepted. */
static bool parse_rgb565(std::string_view s, uint16_t* out)
{
    if (s.empty()) return false;
    if (s.size() >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s.remove_prefix(2);
    else if (s[0] == '#') s.remove_prefix(1);
    bool hex = false;
    for (char c : s)
        if ((c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')) hex = true;
    if (hex || (s.size() == 4 && s.find_first_not_of("0123456789abcdefABCDEF") == std::string_view::npos
                && s.find_first_of("abcdefABCDEF") != std::string_view::npos)) {
        if (s.size() != 4) return false;
        unsigned v = 0;
        for (char c : s) {
            v <<= 4;
            if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
            else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
            else return false;
        }
        *out = (uint16_t)v;
        return true;
    }
    long v;
    if (!parse_long(s, &v) || v < 0 || v > 65535) return false;
    *out = (uint16_t)v;
    return true;
}

static int hex_val(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool utf8_put(uint32_t cp, char* dst, size_t* n)
{
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
    char tmp[4];
    int k;
    if (cp < 0x80) { tmp[0] = (char)cp; k = 1; }
    else if (cp < 0x800) {
        tmp[0] = (char)(0xC0 | (cp >> 6));
        tmp[1] = (char)(0x80 | (cp & 0x3F));
        k = 2;
    } else if (cp < 0x10000) {
        tmp[0] = (char)(0xE0 | (cp >> 12));
        tmp[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tmp[2] = (char)(0x80 | (cp & 0x3F));
        k = 3;
    } else {
        tmp[0] = (char)(0xF0 | (cp >> 18));
        tmp[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        tmp[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tmp[3] = (char)(0x80 | (cp & 0x3F));
        k = 4;
    }
    memcpy(dst + *n, tmp, (size_t)k);
    *n += (size_t)k;
    return true;
}

static bool raw_byte(Parser* p, char c);
static bool flush_acc(Parser* p)
{
    if (!p->acc_n) return true;
    if (p->err) return false;
    esp_err_t e = fb_bb_text(&p->b, p->acc, p->acc_n);
    p->acc_n = 0;
    if (e != ESP_OK) return fail(p, e, "text does not fit");
    p->emitted = true;
    return true;
}

/* Text and a held space go out before a tag op, so a span's words stay
   inside the span and a space before a slot is not dropped. */
static bool commit_text(Parser* p)
{
    if (!p->live) return true;
    if (p->pending_space) {
        p->pending_space = false;
        if (!raw_byte(p, ' ')) return false;
    }
    return flush_acc(p);
}

static bool raw_byte(Parser* p, char c)
{
    if (!p->live) return fail(p, ESP_ERR_INVALID_STATE, "text outside a paragraph");
    if (p->acc_n >= sizeof p->acc) {
        if (!flush_acc(p)) return false;
    }
    p->acc[p->acc_n++] = c;
    return true;
}

static bool begin_para(Parser* p, uint8_t align, bool explicit_p)
{
    if (p->err) return false;
    if (p->np >= FB_OML_MAX_PARAS) return fail(p, ESP_ERR_NO_MEM, "too many paragraphs");
    if (p->used >= p->cap) return fail(p, ESP_ERR_NO_MEM, "block buffer full");
    fb_bb_init(&p->b, p->out + p->used, p->cap - p->used);
    if (p->b.err) return fail(p, p->b.err, "block buffer full");
    p->live = true;
    p->emitted = false;
    p->explicit_p = explicit_p;
    p->para_align = align;
    p->para_start = p->used;
    p->para_slot_bits = 0;
    p->at_line_start = true;
    p->pending_space = false;
    p->acc_n = 0;
    if (p->has_class) {
        if (fb_bb_push(&p->b, p->base_style) != ESP_OK)
            return fail(p, p->b.err ? p->b.err : ESP_ERR_INVALID_ARG, "style push failed");
    }
    return true;
}

static bool finish_para(Parser* p, bool force)
{
    if (p->err) return false;
    if (!p->live) {
        if (!force) return true;
        if (!begin_para(p, p->text_align, false)) return false;
    }
    p->pending_space = false;
    if (!flush_acc(p)) return false;
    if (!p->emitted && !p->explicit_p && !force && !p->has_class) {
        p->live = false;
        return true;
    }
    size_t n = 0;
    esp_err_t e = fb_bb_finish(&p->b, &n);
    if (e != ESP_OK) return fail(p, e, "paragraph is not a valid block");
    if (p->np >= FB_OML_MAX_PARAS) return fail(p, ESP_ERR_NO_MEM, "too many paragraphs");
    p->paras[p->np].align = p->para_align;
    p->paras[p->np].off = p->para_start;
    p->paras[p->np].len = n;
    p->np++;
    p->used = p->para_start + n;
    p->live = false;
    return true;
}

static bool ensure_para(Parser* p)
{
    if (p->live) return true;
    return begin_para(p, p->text_align, false);
}

static bool emit_char(Parser* p, char c)
{
    if (!p->pre && is_ws((unsigned char)c)) {
        /* Leading space, and space after a paragraph has already ended,
           does not open a paragraph. */
        if (!p->live || p->at_line_start) return true;
        p->pending_space = true;
        return true;
    }
    if (!ensure_para(p)) return false;
    if (p->pending_space) {
        p->pending_space = false;
        if (!raw_byte(p, ' ')) return false;
    }
    p->at_line_start = false;
    return raw_byte(p, c);
}

static uint8_t current_flags(const Parser* p)
{
    return p->sp > 0 ? p->stack[p->sp - 1].flags : 0;
}

static bool inside_inline(const Parser* p)
{
    for (int i = 0; i < p->sp; ++i) {
        TagId t = p->stack[i].tag;
        if (t == TagId::Span || t == TagId::B || t == TagId::I || t == TagId::U || t == TagId::S)
            return true;
    }
    return false;
}

static uint8_t flag_bit(TagId t)
{
    switch (t) {
    case TagId::B: return FB_FLAG_BOLD;
    case TagId::I: return FB_FLAG_ITALIC;
    case TagId::U: return FB_FLAG_UNDERLINE;
    case TagId::S: return FB_FLAG_STRIKE;
    default:       return 0;
    }
}

static bool style_id_of(std::string_view name, uint16_t* id)
{
    for (const auto& c : kClasses)
        if (name == c.name) { *id = c.id; return true; }
    return false;
}

static bool apply_span_ops(Parser* p, const Attr* attrs, int nattr, uint8_t flags, uint8_t parent_flags)
{
    uint16_t sid = 0;
    bool has_color = false, has_bg = false, has_size = false, has_font = false;
    uint16_t color = 0, bg = 0, size = 0, font = 0;
    AttrVal cls = attr_get(attrs, nattr, AKey::Class);
    bool ok = true;
    std::visit(Overload{
        [&](std::monostate) {},
        [&](bool) { ok = fail(p, ESP_ERR_INVALID_ARG, "class needs a value"); },
        [&](std::string_view sv) {
            if (!style_id_of(sv, &sid)) ok = fail(p, ESP_ERR_INVALID_ARG, "unknown class");
        },
    }, cls);
    if (!ok) return false;

    auto need_color = [&](AKey key, bool* has, uint16_t* dst, const char* what) -> bool {
        AttrVal v = attr_get(attrs, nattr, key);
        bool good = true;
        std::visit(Overload{
            [&](std::monostate) {},
            [&](bool) { good = fail(p, ESP_ERR_INVALID_ARG, what); },
            [&](std::string_view sv) {
                if (!parse_rgb565(sv, dst)) good = fail(p, ESP_ERR_INVALID_ARG, what);
                else *has = true;
            },
        }, v);
        return good;
    };
    if (!need_color(AKey::Color, &has_color, &color, "color is 4 hex digits of RGB565")) return false;
    if (!need_color(AKey::Bg, &has_bg, &bg, "bg is 4 hex digits of RGB565")) return false;

    auto need_num = [&](AKey key, bool* has, uint16_t* dst, long lo, long hi, const char* what) -> bool {
        AttrVal v = attr_get(attrs, nattr, key);
        bool good = true;
        std::visit(Overload{
            [&](std::monostate) {},
            [&](bool) { good = fail(p, ESP_ERR_INVALID_ARG, what); },
            [&](std::string_view sv) {
                long n;
                if (!parse_long(sv, &n) || n < lo || n > hi) good = fail(p, ESP_ERR_INVALID_ARG, what);
                else { *dst = (uint16_t)n; *has = true; }
            },
        }, v);
        return good;
    };
    if (!need_num(AKey::Size, &has_size, &size, 1, 16, "size is 1..16")) return false;
    if (!need_num(AKey::Font, &has_font, &font, 0, 255, "font is 0..255")) return false;

    if (!ensure_para(p)) return false;
    if (!commit_text(p)) return false;
    if (fb_bb_push(&p->b, sid) != ESP_OK)
        return fail(p, p->b.err ? p->b.err : ESP_ERR_INVALID_ARG, "style nested too deep");
    if (has_color && fb_bb_color(&p->b, color) != ESP_OK) return fail(p, p->b.err, "color failed");
    if (has_bg && fb_bb_bg(&p->b, bg) != ESP_OK) return fail(p, p->b.err, "bg failed");
    if (has_size && fb_bb_size(&p->b, size) != ESP_OK) return fail(p, p->b.err, "size failed");
    if (has_font && fb_bb_font(&p->b, font) != ESP_OK) return fail(p, p->b.err, "font failed");
    if (flags != parent_flags) {
        if (fb_bb_flags(&p->b, flags) != ESP_OK) return fail(p, p->b.err, "flags failed");
    }
    p->emitted = true;
    return true;
}

static bool push_frame(Parser* p, TagId tag, uint8_t flags)
{
    if (p->sp >= FB_OML_MAX_DEPTH) return fail(p, ESP_ERR_INVALID_ARG, "tags nested too deep");
    p->stack[p->sp].tag = tag;
    p->stack[p->sp].flags = flags;
    p->stack[p->sp].line = p->line;
    p->stack[p->sp].col = p->col;
    p->sp++;
    return true;
}

static bool open_inline(Parser* p, TagId tag, const Attr* attrs, int nattr)
{
    uint8_t parent = current_flags(p);
    uint8_t flags = (uint8_t)(parent | flag_bit(tag));
    if (!apply_span_ops(p, attrs, nattr, flags, parent)) return false;
    return push_frame(p, tag, flags);
}

static bool close_inline(Parser* p)
{
    if (p->sp <= 0) return fail(p, ESP_ERR_INVALID_ARG, "nothing to close");
    if (!commit_text(p)) return false;
    p->sp--;
    if (!p->live) return fail(p, ESP_ERR_INVALID_STATE, "style close outside a paragraph");
    if (fb_bb_pop(&p->b) != ESP_OK) return fail(p, p->b.err, "style pop failed");
    return true;
}

static int align_of(std::string_view s, uint8_t* align)
{
    if (s == "left") { *align = 0; return 1; }
    if (s == "center") { *align = 1; return 1; }
    if (s == "right") { *align = 2; return 1; }
    return 0;
}

static bool take_align(Parser* p, const Attr* attrs, int nattr, uint8_t* align)
{
    AttrVal v = attr_get(attrs, nattr, AKey::Align);
    bool ok = true;
    std::visit(Overload{
        [&](std::monostate) {},
        [&](bool) { ok = fail(p, ESP_ERR_INVALID_ARG, "align needs left, center or right"); },
        [&](std::string_view sv) {
            if (!align_of(sv, align)) ok = fail(p, ESP_ERR_INVALID_ARG, "align needs left, center or right");
        },
    }, v);
    return ok;
}

static bool copy_name(Parser* p, std::string_view sv, char* dst, size_t dstn, const char* what)
{
    if (sv.empty() || sv.size() >= dstn) return fail(p, ESP_ERR_INVALID_SIZE, what);
    if (!((sv[0] >= 'A' && sv[0] <= 'Z') || (sv[0] >= 'a' && sv[0] <= 'z') || sv[0] == '_'))
        return fail(p, ESP_ERR_INVALID_ARG, what);
    for (char c : sv) {
        bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
        if (!ok) return fail(p, ESP_ERR_INVALID_ARG, what);
    }
    memcpy(dst, sv.data(), sv.size());
    dst[sv.size()] = 0;
    return true;
}

static bool alloc_slot_id(Parser* p, const Attr* attrs, int nattr, uint8_t* id, char* name_out)
{
    AttrVal v = attr_get(attrs, nattr, AKey::Id);
    if (std::holds_alternative<std::monostate>(v))
        return fail(p, ESP_ERR_INVALID_ARG, "slot needs an id");
    if (std::holds_alternative<bool>(v))
        return fail(p, ESP_ERR_INVALID_ARG, "slot id needs a value");
    std::string_view sv = std::get<std::string_view>(v);
    long num;
    if (parse_long(sv, &num)) {
        if (num < 0 || num >= FB_BLOCK_MAX_SLOTS)
            return fail(p, ESP_ERR_INVALID_ARG, "slot id is 0..31");
        *id = (uint8_t)num;
        snprintf(name_out, FB_OML_NAME_LEN, "%ld", num);
        p->used_ids |= 1u << *id;
        return true;
    }
    if (!copy_name(p, sv, name_out, FB_OML_NAME_LEN, "slot id is a name or a number")) return false;
    for (int i = 0; i < p->name_n; ++i) {
        if (strcmp(p->names[i].name, name_out) == 0) {
            *id = p->names[i].id;
            return true;
        }
    }
    int free_id = -1;
    for (int i = 0; i < FB_BLOCK_MAX_SLOTS; ++i) {
        if ((p->used_ids & (1u << i)) == 0) { free_id = i; break; }
    }
    if (free_id < 0 || p->name_n >= FB_BLOCK_MAX_SLOTS)
        return fail(p, ESP_ERR_NO_MEM, "too many slots");
    *id = (uint8_t)free_id;
    p->used_ids |= 1u << *id;
    memcpy(p->names[p->name_n].name, name_out, FB_OML_NAME_LEN);
    p->names[p->name_n].id = *id;
    p->name_n++;
    return true;
}

static bool flag_on(const Attr* attrs, int nattr, AKey key, bool* on)
{
    AttrVal v = attr_get(attrs, nattr, key);
    *on = false;
    bool good = true;
    std::visit(Overload{
        [](std::monostate) {},
        [&](bool b) { *on = b; },
        [&](std::string_view sv) {
            if (sv == "0" || sv == "false") *on = false;
            else *on = true;
        },
    }, v);
    (void)good;
    return true;
}

static bool resolve_icon(Parser* p, const Attr* attrs, int nattr, uint16_t* cp)
{
    AttrVal name = attr_get(attrs, nattr, AKey::Name);
    AttrVal cpa = attr_get(attrs, nattr, AKey::Cp);
    std::string_view sv;
    bool have = false;
    auto take = [&](const AttrVal& v) {
        std::visit(Overload{
            [](std::monostate) {},
            [&](bool) { have = false; },
            [&](std::string_view s) { sv = s; have = true; },
        }, v);
    };
    if (!std::holds_alternative<std::monostate>(cpa)) take(cpa);
    else take(name);
    if (!have) return fail(p, ESP_ERR_INVALID_ARG, "icon needs a name or cp");
    if (p->env && !std::holds_alternative<std::monostate>(name)) {
        std::string_view ns;
        bool named = false;
        std::visit(Overload{
            [](std::monostate) {},
            [](bool) {},
            [&](std::string_view s) { ns = s; named = true; },
        }, name);
        if (named) {
            for (int i = 0; p->env->icons && i < p->env->icon_count; ++i) {
                if (p->env->icons[i].name && ns == p->env->icons[i].name) {
                    *cp = p->env->icons[i].cp;
                    return true;
                }
            }
        }
    }
    uint16_t v;
    if (!parse_rgb565(sv, &v) || v < 0xE000 || v > 0xF8FF)
        return fail(p, ESP_ERR_INVALID_ARG, "unknown icon");
    *cp = v;
    return true;
}

static bool emit_slot(Parser* p, const Attr* attrs, int nattr, int is_bind)
{
    if (!ensure_para(p)) return false;
    if (!commit_text(p)) return false;
    uint8_t id = 0;
    char name[FB_OML_NAME_LEN];
    name[0] = 0;
    if (!alloc_slot_id(p, attrs, nattr, &id, name)) return false;
    if (p->para_slot_bits & (1u << id))
        return fail(p, ESP_ERR_INVALID_ARG, "slot id repeated in this paragraph");
    AttrVal capv = attr_get(attrs, nattr, AKey::Cap);
    long capn = 0;
    bool got_cap = false;
    std::visit(Overload{
        [](std::monostate) {},
        [&](bool) { got_cap = false; },
        [&](std::string_view sv) { got_cap = parse_long(sv, &capn); },
    }, capv);
    if (!got_cap || capn < 1 || capn > FB_BLOCK_MAX_SLOT_CAP)
        return fail(p, ESP_ERR_INVALID_ARG, "slot cap is 1..255");
    bool multi = false;
    flag_on(attrs, nattr, AKey::Multiline, &multi);
    uint16_t flags = multi ? FB_SLOT_F_MULTILINE : 0;
    if (fb_bb_slot(&p->b, id, (uint16_t)capn, flags) != ESP_OK)
        return fail(p, p->b.err ? p->b.err : ESP_ERR_INVALID_ARG, "slot failed");
    p->para_slot_bits |= 1u << id;
    p->emitted = true;

    uint8_t type = 255;
    char fmt[FB_OML_FMT_LEN];
    fmt[0] = 0;
    uint32_t period = 0;
    if (is_bind) {
        AttrVal tv = attr_get(attrs, nattr, AKey::Type);
        bool typed = false;
        std::visit(Overload{
            [](std::monostate) {},
            [&](bool) { typed = false; },
            [&](std::string_view sv) {
                if (sv == "u32") { type = FB_SLOT_U32; typed = true; }
                else if (sv == "i32") { type = FB_SLOT_I32; typed = true; }
                else if (sv == "f32") { type = FB_SLOT_F32; typed = true; }
            },
        }, tv);
        if (!typed) return fail(p, ESP_ERR_INVALID_ARG, "bind type is u32, i32 or f32");
        AttrVal fv = attr_get(attrs, nattr, AKey::Fmt);
        bool got_fmt = false;
        std::visit(Overload{
            [](std::monostate) {},
            [&](bool) { got_fmt = false; },
            [&](std::string_view sv) {
                if (sv.empty() || sv.size() >= FB_OML_FMT_LEN) return;
                memcpy(fmt, sv.data(), sv.size());
                fmt[sv.size()] = 0;
                got_fmt = true;
            },
        }, fv);
        if (!got_fmt) return fail(p, ESP_ERR_INVALID_ARG, "bind needs a fmt");
        auto take_period = [&](AKey key) {
            AttrVal pv = attr_get(attrs, nattr, key);
            std::visit(Overload{
                [](std::monostate) {},
                [](bool) {},
                [&](std::string_view sv) {
                    long n;
                    if (parse_long(sv, &n) && n >= 0) period = (uint32_t)n;
                },
            }, pv);
        };
        take_period(AKey::Period);
        take_period(AKey::PeriodMs);
    }
    if (p->ns >= FB_BLOCK_MAX_SLOTS) return fail(p, ESP_ERR_NO_MEM, "too many slots");
    fb_oml_slot_t* sl = &p->slots[p->ns++];
    memset(sl, 0, sizeof *sl);
    sl->id = id;
    sl->para = (uint8_t)p->np;
    sl->type = type;
    sl->multiline = multi ? 1 : 0;
    sl->cap = (uint16_t)capn;
    sl->period_ms = period;
    memcpy(sl->name, name, FB_OML_NAME_LEN);
    memcpy(sl->fmt, fmt, FB_OML_FMT_LEN);
    return true;
}

static bool on_br(Parser* p)
{
    if (!ensure_para(p)) return false;
    if (!commit_text(p)) return false;
    p->pending_space = false;
    if (fb_bb_break(&p->b) != ESP_OK) return fail(p, p->b.err, "break failed");
    p->emitted = true;
    p->at_line_start = true;
    return true;
}

static bool read_name(Parser* p, char* dst, size_t dstn)
{
    size_t k = 0;
    if (p->i >= p->n || !((p->s[p->i] >= 'a' && p->s[p->i] <= 'z')))
        return fail(p, ESP_ERR_INVALID_ARG, "bad tag name");
    while (p->i < p->n) {
        char c = p->s[p->i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        if (!ok) break;
        if (k + 1 >= dstn) return fail(p, ESP_ERR_INVALID_ARG, "tag name too long");
        dst[k++] = c;
        bump(p, c);
        p->i++;
    }
    dst[k] = 0;
    return k > 0;
}

static bool skip_ws(Parser* p)
{
    while (p->i < p->n && is_ws((unsigned char)p->s[p->i])) {
        bump(p, p->s[p->i]);
        p->i++;
    }
    return true;
}

/* Decode one entity at p->i (on '&') into dst. Advances p->i. */
static bool read_entity(Parser* p, char* dst, size_t dstn, size_t* nout)
{
    int el = p->line, ec = p->col;
    if (p->i >= p->n || p->s[p->i] != '&') return fail(p, ESP_ERR_INVALID_ARG, "bad entity");
    bump(p, '&');
    p->i++;
    const char* start = p->s + p->i;
    size_t k = 0;
    while (p->i < p->n && p->s[p->i] != ';' && !is_ws((unsigned char)p->s[p->i]) && p->s[p->i] != '<' && k < 12) {
        bump(p, p->s[p->i]);
        p->i++;
        k++;
    }
    if (p->i >= p->n || p->s[p->i] != ';')
        return fail_at(p, el, ec, ESP_ERR_INVALID_ARG, "entity has no semicolon");
    bump(p, ';');
    p->i++;
    std::string_view body(start, k);
    uint32_t cp = 0;
    bool known = true;
    if (body == "lt") cp = '<';
    else if (body == "gt") cp = '>';
    else if (body == "amp") cp = '&';
    else if (body == "quot") cp = '"';
    else if (!body.empty() && body[0] == '#') {
        long v = 0;
        if (body.size() >= 2 && (body[1] == 'x' || body[1] == 'X')) {
            if (body.size() < 3) known = false;
            for (size_t t = 2; t < body.size(); ++t) {
                int h = hex_val(body[t]);
                if (h < 0) { known = false; break; }
                v = (v << 4) | h;
            }
        } else {
            if (body.size() < 2) known = false;
            for (size_t t = 1; t < body.size(); ++t) {
                if (body[t] < '0' || body[t] > '9') { known = false; break; }
                v = v * 10 + (body[t] - '0');
            }
        }
        if (v <= 0 || v > 0x10FFFF) known = false;
        cp = (uint32_t)v;
    } else known = false;
    if (!known) return fail_at(p, el, ec, ESP_ERR_INVALID_ARG, "unknown entity");
    size_t n = 0;
    char tmp[4];
    if (!utf8_put(cp, tmp, &n) || *nout + n > dstn)
        return fail_at(p, el, ec, ESP_ERR_INVALID_ARG, "bad codepoint");
    memcpy(dst + *nout, tmp, n);
    *nout += n;
    return true;
}

static bool read_attr_value(Parser* p, char* dst, size_t dstn)
{
    if (p->i >= p->n) return fail(p, ESP_ERR_INVALID_ARG, "attribute value missing");
    char q = p->s[p->i];
    size_t n = 0;
    if (q == '"' || q == '\'') {
        bump(p, q);
        p->i++;
        while (p->i < p->n && p->s[p->i] != q) {
            if (p->s[p->i] == '&') {
                if (!read_entity(p, dst, dstn - 1, &n)) return false;
                continue;
            }
            if (n + 1 >= dstn) return fail(p, ESP_ERR_INVALID_SIZE, "attribute value too long");
            dst[n++] = p->s[p->i];
            bump(p, p->s[p->i]);
            p->i++;
        }
        if (p->i >= p->n || p->s[p->i] != q) return fail(p, ESP_ERR_INVALID_ARG, "attribute quote not closed");
        bump(p, q);
        p->i++;
    } else {
        while (p->i < p->n && !is_ws((unsigned char)p->s[p->i]) && p->s[p->i] != '>' && p->s[p->i] != '/') {
            if (n + 1 >= dstn) return fail(p, ESP_ERR_INVALID_SIZE, "attribute value too long");
            dst[n++] = p->s[p->i];
            bump(p, p->s[p->i]);
            p->i++;
        }
        if (n == 0) return fail(p, ESP_ERR_INVALID_ARG, "attribute value missing");
    }
    dst[n] = 0;
    return true;
}

struct Open {
    TagId tag;
    bool  self;
    Attr  attrs[8];
    int   nattr;
    int   line;
    int   col;
};

static bool read_open(Parser* p, Open* o, bool* is_close, char* close_name, size_t close_n)
{
    /* p->i is on '<'. */
    int tl = p->line, tc = p->col;
    bump(p, '<');
    p->i++;
    if (p->i < p->n && p->s[p->i] == '/') {
        bump(p, '/');
        p->i++;
        *is_close = true;
        skip_ws(p);
        if (!read_name(p, close_name, close_n)) return false;
        skip_ws(p);
        if (p->i >= p->n || p->s[p->i] != '>')
            return fail(p, ESP_ERR_INVALID_ARG, "close tag is missing >");
        bump(p, '>');
        p->i++;
        return true;
    }
    *is_close = false;
    o->line = tl;
    o->col = tc;
    o->self = false;
    o->nattr = 0;
    char name[16];
    if (!read_name(p, name, sizeof name)) return false;
    TagId id = find_tag(name);
    if (id == TagId::Count) return fail_at(p, tl, tc, ESP_ERR_INVALID_ARG, "unknown tag");
    o->tag = id;
    uint32_t allow = kTags[(unsigned)id].attrs;
    for (;;) {
        skip_ws(p);
        if (p->i >= p->n) return fail(p, ESP_ERR_INVALID_ARG, "tag not closed");
        if (p->s[p->i] == '>') {
            bump(p, '>');
            p->i++;
            break;
        }
        if (p->s[p->i] == '/' && p->i + 1 < p->n && p->s[p->i + 1] == '>') {
            bump(p, '/');
            bump(p, '>');
            p->i += 2;
            o->self = true;
            break;
        }
        char an[24];
        size_t k = 0;
        if (!((p->s[p->i] >= 'a' && p->s[p->i] <= 'z') || p->s[p->i] == '_'))
            return fail(p, ESP_ERR_INVALID_ARG, "bad attribute");
        while (p->i < p->n) {
            char c = p->s[p->i];
            bool okc = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
            if (!okc) break;
            if (k + 1 >= sizeof an) return fail(p, ESP_ERR_INVALID_ARG, "attribute name too long");
            an[k++] = c;
            bump(p, c);
            p->i++;
        }
        an[k] = 0;
        AKey key = find_attr(an);
        if (key == AKey::Count) return fail(p, ESP_ERR_INVALID_ARG, "unknown attribute");
        if ((allow & (1u << (unsigned)key)) == 0)
            return fail(p, ESP_ERR_INVALID_ARG, "attribute not allowed on this tag");
        if (o->nattr >= 8) return fail(p, ESP_ERR_INVALID_ARG, "too many attributes");
        Attr* a = &o->attrs[o->nattr++];
        a->key = key;
        a->val[0] = 0;
        a->has_val = false;
        skip_ws(p);
        if (p->i < p->n && p->s[p->i] == '=') {
            bump(p, '=');
            p->i++;
            skip_ws(p);
            a->has_val = true;
            if (!read_attr_value(p, a->val, sizeof a->val)) return false;
        }
    }
    if (kTags[(unsigned)id].void_tag && !o->self)
        return fail_at(p, tl, tc, ESP_ERR_INVALID_ARG, "void tag needs />");
    if (!kTags[(unsigned)id].void_tag && o->self)
        return fail_at(p, tl, tc, ESP_ERR_INVALID_ARG, "this tag is not void");
    return true;
}

static bool handle_open(Parser* p, const Open* o)
{
    switch (o->tag) {
    case TagId::Text: {
        if (p->in_text || p->sp != 0) return fail_at(p, o->line, o->col, ESP_ERR_INVALID_ARG, "text nested");
        if (!take_align(p, o->attrs, o->nattr, &p->text_align)) return false;
        AttrVal w = attr_get(o->attrs, o->nattr, AKey::Wrap);
        std::visit(Overload{
            [](std::monostate) {},
            [&](bool) { fail(p, ESP_ERR_INVALID_ARG, "wrap needs word, char or none"); },
            [&](std::string_view sv) {
                if (sv == "word") p->wrap = 0;
                else if (sv == "char") p->wrap = 1;
                else if (sv == "none") p->wrap = 2;
                else fail(p, ESP_ERR_INVALID_ARG, "wrap needs word, char or none");
            },
        }, w);
        if (p->err) return false;
        bool pre = false;
        flag_on(o->attrs, o->nattr, AKey::Pre, &pre);
        p->pre = pre;
        AttrVal cls = attr_get(o->attrs, o->nattr, AKey::Class);
        std::visit(Overload{
            [](std::monostate) {},
            [&](bool) { fail(p, ESP_ERR_INVALID_ARG, "class needs a value"); },
            [&](std::string_view sv) {
                uint16_t id;
                if (!style_id_of(sv, &id)) fail(p, ESP_ERR_INVALID_ARG, "unknown class");
                else { p->has_class = true; p->base_style = id; }
            },
        }, cls);
        if (p->err) return false;
        AttrVal idv = attr_get(o->attrs, o->nattr, AKey::Id);
        std::visit(Overload{
            [](std::monostate) {},
            [&](bool) { fail(p, ESP_ERR_INVALID_ARG, "id needs a value"); },
            [&](std::string_view sv) {
                copy_name(p, sv, p->text_id, sizeof p->text_id, "text id is a C name");
            },
        }, idv);
        if (p->err) return false;
        p->in_text = true;
        return push_frame(p, TagId::Text, 0);
    }
    case TagId::P: {
        if (inside_inline(p)) return fail_at(p, o->line, o->col, ESP_ERR_INVALID_ARG, "p inside a span");
        if (p->sp > 0 && p->stack[p->sp - 1].tag == TagId::P)
            return fail_at(p, o->line, o->col, ESP_ERR_INVALID_ARG, "p nested");
        uint8_t al = p->text_align;
        if (!take_align(p, o->attrs, o->nattr, &al)) return false;
        if (p->live && (p->emitted || p->acc_n || p->explicit_p)) {
            if (!finish_para(p, false)) return false;
        } else if (p->live) {
            p->para_align = al;
            p->explicit_p = true;
            return push_frame(p, TagId::P, 0);
        }
        if (!begin_para(p, al, true)) return false;
        return push_frame(p, TagId::P, 0);
    }
    case TagId::Span:
    case TagId::B:
    case TagId::I:
    case TagId::U:
    case TagId::S:
        return open_inline(p, o->tag, o->attrs, o->nattr);
    case TagId::Br:
        return on_br(p);
    case TagId::Icon: {
        uint16_t cp;
        if (!resolve_icon(p, o->attrs, o->nattr, &cp)) return false;
        if (!ensure_para(p)) return false;
        if (!commit_text(p)) return false;
        if (fb_bb_icon(&p->b, cp) != ESP_OK) return fail(p, p->b.err, "icon failed");
        p->emitted = true;
        return true;
    }
    case TagId::Slot:
        return emit_slot(p, o->attrs, o->nattr, 0);
    case TagId::Bind:
        return emit_slot(p, o->attrs, o->nattr, 1);
    default:
        return fail(p, ESP_ERR_INVALID_ARG, "unknown tag");
    }
}

static bool handle_close(Parser* p, const char* name)
{
    TagId id = find_tag(name);
    if (id == TagId::Count) return fail(p, ESP_ERR_INVALID_ARG, "unknown close tag");
    if (p->sp <= 0 || p->stack[p->sp - 1].tag != id)
        return fail(p, ESP_ERR_INVALID_ARG, "close tag does not match");
    switch (id) {
    case TagId::Text:
        if (inside_inline(p)) return fail(p, ESP_ERR_INVALID_ARG, "unclosed span");
        if (p->sp >= 2 && p->stack[p->sp - 2].tag == TagId::P)
            return fail(p, ESP_ERR_INVALID_ARG, "unclosed p");
        /* top is text. A p would be above it. */
        if (p->sp >= 2) return fail(p, ESP_ERR_INVALID_ARG, "unclosed tag");
        if (p->live || p->np == 0) {
            if (!finish_para(p, true)) return false;
        }
        p->sp--;
        p->in_text = false;
        return true;
    case TagId::P:
        if (!finish_para(p, true)) return false;
        p->sp--;
        return true;
    case TagId::Span:
    case TagId::B:
    case TagId::I:
    case TagId::U:
    case TagId::S:
        return close_inline(p);
    default:
        return fail(p, ESP_ERR_INVALID_ARG, "this tag is not closed that way");
    }
}

static bool feed_text(Parser* p)
{
    while (p->i < p->n && p->err == ESP_OK) {
        char c = p->s[p->i];
        if (c == '<') return true;
        if (c == '&') {
            char tmp[4];
            size_t n = 0;
            if (!read_entity(p, tmp, sizeof tmp, &n)) return false;
            for (size_t k = 0; k < n; ++k)
                if (!emit_char(p, tmp[k])) return false;
            continue;
        }
        bump(p, c);
        p->i++;
        if (!emit_char(p, c)) return false;
    }
    return p->err == ESP_OK;
}

static esp_err_t parse_doc(Parser* p)
{
    while (p->i < p->n && p->err == ESP_OK) {
        if (!feed_text(p) || p->err) break;
        if (p->i >= p->n) break;
        Open o;
        bool is_close = false;
        char cname[16];
        memset(&o, 0, sizeof o);
        if (!read_open(p, &o, &is_close, cname, sizeof cname)) break;
        if (is_close) {
            if (!handle_close(p, cname)) break;
        } else {
            int saved_line = p->line, saved_col = p->col;
            p->line = o.line;
            p->col = o.col;
            bool ok = handle_open(p, &o);
            if (p->err == ESP_OK) {
                p->line = saved_line;
                p->col = saved_col;
            }
            if (!ok) break;
        }
    }
    if (p->err) return p->err;
    if (p->sp != 0) {
        p->line = p->stack[p->sp - 1].line;
        p->col = p->stack[p->sp - 1].col;
        return fail(p, ESP_ERR_INVALID_ARG, "unclosed tag") ? p->err : ESP_ERR_INVALID_ARG;
    }
    if (p->live) {
        if (!finish_para(p, true)) return p->err;
    } else if (p->np == 0) {
        if (!finish_para(p, true)) return p->err;
    }
    return p->err;
}

esp_err_t fb_oml_parse(const char* src, size_t len, const fb_oml_env_t* env,
                       uint8_t* out, size_t cap, size_t* out_len,
                       fb_oml_para_t* paras, int para_cap, int* para_count,
                       fb_oml_slot_t* slots, int slot_cap, int* slot_count,
                       fb_oml_doc_t* doc, int* err_line, int* err_col)
{
    if (out_len) *out_len = 0;
    if (para_count) *para_count = 0;
    if (slot_count) *slot_count = 0;
    if (err_line) *err_line = 0;
    if (err_col) *err_col = 0;
    if (!src || !out || !out_len) return ESP_ERR_INVALID_ARG;
    if (paras && para_cap < 1) return ESP_ERR_INVALID_ARG;
    if (slots && slot_cap < 1) return ESP_ERR_NO_MEM;

    Parser* pp = (Parser*)calloc(1, sizeof(Parser));
    if (!pp) return ESP_ERR_NO_MEM;
    Parser& p = *pp;
    p.s = src;
    p.n = len;
    p.line = 1;
    p.col = 1;
    p.env = env;
    p.out = out;
    p.cap = cap;
    p.err = ESP_OK;
    p.text_align = 0;
    p.wrap = 0;

    esp_err_t e = parse_doc(&p);
    if (e != ESP_OK) {
        if (err_line) *err_line = p.eline ? p.eline : p.line;
        if (err_col) *err_col = p.ecol ? p.ecol : p.col;
        free(pp);
        return e;
    }
    if (paras) {
        if (p.np > para_cap) { free(pp); return ESP_ERR_NO_MEM; }
        memcpy(paras, p.paras, (size_t)p.np * sizeof *paras);
    }
    if (slots) {
        if (p.ns > slot_cap) { free(pp); return ESP_ERR_NO_MEM; }
        memcpy(slots, p.slots, (size_t)p.ns * sizeof *slots);
    }
    if (para_count) *para_count = p.np;
    if (slot_count) *slot_count = p.ns;
    if (doc) {
        memset(doc, 0, sizeof *doc);
        memcpy(doc->text_id, p.text_id, sizeof doc->text_id);
        doc->wrap = p.wrap;
        doc->pre = p.pre ? 1 : 0;
        doc->align = p.text_align;
    }
    *out_len = p.used;
    free(pp);
    return ESP_OK;
}

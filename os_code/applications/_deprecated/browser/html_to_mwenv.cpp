#include "html_to_mwenv.hpp"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static inline bool is_ws(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}

static std::string tolower_str(const std::string& s) {
    std::string o = s;
    for (char& c : o) c = (char)tolower((unsigned char)c);
    return o;
}

// RGB888 → RGB565
static uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static uint16_t parse_hex_color(const char* p) {
    // #RGB or #RRGGBB
    if (!p || *p != '#') return 0xFFFF;
    ++p;
    auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        c = (char)tolower((unsigned char)c);
        if (c >= 'a' && c <= 'f') return 10 + c - 'a';
        return -1;
    };
    int len = 0;
    while (p[len] && isxdigit((unsigned char)p[len])) ++len;
    uint8_t r = 0, g = 0, b = 0;
    if (len == 3) {
        int rh = hex(p[0]), gh = hex(p[1]), bh = hex(p[2]);
        if (rh < 0 || gh < 0 || bh < 0) return 0xFFFF;
        r = (uint8_t)(rh * 17); g = (uint8_t)(gh * 17); b = (uint8_t)(bh * 17);
    } else if (len >= 6) {
        int r1 = hex(p[0]), r0 = hex(p[1]);
        int g1 = hex(p[2]), g0 = hex(p[3]);
        int b1 = hex(p[4]), b0 = hex(p[5]);
        if (r1 < 0 || r0 < 0 || g1 < 0 || g0 < 0 || b1 < 0 || b0 < 0) return 0xFFFF;
        r = (uint8_t)((r1 << 4) | r0);
        g = (uint8_t)((g1 << 4) | g0);
        b = (uint8_t)((b1 << 4) | b0);
    } else {
        return 0xFFFF;
    }
    return rgb565(r, g, b);
}

static uint16_t named_color(const std::string& name) {
    std::string n = tolower_str(name);
    if (n == "red")     return rgb565(255, 0, 0);
    if (n == "green")   return rgb565(0, 180, 0);
    if (n == "blue")    return rgb565(40, 120, 255);
    if (n == "white")   return 0xFFFF;
    if (n == "black")   return 0x0000;
    if (n == "yellow")  return rgb565(255, 220, 0);
    if (n == "cyan")    return rgb565(0, 220, 220);
    if (n == "magenta") return rgb565(255, 0, 200);
    if (n == "orange")  return rgb565(255, 140, 0);
    if (n == "gray" || n == "grey") return rgb565(160, 160, 160);
    if (n == "silver")  return rgb565(192, 192, 192);
    if (n == "navy")    return rgb565(0, 0, 128);
    if (n == "purple")  return rgb565(160, 32, 240);
    return 0xFFFF;
}

static uint16_t color_from_attr(const std::string& val) {
    std::string v = val;
    // trim
    while (!v.empty() && is_ws(v.front())) v.erase(v.begin());
    while (!v.empty() && is_ws(v.back()))  v.pop_back();
    if (v.empty()) return 0xFFFF;
    if (v[0] == '#') return parse_hex_color(v.c_str());
    // style="color: #abc" — caller may pass full style; search color:
    auto pos = v.find("color:");
    if (pos == std::string::npos) pos = v.find("color=");
    if (pos != std::string::npos) {
        pos = v.find_first_not_of(" \t:=", pos + 5);
        if (pos != std::string::npos) {
            size_t end = pos;
            while (end < v.size() && !is_ws(v[end]) && v[end] != ';' && v[end] != '"')
                ++end;
            return color_from_attr(v.substr(pos, end - pos));
        }
    }
    return named_color(v);
}

// Decode a single HTML entity starting at s[i]; advances i past it.
static void decode_entity(const char* s, size_t len, size_t& i, std::string& out) {
    if (i >= len || s[i] != '&') { out.push_back(s[i++]); return; }
    size_t start = i;
    ++i;
    if (i < len && s[i] == '#') {
        ++i;
        int base = 10;
        if (i < len && (s[i] == 'x' || s[i] == 'X')) { base = 16; ++i; }
        long code = 0;
        while (i < len && s[i] != ';') {
            int d = -1;
            char c = s[i];
            if (c >= '0' && c <= '9') d = c - '0';
            else if (base == 16) {
                c = (char)tolower((unsigned char)c);
                if (c >= 'a' && c <= 'f') d = 10 + c - 'a';
            }
            if (d < 0) break;
            code = code * base + d;
            ++i;
            if (code > 0x10FFFF) break;
        }
        if (i < len && s[i] == ';') ++i;
        if (code > 0 && code < 128) out.push_back((char)code);
        else if (code == 160) out.push_back(' ');
        else out.push_back('?');
        return;
    }
    // named
    size_t j = i;
    while (j < len && isalpha((unsigned char)s[j])) ++j;
    std::string name(s + i, s + j);
    if (j < len && s[j] == ';') ++j;
    i = j;
    if (name == "amp") out.push_back('&');
    else if (name == "lt") out.push_back('<');
    else if (name == "gt") out.push_back('>');
    else if (name == "quot") out.push_back('"');
    else if (name == "apos") out.push_back('\'');
    else if (name == "nbsp") out.push_back(' ');
    else if (name == "copy") out += "(c)";
    else if (name == "mdash" || name == "ndash") out.push_back('-');
    else {
        // unknown – keep raw
        out.append(s + start, s + i);
    }
}

// Escape characters that are OML syntax. <pre> newlines stay; other
// newlines are spaces (OML collapses runs of whitespace).
static void append_oml_text(std::string& out, const char* t, size_t n, bool pre) {
    for (size_t i = 0; i < n; ++i) {
        unsigned char c = (unsigned char)t[i];
        if (c == '\r') continue;
        if (c == '&') { out += "&" "amp;"; continue; }
        if (c == '<') { out += "&" "lt;"; continue; }
        if (c == '>') { out += "&" "gt;"; continue; }
        if (!pre && (c == '\n' || c == '\t' || c == '\f')) c = ' ';
        out.push_back((char)c);
    }
}

static void append_decoded_text(std::string& out, const char* s, size_t len, bool pre) {
    size_t i = 0;
    while (i < len) {
        if (s[i] == '&') {
            std::string tmp;
            decode_entity(s, len, i, tmp);
            append_oml_text(out, tmp.c_str(), tmp.size(), pre);
        } else {
            size_t j = i;
            while (j < len && s[j] != '&') ++j;
            append_oml_text(out, s + i, j - i, pre);
            i = j;
        }
    }
}

// ---------------------------------------------------------------------------
// Tag parse
// ---------------------------------------------------------------------------

struct Attr {
    std::string key;
    std::string val;
};

struct Tag {
    std::string name;
    std::vector<Attr> attrs;
    bool closing = false;
    bool self_closing = false;
};

static std::string attr_get(const Tag& t, const char* key) {
    std::string k = tolower_str(key);
    for (auto& a : t.attrs) {
        if (tolower_str(a.key) == k) return a.val;
    }
    return {};
}

// Parse one tag starting at s[i] where s[i]=='<'. Advances i past '>'.
static bool parse_tag(const char* s, size_t len, size_t& i, Tag& out) {
    out = Tag{};
    if (i >= len || s[i] != '<') return false;
    ++i;
    while (i < len && is_ws(s[i])) ++i;
    if (i < len && s[i] == '/') { out.closing = true; ++i; }
    while (i < len && is_ws(s[i])) ++i;

    size_t ns = i;
    while (i < len && (isalnum((unsigned char)s[i]) || s[i] == '-' || s[i] == ':')) ++i;
    out.name = tolower_str(std::string(s + ns, s + i));

    // attrs
    while (i < len && s[i] != '>') {
        while (i < len && is_ws(s[i])) ++i;
        if (i >= len || s[i] == '>') break;
        if (s[i] == '/') { out.self_closing = true; ++i; continue; }

        size_t ks = i;
        while (i < len && (isalnum((unsigned char)s[i]) || s[i] == '-' || s[i] == ':')) ++i;
        Attr a;
        a.key = std::string(s + ks, s + i);
        while (i < len && is_ws(s[i])) ++i;
        if (i < len && s[i] == '=') {
            ++i;
            while (i < len && is_ws(s[i])) ++i;
            if (i < len && (s[i] == '"' || s[i] == '\'')) {
                char q = s[i++];
                size_t vs = i;
                while (i < len && s[i] != q) ++i;
                a.val = std::string(s + vs, s + i);
                if (i < len) ++i;
            } else {
                size_t vs = i;
                while (i < len && !is_ws(s[i]) && s[i] != '>') ++i;
                a.val = std::string(s + vs, s + i);
            }
        }
        if (!a.key.empty()) out.attrs.push_back(std::move(a));
    }
    if (i < len && s[i] == '>') ++i;
    return !out.name.empty();
}

// ---------------------------------------------------------------------------
// Converter state machine
//
// Every HTML open pushes a mark (how many OML tags it opened). The matching
// close pops that many. Ignored tags push 0, so a stray close cannot eat
// a real span. OML only has text/p/span/b/i/u/s/br, so unknown HTML is omitted.
// ---------------------------------------------------------------------------

struct Conv {
    const HtmlConvertOptions& opt;
    HtmlDoc& doc;
    std::string& out;

    std::vector<std::string> stack;
    std::vector<int> marks;
    int paras = 0;
    bool in_pre = false;
    bool in_script = false;
    bool in_style = false;
    bool in_title = false;
    int  skip_depth = 0;
    int  list_depth = 0;
    int  ol_counter[8] = {0};
    bool ol_here[8] = {false};
    bool truncated = false;

    Conv(const HtmlConvertOptions& o, HtmlDoc& d)
        : opt(o), doc(d), out(d.markup) {}

    bool is_open(const char* tag) const {
        for (const auto& s : stack)
            if (s == tag) return true;
        return false;
    }

    void close_top() {
        if (stack.empty() || stack.back() == "text") return;
        out += "</";
        out += stack.back();
        out += ">";
        stack.pop_back();
    }

    void close_inlines() {
        while (!stack.empty()) {
            const std::string& t = stack.back();
            if (t == "p" || t == "text") break;
            close_top();
        }
    }

    void close_n(int n) {
        while (n-- > 0) close_top();
    }

    /* 1 if a <p> was opened. At the paragraph cap, a <br/> stays inside
       the current paragraph so the document still parses. */
    int open_p() {
        close_inlines();
        if (paras >= 14 && is_open("p")) {
            out += "<br/>";
            return 0;
        }
        if (is_open("p")) {
            close_inlines();
            if (!stack.empty() && stack.back() == "p") {
                out += "</p>";
                stack.pop_back();
            }
        }
        if (paras >= 15) {
            if (is_open("p")) out += "<br/>";
            return 0;
        }
        out += "<p>";
        stack.push_back("p");
        paras++;
        return 1;
    }

    void ensure_p() {
        if (!is_open("p")) open_p();
    }

    int open_span(bool has_color, uint16_t color, bool has_size, int size) {
        if (stack.size() >= 7) return 0;
        if (!is_open("p")) {
            if (!open_p()) return 0;
        }
        out += "<span";
        if (has_color) {
            char buf[8];
            snprintf(buf, sizeof(buf), "%04X", (unsigned)color);
            out += " color=\"";
            out += buf;
            out += "\"";
        }
        if (has_size) {
            int s = size;
            if (s < 1) s = 1;
            if (s > 16) s = 16;
            char buf[24];
            snprintf(buf, sizeof(buf), " size=\"%d\"", s);
            out += buf;
        }
        out += ">";
        stack.push_back("span");
        return 1;
    }

    int open_flag(const char* tag) {
        if (stack.size() >= 7) return 0;
        ensure_p();
        if (!is_open("p")) return 0;
        out += "<";
        out += tag;
        out += ">";
        stack.push_back(tag);
        return 1;
    }

    bool tag_has_color(const Tag& t, uint16_t* c) const {
        std::string col = attr_get(t, "color");
        std::string st = attr_get(t, "style");
        if (!col.empty()) {
            *c = color_from_attr(col);
            return true;
        }
        if (st.find("color") != std::string::npos) {
            *c = color_from_attr(st);
            return true;
        }
        return false;
    }

    void push_mark(int frames) { marks.push_back(frames); }

    void emit_text(const char* t, size_t n) {
        if (skip_depth || in_script || in_style) return;
        if (in_title) {
            std::string tmp;
            size_t i = 0;
            while (i < n) {
                if (t[i] == '&') decode_entity(t, n, i, tmp);
                else tmp.push_back(t[i++]);
            }
            while (!tmp.empty() && is_ws(tmp.front())) tmp.erase(tmp.begin());
            while (!tmp.empty() && is_ws(tmp.back())) tmp.pop_back();
            if (!tmp.empty()) doc.title = tmp;
            return;
        }
        if (n == 0) return;
        if (in_pre) {
            size_t i = 0;
            while (i < n) {
                size_t j = i;
                while (j < n && t[j] != '\n') ++j;
                if (j > i) {
                    ensure_p();
                    append_decoded_text(out, t + i, j - i, true);
                }
                if (j < n && t[j] == '\n') {
                    ensure_p();
                    out += "<br/>";
                    ++j;
                }
                i = j;
            }
            return;
        }
        size_t a = 0;
        while (a < n && is_ws(t[a])) ++a;
        if (a == n) {
            if (is_open("p")) out.push_back(' ');
            return;
        }
        ensure_p();
        if (a > 0 && !out.empty() && out.back() != '>') out.push_back(' ');
        size_t b = n;
        while (b > a && is_ws(t[b - 1])) --b;
        append_decoded_text(out, t + a, b - a, false);
        if (b < n) out.push_back(' ');
    }

    void open_tag(const Tag& t) {
        const std::string& n = t.name;

        if (n == "script" || n == "style" || n == "svg" || n == "iframe" ||
            n == "object" || n == "noscript") {
            if (n == "script") in_script = true;
            if (n == "style")  in_style = true;
            ++skip_depth;
            push_mark(0);
            return;
        }
        if (skip_depth) { push_mark(0); return; }

        if (n == "title") { in_title = true; push_mark(0); return; }

        if (n == "br") {
            ensure_p();
            out += "<br/>";
            push_mark(0);
            return;
        }
        if (n == "hr") {
            int pushed = open_p();
            uint16_t c = opt.muted_color;
            pushed += open_span(true, c, false, 0);
            out += "----------";
            close_n(pushed);
            push_mark(0);
            return;
        }
        if (n == "pre") { in_pre = true; push_mark(0); return; }

        if (n == "h1" || n == "h2" || n == "h3" || n == "h4" || n == "h5" || n == "h6") {
            int sz = opt.base_size;
            uint16_t col = opt.default_color;
            bool has_col = false;
            if (n == "h1") { sz += 3; col = 0xFFE0; has_col = true; }
            else if (n == "h2") { sz += 2; col = 0xF7BE; has_col = true; }
            else if (n == "h3") { sz += 1; col = 0xEF5D; has_col = true; }
            else sz += 1;
            if (sz > 16) sz = 16;
            int pushed = open_p();
            pushed += open_span(has_col, col, true, sz);
            push_mark(pushed);
            return;
        }

        if (n == "p" || n == "blockquote") {
            int pushed = open_p();
            uint16_t c = 0;
            if (tag_has_color(t, &c)) pushed += open_span(true, c, false, 0);
            push_mark(pushed);
            return;
        }

        if (n == "code") {
            int pushed = open_span(true, opt.code_color, false, 0);
            push_mark(pushed);
            return;
        }
        if (n == "b" || n == "strong") { push_mark(open_flag("b")); return; }
        if (n == "i" || n == "em")     { push_mark(open_flag("i")); return; }
        if (n == "u")                  { push_mark(open_flag("u")); return; }
        if (n == "s" || n == "strike" || n == "del") { push_mark(open_flag("s")); return; }

        if (n == "small") {
            int s = opt.base_size - 1;
            if (s < 1) s = 1;
            push_mark(open_span(false, 0, true, s));
            return;
        }
        if (n == "big") {
            int s = opt.base_size + 1;
            if (s > 16) s = 16;
            push_mark(open_span(false, 0, true, s));
            return;
        }

        if (n == "span" || n == "font") {
            uint16_t c = 0;
            int pushed = 0;
            if (tag_has_color(t, &c)) pushed = open_span(true, c, false, 0);
            push_mark(pushed);
            return;
        }

        if (n == "a") {
            std::string href = attr_get(t, "href");
            HtmlLink lk;
            lk.href = href;
            lk.index = (int)doc.links.size() + 1;
            doc.links.push_back(lk);
            int pushed = open_flag("u");
            pushed += open_span(true, opt.link_color, false, 0);
            push_mark(pushed);
            return;
        }

        if (n == "ul" || n == "ol") {
            if (list_depth < 8) {
                ol_here[list_depth] = (n == "ol");
                ol_counter[list_depth] = 0;
            }
            ++list_depth;
            push_mark(0);
            return;
        }
        if (n == "li") {
            int pushed = open_p();
            int idx = list_depth - 1;
            if (idx >= 0 && idx < 8 && ol_here[idx]) {
                ol_counter[idx]++;
                char buf[16];
                snprintf(buf, sizeof(buf), "%d. ", ol_counter[idx]);
                out += buf;
            } else {
                out += "* ";
            }
            push_mark(pushed);
            return;
        }

        if (n == "tr") { push_mark(open_p()); return; }
        if (n == "td" || n == "th") {
            ensure_p();
            out += " | ";
            int pushed = 0;
            if (n == "th") pushed = open_flag("b");
            push_mark(pushed);
            return;
        }
        if (n == "img") {
            std::string alt = attr_get(t, "alt");
            if (alt.empty()) alt = "img";
            int pushed = open_span(true, opt.muted_color, false, 0);
            out += "[";
            append_decoded_text(out, alt.c_str(), alt.size(), false);
            out += "]";
            close_n(pushed);
            push_mark(0);
            return;
        }

        /* html, body, div, table, and anything else: no OML tag. */
        push_mark(0);
    }

    void close_tag(const Tag& t) {
        int frames = 0;
        if (!marks.empty()) {
            frames = marks.back();
            marks.pop_back();
        }
        const std::string& n = t.name;
        if (n == "script" || n == "style" || n == "svg" || n == "iframe" ||
            n == "object" || n == "noscript") {
            if (skip_depth > 0) --skip_depth;
            if (n == "script") in_script = false;
            if (n == "style")  in_style = false;
            return;
        }
        if (skip_depth) return;
        if (n == "title") { in_title = false; return; }
        if (n == "pre") { in_pre = false; return; }
        if (n == "a" && opt.emit_link_markers && !doc.links.empty()) {
            close_n(frames);
            char buf[16];
            snprintf(buf, sizeof(buf), "[%d]", doc.links.back().index);
            out += buf;
            return;
        }
        if (n == "ul" || n == "ol") {
            if (list_depth > 0) --list_depth;
            return;
        }
        close_n(frames);
    }

    void finish() {
        close_inlines();
        while (!stack.empty() && stack.back() != "text") close_top();
        if (truncated && paras < 15) {
            open_p();
            int sp = open_span(true, 0xF800, false, 0);
            out += "[truncated]";
            close_n(sp);
            close_inlines();
            while (!stack.empty() && stack.back() != "text") close_top();
        }
        if (!stack.empty() && stack.back() == "text") {
            out += "</text>";
            stack.pop_back();
        }
    }
};

HtmlDoc html_to_mwenv(const char* html, size_t len, const HtmlConvertOptions& opt) {
    HtmlDoc doc;
    if (!html || len == 0) {
        doc.error = "empty input";
        return doc;
    }

    Conv c(opt, doc);
    doc.markup = "<text id=\"page\" wrap=\"word\">";
    c.stack.push_back("text");

    size_t i = 0;
    while (i < len) {
        if ((int)doc.markup.size() >= opt.max_output_chars) {
            c.truncated = true;
            break;
        }

        if (html[i] == '<') {
            if (i + 3 < len && html[i + 1] == '!' && html[i + 2] == '-' && html[i + 3] == '-') {
                i += 4;
                while (i + 2 < len && !(html[i] == '-' && html[i + 1] == '-' && html[i + 2] == '>'))
                    ++i;
                if (i + 2 < len) i += 3;
                continue;
            }
            if (i + 2 < len && html[i + 1] == '!') {
                while (i < len && html[i] != '>') ++i;
                if (i < len) ++i;
                continue;
            }

            Tag tag;
            size_t before = i;
            if (!parse_tag(html, len, i, tag)) {
                i = before + 1;
                c.emit_text("<", 1);
                continue;
            }
            if (tag.closing) c.close_tag(tag);
            else {
                c.open_tag(tag);
                if (tag.self_closing) c.close_tag(tag);
            }
        } else {
            size_t j = i;
            while (j < len && html[j] != '<') ++j;
            c.emit_text(html + i, j - i);
            i = j;
        }
    }

    c.finish();
    if (doc.title.empty()) doc.title = "Untitled";
    doc.ok = true;
    return doc;
}

std::string plain_to_mwenv(const char* text, size_t len) {
    std::string out = "<text wrap=\"word\"><p>";
    if (text && len) {
        size_t i = 0;
        while (i < len) {
            if (text[i] == '\n') { out += "<br/>"; ++i; continue; }
            if (text[i] == '\r') { ++i; continue; }
            size_t j = i;
            while (j < len && text[j] != '\n' && text[j] != '\r') ++j;
            append_oml_text(out, text + i, j - i, false);
            i = j;
        }
    }
    out += "</p></text>";
    return out;
}

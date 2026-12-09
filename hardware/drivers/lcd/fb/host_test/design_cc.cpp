/* Host tool: a window document -> the watch widget tree -> PPM.
   Built by desktop/designer.sh. The pixels are ui_w_draw, not a copy of it.
   Document (desktop/designer/*.wdm):

     label 8 24 120 10 fg=D69A bg=0000 accent=7BFF border=2945 "battery"
     bar 8 36 160 12 v=6 m=10 fg=D69A bg=0000 accent=7BFF border=2945
     list 8 56 120 44 v=0 m=2 fg=D69A bg=0000 accent=7BFF border=2945
       label 0 0 0 0 fg=D69A bg=0000 accent=7BFF border=2945 "Apps"
       label 0 0 0 0 fg=D69A bg=0000 accent=7BFF border=2945 "Files"

   Indent is two spaces per parent. A text node's quote is plain prose,
   or HTML when it contains '<'. Spark quotes are sample numbers.
*/
#include "os_code/applications/_deprecated/browser/html_to_mwenv.hpp"
#include "hardware/drivers/lcd/fb/fb_oml.h"
#include "hardware/drivers/lcd/fb/fb_block.h"
#include "hardware/drivers/lcd/fb/fb_core.h"
#include "hardware/drivers/lcd/fb/fb_draw.h"
#include "hardware/drivers/lcd/fb/lcd_color.h"
#include "os_code/core/window_env/ui/ui_widget.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <deque>
#include <string>
#include <vector>

int host_log_errors = 0;
int host_fail_alloc_at = 0;
int host_alloc_calls = 0;

static void die(const char* m)
{
    fprintf(stderr, "design: %s\n", m);
    exit(1);
}

static void die_line(int line, const std::string& m)
{
    fprintf(stderr, "design: line %d: %s\n", line, m.c_str());
    exit(1);
}

struct Tok {
    int quoted;
    std::string s;
};

static std::vector<Tok> lex(const std::string& in, int line)
{
    std::vector<Tok> out;
    size_t i = 0;
    while (i < in.size()) {
        while (i < in.size() && (in[i] == ' ' || in[i] == '\t')) ++i;
        if (i >= in.size() || in[i] == '#') break;
        if (in[i] == '"') {
            ++i;
            std::string s;
            while (i < in.size() && in[i] != '"') {
                if (in[i] == '\\' && i + 1 < in.size()) {
                    ++i;
                    s.push_back(in[i]);
                } else {
                    s.push_back(in[i]);
                }
                ++i;
            }
            if (i >= in.size() || in[i] != '"') die_line(line, "unclosed quote");
            ++i;
            out.push_back({1, s});
            continue;
        }
        size_t j = i;
        while (j < in.size() && in[j] != ' ' && in[j] != '\t' && in[j] != '"') ++j;
        out.push_back({0, in.substr(i, j - i)});
        i = j;
    }
    return out;
}

static int is_int_tok(const std::string& s)
{
    if (s.empty()) return 0;
    size_t i = (s[0] == '-' || s[0] == '+') ? 1 : 0;
    if (i >= s.size()) return 0;
    for (; i < s.size(); ++i)
        if (s[i] < '0' || s[i] > '9') return 0;
    return 1;
}

static int hex4(const std::string& s, uint16_t* out)
{
    if (s.size() != 4) return 0;
    unsigned v = 0;
    for (char c : s) {
        v <<= 4;
        if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
        else return 0;
    }
    *out = (uint16_t)v;
    return 1;
}

static ui_wtype_t kind_of(const std::string& s)
{
    if (s == "box") return UI_W_BOX;
    if (s == "label") return UI_W_LABEL;
    if (s == "bar") return UI_W_BAR;
    if (s == "button") return UI_W_BUTTON;
    if (s == "arc") return UI_W_ARC;
    if (s == "spark") return UI_W_SPARK;
    if (s == "title") return UI_W_TITLE;
    if (s == "list") return UI_W_LIST;
    if (s == "text") return UI_W_TEXT;
    return UI_W_NONE;
}

static uint16_t host_px(uint16_t stored)
{
    return lcd_byteswap ? (uint16_t)__builtin_bswap16(stored) : stored;
}

static int write_ppm(const char* path, int scale)
{
    FILE* f = fopen(path, "wb");
    if (!f) return -1;
    int w = SCREEN_W * scale;
    int h = SCREEN_H * scale;
    if (fprintf(f, "P6\n%d %d\n255\n", w, h) < 0) { fclose(f); return -1; }
    std::vector<uint8_t> row((size_t)w * 3);
    for (int y = 0; y < SCREEN_H; ++y) {
        for (int x = 0; x < SCREEN_W; ++x) {
            uint16_t c = host_px(framebuffer[(size_t)y * SCREEN_W + x]);
            uint8_t r = (uint8_t)(((c >> 11) & 31) * 255 / 31);
            uint8_t g = (uint8_t)(((c >> 5) & 63) * 255 / 63);
            uint8_t b = (uint8_t)((c & 31) * 255 / 31);
            for (int s = 0; s < scale; ++s) {
                uint8_t* p = row.data() + (x * scale + s) * 3;
                p[0] = r; p[1] = g; p[2] = b;
            }
        }
        for (int s = 0; s < scale; ++s)
            if (fwrite(row.data(), 1, row.size(), f) != row.size()) { fclose(f); return -1; }
    }
    fclose(f);
    return 0;
}

static void set_text_block(ui_widget_t* w, const std::string& text, int line)
{
    std::string src;
    if (text.find('<') != std::string::npos) {
        HtmlDoc doc = html_to_mwenv(text.c_str(), text.size());
        if (!doc.ok) die_line(line, doc.error.empty() ? "html convert failed" : doc.error);
        src = std::move(doc.markup);
    } else {
        src = plain_to_mwenv(text.c_str(), text.size());
    }
    uint8_t* block = (uint8_t*)malloc(FB_BLOCK_MAX_BYTES);
    if (!block) die("out of memory");
    fb_oml_para_t paras[FB_OML_MAX_PARAS];
    int np = 0, el = 0, ec = 0;
    size_t n = 0;
    esp_err_t e = fb_oml_parse(src.c_str(), src.size(), nullptr,
                               block, FB_BLOCK_MAX_BYTES, &n,
                               paras, FB_OML_MAX_PARAS, &np,
                               nullptr, 0, nullptr,
                               nullptr, &el, &ec);
    if (e != ESP_OK) {
        fprintf(stderr, "design: line %d: oml %s at %d:%d\n", line, esp_err_to_name(e), el, ec);
        exit(1);
    }
    if (!w->node) w->node = text_node_create();
    if (!w->node) die("text node");
    const uint8_t* b = np >= 1 ? block + paras[0].off : block;
    size_t len = np >= 1 ? paras[0].len : n;
    if (text_node_set_blob(w->node, b, len) != ESP_OK) die_line(line, "text block rejected");
    if (np > 1) fprintf(stderr, "design: line %d: text widget kept the first paragraph of %d\n", line, np);
    free(block);
}

int main(int argc, char** argv)
{
    const char* in_path = nullptr;
    const char* out_path = nullptr;
    int scale = 1;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "-i") == 0 && i + 1 < argc) in_path = argv[++i];
        else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) out_path = argv[++i];
        else if (strcmp(argv[i], "-s") == 0 && i + 1 < argc) scale = atoi(argv[++i]);
        else die("usage: design -i FILE.wdm -o FILE.ppm [-s SCALE]");
    }
    if (!in_path || !out_path) die("usage: design -i FILE.wdm -o FILE.ppm [-s SCALE]");
    if (scale < 1 || scale > 8) die("scale is 1..8");

    FILE* f = fopen(in_path, "rb");
    if (!f) die("cannot read input");
    std::string doc;
    char tmp[1024];
    size_t got;
    while ((got = fread(tmp, 1, sizeof tmp, f)) > 0) doc.append(tmp, got);
    fclose(f);

    if (framebuffer_alloc() != ESP_OK) die("framebuffer");
    ui_widget_t* root = ui_w_box(nullptr, SCREEN_W, SCREEN_H);
    if (!root) die("root");

    std::deque<std::string> pool;
    std::deque<std::vector<int16_t>> series;
    std::vector<ui_widget_t*> stack(1, root);

    int lineno = 0;
    size_t pos = 0;
    while (pos < doc.size()) {
        size_t nl = doc.find('\n', pos);
        if (nl == std::string::npos) nl = doc.size();
        std::string line = doc.substr(pos, nl - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        pos = nl + (nl < doc.size() ? 1 : 0);
        ++lineno;

        int depth = 0;
        while (depth < (int)line.size() && line[depth] == ' ') ++depth;
        if (depth == (int)line.size() || line[depth] == '#') continue;
        if (depth % 2) die_line(lineno, "indent is two spaces");
        depth /= 2;
        if (depth < 0 || depth >= (int)stack.size()) die_line(lineno, "indent has no parent");

        std::vector<Tok> tok = lex(line.substr((size_t)depth * 2), lineno);
        if (tok.empty()) continue;
        if (tok[0].quoted) die_line(lineno, "line starts with a string");
        ui_wtype_t kind = kind_of(tok[0].s);
        if (kind == UI_W_NONE) die_line(lineno, "unknown widget " + tok[0].s);

        int num[4] = {0, 0, 0, 0};
        int ni = 0;
        int value = 0, maxv = 1, font = 8, focus = 0;
        int have_text = 0;
        std::string text;
        uint16_t fg = 0, bg = 0, accent = 0, border = 0;
        int have_fg = 0, have_bg = 0, have_accent = 0, have_border = 0;
        for (size_t t = 1; t < tok.size(); ++t) {
            const Tok& k = tok[t];
            if (k.quoted) {
                if (have_text) die_line(lineno, "two strings");
                text = k.s;
                have_text = 1;
                continue;
            }
            if (k.s == "focus") { focus = 1; continue; }
            auto eq = k.s.find('=');
            if (eq != std::string::npos) {
                std::string key = k.s.substr(0, eq);
                std::string val = k.s.substr(eq + 1);
                uint16_t col = 0;
                if (key == "v" || key == "m" || key == "font") {
                    if (!is_int_tok(val)) die_line(lineno, "bad number");
                    int n = atoi(val.c_str());
                    if (key == "v") value = n;
                    else if (key == "m") maxv = n;
                    else font = n;
                } else if (key == "fg" || key == "bg" || key == "accent" || key == "border") {
                    if (!hex4(val, &col)) die_line(lineno, "color is 4 hex digits");
                    if (key == "fg") { fg = col; have_fg = 1; }
                    else if (key == "bg") { bg = col; have_bg = 1; }
                    else if (key == "accent") { accent = col; have_accent = 1; }
                    else { border = col; have_border = 1; }
                } else die_line(lineno, "unknown field " + key);
                continue;
            }
            if (!is_int_tok(k.s) || ni >= 4) die_line(lineno, "expected x y w h");
            num[ni++] = atoi(k.s.c_str());
        }
        if (ni < 4) die_line(lineno, "need x y w h");

        ui_widget_t* parent = stack[(size_t)depth];
        ui_widget_t* w = ui_w_create(kind, parent);
        if (!w) die("out of memory");
        w->x = (int16_t)num[0];
        w->y = (int16_t)num[1];
        w->w = (int16_t)num[2];
        w->h = (int16_t)num[3];
        w->value = value;
        w->maxv = maxv > 0 ? maxv : 1;
        w->focused = focus;
        if (font >= 12) w->font = UI_FONT_16;
        else w->font = UI_FONT_8;
        if (have_fg) w->style.fg = fg;
        if (have_bg) w->style.bg = bg;
        if (have_accent) w->style.accent = accent;
        if (have_border) w->style.border = border;
        if (parent->type == UI_W_LIST && kind == UI_W_LABEL) w->visible = false;

        if (have_text && (kind == UI_W_LABEL || kind == UI_W_BUTTON || kind == UI_W_TITLE)) {
            pool.push_back(text);
            w->text = pool.back().c_str();
        } else if (kind == UI_W_TEXT && have_text) {
            set_text_block(w, text, lineno);
        } else if (kind == UI_W_SPARK && have_text) {
            std::vector<int16_t> samples;
            size_t i = 0;
            while (i < text.size()) {
                while (i < text.size() && text[i] == ' ') ++i;
                if (i >= text.size()) break;
                char* end = nullptr;
                long v = strtol(text.c_str() + i, &end, 10);
                if (end == text.c_str() + i) die_line(lineno, "spark samples are numbers");
                samples.push_back((int16_t)v);
                i = (size_t)(end - text.c_str());
            }
            if (samples.size() < 2) die_line(lineno, "spark needs two samples");
            series.push_back(std::move(samples));
            w->samples = series.back().data();
            w->sample_n = (int16_t)series.back().size();
        }

        stack.resize((size_t)depth + 1);
        stack.push_back(w);
    }

    fb_clear(root->style.bg);
    ui_w_draw(root, 0, 0);
    if (write_ppm(out_path, scale) != 0) die("cannot write ppm");
    return 0;
}

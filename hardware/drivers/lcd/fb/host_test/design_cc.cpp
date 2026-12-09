/* Host tool: a window document -> the watch widget tree -> PPM.
   Built by desktop/designer.sh. The pixels are ui_w_draw, not a copy of it.
   Document (desktop/designer/*.wdm):

   screen 240 280 bg=0000
   window 0 0 240 160 bg=0000 border=2945 "Status"
     button 8 80 72 22 onclick="close this" "OK"

   Several windows are drawn, later ones on top. A button's onclick is a
   note for the editor; it is not a firmware callback. screen and window
   sizes are pixels. The host canvas is 640x640; a larger screen is rejected.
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
    if (s == "slider") return UI_W_SLIDER;
    if (s == "button") return UI_W_BUTTON;
    if (s == "arc") return UI_W_ARC;
    if (s == "spark") return UI_W_SPARK;
    if (s == "title") return UI_W_TITLE;
    if (s == "list") return UI_W_LIST;
    if (s == "text") return UI_W_TEXT;
    if (s == "field") return UI_W_FIELD;
    return UI_W_NONE;
}

static uint16_t host_px(uint16_t stored)
{
    return lcd_byteswap ? (uint16_t)__builtin_bswap16(stored) : stored;
}

static int write_ppm(const char* path, int sw, int sh, int scale)
{
    FILE* f = fopen(path, "wb");
    if (!f) return -1;
    int w = sw * scale;
    int h = sh * scale;
    if (fprintf(f, "P6\n%d %d\n255\n", w, h) < 0) { fclose(f); return -1; }
    std::vector<uint8_t> row((size_t)w * 3);
    for (int y = 0; y < sh; ++y) {
        for (int x = 0; x < sw; ++x) {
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

    struct Frame {
        int x, y, w, h;
        uint16_t bg, border;
        int have_bg, have_border;
        ui_widget_t* root;
        std::vector<ui_widget_t*> stack;
    };
    std::vector<Frame> frames;
    int sw = 240, sh = 280;
    uint16_t screen_bg = 0x0000;
    int explicit_windows = 0;

    std::deque<std::string> pool;
    std::deque<std::vector<int16_t>> series;

    auto new_frame = [&](int x, int y, int w, int h) -> Frame& {
        Frame fr;
        fr.x = x; fr.y = y; fr.w = w; fr.h = h;
        fr.bg = 0; fr.border = 0x2945;
        fr.have_bg = 0; fr.have_border = 0;
        fr.root = ui_w_box(nullptr, w, h);
        if (!fr.root) die("out of memory");
        fr.stack.push_back(fr.root);
        frames.push_back(std::move(fr));
        return frames.back();
    };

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

        std::vector<Tok> tok = lex(line.substr((size_t)depth * 2), lineno);
        if (tok.empty()) continue;
        if (tok[0].quoted) die_line(lineno, "line starts with a string");

        if (tok[0].s == "screen" || tok[0].s == "window") {
            if (depth != 0) die_line(lineno, tok[0].s + " is not indented");
            int num[4] = {0, 0, 0, 0};
            int ni = 0;
            std::string title;
            uint16_t bg = 0, border = 0x2945;
            int have_bg = 0, have_border = 0;
            for (size_t t = 1; t < tok.size(); ++t) {
                const Tok& k = tok[t];
                if (k.quoted) { title = k.s; continue; }
                auto eq = k.s.find('=');
                if (eq != std::string::npos) {
                    std::string key = k.s.substr(0, eq);
                    std::string val = k.s.substr(eq + 1);
                    uint16_t col = 0;
                    if (key == "bg" || key == "border") {
                        if (!hex4(val, &col)) die_line(lineno, "color is 4 hex digits");
                        if (key == "bg") { bg = col; have_bg = 1; }
                        else { border = col; have_border = 1; }
                    } else die_line(lineno, "unknown field " + key);
                    continue;
                }
                if (!is_int_tok(k.s) || ni >= 4) die_line(lineno, "expected numbers");
                num[ni++] = atoi(k.s.c_str());
            }
            if (tok[0].s == "screen") {
                if (ni < 2) die_line(lineno, "screen needs width and height");
                if (num[0] < 1 || num[1] < 1 || num[0] > SCREEN_W || num[1] > SCREEN_H) {
                    fprintf(stderr, "design: line %d: screen is %d..%d by %d..%d\n",
                            lineno, 1, SCREEN_W, 1, SCREEN_H);
                    exit(1);
                }
                sw = num[0];
                sh = num[1];
                if (have_bg) screen_bg = bg;
                continue;
            }
            if (ni < 4) die_line(lineno, "window needs x y w h");
            if (!frames.empty() && !explicit_windows) die_line(lineno, "window mixed with a bare widget");
            explicit_windows = 1;
            Frame& fr = new_frame(num[0], num[1], num[2], num[3]);
            if (have_bg) { fr.bg = bg; fr.have_bg = 1; }
            if (have_border) { fr.border = border; fr.have_border = 1; }
            (void)title;
            continue;
        }

        ui_wtype_t kind = kind_of(tok[0].s);
        if (kind == UI_W_NONE) die_line(lineno, "unknown widget " + tok[0].s);

        if (frames.empty()) new_frame(0, 0, sw, sh);
        Frame& fr = frames.back();
        int slot = explicit_windows ? depth - 1 : depth;
        if (explicit_windows && depth < 1) die_line(lineno, "widget must be inside a window");
        if (slot < 0 || slot >= (int)fr.stack.size()) die_line(lineno, "indent has no parent");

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
                if (key == "onclick") {
                    if (val.empty()) {
                        if (t + 1 < tok.size() && tok[t + 1].quoted) ++t;
                    }
                    continue;
                }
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

        ui_widget_t* parent = fr.stack[(size_t)slot];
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
        } else if (kind == UI_W_FIELD && w->text) {
            strncpy((char*)w->text, text.c_str(), 31);
            ((char*)w->text)[31] = 0;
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

        fr.stack.resize((size_t)slot + 1);
        fr.stack.push_back(w);
    }

    fb_clip_t screen_clip = {};
    screen_clip.x0 = 0;
    screen_clip.y0 = 0;
    screen_clip.x1 = (int16_t)(sw - 1);
    screen_clip.y1 = (int16_t)(sh - 1);
    fb_clip_set(&screen_clip);
    fb_clear(screen_bg);
    for (Frame& fr : frames) {
        int x0 = fr.x < 0 ? 0 : fr.x;
        int y0 = fr.y < 0 ? 0 : fr.y;
        int x1 = fr.x + fr.w - 1;
        int y1 = fr.y + fr.h - 1;
        if (x1 > sw - 1) x1 = sw - 1;
        if (y1 > sh - 1) y1 = sh - 1;
        if (x0 > x1 || y0 > y1) continue;
        fb_clip_t wc = {};
        wc.x0 = (int16_t)x0;
        wc.y0 = (int16_t)y0;
        wc.x1 = (int16_t)x1;
        wc.y1 = (int16_t)y1;
        fb_clip_set(&wc);
        fb_rect(true, 1, fr.x, fr.y, fr.w, fr.h,
                fr.have_bg ? fr.bg : screen_bg,
                fr.have_border ? fr.border : (uint16_t)0x2945);
        ui_w_draw(fr.root, fr.x, fr.y);
    }
    if (write_ppm(out_path, sw, sh, scale) != 0) die("cannot write ppm");
    return 0;
}

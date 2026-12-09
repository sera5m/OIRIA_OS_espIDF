/* Host tool: draw an HTML or OML page with the watch text node.
   Built by desktop/preview.sh. The pixels are text_node_draw into the
   240x280 framebuffer, then a scaled PPM. Not a second layout. */
#include "os_code/applications/_deprecated/browser/html_to_mwenv.hpp"
#include "hardware/drivers/lcd/fb/fb_oml.h"
#include "hardware/drivers/lcd/fb/fb_block.h"
#include "hardware/drivers/lcd/fb/fb_core.h"
#include "hardware/drivers/lcd/fb/fb_draw.h"
#include "hardware/drivers/lcd/fb/lcd_color.h"
#include "os_code/core/window_env/text_node.h"
#include "os_code/core/window_env/ui/ui_style.h"
#include "os_code/core/window_env/ui/ui_font.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

int host_log_errors = 0;
int host_fail_alloc_at = 0;
int host_alloc_calls = 0;

static void die(const char* m)
{
    fprintf(stderr, "preview: %s\n", m);
    exit(1);
}

static char* read_all(FILE* f, size_t* n)
{
    if (!f) die("cannot read input");
    char* b = nullptr;
    size_t cap = 0, len = 0;
    char tmp[4096];
    size_t got;
    while ((got = fread(tmp, 1, sizeof tmp, f)) > 0) {
        if (len + got > 1024 * 1024) die("input size");
        if (len + got + 1 > cap) {
            size_t ncap = cap ? cap * 2 : 8192;
            while (ncap < len + got + 1) ncap *= 2;
            char* nb = (char*)realloc(b, ncap);
            if (!nb) die("out of memory");
            b = nb;
            cap = ncap;
        }
        memcpy(b + len, tmp, got);
        len += got;
    }
    if (ferror(f)) die("read");
    if (!b) {
        b = (char*)malloc(1);
        if (!b) die("out of memory");
    }
    b[len] = 0;
    *n = len;
    return b;
}

static int ends_with(const char* s, const char* suf)
{
    size_t n = strlen(s), m = strlen(suf);
    if (n < m) return 0;
    for (size_t i = 0; i < m; ++i) {
        char a = (char)tolower((unsigned char)s[n - m + i]);
        char b = (char)tolower((unsigned char)suf[i]);
        if (a != b) return 0;
    }
    return 1;
}

static int looks_oml(const char* s, size_t n)
{
    size_t i = 0;
    while (i < n && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t')) ++i;
    return i + 5 <= n && memcmp(s + i, "<text", 5) == 0;
}

static uint16_t host_px(uint16_t stored)
{
    return lcd_byteswap ? __builtin_bswap16(stored) : stored;
}

static void rgb_of(uint16_t stored, uint8_t* r, uint8_t* g, uint8_t* b)
{
    uint16_t c = host_px(stored);
    *r = (uint8_t)(((c >> 11) & 31) * 255 / 31);
    *g = (uint8_t)(((c >> 5) & 63) * 255 / 63);
    *b = (uint8_t)((c & 31) * 255 / 31);
}

static int row_has_ink(int y, int x0, int x1, uint16_t bg)
{
    for (int x = x0; x <= x1; ++x)
        if (framebuffer[(size_t)y * SCREEN_W + x] != bg) return 1;
    return 0;
}

static int write_ppm(const char* path, int scale)
{
    if (scale < 1) scale = 1;
    if (scale > 8) scale = 8;
    FILE* f = fopen(path, "wb");
    if (!f) return -1;
    int w = SCREEN_W * scale;
    int h = SCREEN_H * scale;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    uint8_t* row = (uint8_t*)malloc((size_t)w * 3);
    if (!row) { fclose(f); return -1; }
    for (int y = 0; y < SCREEN_H; ++y) {
        for (int x = 0; x < SCREEN_W; ++x) {
            uint8_t r, g, b;
            rgb_of(framebuffer[(size_t)y * SCREEN_W + x], &r, &g, &b);
            for (int s = 0; s < scale; ++s) {
                uint8_t* p = row + (x * scale + s) * 3;
                p[0] = r; p[1] = g; p[2] = b;
            }
        }
        for (int s = 0; s < scale; ++s)
            if (fwrite(row, 1, (size_t)w * 3, f) != (size_t)w * 3) {
                free(row);
                fclose(f);
                return -1;
            }
    }
    free(row);
    fclose(f);
    return 0;
}

int main(int argc, char** argv)
{
    const char* in_path = nullptr;
    const char* out_path = "preview.ppm";
    int scale = 3;
    int force = 0; /* 1 html, 2 oml */
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "-i") == 0 && i + 1 < argc) in_path = argv[++i];
        else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) out_path = argv[++i];
        else if (strcmp(argv[i], "-s") == 0 && i + 1 < argc) scale = atoi(argv[++i]);
        else if (strcmp(argv[i], "-t") == 0 && i + 1 < argc) {
            ++i;
            if (strcmp(argv[i], "html") == 0) force = 1;
            else if (strcmp(argv[i], "oml") == 0) force = 2;
            else die("usage: preview.sh -i FILE [-o FILE.ppm] [-s SCALE] [-t html|oml]");
        } else die("usage: preview.sh -i FILE [-o FILE.ppm] [-s SCALE] [-t html|oml]");
    }
    if (!in_path) die("usage: preview.sh -i FILE [-o FILE.ppm] [-s SCALE] [-t html|oml]");
    if (scale < 1 || scale > 8) die("scale is 1..8");

    size_t slen = 0;
    FILE* inf = fopen(in_path, "rb");
    char* src = read_all(inf, &slen);
    if (inf) fclose(inf);

    int as_oml = force == 2 || (force == 0 && (ends_with(in_path, ".oml") || looks_oml(src, slen)));
    std::string oml;
    std::string title;
    if (!as_oml) {
        HtmlDoc doc = html_to_mwenv(src, slen);
        free(src);
        if (!doc.ok) die(doc.error.empty() ? "convert failed" : doc.error.c_str());
        oml = std::move(doc.markup);
        title = doc.title;
        fprintf(stderr, "preview: html title %s, %d link(s)\n",
                title.c_str(), (int)doc.links.size());
    } else {
        oml.assign(src, slen);
        free(src);
        title = in_path;
    }

    uint8_t* block = (uint8_t*)malloc(FB_BLOCK_MAX_BYTES);
    if (!block) die("out of memory");
    fb_oml_para_t paras[FB_OML_MAX_PARAS];
    fb_oml_doc_t doc;
    memset(&doc, 0, sizeof doc);
    int np = 0, line = 0, col = 0;
    size_t n = 0;
    esp_err_t e = fb_oml_parse(oml.c_str(), oml.size(), nullptr,
                               block, FB_BLOCK_MAX_BYTES, &n,
                               paras, FB_OML_MAX_PARAS, &np,
                               nullptr, 0, nullptr,
                               &doc, &line, &col);
    if (e != ESP_OK) {
        fprintf(stderr, "preview: oml %s at %d:%d\n", esp_err_to_name(e), line, col);
        return 1;
    }

    if (framebuffer_alloc() != ESP_OK) die("framebuffer");
    ui_style_t style = ui_style_dark();
    fb_clear(style.bg);
    fb_rect(false, 1, 0, 0, SCREEN_W, SCREEN_H, style.border, style.border);

    fontdata font = ui_font(UI_FONT_8);
    int line_h = fb_font_line_h(font);
    if (line_h < 1) line_h = 8;
    const int pad = style.pad > 0 ? style.pad : 2;
    int x = pad;
    int y = pad;
    int box_w = SCREEN_W - pad * 2;
    int bottom = SCREEN_H - pad;
    uint16_t bg_fb = lcd_color(style.bg);
    if (box_w < 8) die("panel too narrow");

    for (int i = 0; i < np; ++i) {
        if (y >= bottom - line_h) {
            fprintf(stderr, "preview: stopped at paragraph %d, panel is full\n", i);
            break;
        }
        text_node_t* node = text_node_create();
        if (!node) die("text node");
        if (text_node_set_blob(node, block + paras[i].off, paras[i].len) != ESP_OK)
            die("block");
        text_node_set_wrap(node, doc.wrap);
        int h = bottom - y;
        text_node_draw(node, x, y, box_w, h, font, &style, paras[i].align);
        text_node_free(node);

        int y1 = y - 1;
        int x0 = pad;
        int x1 = SCREEN_W - pad - 1;
        for (int yy = y; yy < SCREEN_H - 1; ++yy)
            if (row_has_ink(yy, x0, x1, bg_fb)) y1 = yy;
        int next = y1 + 1;
        if (next <= y) next = y + line_h;
        if (style.para_below_half) next += line_h / 2;
        else next += style.para_below;
        y = next;
    }
    free(block);

    if (write_ppm(out_path, scale) != 0) die("cannot write ppm");
    fprintf(stderr, "preview: %s  %dx%d panel, scale %d, %d paragraph(s)\n",
            out_path, SCREEN_W, SCREEN_H, scale, np);
    return 0;
}

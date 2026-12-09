/* Host tool: HTML -> OML. Built by desktop/html.sh.
   Same converter the firmware calls (html_to_mwenv). The output is checked
   with fb_oml_parse before it is written, so a page that will not load on
   the watch is rejected here. */
#include "os_code/applications/_deprecated/browser/html_to_mwenv.hpp"
#include "hardware/drivers/lcd/fb/fb_oml.h"
#include "hardware/drivers/lcd/fb/fb_block.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int host_log_errors = 0;

static void die(const char* m)
{
    fprintf(stderr, "html: %s\n", m);
    exit(1);
}

static char* read_all(FILE* f, size_t* n)
{
    if (!f) die("cannot read input");
    char* b = nullptr;
    size_t cap = 0;
    size_t len = 0;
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

int main(int argc, char** argv)
{
    const char* in_path = nullptr;
    const char* out_path = nullptr;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "-i") == 0 && i + 1 < argc) in_path = argv[++i];
        else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) out_path = argv[++i];
        else die("usage: html.sh [-i FILE.html] [-o FILE.oml]");
    }

    size_t slen = 0;
    char* src;
    if (in_path) {
        FILE* f = fopen(in_path, "rb");
        src = read_all(f, &slen);
        if (f) fclose(f);
    } else {
        src = read_all(stdin, &slen);
    }

    HtmlDoc doc = html_to_mwenv(src, slen);
    free(src);
    if (!doc.ok) die(doc.error.empty() ? "convert failed" : doc.error.c_str());

    uint8_t* block = (uint8_t*)malloc(FB_BLOCK_MAX_BYTES);
    if (!block) die("out of memory");
    size_t n = 0;
    int line = 0, col = 0, np = 0;
    fb_oml_para_t paras[FB_OML_MAX_PARAS];
    esp_err_t e = fb_oml_parse(doc.markup.c_str(), doc.markup.size(), nullptr,
                               block, FB_BLOCK_MAX_BYTES, &n,
                               paras, FB_OML_MAX_PARAS, &np,
                               nullptr, 0, nullptr,
                               nullptr, &line, &col);
    free(block);
    if (e != ESP_OK) {
        fprintf(stderr, "html: oml %s at %d:%d\n", esp_err_to_name(e), line, col);
        return 1;
    }

    fprintf(stderr, "html: title %s, %d link(s), %d paragraph(s)\n",
            doc.title.c_str(), (int)doc.links.size(), np);
    for (const HtmlLink& lk : doc.links)
        fprintf(stderr, "html: link %d %s\n", lk.index, lk.href.c_str());

    FILE* out = stdout;
    if (out_path) {
        out = fopen(out_path, "wb");
        if (!out) die("cannot write output");
    }
    if (fwrite(doc.markup.data(), 1, doc.markup.size(), out) != doc.markup.size())
        die("write");
    if (doc.markup.empty() || doc.markup.back() != '\n') fputc('\n', out);
    if (out_path) fclose(out);
    return 0;
}

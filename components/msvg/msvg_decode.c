#include "msvg.h"
#include <stdio.h>
#include <stdlib.h>

bool msvg_decode_file(const char* path, uint16_t* fb, int fb_w, int fb_h)
{
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t* buf = malloc(n);
    if (!buf) { fclose(f); return false; }
    fread(buf, 1, n, f);
    fclose(f);
    msvg_doc_t doc;
    int ok = msvg_load(buf, n, &doc);
    free(buf);
    if (ok != 0) return false;
    msvg_raster(&doc, fb, fb_w, fb_h);
    msvg_free(&doc);
    return true;
}

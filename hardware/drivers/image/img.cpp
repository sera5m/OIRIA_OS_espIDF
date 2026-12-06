#include "img.h"
#include "hardware/drivers/sd_card/d_sdc.h"
#include "JPEGDEC.h"
#include "PNGdec.h"
#include "AnimatedGIF.h"
#include "esp_log.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <math.h>

// Header-only decoders
#define SIMPLEWEBP_IMPLEMENTATION
#include "simplewebp.h"

#define NANOSVG_IMPLEMENTATION
#include "nanosvg.h"
#define NANOSVGRAST_IMPLEMENTATION
#include "nanosvgrast.h"

/*
 * Scale is nearest neighbor. One sample per dest pixel.
 * No intermediate full-size buffer for BMP and TGA.
 * JPEG uses jpegdec's own half/quarter/eighth, then the same scale.
 * WebP / SVG / HDR decode to temp then nearest-neighbor scale.
 */
static const char* TAG = "img";

static uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static void scale_rgba_to_565(const uint8_t* src, int sw, int sh, uint16_t* dest, int dw, int dh) {
    for (int dy = 0; dy < dh; ++dy) {
        int sy = (dy * sh) / dh;
        const uint8_t* row = src + sy * sw * 4;
        for (int dx = 0; dx < dw; ++dx) {
            int sx = (dx * sw) / dw;
            const uint8_t* p = row + sx * 4;
            dest[dy * dw + dx] = rgb565(p[0], p[1], p[2]);
        }
    }
}

static bool load_bmp(FILE* f, uint16_t* dest, int dw, int dh) {
    uint8_t hdr[54];
    if (fread(hdr, 1, 54, f) != 54) return false;
    if (hdr[0] != 'B' || hdr[1] != 'M') return false;
    int w = hdr[18] | (hdr[19] << 8) | (hdr[20] << 16) | (hdr[21] << 24);
    int h = hdr[22] | (hdr[23] << 8) | (hdr[24] << 16) | (hdr[25] << 24);
    int bpp = hdr[28] | (hdr[29] << 8);
    int off = hdr[10] | (hdr[11] << 8) | (hdr[12] << 16) | (hdr[13] << 24);
    if (w <= 0 || h == 0 || (bpp != 24 && bpp != 32)) return false;
    int bottom_up = h > 0;
    if (h < 0) h = -h;
    int row = ((w * (bpp / 8)) + 3) & ~3;
    uint8_t* line = (uint8_t*)malloc(row);
    if (!line) return false;
    for (int dy = 0; dy < dh; ++dy) {
        int sy = (dy * h) / dh;
        int src_row = bottom_up ? (h - 1 - sy) : sy;
        fseek(f, off + src_row * row, SEEK_SET);
        if (fread(line, 1, row, f) != (size_t)row) { free(line); return false; }
        for (int dx = 0; dx < dw; ++dx) {
            int sx = (dx * w) / dw;
            uint8_t* p = line + sx * (bpp / 8);
            dest[dy * dw + dx] = rgb565(p[2], p[1], p[0]);
        }
    }
    free(line);
    return true;
}

static bool load_tga(FILE* f, uint16_t* dest, int dw, int dh) {
    uint8_t hdr[18];
    if (fread(hdr, 1, 18, f) != 18) return false;
    if (hdr[2] != 2) return false;
    int w = hdr[12] | (hdr[13] << 8);
    int h = hdr[14] | (hdr[15] << 8);
    int bpp = hdr[16];
    if (w <= 0 || h <= 0 || (bpp != 24 && bpp != 32)) return false;
    int px = bpp / 8;
    uint8_t* row = (uint8_t*)malloc(w * px);
    if (!row) return false;
    for (int dy = 0; dy < dh; ++dy) {
        int sy = (dy * h) / dh;
        fseek(f, 18 + sy * w * px, SEEK_SET);
        if (fread(row, 1, w * px, f) != (size_t)(w * px)) { free(row); return false; }
        for (int dx = 0; dx < dw; ++dx) {
            int sx = (dx * w) / dw;
            uint8_t* p = row + sx * px;
            dest[dy * dw + dx] = rgb565(p[2], p[1], p[0]);
        }
    }
    free(row);
    return true;
}

struct JpegSink { uint16_t* dest; int dw, dh, sw, sh; };

static int jpeg_draw(JPEGDRAW* d) {
    JpegSink* s = (JpegSink*)d->pUser;
    if (!s) return 0;
    for (int row = 0; row < d->iHeight; ++row) {
        int dy = ((d->y + row) * s->dh) / s->sh;
        if (dy < 0 || dy >= s->dh) continue;
        for (int col = 0; col < d->iWidth; ++col) {
            int dx = ((d->x + col) * s->dw) / s->sw;
            if (dx < 0 || dx >= s->dw) continue;
            s->dest[dy * s->dw + dx] = d->pPixels[row * d->iWidth + col];
        }
    }
    return 1;
}

static bool load_jpeg(const char* path, uint16_t* dest, int dw, int dh) {
    static JPEGDEC jpeg;
    if (!jpeg.open((char*)path, jpeg_draw)) return false;
    JpegSink sink = { dest, dw, dh, jpeg.getWidth(), jpeg.getHeight() };
    jpeg.setUserPointer(&sink);
    jpeg.setPixelType(RGB565_LITTLE_ENDIAN);
    int opt = 0;
    if (sink.sw > dw * 4 || sink.sh > dh * 4) opt = JPEG_SCALE_EIGHTH;
    else if (sink.sw > dw * 2 || sink.sh > dh * 2) opt = JPEG_SCALE_QUARTER;
    else if (sink.sw > dw || sink.sh > dh) opt = JPEG_SCALE_HALF;
    if (opt) { sink.sw >>= (opt == JPEG_SCALE_HALF ? 1 : opt == JPEG_SCALE_QUARTER ? 2 : 3);
               sink.sh >>= (opt == JPEG_SCALE_HALF ? 1 : opt == JPEG_SCALE_QUARTER ? 2 : 3); }
    bool ok = jpeg.decode(0, 0, opt) != 0;
    jpeg.close();
    return ok;
}

struct PngSink { uint16_t* dest; int dw, dh, sw, sh; };
static int png_draw(PNGDRAW* d) {
    PngSink* s = (PngSink*)d->pUser;
    int dy = (d->y * s->dh) / s->sh;
    if (dy < 0 || dy >= s->dh) return 1;
    for (int x = 0; x < d->iWidth; ++x) {
        int dx = (x * s->dw) / s->sw;
        if (dx < 0 || dx >= s->dw) continue;
        uint16_t c = d->pFastPalette ? d->pFastPalette[d->pPixels[x]] : 0;
        s->dest[dy * s->dw + dx] = c;
    }
    return 1;
}
static bool load_png(const char* path, uint16_t* dest, int dw, int dh) {
    static PNG png;
    if (png.open(path, png_draw) != PNG_SUCCESS) return false;
    PngSink s = { dest, dw, dh, png.getWidth(), png.getHeight() };
    bool ok = png.decode(&s, 0) == PNG_SUCCESS;
    png.close();
    return ok;
}

struct GifSink { uint16_t* dest; int dw, dh, sw, sh; };
static void gif_draw(GIFDRAW* d) {
    GifSink* s = (GifSink*)d->pUser;
    int dy = ((d->iY + d->y) * s->dh) / s->sh;
    if (dy < 0 || dy >= s->dh) return;
    for (int x = 0; x < d->iWidth; ++x) {
        if (d->ucHasTransparency && d->pPixels[x] == d->ucTransparent) continue;
        int dx = ((d->iX + x) * s->dw) / s->sw;
        if (dx < 0 || dx >= s->dw) continue;
        s->dest[dy * s->dw + dx] = d->pPalette[d->pPixels[x]];
    }
}
static bool load_gif(const char* path, uint16_t* dest, int dw, int dh) {
    static GIFIMAGE gif;
    if (!GIF_openFile(&gif, path, gif_draw)) return false;
    GifSink s = { dest, dw, dh, gif.iWidth, gif.iHeight };
    int delay = 0;
    GIF_playFrame(&gif, &delay, &s);
    gif.close();
    return true;
}

static bool load_webp(const char* path, uint16_t* dest, int dw, int dh) {
    simplewebp* swebp = nullptr;
    if (simplewebp_load_from_filename(path, nullptr, &swebp) != 0) return false;
    size_t sw = 0, sh = 0;
    simplewebp_get_dimensions(swebp, &sw, &sh);
    if (sw == 0 || sh == 0) { simplewebp_unload(swebp); return false; }
    uint8_t* rgba = (uint8_t*)malloc(sw * sh * 4);
    if (!rgba) { simplewebp_unload(swebp); return false; }
    if (simplewebp_decode(swebp, rgba, nullptr) != 0) {
        free(rgba); simplewebp_unload(swebp); return false;
    }
    scale_rgba_to_565(rgba, (int)sw, (int)sh, dest, dw, dh);
    free(rgba);
    simplewebp_unload(swebp);
    return true;
}

static bool load_svg(const char* path, uint16_t* dest, int dw, int dh) {
    NSVGimage* image = nsvgParseFromFile(path, "px", 96);
    if (!image) return false;
    NSVGrasterizer* rast = nsvgCreateRasterizer();
    if (!rast) { nsvgDelete(image); return false; }
    int sw = (int)image->width;
    int sh = (int)image->height;
    if (sw <= 0 || sh <= 0) { nsvgDeleteRasterizer(rast); nsvgDelete(image); return false; }
    uint8_t* rgba = (uint8_t*)malloc(sw * sh * 4);
    if (!rgba) { nsvgDeleteRasterizer(rast); nsvgDelete(image); return false; }
    nsvgRasterize(rast, image, 0, 0, 1, rgba, sw, sh, sw * 4);
    scale_rgba_to_565(rgba, sw, sh, dest, dw, dh);
    free(rgba);
    nsvgDeleteRasterizer(rast);
    nsvgDelete(image);
    return true;
}

// Simple Radiance HDR (RGBE) decoder with basic tone map -- STUB: full RLE path not complete
static bool load_hdr(FILE* f, uint16_t* dest, int dw, int dh) {
    ESP_LOGW(TAG, "HDR decoder is a stub (full RLE + tone-map pending)");
    (void)f; (void)dest; (void)dw; (void)dh;
    return false;
}

// ICO: pick first entry, if PNG dispatch, else treat as BMP-like -- STUB
static bool load_ico(const char* path, uint16_t* dest, int dw, int dh) {
    ESP_LOGW(TAG, "ICO decoder is a stub (extract + dispatch to PNG/BMP pending)");
    (void)path; (void)dest; (void)dw; (void)dh;
    return false;
}

bool img_load(const char* path, uint16_t* dest, int dw, int dh) {
    if (!path || !dest || dw <= 0 || dh <= 0) return false;
    OFV_Mode mode = OFV_GetModeFromPath(path);
    if (mode != OFV_IMG) return false;
    const char* ext = OFV_GetExtension(path);
    if (!ext) return false;

    if (!strcasecmp(ext, ".jpg") || !strcasecmp(ext, ".jpeg"))
        return load_jpeg(path, dest, dw, dh);
    if (!strcasecmp(ext, ".png")) return load_png(path, dest, dw, dh);
    if (!strcasecmp(ext, ".gif")) return load_gif(path, dest, dw, dh);
    if (!strcasecmp(ext, ".webp")) return load_webp(path, dest, dw, dh);
    if (!strcasecmp(ext, ".svg")) return load_svg(path, dest, dw, dh);

    FILE* f = fopen(path, "rb");
    if (!f) return false;
    bool ok = false;
    if (!strcasecmp(ext, ".bmp")) ok = load_bmp(f, dest, dw, dh);
    else if (!strcasecmp(ext, ".tga")) ok = load_tga(f, dest, dw, dh);
    else if (!strcasecmp(ext, ".hdr")) ok = load_hdr(f, dest, dw, dh);
    else if (!strcasecmp(ext, ".ico")) { fclose(f); return load_ico(path, dest, dw, dh); }
    else if (!strcasecmp(ext, ".tif") || !strcasecmp(ext, ".tiff") ||
             !strcasecmp(ext, ".psd") || !strcasecmp(ext, ".avif") ||
             !strcasecmp(ext, ".heic")) {
        ESP_LOGW(TAG, "decoder for %s is a stub (full codec too heavy for ESP32-S3)", ext);
        ok = false;
    } else {
        ESP_LOGW(TAG, "no decoder for %s", ext);
    }
    fclose(f);
    return ok;
}

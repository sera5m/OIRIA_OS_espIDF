/*
 * msvg: CBOR-encoded subset of SVG.
 * Paths and paints only. No filters, no text, no CSS.
 * Desktop converts SVG <-> msvg. Device loads msvg.
 */
#pragma once
#include <stdint.h>
#include <stddef.h>

#define MSVG_MAGIC "msvg"
#define MSVG_VERSION 1

typedef enum {
    MSVG_MOVE = 1,
    MSVG_LINE = 2,
    MSVG_CUBIC = 3,
    MSVG_CLOSE = 4,
    MSVG_RECT = 5
} msvg_cmd_t;

typedef struct {
    float x, y;
} msvg_pt_t;

typedef struct {
    msvg_cmd_t cmd;
    msvg_pt_t  p[3];     /* line uses p[0]; cubic uses p[0..2] */
    uint32_t   fill;     /* RGB565, 0 = none */
    uint32_t   stroke;
} msvg_op_t;

typedef struct {
    float width, height;
    int   count;
    msvg_op_t* ops;
} msvg_doc_t;

/* Load from a CBOR buffer. Caller frees with msvg_free. */
int msvg_load(const uint8_t* data, size_t len, msvg_doc_t* out);
void msvg_free(msvg_doc_t* doc);

/* Rasterize into an RGB565 framebuffer. */
int msvg_raster(const msvg_doc_t* doc, uint16_t* fb, int fb_w, int fb_h);

/* Flatten ops to a point list for the existing n-gon rasterizer.
   Caller provides pts buffer. Returns number of points written. */
int msvg_to_points(const msvg_doc_t* doc, msvg_pt_t* pts, int max_pts);

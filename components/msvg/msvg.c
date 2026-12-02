#include "msvg.h"
#include <stdlib.h>
#include <string.h>
#include "cbor.h"

static int rd_float(CborValue* it, float* out)
{
    double d;
    if (cbor_value_get_double(it, &d) != CborNoError) return -1;
    *out = (float)d;
    return cbor_value_advance(it) == CborNoError ? 0 : -1;
}

int msvg_load(const uint8_t* data, size_t len, msvg_doc_t* out)
{
    if (!data || !out) return -1;
    memset(out, 0, sizeof(*out));
    CborParser p;
    CborValue root;
    if (cbor_parser_init(data, len, 0, &p, &root) != CborNoError) return -1;
    if (!cbor_value_is_map(&root)) return -1;

    CborValue it;
    cbor_value_enter_container(&root, &it);
    while (!cbor_value_at_end(&it)) {
        char key[16];
        size_t klen = sizeof(key);
        if (cbor_value_get_string(&it, key, &klen) != CborNoError) break;
        cbor_value_advance(&it);
        if (strcmp(key, "w") == 0) rd_float(&it, &out->width);
        else if (strcmp(key, "h") == 0) rd_float(&it, &out->height);
        else if (strcmp(key, "ops") == 0 && cbor_value_is_array(&it)) {
            CborValue arr;
            cbor_value_enter_container(&it, &arr);
            /* count first */
            size_t n = 0;
            CborValue cnt = arr;
            while (!cbor_value_at_end(&cnt)) { n++; cbor_value_advance(&cnt); }
            out->ops = calloc(n, sizeof(msvg_op_t));
            out->count = 0;
            while (!cbor_value_at_end(&arr) && out->count < (int)n) {
                if (!cbor_value_is_map(&arr)) { cbor_value_advance(&arr); continue; }
                CborValue op;
                cbor_value_enter_container(&arr, &op);
                msvg_op_t* o = &out->ops[out->count];
                while (!cbor_value_at_end(&op)) {
                    char k[8]; size_t kl = sizeof(k);
                    cbor_value_get_string(&op, k, &kl);
                    cbor_value_advance(&op);
                    if (strcmp(k, "c") == 0) {
                        int v; cbor_value_get_int(&op, &v); o->cmd = (msvg_cmd_t)v;
                        cbor_value_advance(&op);
                    } else if (strcmp(k, "x") == 0) rd_float(&op, &o->p[0].x);
                    else if (strcmp(k, "y") == 0) rd_float(&op, &o->p[0].y);
                    else if (strcmp(k, "f") == 0) {
                        int v; cbor_value_get_int(&op, &v); o->fill = (uint32_t)v;
                        cbor_value_advance(&op);
                    } else cbor_value_advance(&op);
                }
                cbor_value_leave_container(&arr, &op);
                out->count++;
            }
            cbor_value_leave_container(&it, &arr);
        } else cbor_value_advance(&it);
    }
    return 0;
}

void msvg_free(msvg_doc_t* doc)
{
    if (doc) { free(doc->ops); doc->ops = NULL; doc->count = 0; }
}

int msvg_raster(const msvg_doc_t* doc, uint16_t* fb, int fb_w, int fb_h)
{
    if (!doc || !fb) return -1;
    float sx = fb_w / (doc->width > 0 ? doc->width : 1);
    float sy = fb_h / (doc->height > 0 ? doc->height : 1);
    for (int i = 0; i < doc->count; ++i) {
        const msvg_op_t* o = &doc->ops[i];
        if (o->cmd == MSVG_RECT && o->fill) {
            int x = (int)(o->p[0].x * sx);
            int y = (int)(o->p[0].y * sy);
            int w = (int)(o->p[1].x * sx);
            int h = (int)(o->p[1].y * sy);
            for (int yy = y; yy < y + h && yy < fb_h; ++yy)
                for (int xx = x; xx < x + w && xx < fb_w; ++xx)
                    if (xx >= 0 && yy >= 0) fb[yy * fb_w + xx] = (uint16_t)o->fill;
        }
    }
    return 0;
}

int msvg_to_points(const msvg_doc_t* doc, msvg_pt_t* pts, int max_pts)
{
    if (!doc || !pts || max_pts <= 0) return 0;
    int n = 0;
    for (int i = 0; i < doc->count && n < max_pts; ++i) {
        const msvg_op_t* o = &doc->ops[i];
        if (o->cmd == MSVG_MOVE || o->cmd == MSVG_LINE || o->cmd == MSVG_RECT) {
            pts[n++] = o->p[0];
            if (o->cmd == MSVG_RECT && n < max_pts) {
                msvg_pt_t p = { o->p[0].x + o->p[1].x, o->p[0].y };
                pts[n++] = p;
                if (n < max_pts) { p.y = o->p[0].y + o->p[1].y; pts[n++] = p; }
                if (n < max_pts) { p.x = o->p[0].x; pts[n++] = p; }
            }
        } else if (o->cmd == MSVG_CUBIC && n + 2 < max_pts) {
            /* Flatten cubic to two segments. */
            pts[n++] = o->p[1];
            pts[n++] = o->p[2];
        }
    }
    return n;
}

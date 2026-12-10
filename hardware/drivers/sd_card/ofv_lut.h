#pragma once
/*
 * Extension lookup and type behaviors for the OFV map.
 * Source of truth stays g_ofv_ext_map. This builds a hash over it at init
 * and owns the per-mode size / split / frame table.
 *
 * Per-file tags (xattrs) are not here. This is type-level only.
 */
#include "ofv_mode.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    OFV_FRAME_NONE = 0,
    OFV_FRAME_JSON,
    OFV_FRAME_CBOR,
    OFV_FRAME_BINARY,
    OFV_FRAME_CSV
} ofv_frame_t;

typedef struct {
    OFV_Mode    mode;
    const char *name;
    uint32_t    max_ok_bytes;
    uint32_t    max_hard_bytes;
    uint32_t    split_chunk;   /* 0 = do not split */
    ofv_frame_t frame;
} ofv_behavior_t;

void ofv_lut_init(void);
const OFV_ExtMap *ofv_lut_find(const char *ext);
const ofv_behavior_t *ofv_behavior_get(OFV_Mode mode);

/* Tag query. Fills idx[] with entry indices that have any of the bits.
   Returns the count written. */
int ofv_entries_with_tag(uint32_t tag_bits, int *idx, int max);

#ifdef __cplusplus
}
#endif

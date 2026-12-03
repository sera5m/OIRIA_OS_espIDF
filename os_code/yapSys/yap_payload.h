#pragma once
/*
 * Layer 2 is a view of the filesystem type table.
 * Extensions and tags live in d_sdc.h. Size, split, and frame live in ofv_lut.
 * This header only maps the FS frame enum onto the messenger format enum.
 */
#include "yapSys_enums.h"
#include "hardware/drivers/sd_card/ofv_lut.h"

static inline format_type_t yap_frame_to_format(ofv_frame_t f) {
    switch (f) {
        case OFV_FRAME_JSON:   return FORMAT_JSON;
        case OFV_FRAME_CBOR:   return FORMAT_CBOR;
        case OFV_FRAME_BINARY: return FORMAT_BINARY;
        case OFV_FRAME_CSV:    return FORMAT_CSV;
        default:               return FORMAT_NONE;
    }
}

static inline const ofv_behavior_t *yap_payload_get(OFV_Mode m) {
    return ofv_behavior_get(m);
}

static inline OFV_Mode yap_mode_from_ext(const char *ext) {
    return OFV_GetModeFromExt(ext);
}

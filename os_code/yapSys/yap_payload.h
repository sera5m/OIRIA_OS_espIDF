#pragma once
/*
 * Layer 2: payload classification.
 * Hardware awareness (layer 1) is yapSys_enums.h.
 * Services (layer 3) are messanger_services.h.
 *
 * Each OFV mode has a size budget and a split rule.
 * Extensions still come from g_ofv_ext_map in d_sdc.h; this table does not
 * duplicate them. Look up the mode there, then look up the limits here.
 */
#include "yapSys_enums.h"
#include <string.h>
#include <strings.h>

typedef struct {
    OFV_Mode     mode;
    const char  *name;
    uint32_t     max_ok_bytes;    /* under this: fine where the matrix says YAP_OK */
    uint32_t     max_hard_bytes;  /* over this: reject even with override */
    uint32_t     split_chunk;     /* 0 = do not split. else split above this size */
    format_type_t preferred;      /* how the body is framed for send */
} yap_payload_desc_t;

/* Budgets are estimates. Replace with measured numbers once a pipe exists. */
static const yap_payload_desc_t yap_payload_table[OFV_COUNT] = {
    [OFV_TXT]               = { OFV_TXT,               "text",     64*1024,    1*1024*1024,  4*1024,  FORMAT_JSON },
    [OFV_WEBPAGE]           = { OFV_WEBPAGE,           "webpage",  256*1024,   2*1024*1024,  16*1024, FORMAT_JSON },
    [OFV_IMG]               = { OFV_IMG,               "image",    512*1024,   8*1024*1024,  32*1024, FORMAT_BINARY },
    [OFV_AUDIO]             = { OFV_AUDIO,             "audio",    2*1024*1024,32*1024*1024, 64*1024, FORMAT_BINARY },
    [OFV_VIDEO]             = { OFV_VIDEO,             "video",    8*1024*1024,128*1024*1024,256*1024,FORMAT_BINARY },
    [OFV_STREAMED_AUDIO]    = { OFV_STREAMED_AUDIO,    "stream_a", 0,          0,            0,       FORMAT_BINARY },
    [OFV_STREAMED_VIDEO]    = { OFV_STREAMED_VIDEO,    "stream_v", 0,          0,            0,       FORMAT_BINARY },
    [OFV_3DOBJ]             = { OFV_3DOBJ,             "3d",       1*1024*1024,16*1024*1024, 64*1024, FORMAT_BINARY },
    [OFV_XR]                = { OFV_XR,                "xr",       512*1024,   4*1024*1024,  32*1024, FORMAT_BINARY },
    [OFV_CANVAS_ANIM_REPLAY]= { OFV_CANVAS_ANIM_REPLAY,"canvas",   64*1024,    512*1024,     8*1024,  FORMAT_CBOR },
    [OFV_RAW]               = { OFV_RAW,               "raw",      256*1024,   8*1024*1024,  16*1024, FORMAT_BINARY },
    [OFV_RSHELL_SPECIAL]    = { OFV_RSHELL_SPECIAL,    "rshell",   16*1024,    256*1024,     4*1024,  FORMAT_BINARY },
    [OFV_UNKNOWN]           = { OFV_UNKNOWN,           "unknown",  64*1024,    1*1024*1024,  4*1024,  FORMAT_BINARY },
    [OFV_CUSTOM]            = { OFV_CUSTOM,            "custom",   64*1024,    1*1024*1024,  4*1024,  FORMAT_BINARY },
};

static inline const yap_payload_desc_t *yap_payload_get(OFV_Mode m) {
    if (m >= OFV_COUNT) return NULL;
    return &yap_payload_table[m];
}

/* Resolve an extension (".md", "md", ".JPG") to an OFV mode via g_ofv_ext_map. */
static inline OFV_Mode yap_mode_from_ext(const char *ext) {
    if (!ext) return OFV_UNKNOWN;
    const char *dot = ext;
    char buf[16];
    if (ext[0] != '.') {
        buf[0] = '.';
        int i = 0;
        while (ext[i] && i < 14) { buf[i+1] = ext[i]; ++i; }
        buf[i+1] = 0;
        dot = buf;
    }
    for (size_t i = 0; i < sizeof(g_ofv_ext_map)/sizeof(g_ofv_ext_map[0]); ++i) {
        if (g_ofv_ext_map[i].ext && strcasecmp(g_ofv_ext_map[i].ext, dot) == 0)
            return g_ofv_ext_map[i].mode;
    }
    return OFV_UNKNOWN;
}

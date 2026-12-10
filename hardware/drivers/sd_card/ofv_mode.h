#pragma once
/* File type and attributes. No SD, SPI, or FAT includes.
   The driver header includes this. Everyone else includes this, not d_sdc.h. */
#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    OFV_TXT,
    OFV_WEBPAGE,
    OFV_IMG,
    OFV_AUDIO,
    OFV_VIDEO,
    OFV_STREAMED_AUDIO,
    OFV_STREAMED_VIDEO,
    OFV_3DOBJ,
    OFV_XR,
    OFV_CANVAS_ANIM_REPLAY,
    OFV_RAW,
    OFV_RSHELL_SPECIAL,
    OFV_NFC,
    OFV_ORP,
    OFV_UNKNOWN,
    OFV_CUSTOM,
    OFV_COUNT
} OFV_Mode;

typedef struct {
    const char* ext;
    OFV_Mode mode;
    uint32_t attrs;
} OFV_ExtMap;

typedef enum {
    fsattr_none      = 0,
    fsattr_doc       = 1<<0,
    fsattr_code      = 1<<1,
    fsattr_exec      = 1<<2,
    fsattr_cfg       = 1<<3,
    fsattr_locked    = 1<<4,
    fsattr_hidden    = 1<<5,
    fsattr_media     = 1<<6,
    fsattr_binary    = 1<<7,
    fsattr_heavy     = 1<<8,
    fsattr_tmp       = 1<<9,
    fsattr_system    = 1<<10,
    fsattr_readonly  = 1<<11,
    fsattr_sensitive = 1<<12,
    fsattr_net       = 1<<13,
    fsattr_archive   = 1<<14,
    fsattr_important = 1<<15,
    fsattr_editable  = 1<<16
} fs_attribs;

extern const OFV_ExtMap g_ofv_ext_map[];
extern const size_t g_ofv_ext_count;

const OFV_ExtMap* OFV_GetEntryFromExt(const char* ext);
const OFV_ExtMap* OFV_GetEntryFromPath(const char* path);
OFV_Mode OFV_GetModeFromExt(const char* ext);
OFV_Mode OFV_GetModeFromPath(const char* path);
const char* OFV_GetExtension(const char* path);
uint32_t OFV_GetAttrsFromExt(const char* ext);
uint32_t OFV_GetAttrsFromPath(const char* path);
bool OFV_HasAttrFromExt(const char* ext, uint32_t attrs);
bool OFV_HasAttrFromPath(const char* path, uint32_t attrs);
bool OFV_HasAnyAttrFromExt(const char* ext, uint32_t attrs);
bool OFV_HasAnyAttrFromPath(const char* path, uint32_t attrs);

#ifdef __cplusplus
}
#endif

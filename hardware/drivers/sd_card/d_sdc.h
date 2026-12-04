



#pragma once
#include <stddef.h>

#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "driver/spi_master.h"
#include <stdbool.h>
#include <stdint.h>

#ifndef D_SDC_H
#define D_SDC_H

//content

 typedef enum{
        OFV_TXT, //the most normal thing here bro
        OFV_WEBPAGE, //read the html of web servers this thing can pull up or view it
        OFV_IMG, //entrypoint
        OFV_AUDIO, //listen to mp3 or wav or whatnot
        OFV_VIDEO, //see a video file (no mp4 because decode takes forever)
        OFV_STREAMED_AUDIO, //call people
        OFV_STREAMED_VIDEO, //remote cam
        OFV_3DOBJ, //view an .obj file or shitty scan
        OFV_XR, //future xr overlay for alt modes or headset/target delegate?
        OFV_CANVAS_ANIM_REPLAY, //REPLAY an animation made on device by shapes in the canvas object. future use
        OFV_RAW, //raw file types  that are application specific
        OFV_RSHELL_SPECIAL,
        OFV_NFC, // .nfc dump. not text. card bytes.
        OFV_ORP, // .orp package. length-prefixed. program.elf + assets.
        OFV_UNKNOWN, //TODO: MAKE DEFAULT FOR FILES WE DON'T KNOW! (and knowing me i'll want it to do parametric analysis)
        OFV_CUSTOM, //users or me define this. special rules for this type. like how linux will have default openers for it
        OFV_COUNT
}OFV_Mode; 
        
        
typedef struct{
    const char* ext;
    OFV_Mode mode;
    uint32_t attrs;
} OFV_ExtMap;

//new: 11/29/2026 : file system attributes!
typedef enum {
    fsattr_none     = 0,
    fsattr_doc      = 1<<0,
    fsattr_code     = 1<<1,
    fsattr_exec     = 1<<2,  // shell scripts or interpretable code we can launch
    fsattr_cfg  = 1<<3,  // program or os config files
    fsattr_locked   = 1<<4,  // can't access because you really shouldn't
    fsattr_hidden   = 1<<5,  // sometimes on other file systems
    fsattr_media    = 1<<6,  // image/audio/video, viewer handles it
    fsattr_binary   = 1<<7,  // not human readable, don't open in text view
    fsattr_heavy    = 1<<8,  // slow to decode/load, warn or stream it
    fsattr_tmp     = 1<<9,  // safe to wipe on boot (.rpool_tmp etc)
    fsattr_system   = 1<<10, // os owned, don't let apps touch it
    fsattr_readonly = 1<<11, // viewable, not editable
    fsattr_sensitive= 1<<12, // keys, nfc dumps, creds: encrypt/confirm before share
    fsattr_net      = 1<<13, // streamed/remote source, not local data
    fsattr_archive  = 1<<14, // container (zip/tar), can be browsed into
    fsattr_important = 1<<15, //user made stuff, back it up
    fsattr_editable  = 1<<16, // safe for an editor to modify
} fs_attribs;

//extension map entries carry viewer mode plus fs_attribs flags
extern const OFV_ExtMap g_ofv_ext_map[];
extern const size_t g_ofv_ext_count;



#ifdef __cplusplus
extern "C" {
#endif

/* Extension/path metadata queries. Returned map entries are read-only. */
const OFV_ExtMap* OFV_GetEntryFromExt(const char* ext);
const OFV_ExtMap* OFV_GetEntryFromPath(const char* path);

OFV_Mode OFV_GetModeFromExt(const char* ext);
OFV_Mode OFV_GetModeFromPath(const char* path);
const char* OFV_GetExtension(const char* path);

uint32_t OFV_GetAttrsFromExt(const char* ext);
uint32_t OFV_GetAttrsFromPath(const char* path);

/* True when every requested bit is present. */
bool OFV_HasAttrFromExt(const char* ext, uint32_t attrs);
bool OFV_HasAttrFromPath(const char* path, uint32_t attrs);

/* True when at least one requested bit is present. */
bool OFV_HasAnyAttrFromExt(const char* ext, uint32_t attrs);
bool OFV_HasAnyAttrFromPath(const char* path, uint32_t attrs);

#ifdef __cplusplus
}
#endif
#endif // D_SDC_H

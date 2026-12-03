



#pragma once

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
static const OFV_ExtMap g_ofv_ext_map[] = {

	//specials for apps
	{".ptbl", OFV_RAW, fsattr_binary | fsattr_system},//table of pointers
	{".nfcd", OFV_RAW, fsattr_binary | fsattr_sensitive}, //nfc card data
	{".duck", OFV_RAW, fsattr_code | fsattr_exec}, //my own stupid rubberducky script externsion
	{".ramst", OFV_RAW, fsattr_binary | fsattr_system}, //ram state saved ?
	{".arr", OFV_RAW, fsattr_binary}, //raw array
	{".CBOR", OFV_RAW, fsattr_binary},
	{".cbor", OFV_RAW, fsattr_binary},
    // =========================
    // TEXT / DOCUMENTS
    // =========================
    {".txt", OFV_TXT, fsattr_doc | fsattr_editable},
	{".epub", OFV_TXT, fsattr_doc | fsattr_binary | fsattr_heavy}, //why are you reading a book on a smartwatch?
    {".md", OFV_TXT, fsattr_doc | fsattr_editable}, //love using these. gotta add some data on how to apply formatting here on other things
    {".json", OFV_TXT, fsattr_cfg | fsattr_editable},
    {".xml", OFV_TXT, fsattr_cfg | fsattr_editable},
    {".yaml", OFV_TXT, fsattr_cfg | fsattr_editable},
    {".yml", OFV_TXT, fsattr_cfg | fsattr_editable},
    {".ini", OFV_TXT, fsattr_cfg | fsattr_editable},
    {".cfg", OFV_TXT, fsattr_cfg | fsattr_editable},
    {".conf", OFV_TXT, fsattr_cfg | fsattr_editable},
    {".log", OFV_TXT, fsattr_doc | fsattr_editable},
    {".csv", OFV_TXT, fsattr_doc | fsattr_editable},
    {".c", OFV_TXT, fsattr_code | fsattr_editable}, //can't really compile c onthe device but we can maybe emulate it
    {".h", OFV_TXT, fsattr_code | fsattr_editable},
    {".cpp", OFV_TXT, fsattr_code | fsattr_editable},
    {".hpp", OFV_TXT, fsattr_code | fsattr_editable},
    {".py", OFV_TXT, fsattr_code | fsattr_exec | fsattr_editable},
    {".js", OFV_TXT, fsattr_code | fsattr_exec | fsattr_editable},
    {".ts", OFV_TXT, fsattr_code | fsattr_editable},
    {".java", OFV_TXT, fsattr_code | fsattr_editable},
    {".cs", OFV_TXT, fsattr_code | fsattr_editable},
    {".sh", OFV_TXT, fsattr_code | fsattr_exec | fsattr_editable},
    {".bat", OFV_TXT, fsattr_code | fsattr_exec | fsattr_editable},
    {".lua", OFV_TXT, fsattr_code | fsattr_exec | fsattr_editable},
    {".rs", OFV_TXT, fsattr_code | fsattr_editable}, 
	//my custom language. also used here. might need a special tag, huh?
	{".tpth_s", OFV_TXT, fsattr_code | fsattr_editable}, //there are more. wewill be back

    // Additional common formats (IANA/media types)
    {".pdf", OFV_TXT, fsattr_doc | fsattr_binary | fsattr_heavy},
    {".rtf", OFV_TXT, fsattr_doc | fsattr_editable},
    {".tex", OFV_TXT, fsattr_doc | fsattr_code | fsattr_editable},
    {".toml", OFV_TXT, fsattr_cfg | fsattr_editable},
    {".env", OFV_TXT, fsattr_cfg | fsattr_sensitive | fsattr_editable},
    {".sql", OFV_TXT, fsattr_code | fsattr_editable},
    {".tsx", OFV_TXT, fsattr_code | fsattr_editable},
    {".jsx", OFV_TXT, fsattr_code | fsattr_editable},
    {".go", OFV_TXT, fsattr_code | fsattr_editable},
    {".php", OFV_TXT, fsattr_code | fsattr_editable},
    {".rb", OFV_TXT, fsattr_code | fsattr_editable},
    {".pl", OFV_TXT, fsattr_code | fsattr_editable},
    {".kt", OFV_TXT, fsattr_code | fsattr_editable},
    {".swift", OFV_TXT, fsattr_code | fsattr_editable},
    {".dart", OFV_TXT, fsattr_code | fsattr_editable},
    {".wasm", OFV_RAW, fsattr_binary | fsattr_exec},
    {".bin", OFV_RAW, fsattr_binary},
    {".elf", OFV_RAW, fsattr_binary | fsattr_exec},
    {".zip", OFV_RAW, fsattr_binary | fsattr_archive | fsattr_heavy},
    {".tar", OFV_RAW, fsattr_binary | fsattr_archive | fsattr_heavy},
    {".gz", OFV_RAW, fsattr_binary | fsattr_archive},
    {".7z", OFV_RAW, fsattr_binary | fsattr_archive | fsattr_heavy},
    {".avif", OFV_IMG, fsattr_media | fsattr_binary},
    {".heic", OFV_IMG, fsattr_media | fsattr_binary},
    {".tif", OFV_IMG, fsattr_media | fsattr_binary},
    {".tiff", OFV_IMG, fsattr_media | fsattr_binary},
    {".aiff", OFV_AUDIO, fsattr_media | fsattr_binary},
    {".wma", OFV_AUDIO, fsattr_media | fsattr_binary},
    {".m4v", OFV_VIDEO, fsattr_media | fsattr_binary | fsattr_heavy},
    {".mpeg", OFV_VIDEO, fsattr_media | fsattr_binary | fsattr_heavy},
    {".mpg", OFV_VIDEO, fsattr_media | fsattr_binary | fsattr_heavy},
    {".3gp", OFV_VIDEO, fsattr_media | fsattr_binary | fsattr_heavy},

    // =========================
    // WEB
    // =========================
    {".html", OFV_WEBPAGE, fsattr_doc | fsattr_code | fsattr_editable},
    {".htm", OFV_WEBPAGE, fsattr_doc | fsattr_code | fsattr_editable},
    {".xhtml", OFV_WEBPAGE, fsattr_doc | fsattr_code | fsattr_editable},

    // =========================
    // IMAGES
    // =========================
    {".png", OFV_IMG, fsattr_media | fsattr_binary},
    {".jpg", OFV_IMG, fsattr_media | fsattr_binary},
    {".jpeg", OFV_IMG, fsattr_media | fsattr_binary},
    {".bmp", OFV_IMG, fsattr_media | fsattr_binary},
    {".gif", OFV_IMG, fsattr_media | fsattr_binary}, //shouldn't that be in videos?
    {".webp", OFV_IMG, fsattr_media | fsattr_binary},
    {".tga", OFV_IMG, fsattr_media | fsattr_binary},
    {".psd", OFV_IMG, fsattr_media | fsattr_binary | fsattr_heavy},
    {".hdr", OFV_IMG, fsattr_media | fsattr_binary | fsattr_heavy},
    {".ico", OFV_IMG, fsattr_media | fsattr_binary},
    {".svg", OFV_IMG, fsattr_media | fsattr_doc},

    // =========================
    // AUDIO
    // =========================
    {".wav", OFV_AUDIO, fsattr_media | fsattr_binary},
    {".ogg", OFV_AUDIO, fsattr_media | fsattr_binary},
    {".mp3", OFV_AUDIO, fsattr_media | fsattr_binary},
    {".flac", OFV_AUDIO, fsattr_media | fsattr_binary | fsattr_heavy},
    {".aac", OFV_AUDIO, fsattr_media | fsattr_binary},
    {".m4a", OFV_AUDIO, fsattr_media | fsattr_binary},
    {".opus", OFV_AUDIO, fsattr_media | fsattr_binary},
    {".mid", OFV_AUDIO, fsattr_media | fsattr_binary},
    {".midi", OFV_AUDIO, fsattr_media | fsattr_binary},

    // =========================
    // VIDEO
    // =========================
    {".avi", OFV_VIDEO, fsattr_media | fsattr_binary | fsattr_heavy},
    {".mkv", OFV_VIDEO, fsattr_media | fsattr_binary | fsattr_heavy},
    {".webm", OFV_VIDEO, fsattr_media | fsattr_binary | fsattr_heavy},
    {".mov", OFV_VIDEO, fsattr_media | fsattr_binary | fsattr_heavy},
    {".ogv", OFV_VIDEO, fsattr_media | fsattr_binary | fsattr_heavy},
	{".mp4", OFV_VIDEO, fsattr_media | fsattr_binary | fsattr_heavy},
    // .mp4 -> decode takes forever DONT use it  lol

    // =========================
    // STREAMING / NETWORK MEDIA
    // =========================
    {".sdp", OFV_STREAMED_AUDIO, fsattr_net | fsattr_media | fsattr_doc},
    {".webrtc", OFV_STREAMED_VIDEO, fsattr_net | fsattr_media},
    {".rtsp", OFV_STREAMED_VIDEO, fsattr_net | fsattr_media},
    {".m3u8", OFV_STREAMED_VIDEO, fsattr_net | fsattr_media | fsattr_doc},

    // =========================
    // 3D OBJECTS
    // =========================
    {".obj", OFV_3DOBJ, fsattr_binary | fsattr_heavy},
    {".fbx", OFV_3DOBJ, fsattr_binary | fsattr_heavy},
    {".gltf", OFV_3DOBJ, fsattr_binary | fsattr_heavy},
    {".glb", OFV_3DOBJ, fsattr_binary | fsattr_heavy},
    {".ply", OFV_3DOBJ, fsattr_binary | fsattr_heavy},
    {".stl", OFV_3DOBJ, fsattr_binary | fsattr_heavy},
    {".dae", OFV_3DOBJ, fsattr_binary | fsattr_heavy},
    {".3ds", OFV_3DOBJ, fsattr_binary | fsattr_heavy},

    // =========================
    // XR / SCENE
    // =========================
    {".vrm", OFV_XR, fsattr_binary | fsattr_heavy},
    {".usdz", OFV_XR, fsattr_binary | fsattr_heavy},
    {".xrsc", OFV_XR, fsattr_binary | fsattr_heavy | fsattr_system},

    // =========================
    // CANVAS ANIMATION REPLAY
    // =========================
    {".ofca", OFV_CANVAS_ANIM_REPLAY, fsattr_binary | fsattr_heavy},
    {".canim", OFV_CANVAS_ANIM_REPLAY, fsattr_binary | fsattr_heavy},

    //=======================
    //self-system for rshell integration and custom msc files
    //===================
    {".rpool", OFV_RSHELL_SPECIAL, fsattr_binary | fsattr_system | fsattr_archive}, //specific pool type for rshell pool save state
    {".rpool_tmp", OFV_RSHELL_SPECIAL, fsattr_binary | fsattr_system | fsattr_tmp}, //temporary only rshell pool save, wipe this on init!
	{".rsh", OFV_RSHELL_SPECIAL, fsattr_code | fsattr_exec | fsattr_editable}, //bash for rshell
};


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

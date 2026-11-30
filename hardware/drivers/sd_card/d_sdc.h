



#pragma once

#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "driver/spi_master.h"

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
         OFV_COUNT
}OFV_Mode; 
        
        
typedef struct{
    const char* ext;
    OFV_Mode mode;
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
} fs_attribs;

//todo: tag all these with the fs_attribs enum
static const OFV_ExtMap g_ofv_ext_map[] = {

	//specials for apps
	{".ptbl" ,OFV_RAW},//table of pointers
	{".nfcd" ,OFV_RAW}, //nfc card data
	{".duck",OFV_RAW}, //my own stupid rubberducky script externsion
	{".ramst",OFV_RAW}, //ram state saved ?
	{".arr",OFV_RAW}, //raw array
	{".CBOR",OFV_RAW},
	{".cbor",OFV_RAW},
    // =========================
    // TEXT / DOCUMENTS
    // =========================
    {".txt",   OFV_TXT},
	{".epub", OFV_TXT}, //why are you reading a book on a smartwatch?
    {".md",    OFV_TXT}, //love using these. gotta add some data on how to apply formatting here on other things
    {".json",  OFV_TXT},
    {".xml",   OFV_TXT},
    {".yaml",  OFV_TXT},
    {".yml",   OFV_TXT},
    {".ini",   OFV_TXT},
    {".cfg",   OFV_TXT},
    {".conf",  OFV_TXT},
    {".log",   OFV_TXT},
    {".csv",   OFV_TXT},
    {".c",     OFV_TXT}, //can't really compile c onthe device but we can maybe emulate it
    {".h",     OFV_TXT},
    {".cpp",   OFV_TXT},
    {".hpp",   OFV_TXT},
    {".py",    OFV_TXT},
    {".js",    OFV_TXT},
    {".ts",    OFV_TXT},
    {".java",  OFV_TXT},
    {".cs",    OFV_TXT},
    {".sh",    OFV_TXT},
    {".bat",   OFV_TXT},
    {".lua",   OFV_TXT},
    {".rs",    OFV_TXT}, 
	//my custom language. also used here. might need a special tag, huh?
	{".tpth_s" , OFV_TXT}, //there are more. wewill be back

    // =========================
    // WEB
    // =========================
    {".html",  OFV_WEBPAGE},
    {".htm",   OFV_WEBPAGE},
    {".xhtml", OFV_WEBPAGE},

    // =========================
    // IMAGES
    // =========================
    {".png",   OFV_IMG},
    {".jpg",   OFV_IMG},
    {".jpeg",  OFV_IMG},
    {".bmp",   OFV_IMG},
    {".gif",   OFV_IMG}, //shouldn't that be in videos?
    {".webp",  OFV_IMG},
    {".tga",   OFV_IMG},
    {".psd",   OFV_IMG},
    {".hdr",   OFV_IMG},
    {".ico",   OFV_IMG},
    {".svg",   OFV_IMG},

    // =========================
    // AUDIO
    // =========================
    {".wav",   OFV_AUDIO},
    {".ogg",   OFV_AUDIO},
    {".mp3",   OFV_AUDIO},
    {".flac",  OFV_AUDIO},
    {".aac",   OFV_AUDIO},
    {".m4a",   OFV_AUDIO},
    {".opus",  OFV_AUDIO},
    {".mid",   OFV_AUDIO},
    {".midi",  OFV_AUDIO},

    // =========================
    // VIDEO
    // =========================
    {".avi",   OFV_VIDEO},
    {".mkv",   OFV_VIDEO},
    {".webm",  OFV_VIDEO},
    {".mov",   OFV_VIDEO},
    {".ogv",   OFV_VIDEO},
	{".mp4",OFV_VIDEO},
    // .mp4 -> decode takes forever DONT use it  lol

    // =========================
    // STREAMING / NETWORK MEDIA
    // =========================
    {".sdp",   OFV_STREAMED_AUDIO},
    {".webrtc",OFV_STREAMED_VIDEO},
    {".rtsp",  OFV_STREAMED_VIDEO},
    {".m3u8",  OFV_STREAMED_VIDEO},

    // =========================
    // 3D OBJECTS
    // =========================
    {".obj",   OFV_3DOBJ},
    {".fbx",   OFV_3DOBJ},
    {".gltf",  OFV_3DOBJ},
    {".glb",   OFV_3DOBJ},
    {".ply",   OFV_3DOBJ},
    {".stl",   OFV_3DOBJ},
    {".dae",   OFV_3DOBJ},
    {".3ds",   OFV_3DOBJ},

    // =========================
    // XR / SCENE
    // =========================
    {".vrm",   OFV_XR},
    {".usdz",  OFV_XR},
    {".xrsc", OFV_XR},

    // =========================
    // CANVAS ANIMATION REPLAY
    // =========================
    {".ofca",  OFV_CANVAS_ANIM_REPLAY},
    {".canim", OFV_CANVAS_ANIM_REPLAY},

    //=======================
    //self-system for rshell integration and custom msc files
    //===================
    {".rpool",OFV_RSHELL_SPECIAL}, //specific pool type for rshell pool save state
    {".rpool_tmp",OFV_RSHELL_SPECIAL}, //temporary only rshell pool save, wipe this on init!
	{".rsh",OFV_RSHELL_SPECIAL}, //bash for rshell
};


#ifdef __cplusplus
extern "C" {
#endif

OFV_Mode    OFV_GetModeFromExt(const char* ext);
const char* OFV_GetExtension(const char* path);

#ifdef __cplusplus
}
#endif
#endif // D_SDC_H

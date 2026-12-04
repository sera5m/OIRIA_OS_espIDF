#include "ofv_lut.h"
#include <string.h>
#include <ctype.h>

const OFV_ExtMap g_ofv_ext_map[] = {

	//specials for apps
	{".ptbl", OFV_RAW, fsattr_binary | fsattr_system},//table of pointers
	{".nfc",  OFV_NFC, fsattr_binary | fsattr_sensitive | fsattr_editable}, // tag dump
	{".nfcd", OFV_NFC, fsattr_binary | fsattr_sensitive | fsattr_editable}, // old name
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
    {".orp", OFV_ORP, fsattr_binary | fsattr_exec},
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
const size_t g_ofv_ext_count = sizeof(g_ofv_ext_map) / sizeof(g_ofv_ext_map[0]);

#define OFV_LUT_SLOTS 256  /* power of two, load ~0.45 over 114 entries */

static int g_slots[OFV_LUT_SLOTS];
static int g_inited;

static uint32_t fnv1a(const char *s) {
    uint32_t h = 2166136261u;
    for (; *s; ++s) {
        h ^= (uint8_t)tolower((unsigned char)*s);
        h *= 16777619u;
    }
    return h;
}

static const ofv_behavior_t g_behaviors[OFV_COUNT] = {
    [OFV_TXT]                = { OFV_TXT,                "text",     64*1024,     1*1024*1024,  4*1024,  OFV_FRAME_JSON },
    [OFV_WEBPAGE]            = { OFV_WEBPAGE,            "webpage",  256*1024,    2*1024*1024,  16*1024, OFV_FRAME_JSON },
    [OFV_IMG]                = { OFV_IMG,                "image",    512*1024,    8*1024*1024,  32*1024, OFV_FRAME_BINARY },
    [OFV_AUDIO]              = { OFV_AUDIO,              "audio",    2*1024*1024, 32*1024*1024, 64*1024, OFV_FRAME_BINARY },
    [OFV_VIDEO]              = { OFV_VIDEO,              "video",    8*1024*1024, 128*1024*1024,256*1024,OFV_FRAME_BINARY },
    [OFV_STREAMED_AUDIO]     = { OFV_STREAMED_AUDIO,     "stream_a", 0,           0,            0,       OFV_FRAME_BINARY },
    [OFV_STREAMED_VIDEO]     = { OFV_STREAMED_VIDEO,     "stream_v", 0,           0,            0,       OFV_FRAME_BINARY },
    [OFV_3DOBJ]              = { OFV_3DOBJ,              "3d",       1*1024*1024, 16*1024*1024, 64*1024, OFV_FRAME_BINARY },
    [OFV_XR]                 = { OFV_XR,                 "xr",       512*1024,    4*1024*1024,  32*1024, OFV_FRAME_BINARY },
    [OFV_CANVAS_ANIM_REPLAY] = { OFV_CANVAS_ANIM_REPLAY, "canvas",   64*1024,     512*1024,     8*1024,  OFV_FRAME_CBOR },
    [OFV_RAW]                = { OFV_RAW,                "raw",      256*1024,    8*1024*1024,  16*1024, OFV_FRAME_BINARY },
    [OFV_RSHELL_SPECIAL]     = { OFV_RSHELL_SPECIAL,     "rshell",   16*1024,     256*1024,     4*1024,  OFV_FRAME_BINARY },
    [OFV_ORP]                = { OFV_ORP,                "orp",      64*1024,     2*1024*1024,  64*1024, OFV_FRAME_BINARY },
    [OFV_NFC]                = { OFV_NFC,                "nfc",      4*1024,      64*1024,      1024,    OFV_FRAME_BINARY },
    [OFV_UNKNOWN]            = { OFV_UNKNOWN,            "unknown",  64*1024,     1*1024*1024,  4*1024,  OFV_FRAME_BINARY },
    [OFV_CUSTOM]             = { OFV_CUSTOM,             "custom",   64*1024,     1*1024*1024,  4*1024,  OFV_FRAME_BINARY },
};

void ofv_lut_init(void) {
    if (g_inited) return;
    for (int i = 0; i < OFV_LUT_SLOTS; ++i) g_slots[i] = -1;

    const size_t n = g_ofv_ext_count;
    for (size_t i = 0; i < n; ++i) {
        const char *ext = g_ofv_ext_map[i].ext;
        if (!ext) continue;
        const char *key = (*ext == '.') ? ext + 1 : ext;
        uint32_t h = fnv1a(key);
        int slot = (int)(h & (OFV_LUT_SLOTS - 1));
        while (g_slots[slot] != -1) {
            slot = (slot + 1) & (OFV_LUT_SLOTS - 1);
        }
        g_slots[slot] = (int)i;
    }
    g_inited = 1;
}

const OFV_ExtMap *ofv_lut_find(const char *ext) {
    if (!g_inited) ofv_lut_init();
    if (!ext || !*ext) return NULL;
    const char *key = (*ext == '.') ? ext + 1 : ext;
    uint32_t h = fnv1a(key);
    int slot = (int)(h & (OFV_LUT_SLOTS - 1));
    for (int n = 0; n < OFV_LUT_SLOTS; ++n) {
        int idx = g_slots[slot];
        if (idx < 0) return NULL;
        const char *mapped = g_ofv_ext_map[idx].ext;
        const char *mkey = (mapped && mapped[0] == '.') ? mapped + 1 : mapped;
        /* case-insensitive compare */
        const char *a = key, *b = mkey;
        int eq = 1;
        while (*a && *b) {
            if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) { eq = 0; break; }
            ++a; ++b;
        }
        if (eq && *a == 0 && *b == 0) return &g_ofv_ext_map[idx];
        slot = (slot + 1) & (OFV_LUT_SLOTS - 1);
    }
    return NULL;
}

const ofv_behavior_t *ofv_behavior_get(OFV_Mode mode) {
    if (mode >= OFV_COUNT) return NULL;
    return &g_behaviors[mode];
}

int ofv_entries_with_tag(uint32_t tag_bits, int *idx, int max) {
    if (!idx || max <= 0 || tag_bits == 0) return 0;
    const size_t n = g_ofv_ext_count;
    int w = 0;
    for (size_t i = 0; i < n && w < max; ++i) {
        if (g_ofv_ext_map[i].attrs & tag_bits) idx[w++] = (int)i;
    }
    return w;
}

#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "driver/spi_master.h"
#include "hardware/drivers/sd_card/d_sdc.h"
#include <string.h>
#include <ctype.h>

static int str_ieq(const char* a, const char* b){
    if(!a || !b) return 0;
    while(*a && *b){
        if(tolower((unsigned char)*a) !=
           tolower((unsigned char)*b))
            return 0;
        a++;
        b++;
    }
    return *a == *b;
}

/*
 * Return the authoritative map entry for an extension.
 * The returned pointer refers to the static map in d_sdc.h; callers must
 * not modify it. Extensions may be passed with or without a leading dot.
 */
const OFV_ExtMap* OFV_GetEntryFromExt(const char* ext){
    if(!ext || !*ext) return NULL;

    if(*ext != '.'){
        // Normalize bare extensions without allocating a temporary string.
        for(size_t i = 0;
            i < sizeof(g_ofv_ext_map)/sizeof(g_ofv_ext_map[0]);
            i++)
        {
            const char* mapped = g_ofv_ext_map[i].ext;
            if(mapped && str_ieq(ext, mapped + 1))
                return &g_ofv_ext_map[i];
        }
        return NULL;
    }

    for(size_t i = 0;
        i < sizeof(g_ofv_ext_map)/sizeof(g_ofv_ext_map[0]);
        i++)
    {
        if(str_ieq(ext, g_ofv_ext_map[i].ext))
            return &g_ofv_ext_map[i];
    }

    return NULL;
}

OFV_Mode OFV_GetModeFromExt(const char* ext){
    const OFV_ExtMap* entry = OFV_GetEntryFromExt(ext);
    return entry ? entry->mode : OFV_TXT; // Preserve the existing fallback.
}

uint32_t OFV_GetAttrsFromExt(const char* ext){
    const OFV_ExtMap* entry = OFV_GetEntryFromExt(ext);
    return entry ? entry->attrs : fsattr_none;
}

bool OFV_HasAttrFromExt(const char* ext, uint32_t attrs){
    if(attrs == fsattr_none) return false;
    return (OFV_GetAttrsFromExt(ext) & attrs) == attrs;
}

const char* OFV_GetExtension(const char* path){
    if(!path || !*path) return "";

    // Only consider the basename, so dots in parent directories don't count.
    const char* base = path;
    const char* slash = strrchr(path, '/');
    const char* backslash = strrchr(path, '\\');
    if(slash && slash + 1 > base) base = slash + 1;
    if(backslash && backslash + 1 > base) base = backslash + 1;

    const char* dot = strrchr(base, '.');
    if(!dot) return "";

    // A leading dot is a valid extension for dotfiles (e.g. ".env").
    return dot;
}

uint32_t OFV_GetAttrsFromPath(const char* path){
    return OFV_GetAttrsFromExt(OFV_GetExtension(path));
}

bool OFV_HasAttrFromPath(const char* path, uint32_t attrs){
    if(attrs == fsattr_none) return false;
    return (OFV_GetAttrsFromPath(path) & attrs) == attrs;
}

// use example
/*
OFV_Mode mode =
    OFV_GetModeFromExt(
        OFV_GetExtension("scan.glb")
    );
    */
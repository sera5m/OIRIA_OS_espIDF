#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "driver/spi_master.h"
#include "hardware/drivers/sd_card/d_sdc.h"
#include <string.h>
#include <ctype.h>

/* Case-insensitive extension comparison; accepts extension with or without dot. */
static int str_ieq(const char* a, const char* b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
            return 0;
        ++a;
        ++b;
    }
    return *a == *b;
}

/*
 * The returned map entry points into the static source-of-truth table and is
 * read-only. Both ".ext" and "ext" are accepted.
 */
const OFV_ExtMap* OFV_GetEntryFromExt(const char* ext) {
    if (!ext || !*ext) return NULL;

    const char* key = (*ext == '.') ? ext + 1 : ext;
    for (size_t i = 0; i < sizeof(g_ofv_ext_map) / sizeof(g_ofv_ext_map[0]); ++i) {
        const char* mapped = g_ofv_ext_map[i].ext;
        if (mapped && str_ieq(key, mapped[0] == '.' ? mapped + 1 : mapped))
            return &g_ofv_ext_map[i];
    }
    return NULL;
}

OFV_Mode OFV_GetModeFromExt(const char* ext) {
    const OFV_ExtMap* entry = OFV_GetEntryFromExt(ext);
    return entry ? entry->mode : OFV_TXT;
}

uint32_t OFV_GetAttrsFromExt(const char* ext) {
    const OFV_ExtMap* entry = OFV_GetEntryFromExt(ext);
    return entry ? entry->attrs : fsattr_none;
}

bool OFV_HasAttrFromExt(const char* ext, uint32_t attrs) {
    return attrs != fsattr_none &&
           (OFV_GetAttrsFromExt(ext) & attrs) == attrs;
}

bool OFV_HasAnyAttrFromExt(const char* ext, uint32_t attrs) {
    return attrs != fsattr_none &&
           (OFV_GetAttrsFromExt(ext) & attrs) != 0;
}

const char* OFV_GetExtension(const char* path) {
    if (!path || !*path) return "";

    /* Ignore dots in parent directories; inspect only the basename. */
    const char* base = path;
    const char* slash = strrchr(path, '/');
    const char* backslash = strrchr(path, '\\');
    if (slash && slash + 1 > base) base = slash + 1;
    if (backslash && backslash + 1 > base) base = backslash + 1;

    const char* dot = strrchr(base, '.');
    if (!dot || dot[1] == '\0') return "";
    return dot;
}

const OFV_ExtMap* OFV_GetEntryFromPath(const char* path) {
    return OFV_GetEntryFromExt(OFV_GetExtension(path));
}

OFV_Mode OFV_GetModeFromPath(const char* path) {
    return OFV_GetModeFromExt(OFV_GetExtension(path));
}

uint32_t OFV_GetAttrsFromPath(const char* path) {
    return OFV_GetAttrsFromExt(OFV_GetExtension(path));
}

bool OFV_HasAttrFromPath(const char* path, uint32_t attrs) {
    return attrs != fsattr_none &&
           (OFV_GetAttrsFromPath(path) & attrs) == attrs;
}

bool OFV_HasAnyAttrFromPath(const char* path, uint32_t attrs) {
    return attrs != fsattr_none &&
           (OFV_GetAttrsFromPath(path) & attrs) != 0;
}

/* fs_attribs values describe file types; they are not permission checks. */

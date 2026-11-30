#include "fs_probe.h"
#include <string.h>

static int starts_with(const uint8_t* p, const char* s)
{
    while (*s) { if (*p++ != (uint8_t)*s++) return 0; }
    return 1;
}

fs_type_t fs_probe_sector(const uint8_t* s, size_t len)
{
    if (!s || len < 512) return FS_UNKNOWN;

    /* exFAT: "EXFAT   " at offset 3 */
    if (starts_with(s + 3, "EXFAT   ")) return FS_EXFAT;

    /* NTFS: "NTFS    " at offset 3 */
    if (starts_with(s + 3, "NTFS    ")) return FS_NTFS;

    /* ext superblock is at offset 1024; if we were given only 512, skip. */
    if (len >= 1024 + 2) {
        uint16_t magic = s[1024 + 56] | (s[1024 + 57] << 8);
        if (magic == 0xEF53) return FS_EXT4;
    }

    /* FAT: jump + "FAT" near the BPB, or the classic 0x55AA and media byte. */
    if (s[510] == 0x55 && s[511] == 0xAA) {
        /* FAT32 has "FAT32   " at offset 82 */
        if (starts_with(s + 82, "FAT32   ")) return FS_FAT32;
        if (starts_with(s + 54, "FAT16   ")) return FS_FAT16;
        if (starts_with(s + 54, "FAT12   ")) return FS_FAT12;
        /* Fallback: look for any FAT signature in the OEM or type field */
        if (memcmp(s + 82, "FAT", 3) == 0) return FS_FAT32;
        if (memcmp(s + 54, "FAT", 3) == 0) return FS_FAT16;
    }
    return FS_UNKNOWN;
}

const char* fs_type_name(fs_type_t t)
{
    switch (t) {
        case FS_FAT12:  return "FAT12";
        case FS_FAT16:  return "FAT16";
        case FS_FAT32:  return "FAT32";
        case FS_EXFAT:  return "exFAT";
        case FS_EXT4:   return "ext4";
        case FS_NTFS:   return "NTFS";
        case FS_RAW:    return "raw";
        default:        return "unknown";
    }
}

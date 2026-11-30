#include "fs_partition.h"
#include <string.h>

int fs_parse_mbr(const uint8_t* s, fs_part_table_t* out)
{
    if (!s || !out) return -1;
    if (s[510] != 0x55 || s[511] != 0xAA) return -1;
    memset(out, 0, sizeof(*out));

    /* Protective MBR for GPT has type 0xEE in the first entry. */
    if (s[446 + 4] == 0xEE) {
        out->is_gpt = 1;
        return 0;
    }

    for (int i = 0; i < 4; ++i) {
        const uint8_t* e = s + 446 + i * 16;
        uint8_t type = e[4];
        if (type == 0) continue;
        uint32_t start = e[8] | (e[9]<<8) | (e[10]<<16) | (e[11]<<24);
        uint32_t secs  = e[12] | (e[13]<<8) | (e[14]<<16) | (e[15]<<24);
        if (secs == 0) continue;
        fs_part_t* p = &out->parts[out->count++];
        p->start_lba = start;
        p->sectors = secs;
        p->type = type;
        p->fs = FS_UNKNOWN;
    }
    return out->count;
}

int fs_parse_gpt_header(const uint8_t* s, uint32_t* entry_lba, uint32_t* entry_count)
{
    if (!s || memcmp(s, "EFI PART", 8) != 0) return -1;
    if (entry_lba)   *entry_lba   = s[72] | (s[73]<<8) | (s[74]<<16) | (s[75]<<24);
    if (entry_count) *entry_count = s[80] | (s[81]<<8) | (s[82]<<16) | (s[83]<<24);
    return 0;
}

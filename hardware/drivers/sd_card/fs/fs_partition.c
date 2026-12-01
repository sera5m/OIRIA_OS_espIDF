#include "fs_partition.h"
#include <string.h>

int fs_parse_mbr(const uint8_t* s, fs_part_table_t* out)
{
    if (!s || !out) return -1;
    if (s[510] != 0x55 || s[511] != 0xAA) return -1;
    memset(out, 0, sizeof(*out));

    if (s[446 + 4] == 0xEE) {
        out->is_gpt = 1;
        return 0;
    }

    for (int i = 0; i < 4 && out->count < FS_MAX_PARTS; ++i) {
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

int fs_parse_gpt_header(const uint8_t* s, uint64_t* entry_lba, uint32_t* entry_count, uint32_t* entry_size)
{
    if (!s || memcmp(s, "EFI PART", 8) != 0) return -1;
    if (entry_lba) {
        uint64_t v = 0;
        for (int i = 0; i < 8; ++i) v |= ((uint64_t)s[72 + i]) << (i * 8);
        *entry_lba = v;
    }
    if (entry_count) *entry_count = s[80] | (s[81]<<8) | (s[82]<<16) | (s[83]<<24);
    if (entry_size)  *entry_size  = s[84] | (s[85]<<8) | (s[86]<<16) | (s[87]<<24);
    return 0;
}

static void utf16le_to_ascii(const uint8_t* src, char* dst, size_t dst_len)
{
    size_t j = 0;
    for (size_t i = 0; i < 72 && j + 1 < dst_len; i += 2) {
        uint16_t c = src[i] | (src[i+1] << 8);
        if (c == 0) break;
        dst[j++] = (c < 128) ? (char)c : '?';
    }
    dst[j] = 0;
}

int fs_parse_gpt_entry(const uint8_t* e, fs_part_t* out)
{
    if (!e || !out) return 0;
    /* Type GUID all zero = unused */
    int used = 0;
    for (int i = 0; i < 16; ++i) if (e[i]) { used = 1; break; }
    if (!used) return 0;

    memset(out, 0, sizeof(*out));
    memcpy(out->type_guid, e, 16);
    uint64_t start = 0, end = 0;
    for (int i = 0; i < 8; ++i) {
        start |= ((uint64_t)e[32 + i]) << (i * 8);
        end   |= ((uint64_t)e[40 + i]) << (i * 8);
    }
    out->start_lba = start;
    out->sectors = (end >= start) ? (end - start + 1) : 0;
    utf16le_to_ascii(e + 56, out->name, sizeof(out->name));
    out->fs = FS_UNKNOWN;
    return 1;
}

/*
 * MBR and GPT parsing.
 */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "fs_probe.h"

#define FS_MAX_PARTS 8

typedef struct {
    uint64_t start_lba;
    uint64_t sectors;
    uint8_t  type;          /* MBR type, or 0 for GPT */
    uint8_t  type_guid[16]; /* GPT only */
    fs_type_t fs;
    char     name[36];
} fs_part_t;

typedef struct {
    int is_gpt;
    int count;
    fs_part_t parts[FS_MAX_PARTS];
} fs_part_table_t;

int fs_parse_mbr(const uint8_t* sector, fs_part_table_t* out);
/* Returns entry LBA and count. 0 on success. */
int fs_parse_gpt_header(const uint8_t* sector, uint64_t* entry_lba, uint32_t* entry_count, uint32_t* entry_size);
/* Parse one 128-byte GPT entry into a part. Returns 1 if used, 0 if empty. */
int fs_parse_gpt_entry(const uint8_t* entry, fs_part_t* out);

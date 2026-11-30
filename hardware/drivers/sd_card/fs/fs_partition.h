/*
 * MBR and GPT parsing. Returns partition start LBA and size.
 */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "fs_probe.h"

#define FS_MAX_PARTS 8

typedef struct {
    uint32_t start_lba;
    uint32_t sectors;
    uint8_t  type;          /* MBR type byte, or 0 for GPT */
    fs_type_t fs;
    char     name[36];      /* GPT name or empty */
} fs_part_t;

typedef struct {
    int is_gpt;
    int count;
    fs_part_t parts[FS_MAX_PARTS];
} fs_part_table_t;

/* Parse the first sector. For GPT, also needs the sector at LBA 1. */
int fs_parse_mbr(const uint8_t* sector, fs_part_table_t* out);
int fs_parse_gpt_header(const uint8_t* sector, uint32_t* entry_lba, uint32_t* entry_count);

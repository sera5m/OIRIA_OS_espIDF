#pragma once
/*
 * .orp header. Fixed, little-endian, no compression.
 *
 * First 128 bytes are the permission and service block.
 * Next 64 are reserved.
 * Then the manifest and the offsets.
 *
 * The ELF and the assets sit at the offsets. A prereq list,
 * if any, is a small file inside the assets at prereq_off.
 */
#include "esp_err.h"
#include <stddef.h>
#include <stdint.h>

#define ORP_MAGIC "ORP1"

typedef struct __attribute__((packed)) {
    uint32_t caps;            /* AppCapability bits */
    uint32_t services;        /* which subsystems it may call */
    uint32_t reserved_bits[4];
    char     name[32];
    char     ver[16];
    char     dev[32];
    uint8_t  pad[128 - 4 - 4 - 16 - 32 - 16 - 32];
} orp_perms_t;

typedef struct __attribute__((packed)) {
    char        magic[4];
    uint16_t    fmt_ver;
    uint16_t    flags;
    orp_perms_t perms;        /* 128 */
    uint8_t     reserved[64];
    uint32_t    elf_off;
    uint32_t    elf_len;
    uint32_t    assets_off;
    uint32_t    assets_len;
    uint32_t    info_off;     /* optional extra blob */
    uint32_t    info_len;
    uint32_t    prereq_off;   /* offset inside assets, 0 if none */
} orp_header_t;

typedef struct {
    orp_header_t hdr;
    const uint8_t* elf;
    size_t         elf_len;
    const uint8_t* assets;
    size_t         assets_len;
    const uint8_t* info;
    size_t         info_len;
} orp_view_t;

esp_err_t orp_parse(const uint8_t* buf, size_t n, orp_view_t* out);

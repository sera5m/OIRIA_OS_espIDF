#pragma once
/*
 * .orp header. Fixed, little-endian, no compression.
 *
 * First 128 bytes are the permission block.
 * caps is AppCapability. There is no second services field.
 * Next 64 are reserved.
 * Then the offsets.
 */
#include "esp_err.h"
#include <stddef.h>
#include <stdint.h>

#define ORP_MAGIC "ORP1"

typedef struct __attribute__((packed)) {
    uint32_t caps;            /* AppCapability. the services. */
    char     name[32];
    char     ver[16];
    char     dev[32];
    uint8_t  pad[128 - 4 - 32 - 16 - 32];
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
    uint32_t    info_off;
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

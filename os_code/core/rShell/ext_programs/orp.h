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

/* Hardware the app wants. Same names as the device table.
   A set bit means "I need this present or I should not start." */
enum {
    ORP_HW_BMA400    = 1 << 0,
    ORP_HW_MAX30102  = 1 << 1,
    ORP_HW_DS3231    = 1 << 2,
    ORP_HW_IST8310   = 1 << 3,
    ORP_HW_PN532     = 1 << 4,
    ORP_HW_LORA      = 1 << 5,
    ORP_HW_CST816    = 1 << 6,
    ORP_HW_ST7789    = 1 << 7,
    ORP_HW_SD        = 1 << 8,
    ORP_HW_BLE       = 1 << 9,
    ORP_HW_GAUGE     = 1 << 10,
};

typedef struct __attribute__((packed)) {
    uint32_t caps;            /* AppCapability. the services. */
    uint32_t hw;              /* ORP_HW_* bits. the devices. */
    char     name[32];
    char     ver[16];
    char     dev[32];
    uint8_t  pad[128 - 4 - 4 - 32 - 16 - 32];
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

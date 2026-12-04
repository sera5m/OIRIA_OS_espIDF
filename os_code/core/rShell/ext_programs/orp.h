#pragma once
/*
 * .orp is a length-prefixed box. No compression. No zip.
 * Magic "ORP1", then pairs of (tag, length, bytes).
 * Tags: 1 = program.elf, 2 = assets.
 * Standard tools do not open it. The watch reads two lengths and copies.
 */
#include "esp_err.h"
#include <stddef.h>
#include <stdint.h>

#define ORP_TAG_ELF    1
#define ORP_TAG_ASSETS 2

typedef struct {
    uint8_t* elf;
    size_t   elf_len;
    uint8_t* assets;
    size_t   assets_len;
} orp_t;

esp_err_t orp_open(const uint8_t* buf, size_t n, orp_t* out);
void      orp_free(orp_t* p);

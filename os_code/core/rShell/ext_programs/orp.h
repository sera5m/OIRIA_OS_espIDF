#pragma once
/*
 * .orp is a zip. It contains program.elf and assets.zip.
 * That is the whole custom format. ELF stays ELF.
 */
#include "esp_err.h"
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t* elf;
    size_t   elf_len;
    uint8_t* assets;
    size_t   assets_len;
} orp_t;

esp_err_t orp_open(const uint8_t* zip, size_t n, orp_t* out);
void      orp_free(orp_t* p);

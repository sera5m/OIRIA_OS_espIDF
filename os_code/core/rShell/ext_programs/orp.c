#include "orp.h"
#include "esp_log.h"
#include <stdlib.h>
#include <string.h>

/*
 * Walk ZIP local headers (PK\\x03\\x04). Copy program.elf and assets.zip.
 * No general unzip. Those two names are the contract.
 */
static const char* TAG = "orp";

static int find_local(const uint8_t* z, size_t n, size_t* at) {
    for (size_t i = *at; i + 30 < n; ++i) {
        if (z[i] == 'P' && z[i+1] == 'K' && z[i+2] == 3 && z[i+3] == 4) {
            *at = i;
            return 1;
        }
    }
    return 0;
}

static uint8_t* take(const uint8_t* z, size_t n, size_t off, size_t comp, size_t uncomp, int method, size_t* out_n) {
    if (method != 0) { ESP_LOGW(TAG, "entry is compressed; store-only"); return NULL; }
    if (off + comp > n) return NULL;
    uint8_t* b = malloc(uncomp ? uncomp : 1);
    if (!b) return NULL;
    memcpy(b, z + off, comp);
    *out_n = comp;
    return b;
}

esp_err_t orp_open(const uint8_t* zip, size_t n, orp_t* out) {
    if (!zip || !out) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    size_t at = 0;
    while (find_local(zip, n, &at)) {
        uint16_t method = zip[at+8] | (zip[at+9] << 8);
        uint32_t comp = zip[at+18] | (zip[at+19]<<8) | (zip[at+20]<<16) | (zip[at+21]<<24);
        uint32_t uncomp = zip[at+22] | (zip[at+23]<<8) | (zip[at+24]<<16) | (zip[at+25]<<24);
        uint16_t namelen = zip[at+26] | (zip[at+27] << 8);
        uint16_t extra = zip[at+28] | (zip[at+29] << 8);
        size_t name_at = at + 30;
        size_t data_at = name_at + namelen + extra;
        if (name_at + namelen > n) break;
        char name[64] = {0};
        size_t copy = namelen < 63 ? namelen : 63;
        memcpy(name, zip + name_at, copy);
        if (strcmp(name, "program.elf") == 0)
            out->elf = take(zip, n, data_at, comp, uncomp, method, &out->elf_len);
        else if (strcmp(name, "assets.zip") == 0)
            out->assets = take(zip, n, data_at, comp, uncomp, method, &out->assets_len);
        at = data_at + comp;
    }
    if (!out->elf) { orp_free(out); return ESP_ERR_NOT_FOUND; }
    ESP_LOGI(TAG, "elf %u assets %u", (unsigned)out->elf_len, (unsigned)out->assets_len);
    return ESP_OK;
}

void orp_free(orp_t* p) {
    if (!p) return;
    free(p->elf); free(p->assets);
    memset(p, 0, sizeof(*p));
}

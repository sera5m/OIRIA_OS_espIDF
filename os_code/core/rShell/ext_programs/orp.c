#include "orp.h"
#include "esp_log.h"
#include <stdlib.h>
#include <string.h>

/*
 * Layout, little-endian:
 *   4  magic "ORP1"
 *   2  count
 *   repeated:
 *     2  tag
 *     4  length
 *     length bytes
 * Why not zip: inflate is CPU and a library. A length is a copy.
 */
static const char* TAG = "orp";

static uint16_t ru16(const uint8_t* p) { return p[0] | (p[1] << 8); }
static uint32_t ru32(const uint8_t* p) {
    return p[0] | (p[1]<<8) | (p[2]<<16) | (p[3]<<24);
}

esp_err_t orp_open(const uint8_t* buf, size_t n, orp_t* out) {
    if (!buf || !out || n < 6) return ESP_ERR_INVALID_ARG;
    if (memcmp(buf, "ORP1", 4) != 0) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    uint16_t count = ru16(buf + 4);
    size_t at = 6;
    for (uint16_t i = 0; i < count; ++i) {
        if (at + 6 > n) { orp_free(out); return ESP_ERR_INVALID_SIZE; }
        uint16_t tag = ru16(buf + at);
        uint32_t len = ru32(buf + at + 2);
        at += 6;
        if (at + len > n) { orp_free(out); return ESP_ERR_INVALID_SIZE; }
        if (tag == ORP_TAG_ELF || tag == ORP_TAG_ASSETS) {
            uint8_t* b = malloc(len ? len : 1);
            if (!b) { orp_free(out); return ESP_ERR_NO_MEM; }
            memcpy(b, buf + at, len);
            if (tag == ORP_TAG_ELF) { out->elf = b; out->elf_len = len; }
            else { out->assets = b; out->assets_len = len; }
        }
        at += len;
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

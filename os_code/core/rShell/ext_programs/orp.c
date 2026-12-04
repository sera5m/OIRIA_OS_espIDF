#include "orp.h"
#include "esp_log.h"
#include <string.h>

/*
 * Parse only. No copy, no inflate. Offsets are checked against n.
 * The caller uses the view. It does not own the bytes.
 */
static const char* TAG = "orp";

static uint32_t ru32(const uint8_t* p) {
    return p[0] | (p[1]<<8) | (p[2]<<16) | (p[3]<<24);
}
static uint16_t ru16(const uint8_t* p) { return p[0] | (p[1]<<8); }

static int in_range(size_t n, uint32_t off, uint32_t len) {
    return len == 0 || (off < n && (size_t)off + len <= n);
}

esp_err_t orp_parse(const uint8_t* buf, size_t n, orp_view_t* out) {
    if (!buf || !out || n < sizeof(orp_header_t)) return ESP_ERR_INVALID_ARG;
    if (memcmp(buf, ORP_MAGIC, 4) != 0) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    const uint8_t* p = buf;
    memcpy(out->hdr.magic, p, 4);
    out->hdr.fmt_ver = ru16(p + 4);
    out->hdr.flags   = ru16(p + 6);
    memcpy(&out->hdr.perms, p + 8, sizeof(orp_perms_t));
    memcpy(out->hdr.reserved, p + 8 + sizeof(orp_perms_t), 64);
    size_t base = 8 + sizeof(orp_perms_t) + 64; /* magic+ver+flags + 128 + 64 */
    out->hdr.elf_off    = ru32(p + base);
    out->hdr.elf_len    = ru32(p + base + 4);
    out->hdr.assets_off = ru32(p + base + 8);
    out->hdr.assets_len = ru32(p + base + 12);
    out->hdr.info_off   = ru32(p + base + 16);
    out->hdr.info_len   = ru32(p + base + 20);
    out->hdr.prereq_off = ru32(p + base + 24);

    if (!in_range(n, out->hdr.elf_off, out->hdr.elf_len)) return ESP_ERR_INVALID_SIZE;
    if (!in_range(n, out->hdr.assets_off, out->hdr.assets_len)) return ESP_ERR_INVALID_SIZE;
    if (!in_range(n, out->hdr.info_off, out->hdr.info_len)) return ESP_ERR_INVALID_SIZE;

    out->elf = buf + out->hdr.elf_off;
    out->elf_len = out->hdr.elf_len;
    out->assets = out->hdr.assets_len ? buf + out->hdr.assets_off : NULL;
    out->assets_len = out->hdr.assets_len;
    out->info = out->hdr.info_len ? buf + out->hdr.info_off : NULL;
    out->info_len = out->hdr.info_len;

    ESP_LOGI(TAG, "%s %s by %s caps=0x%lx hw=0x%lx",
             out->hdr.perms.name, out->hdr.perms.ver, out->hdr.perms.dev,
             (unsigned long)out->hdr.perms.caps,
             (unsigned long)out->hdr.perms.hw);
    return ESP_OK;
}

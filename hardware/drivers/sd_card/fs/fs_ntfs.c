#include "fs_ntfs.h"
#include "fs_block.h"
#include "esp_log.h"
#include <string.h>

static const char* TAG = "ntfs";

static fs_volume_t* s_vol;
static uint64_t     s_part_lba;
static uint32_t     s_bps;
static uint32_t     s_spc;
static uint64_t     s_mft_lcn;
static uint32_t     s_mft_size;
static int          s_mounted;

static uint16_t r16(const uint8_t* p) { return p[0] | (p[1] << 8); }
static uint32_t r32(const uint8_t* p) { return r16(p) | ((uint32_t)r16(p+2) << 16); }
static uint64_t r64(const uint8_t* p) { return r32(p) | ((uint64_t)r32(p+4) << 32); }

static esp_err_t read_lba(uint64_t lba, void* buf, size_t n) {
    return fs_block_read(&s_vol->block, s_part_lba + lba, buf, n);
}

static esp_err_t read_cluster(uint64_t lcn, void* buf) {
    return read_lba(lcn * s_spc, buf, s_spc);
}

esp_err_t fs_ntfs_mount(fs_volume_t* vol, const fs_part_t* part) {
    if (!vol || !part) return ESP_ERR_INVALID_ARG;
    if (s_mounted) return ESP_OK;
    uint8_t boot[512];
    if (fs_block_read(&vol->block, part->start_lba, boot, 1) != ESP_OK)
        return ESP_FAIL;
    if (memcmp(boot + 3, "NTFS    ", 8) != 0) return ESP_ERR_NOT_FOUND;

    s_vol = vol;
    s_part_lba = part->start_lba;
    s_bps = r16(boot + 0x0B);
    s_spc = boot[0x0D];
    s_mft_lcn = r64(boot + 0x30);
    int8_t cpr = (int8_t)boot[0x40];
    s_mft_size = (cpr < 0) ? (1u << (uint8_t)(-cpr)) : (uint32_t)cpr * s_spc * s_bps;
    if (s_bps != 512 || s_spc == 0 || s_mft_size < 512 || s_mft_size > 4096) {
        ESP_LOGE(TAG, "unsupported geometry bps=%u spc=%u mft=%u", s_bps, s_spc, s_mft_size);
        return ESP_ERR_NOT_SUPPORTED;
    }
    s_mounted = 1;
    ESP_LOGI(TAG, "mounted mft_lcn=%llu record=%u", (unsigned long long)s_mft_lcn, s_mft_size);
    return ESP_OK;
}

static esp_err_t read_mft(uint64_t no, uint8_t* rec) {
    uint64_t byte_off = no * s_mft_size;
    uint64_t lcn = s_mft_lcn + (byte_off / (s_spc * s_bps));
    uint32_t off = (uint32_t)(byte_off % (s_spc * s_bps));
    uint8_t cl[4096];
    if (s_spc * s_bps > sizeof(cl)) return ESP_ERR_NOT_SUPPORTED;
    if (read_cluster(lcn, cl) != ESP_OK) return ESP_FAIL;
    if (off + s_mft_size > s_spc * s_bps) return ESP_ERR_NOT_SUPPORTED;
    memcpy(rec, cl + off, s_mft_size);
    if (memcmp(rec, "FILE", 4) != 0) return ESP_FAIL;
    return ESP_OK;
}

/* Decode a simple single-run non-resident attribute into a cluster. */
static int run_first_lcn(const uint8_t* run, uint64_t* lcn, uint64_t* len) {
    if (!run || !*run) return 0;
    uint8_t hdr = *run++;
    int llen = hdr & 0x0F;
    int olen = (hdr >> 4) & 0x0F;
    if (!llen || !olen) return 0;
    uint64_t l = 0, o = 0;
    for (int i = 0; i < llen; ++i) l |= ((uint64_t)run[i]) << (8 * i);
    run += llen;
    for (int i = 0; i < olen; ++i) o |= ((uint64_t)run[i]) << (8 * i);
    if (olen && (run[-1] & 0x80)) {
        uint64_t sign = 1ull << (olen * 8 - 1);
        if (o & sign) o |= ~((1ull << (olen * 8)) - 1);
    }
    *len = l;
    *lcn = o;
    return 1;
}

static const uint8_t* find_attr(const uint8_t* rec, uint32_t type) {
    uint16_t off = r16(rec + 0x14);
    while (off + 8 < s_mft_size) {
        uint32_t t = r32(rec + off);
        uint32_t len = r32(rec + off + 4);
        if (t == 0xFFFFFFFF || len < 8) break;
        if (t == type) return rec + off;
        off += len;
    }
    return NULL;
}

esp_err_t fs_ntfs_list_root(ntfs_dir_t* out) {
    if (!s_mounted || !out) return ESP_ERR_INVALID_STATE;
    memset(out, 0, sizeof(*out));
    uint8_t rec[4096];
    if (read_mft(5, rec) != ESP_OK) return ESP_FAIL; /* root is MFT 5 */
    const uint8_t* idx = find_attr(rec, 0x90); /* $INDEX_ROOT */
    if (!idx) return ESP_ERR_NOT_FOUND;
    uint8_t nonres = idx[8];
    if (nonres) return ESP_ERR_NOT_SUPPORTED; /* large dir needs $INDEX_ALLOCATION */
    uint16_t val_off = r16(idx + 0x14);
    const uint8_t* index = idx + val_off;
    uint32_t entries_off = r32(index + 0x10); /* relative to index header start... */
    /* index header is at val; entries start at 0x18 into the header for a simple root */
    const uint8_t* e = index + 0x18;
    const uint8_t* end = idx + r32(idx + 4);
    while (e + 16 < end && out->count < NTFS_LIST_MAX) {
        uint64_t mref = r64(e);
        uint16_t elen = r16(e + 8);
        uint16_t flags = r16(e + 12);
        if (elen < 16) break;
        if (flags & 0x02) break; /* last entry */
        uint8_t nlen = e[0x50];
        if (nlen && nlen < NTFS_NAME_MAX && e + 0x52 + nlen * 2 < end) {
            ntfs_dirent_t* d = &out->entries[out->count];
            for (int i = 0; i < nlen && i < NTFS_NAME_MAX - 1; ++i)
                d->name[i] = e[0x52 + i * 2];
            d->name[nlen] = 0;
            d->mft_no = mref & 0xFFFFFFFFFFFFull;
            d->size = r64(e + 0x40);
            d->is_dir = (e[0x51] & 0x10) ? 1 : 0;
            if (d->name[0] != '.' && d->name[0] != '$') out->count++;
        }
        e += elen;
    }
    return ESP_OK;
}

esp_err_t fs_ntfs_read(uint64_t mft_no, uint64_t offset, void* buf, size_t len, size_t* got) {
    if (!s_mounted || !buf) return ESP_ERR_INVALID_STATE;
    if (got) *got = 0;
    uint8_t rec[4096];
    if (read_mft(mft_no, rec) != ESP_OK) return ESP_FAIL;
    const uint8_t* data = find_attr(rec, 0x80);
    if (!data) return ESP_ERR_NOT_FOUND;
    uint8_t nonres = data[8];
    if (!nonres) {
        uint32_t vlen = r32(data + 0x10);
        uint16_t voff = r16(data + 0x14);
        if (offset >= vlen) return ESP_OK;
        size_t n = len;
        if (offset + n > vlen) n = (size_t)(vlen - offset);
        memcpy(buf, data + voff + offset, n);
        if (got) *got = n;
        return ESP_OK;
    }
    uint64_t lcn = 0, rlen = 0;
    uint16_t run_off = r16(data + 0x20);
    if (!run_first_lcn(data + run_off, &lcn, &rlen)) return ESP_ERR_NOT_SUPPORTED;
    uint64_t data_size = r64(data + 0x30);
    if (offset >= data_size) return ESP_OK;
    size_t n = len;
    if (offset + n > data_size) n = (size_t)(data_size - offset);
    uint64_t cluster_bytes = (uint64_t)s_spc * s_bps;
    uint64_t cl = lcn + (offset / cluster_bytes);
    uint32_t in = (uint32_t)(offset % cluster_bytes);
    uint8_t clbuf[4096];
    if (cluster_bytes > sizeof(clbuf)) return ESP_ERR_NOT_SUPPORTED;
    if (read_cluster(cl, clbuf) != ESP_OK) return ESP_FAIL;
    size_t chunk = n;
    if (in + chunk > cluster_bytes) chunk = (size_t)(cluster_bytes - in);
    memcpy(buf, clbuf + in, chunk);
    if (got) *got = chunk;
    return ESP_OK;
}

esp_err_t fs_ntfs_write(uint64_t mft_no, uint64_t offset, const void* buf, size_t len) {
    (void)mft_no; (void)offset; (void)buf; (void)len;
    ESP_LOGW(TAG, "write is a stub: journal and allocation are not implemented");
    return ESP_ERR_NOT_SUPPORTED;
}

int fs_ntfs_mounted(void) { return s_mounted; }

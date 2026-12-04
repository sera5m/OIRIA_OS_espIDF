#include "pn532.h"
#include "i2c_bus.h"
#include "esp_log.h"
#include "driver/i2c_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>
#include <string.h>

/*
 * PN532 over I2C 0x24.
 * Frame: 00 00 FF LEN LCS TFI PD ... DCS 00.
 * InDataExchange (0x40) carries the card command. The chip does the
 * Classic crypto when the payload is an auth (0x60/0x61).
 * Why: a UID is not the card. Apps need the bytes.
 * Connection: hrs_pn532.h. Bus from i2c_bus_get. Files via fopen.
 */
static const char* TAG = "pn532";
static dev_sm_t s = DEV_SM_IDLE;
static i2c_master_dev_handle_t s_dev;
static uint8_t s_uid[NFC_UID_MAX];
static uint8_t s_uid_len;

static esp_err_t write_cmd(uint8_t cmd, const uint8_t* data, uint8_t n) {
    uint8_t frame[80];
    uint8_t len = (uint8_t)(2 + n);
    frame[0] = 0x00; frame[1] = 0x00; frame[2] = 0xFF;
    frame[3] = len; frame[4] = (uint8_t)(~len + 1);
    frame[5] = 0xD4; frame[6] = cmd;
    uint8_t sum = (uint8_t)(0xD4 + cmd);
    for (uint8_t i = 0; i < n; ++i) { frame[7 + i] = data[i]; sum = (uint8_t)(sum + data[i]); }
    frame[7 + n] = (uint8_t)(~sum + 1);
    frame[8 + n] = 0x00;
    return i2c_master_transmit(s_dev, frame, 9 + n, 100);
}

static esp_err_t read_resp(uint8_t* out, size_t cap, size_t* got) {
    for (int i = 0; i < 30; ++i) {
        uint8_t st = 0;
        if (i2c_master_receive(s_dev, &st, 1, 50) == ESP_OK && (st & 1)) break;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    uint8_t buf[80];
    if (i2c_master_receive(s_dev, buf, sizeof(buf), 150) != ESP_OK) return ESP_FAIL;
    if (buf[1] != 0x00 || buf[2] != 0x00 || buf[3] != 0xFF) return ESP_FAIL;
    uint8_t len = buf[4];
    if (len < 2) return ESP_FAIL;
    size_t n = (size_t)(len - 2);
    if (n > cap) n = cap;
    memcpy(out, buf + 7, n);
    if (got) *got = n;
    return ESP_OK;
}

static esp_err_t exchange(const uint8_t* in, uint8_t n, uint8_t* out, size_t cap, size_t* got) {
    uint8_t payload[70] = { 0x01 }; /* target 1 */
    if (n > sizeof(payload) - 1) return ESP_ERR_INVALID_ARG;
    memcpy(payload + 1, in, n);
    if (write_cmd(0x40, payload, (uint8_t)(1 + n)) != ESP_OK) return ESP_FAIL;
    uint8_t resp[70]; size_t rn = 0;
    if (read_resp(resp, sizeof(resp), &rn) != ESP_OK || rn < 1) return ESP_FAIL;
    if (resp[0] != 0x00) return ESP_FAIL; /* status */
    size_t m = rn - 1;
    if (m > cap) m = cap;
    if (out && m) memcpy(out, resp + 1, m);
    if (got) *got = m;
    return ESP_OK;
}

esp_err_t pn532_probe(void* ctx) {
    (void)ctx;
    s = DEV_SM_PROBE;
    i2c_master_bus_handle_t bus = i2c_bus_get();
    if (!bus) { s = DEV_SM_ERROR; return ESP_ERR_NOT_FOUND; }
    i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = 0x24,
        .scl_speed_hz = 100000,
    };
    if (i2c_master_bus_add_device(bus, &cfg, &s_dev) != ESP_OK) {
        s = DEV_SM_ERROR; return ESP_ERR_NOT_FOUND;
    }
    uint8_t sam[2] = { 0x01, 0x00 }; /* normal mode, no timeout */
    write_cmd(0x14, sam, 2); /* SAMConfiguration */
    uint8_t ignore[8]; size_t ig = 0; read_resp(ignore, sizeof(ignore), &ig);
    if (write_cmd(0x02, NULL, 0) != ESP_OK) { s = DEV_SM_ERROR; return ESP_ERR_NOT_FOUND; }
    uint8_t resp[8]; size_t n = 0;
    if (read_resp(resp, sizeof(resp), &n) != ESP_OK || n < 4) {
        s = DEV_SM_ERROR; return ESP_ERR_NOT_FOUND;
    }
    s = DEV_SM_READY;
    ESP_LOGI(TAG, "ic=%u ver=%u.%u", resp[0], resp[1], resp[2]);
    return ESP_OK;
}

esp_err_t pn532_poll_tag(uint8_t* uid, size_t cap, size_t* uid_len) {
    if (s != DEV_SM_READY) return ESP_ERR_INVALID_STATE;
    uint8_t arg[3] = { 1, 0x00, 0x00 };
    if (write_cmd(0x4A, arg, 3) != ESP_OK) return ESP_FAIL;
    uint8_t resp[32]; size_t n = 0;
    if (read_resp(resp, sizeof(resp), &n) != ESP_OK || n < 7) return ESP_ERR_NOT_FOUND;
    s_uid_len = resp[5];
    if (s_uid_len > NFC_UID_MAX) s_uid_len = NFC_UID_MAX;
    memcpy(s_uid, resp + 6, s_uid_len);
    if (uid && cap) {
        size_t c = s_uid_len < cap ? s_uid_len : cap;
        memcpy(uid, s_uid, c);
    }
    if (uid_len) *uid_len = s_uid_len;
    return ESP_OK;
}

esp_err_t pn532_classic_auth(uint8_t block, const uint8_t key[6], int key_b) {
    if (s != DEV_SM_READY || !key || s_uid_len < 4) return ESP_ERR_INVALID_STATE;
    uint8_t cmd[12] = { key_b ? 0x61 : 0x60, block };
    memcpy(cmd + 2, key, 6);
    memcpy(cmd + 8, s_uid, 4);
    return exchange(cmd, 12, NULL, 0, NULL);
}

esp_err_t pn532_classic_read(uint8_t block, uint8_t out[16]) {
    uint8_t cmd[2] = { 0x30, block };
    size_t n = 0;
    esp_err_t e = exchange(cmd, 2, out, 16, &n);
    return (e == ESP_OK && n >= 16) ? ESP_OK : ESP_FAIL;
}

esp_err_t pn532_classic_write(uint8_t block, const uint8_t in[16]) {
    uint8_t cmd[18] = { 0xA0, block };
    memcpy(cmd + 2, in, 16);
    return exchange(cmd, 18, NULL, 0, NULL);
}

esp_err_t pn532_ul_read(uint8_t page, uint8_t out[4]) {
    uint8_t cmd[2] = { 0x30, page };
    uint8_t buf[16]; size_t n = 0;
    esp_err_t e = exchange(cmd, 2, buf, 16, &n);
    if (e != ESP_OK || n < 4) return ESP_FAIL;
    memcpy(out, buf, 4);
    return ESP_OK;
}

esp_err_t pn532_ul_write(uint8_t page, const uint8_t in[4]) {
    uint8_t cmd[6] = { 0xA2, page };
    memcpy(cmd + 2, in, 4);
    return exchange(cmd, 6, NULL, 0, NULL);
}

esp_err_t pn532_dump_read(nfc_dump_t* out, const uint8_t* key, int key_b) {
    if (!out) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    if (pn532_poll_tag(out->uid, NFC_UID_MAX, NULL) != ESP_OK) return ESP_ERR_NOT_FOUND;
    out->uid_len = s_uid_len;
    /* Try Classic first. A failed auth means Ultralight. */
    if (key && pn532_classic_auth(0, key, key_b) == ESP_OK) {
        out->kind = NFC_CLASSIC;
        out->units = NFC_CLASSIC_BLOCKS;
        for (uint8_t b = 0; b < NFC_CLASSIC_BLOCKS; ++b) {
            if ((b % 4) == 0 && pn532_classic_auth(b, key, key_b) != ESP_OK) continue;
            pn532_classic_read(b, out->data + b * NFC_BLOCK);
        }
        return ESP_OK;
    }
    out->kind = NFC_ULTRALIGHT;
    out->units = NFC_UL_PAGES;
    for (uint8_t p = 0; p < NFC_UL_PAGES; ++p) {
        if (pn532_ul_read(p, out->data + p * NFC_PAGE) != ESP_OK) break;
    }
    return ESP_OK;
}

esp_err_t pn532_dump_write(const nfc_dump_t* in, const uint8_t* key, int key_b) {
    if (!in) return ESP_ERR_INVALID_ARG;
    if (pn532_poll_tag(NULL, 0, NULL) != ESP_OK) return ESP_ERR_NOT_FOUND;
    if (in->kind == NFC_CLASSIC) {
        if (!key) return ESP_ERR_INVALID_ARG;
        for (uint8_t b = 0; b < in->units && b < NFC_CLASSIC_BLOCKS; ++b) {
            if ((b % 4) == 3) continue; /* skip trailer unless you mean to */
            if ((b % 4) == 0 && pn532_classic_auth(b, key, key_b) != ESP_OK) return ESP_FAIL;
            if (pn532_classic_write(b, in->data + b * NFC_BLOCK) != ESP_OK) return ESP_FAIL;
        }
        return ESP_OK;
    }
    if (in->kind == NFC_ULTRALIGHT) {
        for (uint8_t p = 4; p < in->units && p < NFC_UL_PAGES; ++p) { /* skip UID pages */
            if (pn532_ul_write(p, in->data + p * NFC_PAGE) != ESP_OK) return ESP_FAIL;
        }
        return ESP_OK;
    }
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t nfc_dump_save(const nfc_dump_t* d, const char* path) {
    if (!d || !path) return ESP_ERR_INVALID_ARG;
    FILE* f = fopen(path, "w");
    if (!f) return ESP_FAIL;
    fprintf(f, "NFC1 %u %u\n", (unsigned)d->kind, (unsigned)d->uid_len); /* .nfc, not text */
    for (uint8_t i = 0; i < d->uid_len; ++i) fprintf(f, "%02x", d->uid[i]);
    fprintf(f, "\n%u\n", (unsigned)d->units);
    for (uint16_t u = 0; u < d->units; ++u) {
        uint8_t sz = d->kind == NFC_CLASSIC ? NFC_BLOCK : NFC_PAGE;
        fprintf(f, "%u ", (unsigned)u);
        for (uint8_t i = 0; i < sz; ++i) fprintf(f, "%02x", d->data[u * sz + i]);
        fprintf(f, "\n");
    }
    fclose(f);
    return ESP_OK;
}

esp_err_t nfc_dump_load(nfc_dump_t* d, const char* path) {
    if (!d || !path) return ESP_ERR_INVALID_ARG;
    FILE* f = fopen(path, "r");
    if (!f) return ESP_FAIL;
    memset(d, 0, sizeof(*d));
    unsigned kind = 0, ulen = 0, units = 0;
    if (fscanf(f, "NFC1 %u %u\n", &kind, &ulen) != 2) { fclose(f); return ESP_FAIL; }
    d->kind = (nfc_kind_t)kind;
    d->uid_len = (uint8_t)ulen;
    for (unsigned i = 0; i < ulen && i < NFC_UID_MAX; ++i) {
        unsigned b = 0; fscanf(f, "%02x", &b); d->uid[i] = (uint8_t)b;
    }
    fscanf(f, "\n%u\n", &units);
    d->units = (uint16_t)units;
    uint8_t sz = d->kind == NFC_CLASSIC ? NFC_BLOCK : NFC_PAGE;
    for (unsigned u = 0; u < units; ++u) {
        unsigned idx = 0; fscanf(f, "%u", &idx);
        for (uint8_t i = 0; i < sz; ++i) {
            unsigned b = 0; fscanf(f, "%02x", &b);
            d->data[u * sz + i] = (uint8_t)b;
        }
    }
    fclose(f);
    return ESP_OK;
}

dev_sm_t pn532_state(void) { return s; }

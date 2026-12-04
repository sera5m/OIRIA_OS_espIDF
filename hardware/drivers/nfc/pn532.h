#pragma once
/*
 * PN532 read and write for the common open tag types.
 * Classic: auth with a key you supply, then block read/write.
 * Ultralight/NTAG: page read/write.
 * Dump files live on SD or /sys. The file is the edit surface.
 * DESFire and other keyed session cards are not handled.
 */
#include "esp_err.h"
#include "dev_sm.h"
#include <stddef.h>
#include <stdint.h>

#define NFC_UID_MAX 10
#define NFC_CLASSIC_BLOCKS 64
#define NFC_UL_PAGES 48
#define NFC_BLOCK 16
#define NFC_PAGE 4

typedef enum { NFC_NONE = 0, NFC_CLASSIC, NFC_ULTRALIGHT } nfc_kind_t;

typedef struct {
    nfc_kind_t kind;
    uint8_t uid[NFC_UID_MAX];
    uint8_t uid_len;
    uint16_t units;                 /* blocks or pages */
    uint8_t data[NFC_CLASSIC_BLOCKS * NFC_BLOCK];
} nfc_dump_t;

esp_err_t pn532_probe(void* ctx);
esp_err_t pn532_poll_tag(uint8_t* uid, size_t cap, size_t* uid_len);
dev_sm_t  pn532_state(void);

/* Classic. key is 6 bytes. key_b selects key B. */
esp_err_t pn532_classic_auth(uint8_t block, const uint8_t key[6], int key_b);
esp_err_t pn532_classic_read(uint8_t block, uint8_t out[16]);
esp_err_t pn532_classic_write(uint8_t block, const uint8_t in[16]);

/* Ultralight / NTAG. */
esp_err_t pn532_ul_read(uint8_t page, uint8_t out[4]);
esp_err_t pn532_ul_write(uint8_t page, const uint8_t in[4]);

/* Pull a dump off the tag. Classic uses the supplied key for every sector. */
esp_err_t pn532_dump_read(nfc_dump_t* out, const uint8_t* key, int key_b);
/* Write a dump back. Classic uses the supplied key. */
esp_err_t pn532_dump_write(const nfc_dump_t* in, const uint8_t* key, int key_b);

/* File is the edit surface. Hex text. SD or /sys. */
esp_err_t nfc_dump_save(const nfc_dump_t* d, const char* path);
esp_err_t nfc_dump_load(nfc_dump_t* d, const char* path);

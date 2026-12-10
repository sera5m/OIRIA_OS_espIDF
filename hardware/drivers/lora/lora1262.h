#pragma once
/*
 * LoRa1262 (SX1262) on SPI2, same bus as the microSD, own CS.
 * Messenger base: config, send, receive into a buffer, continuous RX,
 * continuous TX, RSSI and SNR. Apps call these. They do not touch SPI.
 */
#include "esp_err.h"
#include "dev_sm.h"
#include <stddef.h>
#include <stdint.h>

esp_err_t lora1262_probe(void* ctx);
esp_err_t lora1262_config(uint32_t freq_hz, uint8_t sf, uint32_t bw_hz);
esp_err_t lora1262_send(const uint8_t* payload, size_t n);
/* Start TX and return. DIO1 goes high on TX_DONE. Does not spin. */
esp_err_t lora1262_send_arm(const uint8_t* payload, size_t n);
int lora1262_tx_done(void);
esp_err_t lora1262_recv(uint8_t* buf, size_t cap, size_t* got, uint32_t timeout_ms);
esp_err_t lora1262_rx_continuous(void);
esp_err_t lora1262_poll(uint8_t* buf, size_t cap, size_t* got);
esp_err_t lora1262_tx_continuous(void);
esp_err_t lora1262_set_standby(void);
int       lora1262_rssi(void);
int       lora1262_snr(void);
dev_sm_t  lora1262_state(void);

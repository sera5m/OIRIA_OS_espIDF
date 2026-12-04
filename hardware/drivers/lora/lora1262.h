#pragma once
/*
 * LoRa1262 (SX1262). SPI.
 * Why: BOM radio. Long-range send is a tool feature on the same device.
 * How: state machine. Probe reads a status register once the SPI bus is owned.
 * Connection: hrs_lora.h already exists. This supplies the probe.
 * Stub: no TX/RX. Probe only.
 */
#include "esp_err.h"
#include "dev_sm.h"
esp_err_t lora1262_probe(void* ctx);
dev_sm_t  lora1262_state(void);

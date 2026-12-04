#pragma once
/*
 * PN532 NFC. I2C 0x24 on the BOM breakout.
 * Why: BOM has it. Tag read is a tool feature on the same device.
 * How: state machine. Probe is an address ack. Full frame protocol is later.
 * Connection: hrs_pn532.h. Absent is optional.
 * Stub: no ISO14443. Probe only.
 */
#include "esp_err.h"
#include "dev_sm.h"
esp_err_t pn532_probe(void* ctx);
dev_sm_t  pn532_state(void);

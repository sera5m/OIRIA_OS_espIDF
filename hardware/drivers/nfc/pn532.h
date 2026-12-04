#pragma once
#include "esp_err.h"
#include "dev_sm.h"
#include <stddef.h>
esp_err_t pn532_probe(void* ctx);
esp_err_t pn532_poll_tag(uint8_t* uid, size_t cap, size_t* uid_len);
dev_sm_t  pn532_state(void);

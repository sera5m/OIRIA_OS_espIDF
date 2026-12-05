#pragma once
#include "esp_err.h"
esp_err_t app_fetch_orp(const char* url, const char* dest);
esp_err_t app_fetch_named(const char* name, const char* dest);

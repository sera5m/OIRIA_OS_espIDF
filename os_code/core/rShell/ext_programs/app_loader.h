#pragma once
/*
 * App loader. One door for a .orp.
 * Reads the file, parses the header, asks the hardware check,
 * and only then hands the ELF to the existing loader.
 */
#include "esp_err.h"

esp_err_t app_load_orp(const char* path);

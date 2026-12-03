#pragma once
/*
 * HTTP GET to a file. One function. aria2 is not here.
 */
#include "esp_err.h"

esp_err_t fs_http_get(const char* url, const char* dest_path);

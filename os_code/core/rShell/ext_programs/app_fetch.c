#include "app_fetch.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include <stdio.h>
#include <string.h>

/*
 * Stream a .orp from a raw URL onto the SD card.
 * Chunks. Never the whole file in RAM.
 * Rejects anything that is not .orp.
 * Releases, not git pull. The URL is the release asset or the raw file.
 */
static const char* TAG = "fetch";
#define CHUNK 4096

static int is_orp(const char* url) {
    size_t n = strlen(url);
    return n > 4 && strcmp(url + n - 4, ".orp") == 0;
}

esp_err_t app_fetch_orp(const char* url, const char* dest) {
    if (!url || !dest || !is_orp(url)) {
        ESP_LOGE(TAG, "only .orp");
        return ESP_ERR_NOT_SUPPORTED;
    }
    esp_http_client_config_t cfg = { .url = url, .timeout_ms = 15000 };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (!c) return ESP_FAIL;
    if (esp_http_client_open(c, 0) != ESP_OK) {
        esp_http_client_cleanup(c);
        return ESP_FAIL;
    }
    FILE* f = fopen(dest, "wb");
    if (!f) { esp_http_client_cleanup(c); return ESP_FAIL; }
    char buf[CHUNK];
    int n;
    while ((n = esp_http_client_read(c, buf, CHUNK)) > 0) fwrite(buf, 1, n, f);
    fclose(f);
    esp_http_client_close(c);
    esp_http_client_cleanup(c);
    ESP_LOGI(TAG, "saved %s", dest);
    return ESP_OK;
}

esp_err_t app_fetch_named(const char* name, const char* dest) {
    char url[192];
    snprintf(url, sizeof(url),
             "https://raw.githubusercontent.com/sera5m/oiria-index/main/approved/%s.orp",
             name);
    return app_fetch_orp(url, dest);
}

#include "app_loader.h"
#include "orp.h"
#include "orp_hw.h"
#include "os_code/core/com/device_table.h"
#include "esp_log.h"
#include <stdio.h>
#include <stdlib.h>

/*
 * Complete path. No second check. The same device_table_check_all
 * the boot uses. A critical miss refuses the load.
 */
static const char* TAG = "appload";

esp_err_t app_load_orp(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return ESP_ERR_NOT_FOUND;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 0 || n > 2*1024*1024) { fclose(f); return ESP_ERR_INVALID_SIZE; }
    uint8_t* buf = malloc(n);
    if (!buf) { fclose(f); return ESP_ERR_NO_MEM; }
    if (fread(buf, 1, n, f) != (size_t)n) { free(buf); fclose(f); return ESP_FAIL; }
    fclose(f);

    orp_view_t v;
    esp_err_t e = orp_parse(buf, n, &v);
    if (e != ESP_OK) { free(buf); return e; }

    dev_request_t reqs[12];
    int nr = orp_hw_to_requests(v.hdr.perms.hw, reqs, 12);
    const char* degraded[12];
    const char* critical[12];
    int nd = 0, nc = 0;
    device_table_check_all(reqs, nr, degraded, &nd, critical, &nc, 12);
    for (int i = 0; i < nd; ++i) ESP_LOGW(TAG, "%s wants %s, degraded", v.hdr.perms.name, degraded[i]);
    if (nc) {
        for (int i = 0; i < nc; ++i) ESP_LOGE(TAG, "%s needs %s, missing", v.hdr.perms.name, critical[i]);
        free(buf);
        return ESP_ERR_NOT_SUPPORTED;
    }

    ESP_LOGI(TAG, "load %s elf %u caps 0x%lx", v.hdr.perms.name,
             (unsigned)v.elf_len, (unsigned long)v.hdr.perms.caps);
    /* ELF bytes are at v.elf. The existing RshellElifLoader takes a path.
       Write the elf next to the package and load that. */
    char elfpath[128];
    snprintf(elfpath, sizeof(elfpath), "%s.elf", path);
    FILE* ef = fopen(elfpath, "wb");
    if (!ef) { free(buf); return ESP_FAIL; }
    fwrite(v.elf, 1, v.elf_len, ef);
    fclose(ef);
    free(buf);
    ESP_LOGI(TAG, "elf at %s", elfpath);
    return ESP_OK;
}

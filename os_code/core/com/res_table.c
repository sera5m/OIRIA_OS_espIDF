#include "res_table.h"
#include "esp_log.h"
#include <stdio.h>
#include <string.h>

static const char* TAG = "res";

#define RES_MAX 48
#define RES_NAME 24

typedef struct {
    char name[RES_NAME];
    uint8_t kind;
    int id;
    int used;
} res_row_t;

static res_row_t rows[RES_MAX];

static int exclusive(res_kind_t kind)
{
    return kind == RES_GPIO || kind == RES_WIRELESS;
}

static const char* kind_name(uint8_t kind)
{
    switch (kind) {
        case RES_POOL: return "pool";
        case RES_PIPE: return "pipe";
        case RES_GPIO: return "gpio";
        case RES_WIRELESS: return "wireless";
        case RES_SD: return "sd";
        case RES_WAKE: return "wake";
        default: return "?";
    }
}

esp_err_t res_claim(const char* app, res_kind_t kind, int id)
{
    int free_i = -1;
    if (!app || !app[0] || kind == 0) return ESP_ERR_INVALID_ARG;
    for (int i = 0; i < RES_MAX; ++i) {
        if (!rows[i].used) {
            if (free_i < 0) free_i = i;
            continue;
        }
        if (rows[i].kind != (uint8_t)kind || rows[i].id != id) continue;
        if (strncmp(rows[i].name, app, RES_NAME) == 0) return ESP_OK;
        if (exclusive(kind)) {
            ESP_LOGW(TAG, "%s %d held by '%s', refused '%s'",
                     kind_name(kind), id, rows[i].name, app);
            return ESP_ERR_INVALID_STATE;
        }
    }
    if (free_i < 0) {
        ESP_LOGE(TAG, "table full, '%s' %s %d not recorded", app, kind_name(kind), id);
        return ESP_ERR_NO_MEM;
    }
    memset(&rows[free_i], 0, sizeof(rows[free_i]));
    strncpy(rows[free_i].name, app, RES_NAME - 1);
    rows[free_i].kind = (uint8_t)kind;
    rows[free_i].id = id;
    rows[free_i].used = 1;
    ESP_LOGI(TAG, "'%s' holds %s %d", app, kind_name(kind), id);
    return ESP_OK;
}

void res_release_app(const char* app)
{
    if (!app) return;
    for (int i = 0; i < RES_MAX; ++i) {
        if (rows[i].used && strncmp(rows[i].name, app, RES_NAME) == 0)
            rows[i].used = 0;
    }
}

void res_release(const char* app, res_kind_t kind, int id)
{
    if (!app) return;
    for (int i = 0; i < RES_MAX; ++i) {
        if (!rows[i].used || rows[i].kind != (uint8_t)kind || rows[i].id != id)
            continue;
        if (strncmp(rows[i].name, app, RES_NAME) == 0)
            rows[i].used = 0;
    }
}

int res_owner(res_kind_t kind, int id, char* name, size_t n)
{
    for (int i = 0; i < RES_MAX; ++i) {
        if (!rows[i].used || rows[i].kind != (uint8_t)kind || rows[i].id != id)
            continue;
        if (name && n) {
            strncpy(name, rows[i].name, n - 1);
            name[n - 1] = 0;
        }
        return 1;
    }
    return 0;
}

int res_dump(char* out, size_t n)
{
    int count = 0;
    size_t used = 0;
    if (out && n) out[0] = 0;
    for (int i = 0; i < RES_MAX; ++i) {
        if (!rows[i].used) continue;
        count++;
        if (!out || used + 1 >= n) continue;
        int w = snprintf(out + used, n - used, "%s %s %d\n",
                         rows[i].name, kind_name(rows[i].kind), rows[i].id);
        if (w < 0) break;
        if ((size_t)w >= n - used) { used = n - 1; break; }
        used += (size_t)w;
    }
    return count;
}

#include "fs_api.h"
#include "fs_lwext4.h"
#include "ext4.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include <stdio.h>
#include <string.h>

static const char* TAG = "fsapi";

#define FS_Q_LEN 8
#define FS_FD_MAX 4

typedef struct {
    FILE* f;
    ext4_file ef;
    int   ext4;
    int   used;
} fs_slot_t;

static QueueHandle_t s_q;
static fs_slot_t     s_fd[FS_FD_MAX];
static SemaphoreHandle_t s_mu;

static int slot_alloc(void) {
    for (int i = 0; i < FS_FD_MAX; ++i) {
        if (!s_fd[i].used) { s_fd[i].used = 1; s_fd[i].f = NULL; s_fd[i].ext4 = 0; return i; }
    }
    return -1;
}

static void run_one(fs_req_t* r) {
    r->result = ESP_OK;
    r->got = 0;
    switch (r->op) {
        case FS_OP_OPEN: {
            const char* mode = r->flags == 1 ? "wb" : r->flags == 2 ? "ab" : "rb";
            int fd = slot_alloc();
            if (fd < 0) { r->result = ESP_ERR_NO_MEM; r->fd = -1; break; }
            if (r->path && strncmp(r->path, "/ext4/", 6) == 0 && fs_lwext4_mounted()) {
                if (ext4_fopen(&s_fd[fd].ef, r->path, mode) != EOK) {
                    s_fd[fd].used = 0; r->result = ESP_FAIL; r->fd = -1; break;
                }
                s_fd[fd].ext4 = 1;
            } else {
                FILE* f = fopen(r->path, mode);
                if (!f) { s_fd[fd].used = 0; r->result = ESP_FAIL; r->fd = -1; break; }
                s_fd[fd].f = f;
            }
            r->fd = fd;
            break;
        }
        case FS_OP_READ: {
            if (r->fd < 0 || r->fd >= FS_FD_MAX || !s_fd[r->fd].used) { r->result = ESP_ERR_INVALID_ARG; break; }
            if (s_fd[r->fd].ext4) {
                size_t n = 0;
                if (ext4_fread(&s_fd[r->fd].ef, r->buf, r->len, &n) != EOK) r->result = ESP_FAIL;
                r->got = n;
            } else r->got = fread(r->buf, 1, r->len, s_fd[r->fd].f);
            break;
        }
        case FS_OP_WRITE: {
            if (r->fd < 0 || r->fd >= FS_FD_MAX || !s_fd[r->fd].used) { r->result = ESP_ERR_INVALID_ARG; break; }
            if (s_fd[r->fd].ext4) {
                size_t n = 0;
                if (ext4_fwrite(&s_fd[r->fd].ef, r->buf, r->len, &n) != EOK) r->result = ESP_FAIL;
                r->got = n;
            } else r->got = fwrite(r->buf, 1, r->len, s_fd[r->fd].f);
            break;
        }
        case FS_OP_CLOSE: {
            if (r->fd < 0 || r->fd >= FS_FD_MAX || !s_fd[r->fd].used) { r->result = ESP_ERR_INVALID_ARG; break; }
            if (s_fd[r->fd].ext4) ext4_fclose(&s_fd[r->fd].ef);
            else if (s_fd[r->fd].f) fclose(s_fd[r->fd].f);
            s_fd[r->fd].used = 0;
            break;
        }
        case FS_OP_LIST: {
            /* NTFS root if mounted and path starts with ntfs:. Otherwise POSIX. */
            if (r->path && strncmp(r->path, "ntfs:", 5) == 0 && fs_ntfs_mounted()) {
                ntfs_dir_t dir;
                r->result = fs_ntfs_list_root(&dir);
                if (r->result == ESP_OK && r->buf && r->len >= sizeof(dir)) {
                    memcpy(r->buf, &dir, sizeof(dir));
                    r->got = sizeof(dir);
                }
            } else {
                r->result = ESP_ERR_NOT_SUPPORTED;
            }
            break;
        }
        default:
            r->result = ESP_ERR_INVALID_ARG;
    }
}

static void worker(void* arg) {
    (void)arg;
    fs_req_t* r;
    while (xQueueReceive(s_q, &r, portMAX_DELAY) == pdTRUE) {
        xSemaphoreTake(s_mu, portMAX_DELAY);
        run_one(r);
        xSemaphoreGive(s_mu);
        if (r->done) xSemaphoreGive((SemaphoreHandle_t)r->done);
    }
}

esp_err_t fs_api_start(void) {
    if (s_q) return ESP_OK;
    s_q = xQueueCreate(FS_Q_LEN, sizeof(fs_req_t*));
    s_mu = xSemaphoreCreateMutex();
    if (!s_q || !s_mu) return ESP_ERR_NO_MEM;
    xTaskCreate(worker, "fsapi", 4096, NULL, 4, NULL);
    ESP_LOGI(TAG, "storage queue up");
    return ESP_OK;
}

esp_err_t fs_api_submit(fs_req_t* req) {
    if (!req) return ESP_ERR_INVALID_ARG;
    if (!s_q && fs_api_start() != ESP_OK) return ESP_FAIL;
    SemaphoreHandle_t done = xSemaphoreCreateBinary();
    if (!done) return ESP_ERR_NO_MEM;
    req->done = done;
    if (xQueueSend(s_q, &req, pdMS_TO_TICKS(1000)) != pdTRUE) {
        vSemaphoreDelete(done);
        return ESP_ERR_TIMEOUT;
    }
    xSemaphoreTake(done, portMAX_DELAY);
    vSemaphoreDelete(done);
    req->done = NULL;
    return req->result;
}

esp_err_t fs_api_open(const char* path, int flags, int* fd) {
    fs_req_t r = { .op = FS_OP_OPEN, .path = path, .flags = flags };
    esp_err_t e = fs_api_submit(&r);
    if (fd) *fd = r.fd;
    return e;
}
esp_err_t fs_api_read(int fd, void* buf, size_t len, size_t* got) {
    fs_req_t r = { .op = FS_OP_READ, .fd = fd, .buf = buf, .len = len };
    esp_err_t e = fs_api_submit(&r);
    if (got) *got = r.got;
    return e;
}
esp_err_t fs_api_write(int fd, const void* buf, size_t len, size_t* got) {
    fs_req_t r = { .op = FS_OP_WRITE, .fd = fd, .buf = (void*)buf, .len = len };
    esp_err_t e = fs_api_submit(&r);
    if (got) *got = r.got;
    return e;
}
esp_err_t fs_api_close(int fd) {
    fs_req_t r = { .op = FS_OP_CLOSE, .fd = fd };
    return fs_api_submit(&r);
}

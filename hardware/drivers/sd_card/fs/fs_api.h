#pragma once
/*
 * App-facing storage API. One door.
 * Requests go on a queue. A worker runs them one at a time.
 * The SD driver does not do simultaneous I/O, so different sectors
 * still wait. Callers block on their own completion.
 *
 * Use this for any path you are not sure is FAT. /ext4/ is handled here.
 * Raw fopen is only for a path you know is the FAT mount.
 */
#include "esp_err.h"
#include <stddef.h>
#include <stdint.h>

typedef enum {
    FS_OP_OPEN = 1,
    FS_OP_READ,
    FS_OP_WRITE,
    FS_OP_CLOSE,
    FS_OP_LIST
} fs_op_t;

typedef struct {
    fs_op_t     op;
    const char* path;
    int         flags;          /* open: 0 read, 1 write, 2 append */
    void*       buf;
    size_t      len;
    size_t      got;            /* filled by worker */
    int         fd;             /* filled on open, used by read/write/close */
    esp_err_t   result;
    void*       done;           /* SemaphoreHandle_t, created by submit */
} fs_req_t;

esp_err_t fs_api_start(void);

/* Submit and wait. req->result and req->got/fd are filled. */
esp_err_t fs_api_submit(fs_req_t* req);

/* Convenience. */
esp_err_t fs_api_open(const char* path, int flags, int* fd);
esp_err_t fs_api_read(int fd, void* buf, size_t len, size_t* got);
esp_err_t fs_api_write(int fd, const void* buf, size_t len, size_t* got);
esp_err_t fs_api_close(int fd);

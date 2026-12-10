#pragma once
/*
 * Directory query. Walks a root and filters by name substring, OFV mode,
 * or tag bits. Type-level tags come from the OFV map. Per-file tags are
 * a stub and are not consulted.
 */
#include "esp_err.h"
#include "hardware/drivers/sd_card/ofv_mode.h"
#include <stddef.h>
#include <stdint.h>

#define FS_QUERY_PATH 160

typedef struct {
    char     path[FS_QUERY_PATH];
    OFV_Mode mode;
    uint32_t tags;
    int      is_dir;
} fs_query_hit_t;

/* mode_filter == OFV_COUNT means any mode. tag_filter == 0 means any tag.
   name_sub may be NULL. Returns the count written. */
int fs_query(const char* root, const char* name_sub,
             OFV_Mode mode_filter, uint32_t tag_filter,
             fs_query_hit_t* out, int max);

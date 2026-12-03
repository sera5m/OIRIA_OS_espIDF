#include "fs_query.h"
#include "hardware/drivers/sd_card/ofv_lut.h"
#include <dirent.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>

static int name_has(const char* name, const char* sub) {
    if (!sub || !*sub) return 1;
    char a[64], b[64];
    int i = 0;
    for (; name[i] && i < 63; ++i) a[i] = (char)tolower((unsigned char)name[i]);
    a[i] = 0;
    i = 0;
    for (; sub[i] && i < 63; ++i) b[i] = (char)tolower((unsigned char)sub[i]);
    b[i] = 0;
    return strstr(a, b) != NULL;
}

static int walk(const char* dir, const char* name_sub,
                OFV_Mode mode_filter, uint32_t tag_filter,
                fs_query_hit_t* out, int max, int depth) {
    if (depth > 4 || !out) return 0;
    DIR* d = opendir(dir);
    if (!d) return 0;
    int n = 0;
    struct dirent* e;
    while ((e = readdir(d)) != NULL && n < max) {
        if (e->d_name[0] == '.') continue;
        char path[FS_QUERY_PATH];
        int wr = snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
        if (wr <= 0 || wr >= (int)sizeof(path)) continue;

        int is_dir = (e->d_type == DT_DIR);
        if (!is_dir && e->d_type == DT_UNKNOWN) {
            DIR* probe = opendir(path);
            if (probe) { is_dir = 1; closedir(probe); }
        }

        if (is_dir) {
            n += walk(path, name_sub, mode_filter, tag_filter, out + n, max - n, depth + 1);
            continue;
        }

        const char* ext = strrchr(e->d_name, '.');
        OFV_Mode mode = OFV_GetModeFromExt(ext ? ext : "");
        uint32_t tags = OFV_GetAttrsFromExt(ext ? ext : "");
        if (mode_filter != OFV_COUNT && mode != mode_filter) continue;
        if (tag_filter && (tags & tag_filter) == 0) continue;
        if (!name_has(e->d_name, name_sub)) continue;

        fs_query_hit_t* h = &out[n++];
        snprintf(h->path, sizeof(h->path), "%s", path);
        h->mode = mode;
        h->tags = tags;
        h->is_dir = 0;
    }
    closedir(d);
    return n;
}

int fs_query(const char* root, const char* name_sub,
             OFV_Mode mode_filter, uint32_t tag_filter,
             fs_query_hit_t* out, int max) {
    if (!root || !out || max <= 0) return 0;
    return walk(root, name_sub, mode_filter, tag_filter, out, max, 0);
}

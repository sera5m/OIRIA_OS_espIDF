#pragma once
#include <stdlib.h>
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define MALLOC_CAP_DMA 4
#define MALLOC_CAP_INTERNAL 8
extern int host_fail_alloc_at;   /* 1-based call index to fail, 0 = never */
extern int host_alloc_calls;
static inline void* heap_caps_aligned_alloc(size_t al, size_t sz, unsigned caps)
{
    (void)caps;
    if (host_fail_alloc_at && ++host_alloc_calls == host_fail_alloc_at) return NULL;
    return aligned_alloc(al, (sz + al - 1) / al * al);
}
static inline void* heap_caps_malloc(size_t sz, unsigned caps)
{
    (void)caps;
    if (host_fail_alloc_at && ++host_alloc_calls == host_fail_alloc_at) return NULL;
    return malloc(sz);
}
static inline void heap_caps_free(void* p) { free(p); }

#pragma once
#include <stdint.h>
#include <stddef.h>
#include "enums_fb_block.h"

#define FB_BLOCK_VERSION        1
#define FB_BLOCK_MAX_BYTES      16384
#define FB_BLOCK_MAX_SEGMENTS   2048
#define FB_BLOCK_MAX_SLOTS      32
#define FB_BLOCK_MAX_STYLE_DEPTH 4
#define FB_BLOCK_MAX_ARGS       4
#define FB_BLOCK_MAX_SLOT_CAP   255

typedef struct {
    uint8_t  id;
    uint8_t  cap;
    uint8_t  flags;
} fb_block_slot_t;

typedef struct {
    uint16_t segment_count;
    uint16_t text_bytes;
    uint8_t  slot_count;
    uint8_t  max_depth;
    uint8_t  uses_icons;
    fb_block_slot_t slots[FB_BLOCK_MAX_SLOTS];
} fb_block_info_t;

typedef struct {
    const uint8_t* p;
    const uint8_t* end;
    const uint8_t* block_end;
    int            left;     /* items left in the top-level array, after version */
    int            opened;
} fb_block_cursor_t;

typedef struct {
    uint8_t        is_text;
    uint8_t        op;
    uint8_t        nargs;
    uint16_t       args[FB_BLOCK_MAX_ARGS];
    const uint8_t* text;
    uint16_t       text_len;
} fb_block_seg_t;

typedef struct {
    uint8_t* buf;
    size_t   cap;
    size_t   len;       /* bytes used after the reserved head */
    uint16_t segments;
    int      depth;
    int      err;       /* esp_err_t */
} fb_block_builder_t;

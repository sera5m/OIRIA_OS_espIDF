#pragma once
#include <stdint.h>

/* Where the source pixels of a tile blit come from, as a byte order.
   Used by blit_tile() / blit_tile_clipped() (PsramBackgroundTile.hpp). */
typedef enum {
    /* Source is in framebuffer (panel) byte order: plain row memcpy.
       Background tiles are pre-swapped once when baked, so this is the default. */
    TILE_SRC_FB_ORDER = 0,
    /* Source is host-order RGB565 (an asset that was not pre-swapped):
       copied with a word-wise byte swap when the panel wants swapped pixels. */
    TILE_SRC_HOST_ORDER,
    TILE_SRC_ORDER_COUNT
} tile_src_order_t;

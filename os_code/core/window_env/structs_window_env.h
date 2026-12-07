#pragma once
#include <stdint.h>

#include "PsramBackgroundTile.hpp"   /* BgFillType */

/* Config structs for the window environment. */

/* Tile edge in pixels for the background surface. Same size as the window
   background tiles, because PsramBackgroundTile::generate_pattern() draws
   the waves pattern for a 32x32 tile. */
constexpr uint16_t WENV_BG_TILE_SIZE = 32;

/* Content of the system background surface (WindowManager::set_background).
   The surface covers the whole screen, sits below every window, and cannot
   be hit-tested. It is drawn first in each frame where it changed. */
struct BackgroundCfg {
    /* Any BgFillType except Transparent and count.
       Solid is the default: it reproduces the plain black screen the window
       manager produced before this surface existed. */
    BgFillType pattern   = BgFillType::Solid;
    /* Black, same as the fb_clear(0x0000) calls this surface replaces. */
    uint16_t   primary   = 0x0000;
    /* Used by patterns that have two colors. Black as well, so the default
       config shows no pattern until the caller picks both colors. */
    uint16_t   secondary = 0x0000;
};

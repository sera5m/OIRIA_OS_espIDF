#pragma once
#include <stdint.h>

/* Enums for the system background surface (wenv_background.hpp).
   See structs_window_env.h for the configs that use them. */

/* What fills the background. A mode dispatch, not a state machine:
   WenvBackground::draw_rect() switches on it once per rect.
     Solid   one color (ramp role `lo`). Default; same as the old black clear.
     Tiled   a PsramBackgroundTile pattern repeated from one small tile,
             the same tile technique the windows use.
     Field   procedural scalar field sampled at zone corners when the
             background is set, bilinear per pixel, banded and Bayer dithered. */
enum class BgMode : uint8_t {
    Solid = 0,
    Tiled,
    Field,
    count
};

/* Overlay curves drawn on top of any mode, in the ramp role `overlay`. */
enum class BgCurveType : uint8_t {
    Line = 0,      /* p[0] -> p[1] */
    QuadBezier,    /* p[0], control p[1], p[2] */
    Parabola,      /* gfx_parabola_cfg_t, converted to a Bezier when set */
    Circle,        /* center p[0], radius */
    Arc,           /* center p[0], radius, from direction p[1] to direction p[2] */
    count
};

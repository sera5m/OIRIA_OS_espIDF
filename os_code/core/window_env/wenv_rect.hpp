#pragma once
// Screen rects. Used by the background (wenv_background), the compositor
// (wenv_compose) and the window manager. Moved out of wenv_background.hpp so
// the compositor does not depend on the background renderer.

#include <stdint.h>


/* Screen rect, x/y top-left, w/h size. Empty when w <= 0 or h <= 0. */
struct WenvRect {
    int16_t x = 0;
    int16_t y = 0;
    int16_t w = 0;
    int16_t h = 0;
};

static inline bool wenv_rect_empty(const WenvRect& r) { return r.w <= 0 || r.h <= 0; }
bool     wenv_rect_overlaps(const WenvRect& a, const WenvRect& b);
WenvRect wenv_rect_intersect(const WenvRect& a, const WenvRect& b);
/* Bounding box of both. An empty input is ignored. */
WenvRect wenv_rect_union(const WenvRect& a, const WenvRect& b);
/* a minus b as up to 4 disjoint rects (top, bottom, left, right bands).
   Returns how many were written to out. */
uint8_t  wenv_rect_subtract(const WenvRect& a, const WenvRect& b, WenvRect out[4]);
WenvRect wenv_rect_screen();

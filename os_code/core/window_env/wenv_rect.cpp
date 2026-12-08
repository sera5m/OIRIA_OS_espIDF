// Screen rect helpers shared by the background, the compositor and the
// window manager. See wenv_rect.hpp.
#include "wenv_rect.hpp"

#include <algorithm>

#include "hardware/drivers/lcd/fb/structs_fb.h"   // SCREEN_W, SCREEN_H


bool wenv_rect_overlaps(const WenvRect& a, const WenvRect& b)
{
    if (wenv_rect_empty(a) || wenv_rect_empty(b)) return false;
    return a.x < b.x + b.w && b.x < a.x + a.w &&
           a.y < b.y + b.h && b.y < a.y + a.h;
}

WenvRect wenv_rect_intersect(const WenvRect& a, const WenvRect& b)
{
    const int x0 = std::max<int>(a.x, b.x);
    const int y0 = std::max<int>(a.y, b.y);
    const int x1 = std::min<int>(a.x + a.w, b.x + b.w);
    const int y1 = std::min<int>(a.y + a.h, b.y + b.h);
    WenvRect r;
    if (x1 <= x0 || y1 <= y0) return r;
    r.x = (int16_t)x0; r.y = (int16_t)y0;
    r.w = (int16_t)(x1 - x0); r.h = (int16_t)(y1 - y0);
    return r;
}

WenvRect wenv_rect_union(const WenvRect& a, const WenvRect& b)
{
    if (wenv_rect_empty(a)) return b;
    if (wenv_rect_empty(b)) return a;
    const int x0 = std::min<int>(a.x, b.x);
    const int y0 = std::min<int>(a.y, b.y);
    const int x1 = std::max<int>(a.x + a.w, b.x + b.w);
    const int y1 = std::max<int>(a.y + a.h, b.y + b.h);
    WenvRect r;
    r.x = (int16_t)x0; r.y = (int16_t)y0;
    r.w = (int16_t)(x1 - x0); r.h = (int16_t)(y1 - y0);
    return r;
}

uint8_t wenv_rect_subtract(const WenvRect& a, const WenvRect& b, WenvRect out[4])
{
    if (wenv_rect_empty(a)) return 0;
    const WenvRect i = wenv_rect_intersect(a, b);
    if (wenv_rect_empty(i)) { out[0] = a; return 1; }
    uint8_t n = 0;
    const int ax1 = a.x + a.w, ay1 = a.y + a.h;
    const int ix1 = i.x + i.w, iy1 = i.y + i.h;
    if (i.y > a.y) { out[n++] = WenvRect{a.x, a.y, a.w, (int16_t)(i.y - a.y)}; }          // top band
    if (iy1 < ay1) { out[n++] = WenvRect{a.x, (int16_t)iy1, a.w, (int16_t)(ay1 - iy1)}; } // bottom band
    if (i.x > a.x) { out[n++] = WenvRect{a.x, i.y, (int16_t)(i.x - a.x), i.h}; }          // left of i
    if (ix1 < ax1) { out[n++] = WenvRect{(int16_t)ix1, i.y, (int16_t)(ax1 - ix1), i.h}; } // right of i
    return n;
}

WenvRect wenv_rect_screen()
{
    return WenvRect{0, 0, (int16_t)SCREEN_W, (int16_t)SCREEN_H};
}

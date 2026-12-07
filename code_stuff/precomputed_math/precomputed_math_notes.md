# precomputed_math notes

December 07, 2026, 13:20 CST

Goal: an integer raster math module for the window manager background and, later, the graphing calculator. It lives here, next to the Q15 sin tables (`unit_circle_i16.h`, `fast_inv_trig_i16.h`), because both users need it and it does not depend on the window manager.

Changes:
- New `gfx_raster_i16.h` / `gfx_raster_i16.c` (pure C, only `stdint`, `stdbool`, `math.h`):
  - `gfx_line_i16`, `gfx_circle_i16`, `gfx_arc_i16`, `gfx_quad_bezier_i16`. Zingl's Bresenham-style algorithms (https://zingl.github.io/Bresenham.pdf). The quadratic Bezier is split where x or y changes direction, as in the paper. The paper computes the split points in `double`; here they are exact integer rationals (i64), so there is no floating point at draw time.
  - Pixels leave through `gfx_plotter_t` (callback + user pointer + clip rect). Every pixel is tested against the clip, and a shape whose bounding box misses the clip is skipped. The output inside a clip rect is exactly the full output restricted to that rect, so a dirty-rect repaint matches a full repaint.
  - `gfx_arc_i16`: the circle rasterizer with a sector test of two i64 cross products per pixel. No `atan2`.
  - `gfx_parabola_to_bezier`: t = a s^2 on [s0, s1] in a rotated, translated local frame, converted to the three Bezier control points in screen pixels. A parabola is exactly a quadratic Bezier, so the only error is rounding the control points. Float, setup time only.
  - `gfx_pla_flatten` / `gfx_pla_draw`: adaptive piecewise-linear approximation of any curve given as `eval(t_q16)`. Midpoint subdivision with the integer flatness test cross^2 <= eps^2 * |chord|^2 (i64), a minimum depth (catches S-curves whose midpoint sits on the chord) and a maximum depth (`GFX_PLA_MAX_DEPTH` 16). Runs on a fixed array on the C stack, no heap. Segments come out in order of t.
  - `gfx_bayer4` and `gfx_bayer4_on(x, y, level)`: 4x4 ordered dither, 17 levels.
  - Inputs are clamped to +/-`GFX_COORD_LIMIT` (16383) so every i64 intermediate stays in range.
- New `test_gfx_raster_i16.c`: host test, not in the firmware build. Run: `cc -std=gnu11 -O1 -Wall -I. test_gfx_raster_i16.c gfx_raster_i16.c -lm && ./a.out`.
- `main/CMakeLists.txt`: added `gfx_raster_i16.c`.

Why: the background needs curves that can be drawn into one dirty rect at a time without float math per pixel. The graphing calculator needs the same primitives plus a way to plot arbitrary functions with few segments.

Verification (host, x86-64, clang/gcc):
- The test passes: line pixel count, endpoints, 8-connectivity and distance; circle radius error <= 0.75 px and no holes for r = 0..119; arc sector limits for a 90 degree and a 270 degree arc; 3000 random Beziers (every pixel within 1.75 px of the true curve, no holes, endpoints present); clipped output == full output inside the clip; parabola control points within 1.5 px of the parabola; PLA segments contiguous and within 2 px of the curve; Bayer level counts.
- `gfx_quad_bezier_i16` was compared with a direct copy of the paper's `plotQuadBezier` (double split math) on 200000 random curves. 453 differ, all at exact .5 ties where the double version rounds down from 0.4999...; with a 1e-7 nudge in the reference, 1 of 200000 differs.
- Not run on the ESP32-S3. Not built with ESP-IDF.

Limits:
- Lines and curves are not clipped analytically. A long line mostly outside the clip still steps through all of its pixels (the bounding-box test only removes shapes that miss the clip completely).
- `gfx_pla_flatten` has no discontinuity handling (asymptotes such as tan x). The calculator will need that on top.
- No cubic Bezier, ellipse or thick lines yet (all in the same paper).

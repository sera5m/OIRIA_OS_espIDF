# vfont notes

December 08, 2026, 17:35 CST

Goal: a display font that can be drawn at any size (clock digits, big headings) without shipping one blitmap per size, and without rasterizing vectors every frame.

## Changes

- `structs_vfont.h`: the source format (`vfont_src_t`, `vfont_glyph_src_t`, 16 B per glyph) and the build config (`vfont_cfg_t`, `VFONT_CFG_DEFAULT`).
- `vfont.h/.c`: `vfont_build`, `vfont_free`, `vfont_fontdata`, `vfont_src_find`. The usage example is in the header comment.
- `desktop/blitmap.sh vector`: TTF/OTF outlines to `vf_NAME.c/.h` (SVG path data per glyph). Options: `--wght` (variable fonts), `--ranges`, `--fallback`, `--golden SIZE` with `--sample TEXT` (FreeType reference render for the host test), `--vfont-include`.
- `fonts/vector/vf_display.c/.h`: Orbitron at weight 700, ASCII 0x20-0x7E (94 glyphs, 22799 B of path data). Orbitron has no `^`, so `^` draws the fallback `?`. It is renamed because of the OFL Reserved Font Name; see `fonts/vector/LICENSES/README.md`.
- `fonts/blitmaps/make_fonts.sh` downloads the font and regenerates `fonts/vector/`.
- `host_test/test_vfont_host.c`: see below.
- `main/CMakeLists.txt`: adds `vfont.c` and `vf_display.c`. nanosvg comes from `components/nanosvg` (already in REQUIRES).

## How a build works

1. Check the config and the source: version, sorted codepoints, paths inside the path data, sane metrics.
2. Select the glyphs. If `cfg.chars` is NULL, every glyph is used. Otherwise the listed characters plus the fallback are used; characters the source lacks are skipped.
3. Plan every glyph's pixel box from its control box (outward rounding), its advance, and the line metrics. Ranges are built from consecutive codepoints.
4. Make one allocation (`cfg.alloc_caps`, PSRAM by default) laid out as `[ranges][glyph table][bitmap]`.
5. Wrap each path as `<svg width="1" height="1" viewBox="0 0 1 1"><path d="..."/></svg>`. nanosvg parses it, then rasterizes it at `size_px / units_per_em`, translated by the box origin. The alpha is quantized to the configured bpp: 1 bpp uses the threshold, while 2 and 4 bpp round to the nearest level.
6. Fill a `blitmap_font_t` and run `blitmap_font_check` on it.

On any error everything is freed and `out` is left empty.

The fixed 1 x 1 viewBox matters. Without a viewBox, nanosvg moves every shape so that its bounds start at (0, 0). Each glyph would then be drawn at its own top-left corner instead of relative to the pen and baseline. The first version had this bug, and nearly every pixel came out blank.

Metrics:
- baseline = ceil(ascender);
- line height = baseline + ceil(-descender) + round(line_gap);
- advance = round half up;
- the glyph box is floor/ceil of the scaled control box.

FreeType's golden render in the tool uses the same rules, so both put the pen in the same place.

## Why

- **Rasterize once, blit every frame.** nanosvg is a scanline rasterizer that parses text and allocates as it goes. Per frame that is far too slow and allocation-heavy for the WM. A built vfont is an ordinary blitmap font, so every text call, wrap, alignment, color span and icon works on it unchanged. It also costs the same per pixel as any other 4 bpp font.
- **SVG path data as the source format, not TTF.** nanosvg is already in the tree for images, so there is no second rasterizer (FreeType or stb_truetype) on the device. Path text is bigger than binary outlines (about 240 B per glyph here), but it sits in flash and is read only at build time.
- **One allocation per built font.** Free is one call, and nothing is left behind after a failed build. The scratch buffers (SVG text, RGBA for the largest glyph, the rasterizer) are freed before `vfont_build` returns.
- **`cfg.chars` subsets.** A 48 px clock needs 11 glyphs, not 94.
- **Antialiased (4 bpp) by default.** Display sizes are where antialiasing shows. A subpixel (`BLITMAP_FLAG_SUBPIXEL`) build is not offered: that flag is 1 bpp only, and the subpixel path does not apply at large sizes.

## Measured (host, x86-64, -O2; not measured on the ESP32-S3)

Built size of the full 94-glyph font:

| size_px | 1 bpp | 4 bpp | host build time |
|---|---|---|---|
| 16 | 2582 B | 6521 B | about 2.6 ms |
| 24 | 4315 B | 12248 B | about 2.8 ms |
| 32 | 6293 B | 20844 B | about 2.9 ms |
| 48 | 12738 B | 43889 B | about 3.5 ms |
| 64 | 20693 B | 77214 B | about 4.1 ms |

At 48 px, 4 bpp, `chars = "0123456789:"` plus the fallback is 12 glyphs and 6629 B. The time on the target has not been measured; expect it to be many times the host figure. Build at screen setup, not per frame.

nanosvg allocates its own temporary memory with plain `malloc`/`realloc`, not `heap_caps`. Where that memory lands on the target depends on the IDF SPIRAM malloc settings.

## Host test and tolerances

Run `hardware/drivers/lcd/vfont/host_test/test_vfont_host.c`; the compile line is in its header. It needs the nanosvg sources.

- A hand-made square glyph must come out as exactly its pixels at 1, 2 and 4 bpp: box, offsets, full coverage and advance.
- A square with its last column 0.6 covered checks the quantization: 1 at 1 bpp (threshold 128), 2 at 2 bpp, 9 at 4 bpp.
- `vf_display` at 24 px, drawn through `fb_draw_text`, is compared with FreeType's render of the same string (`fonts/vector/preview/vf_display_golden_24.pgm`, "OIRIA 12:34 Ag?").

Measured against the golden:

| Measure | Value | Tolerance |
|---|---|---|
| total ink, built vs golden | 421398 vs 425019 (0.9 %) | 3 % |
| mean \|diff\| over pixels inked in either | 4.71 / 255 | 12 |
| pixels off by more than half scale | 0.00 % | 2 % |

The tolerances are loose because nanosvg and FreeType antialias differently. They are still tight enough to catch a glyph placed one pixel off: the test also redraws one pixel off and requires a failure. Measured 1 px off: x gives mean 59.45 and far 21.41 %; y gives mean 63.28 and far 22.64 %.

The test also covers:
- subsets;
- several sizes and bpp through `blitmap_font_check`;
- identical output from two builds;
- the error paths: bad config, bad version, unsorted or out-of-range source, an unparseable path, a size too large for the glyph fields, and each of the five `heap_caps_malloc` calls failing in turn (ASan checks nothing stays allocated; nanosvg's own `malloc` calls are not injected). For this the host stub `heap_caps_malloc` (fb/host_test/stubs/esp_heap_caps.h) now honors `host_fail_alloc_at` like `heap_caps_aligned_alloc` already did; the fb, blitmap and compose tests still pass with it.

Mutation checks, each of which made the test fail:
- baseline rounded down;
- advance rounded down;
- quantization truncating instead of rounding;
- a 1 bpp threshold other than the configured one;
- the raster shifted by 1 px in y;
- ranges not split at codepoint gaps;
- the viewBox removed.

Not done: nothing here has been built with IDF or run on the watch. The `nanosvg_impl.c` component and `vfont.c` pass a clang syntax check against the stub headers and run under ASan/UBSan on the host.

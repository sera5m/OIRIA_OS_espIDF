# blitmap notes

December 08, 2026, 16:30 CST

Goal: one font and 1-bit asset format ("blitmap") that the renderer can blit row by row, with fixed and variable width, Unicode beyond ASCII, room for antialiased and subpixel glyphs, and a desktop tool that makes it from normal font files and images.

## Format (version 1)

`blitmap.h` (structs, lookup), `enums_blitmap.h` (`blitmap_bpp_t`, `blitmap_flag_t`, `BLITMAP_FORMAT_VERSION`). The generated files are plain C data: `bm_NAME.c/.h` for fonts, `bmi_NAME.c/.h` for images.

Rows:
- Every row starts on a byte; `row_bytes = ceil(w * bpp / 8)`.
- Pixels are packed LSB first: pixel x is bit `(x*bpp) % 8` of byte `(x*bpp) / 8`. At 1 bpp this is the same bit order as the clip mask (`fb_clip_t.mask`, bit `x & 7` of byte `x >> 3`), so a glyph row can be shifted by `screen_x & 7` and ANDed with the mask bytes. A PIE version can take 8 px per byte the same way.
- 0 is transparent. At 2/4 bpp the value is coverage; the top value is full color.

Structs (sizes on the 32-bit target, checked by `_Static_assert` in `blitmap.c`):

| Struct | Bytes | Fields |
|---|---|---|
| `blitmap_glyph_t` | 8 | `offset:24` (into bitmap), `advance:8`, `w`, `h`, `x_off`, `y_off` (box top left relative to the pen; pen y is the line top) |
| `blitmap_range_t` | 8 | `first` codepoint, `count`, `glyph` index of `first` |
| `blitmap_font_t` | 36 | version, bpp, flags, cell_w, cell_h, line_h, baseline, reserved, glyph_count, range_count, fallback, bitmap_size, ranges, glyphs, bitmap, name |
| `blitmap_image_t` | 24 | version, bpp, flags, reserved, w, h, row_bytes, bitmap_size, bitmap, name |

Flags:
- `BLITMAP_FLAG_CELLS`: no glyph table. Glyph i is the full `cell_w x cell_h` cell at `i * row_bytes * cell_h`. Monospace fonts that fit their cell use this and save 8 B per glyph.
- `BLITMAP_FLAG_SUBPIXEL`: horizontal metrics (advance, w, x_off) are in subpixels, three per pixel. 1 bpp only.
- `BLITMAP_FLAG_FIXED`: every advance is cell_w (information for layout code).

Lookup: ranges are sorted and do not overlap. `blitmap_glyph_find` tests range 0 first (ASCII in every font here), so ASCII is one compare and one add; other codepoints use a binary search over the ranges. Missing codepoints draw `fallback` ('?' by default, none for the digits font). Control characters (below 0x20, and 0x7F) move the pen by cell_w and draw nothing. Strings are UTF-8; bad bytes become U+FFFD.

Checks: `blitmap_font_check` (whole font: version, bpp, flags, range order, every glyph inside the bitmap) is meant for when a font is registered. `blitmap_font_header_check` is the constant-time part the renderer runs on every draw.

Bytes per glyph: CELLS fonts `ceil(cell_w * bpp / 8) * cell_h`; glyph-table fonts `ceil(w * bpp / 8) * h` for the ink box plus 8 B of table.

## Why this layout

- LSB first instead of the more common MSB first: it matches the clip mask, so clipping is a shift and an AND.
- Byte-aligned rows instead of a continuous bit stream: each row can be read without knowing the rows before it, and every row of a 1 bpp glyph up to 56 px wide fits a 64-bit word for the fast path.
- 24-bit offsets: fonts up to 16 MB of bitmap; keeps the glyph entry at 8 B.
- Pen y is the line top, not the baseline: the old API took the top left of the text, and every call site keeps working.

## Fonts

All in `hardware/drivers/lcd/fonts/blitmaps/`, made by `make_fonts.sh` there. Licenses and sources: `LICENSES/README.md`.

| Blitmap (fontdata handle) | Source | Glyphs | Layout | Line / baseline | Flash |
|---|---|---|---|---|---|
| `bm_avr_classic_6x8` (`ft_AVR_classic_6x8`) | old 6x8 table (SSD1306xLED, MIT) | 92 (space to `{`, as before) | cells 6x8 | 8 / 7 | 780 B |
| `bm_avr_classic_8x16` (`ft_avr_classic_8x16`) | old 8x16 table (SSD1306xLED, MIT) | 95 | cells 8x16 | 16 / 12 | 1564 B |
| `bm_digits_8x8` (`ft_digits_8x8`) | old digits table (OIRIA original) | 12 (space, 0-9, colon) | cells 8x8 | 8 / 8 | 148 B |
| `bm_mono_10x16` (`ft_mono_10x16`) | X11 misc-fixed 5x8 at 2x (public domain) | 319 (ASCII, Latin-1, box drawing) | glyphs, 10 px advance | 16 / 14 | 7016 B |
| `bm_dejavu_mono_12` (`ft_dejavu_mono_12`) | DejaVu Sans Mono 2.37 at 12 px (Bitstream Vera) | 191 (ASCII, Latin-1) | glyphs, 7 px advance | 15 / 12 | 3225 B |
| `bm_dejavu_mono_16` (`ft_dejavu_mono_16`) | DejaVu Sans Mono 2.37 at 16 px | 191 | glyphs, 10 px advance | 19 / 15 | 3935 B |
| `bm_ter_8x16` (`ft_ter_8x16`) | Terminus 4.49.1 ter-u16n (OFL 1.1) | 311 (ASCII, Latin-1, box drawing) | cells 8x16 | 16 / 12 | 5052 B |
| `bm_micro_sp_5x9` (`ft_micro_sp_5x9`) | Tamzen 5x9 (Tamsyn license) | 95 | cells, subpixel 5x9 (5 subpixels = 1 2/3 px advance) | 9 / 7 | 899 B |

Flash = bitmap + glyph table + ranges + 36 B font struct (the 8 B fontdata handle is extra).

The old 6x8 table only has 92 glyphs, so `|`, `}` and `~` now draw the fallback '?' instead of reading past the table.

DejaVu is rendered with `--render mono` (FreeType's hinted monochrome rasterizer) rather than grayscale plus a threshold. Both are 1 bpp. The thresholded version had uneven stems and broken curves at 12 px; the hinted mono one is what terminals draw at these sizes. Compare the two with the tool if you want the other.

Previews: `fonts/blitmaps/preview/bm_NAME.png` (sample lines as the panel would show them, then every glyph zoomed with its line box and baseline). `bm_NAME_sample.ppm` is the golden render of the sample line that the host test compares against.

## Subpixel micro font

`tangmi/really-small-font` was the reference. Findings:
- It has no license (no LICENSE file; GitHub reports none), so nothing was copied from it.
- It is Rust on embedded-graphics. Its glyphs are Tamzen 5x9 (`FONT_5x9` from the bitmap-font crate), drawn at one font pixel per subpixel.
- It assumes RGB stripe order and does no DPI scaling.
- It draws a reference "purple" pixel and dims R and G to match B, and applies per-channel gamma [2.2, 2.0, 1.8], to even out perceived brightness between stripes.

What we have instead: `bm_micro_sp_5x9` is Tamzen 5x9 converted by our tool with `--subpixel`, and `fb_text.c` draws it with its own subpixel mode (pure 1 bpp, no color balancing). Each lit font pixel sets one stripe of one screen pixel to the text color's value in that channel; the other two stripes keep what was there. The stripe order comes from the panel through `screen_get_subpixel_order()` (al_scr). When the panel reports `SUBPIXEL_ORDER_NONE` (CRT, no screen selected), and at 90/270 for every panel, every subpixel is drawn as a full pixel (3x wider text, still readable). Tamzen 5x9 is fine as the source (user, 2026-12-08).

The panel is RGB565 with MADCTL 0x00 (RGB order in memory). That says nothing certain about the physical stripe order, so the default (RGB) is unverified; see `ashtodo.md`.

## Tool: desktop/blitmap.sh

Bash with embedded Python. Needs `python python-pillow python-freetype-py` (Arch); it says which package is missing and how to install it. `BLITMAP_PYTHON=/path/to/venv/bin/python` uses another interpreter.

Inputs: TTF/OTF (outline, `--size` px), BDF/PCF (bitmap strikes), PNG/BMP/PNM glyph sheets (`--cell WxH --first 0x20`). Images: PNG/BMP/PNM, 1 bpp or 2/4 bpp coverage.

```
# outline font, ASCII + Latin-1, hinted mono render
desktop/blitmap.sh font -i DejaVuSansMono.ttf --size 12 --render mono --ranges ascii,latin1 -n dejavu_mono_12 -o OUT
# grayscale cut at a threshold, or 4 bpp antialiased
desktop/blitmap.sh font -i Font.ttf --size 16 --threshold 100 -n f16 -o OUT
desktop/blitmap.sh font -i Font.ttf --size 16 --bpp 4 -n f16aa -o OUT
# BDF, 2x nearest upscale, forced monospace
desktop/blitmap.sh font -i 5x8.bdf --scale 2 --fixed --ranges ascii,latin1,box -n mono_10x16 -o OUT
# PNG glyph sheet, 6x8 cells starting at space
desktop/blitmap.sh font -i sheet.png --cell 6x8 --first 0x20 --count 92 --fixed --baseline 7 -n avr6 -o OUT
# subpixel font (one source pixel = one subpixel)
desktop/blitmap.sh font -i Tamzen5x9r.bdf --subpixel -n micro -o OUT
# 1-bit image asset
desktop/blitmap.sh image -i icon.png -n icon -o OUT
# icon set for inline text icons (U+E000, U+E001, ...), scaled to 8 px high, 2 bpp
desktop/blitmap.sh icons -i battery.png -i wifi.png --height 8 --bpp 2 -n status -o OUT
```

Range aliases: `ascii`, `latin1`, `box`, `block`, `arrows`, `digits`; or `0x2500-0x257f,0x41`. Other options: `--fixed/--advance/--spacing/--space-width`, `--metrics ink|font`, `--ascent`, `--line-height`, `--layout auto|cells|glyphs`, `--fallback`, `--sample`, `--preview-text`, `--fontdata`, `--license`. `--help` lists all.

It lives in `desktop/` (where the repo keeps host tools), not `tools/`.

The tool is split in sections: loaders (FreeType, glyph sheets) produce `Glyph`s; `build_font` runs prepare / metrics / advances / layout / pack / ranges / fallback steps; a reference renderer (same rules as `fb_text_raster.c`) makes the preview and the golden sample; C output writers.

## Verification

`host_test/test_blitmap_host.c` (build line in its header; `make_test_data.sh` regenerates its data): every font through the real `fb_text.c` compared pixel for pixel to the tool's golden render, the 4 angles, sizes 1-3, random off-screen origins, both stripe orders, random clips and masks, that the dirty runs cover every written pixel, background blocks, UTF-8 decoding and lookup, 1/2/4 bpp images. 4075 checks pass under ASan/UBSan/alignment with gcc and clang, with the byte swap on and off. Mutations that were each caught: swapped BGR table, removed mask AND, fast-path shift forced to 0, wrong subpixel box at 180, AA rounding.

Not built with ESP-IDF. Not run on hardware.


December 08, 2026, 17:25 CST

Goal: icons inline in text (text step 2), using the existing image format.

Changes:
- `blitmap_icon_set_t { first_cp, count, icons, name }` (`blitmap.h`): codepoint `first_cp + i` draws `icons[i]`, a normal `blitmap_image_t`. `blitmap_icon_set_check()` (count, codepoints inside the private use area U+E000..U+F8FF, every image) runs once at registration; `blitmap_icon_find()` is one compare per codepoint.
- Codepoints: the Unicode private use area, so icons are characters in a UTF-8 string and need no escape. No font here maps PUA codepoints. With `style.icons` NULL they go to the font as before (fallback glyph).
- `desktop/blitmap.sh icons -i A.png -i B.png [...] -n SET`: one `bmis_SET.c/.h` with every image, the set, and one string `#define` per icon (`BMIS_SET_A "\xEE\x80\x80"`), so a string reads `"Battery " BMIS_STATUS_BATTERY " 80%"`. `--first` moves the codepoints (refused if the set would leave the PUA), `--height` scales every icon (box filter) to a height, e.g. the font's baseline. Icon names come from the file names. Icons are whole-pixel images; `--subpixel` is refused.
- Test data: `host_test/data/bmis_test` (arrow 13x11 and a 3x3 dot, 1 bpp) and `bmis_test_aa` (17x5 ramp, 4 bpp); `make_test_data.sh` makes them.

How an icon sits in a line (fb_text, see `fb/fb_notes.md`): bottom on the baseline; the line's ascent grows to the tallest icon, so a tall icon pushes the baseline (and the glyphs) down instead of overlapping the line above. Advance = icon width + `style.icon_gap`. Icons take the current span color (1 bpp) or blend it (2/4 bpp), drawn in their own mode, so a 4 bpp icon in a 1 bpp line is still antialiased. In a subpixel line the icon starts on the next whole pixel.

Why PUA codepoints and not an escape: the shaper already walks codepoints, so an icon costs one range compare per character and no parsing; icon strings can be `#define`d and concatenated; and a string with icons still measures and wraps like text.

Verification: `test_blitmap_host.c` `test_icons` (see fb_notes.md). Not built with ESP-IDF, not run on hardware.

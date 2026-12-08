#!/usr/bin/env python3
"""One-time migration: draws the three pre-blitmap font tables as PNG glyph
sheets, so desktop/blitmap.sh can convert them like any other sheet.

  python3 desktop/blitmap_legacy/extract_legacy_fonts.py OUT_DIR

Reads (repo root relative):
  hardware/drivers/lcd/fonts/font_avr_classics.c
    avrclassic_font6x8:  6 bytes per glyph, one byte per column, bit 0 = top row,
                         92 glyphs from ' ' (the last slot, '{', holds the
                         "horiz lines" glyph).
    avrclassic_font8x16: 16 bytes per glyph, SSD1306 pages: bytes 0-7 are the
                         columns of rows 0-7, bytes 8-15 the columns of rows
                         8-15, bit 0 = top row of the page. 95 glyphs from ' '.
  hardware/drivers/lcd/fonts/font_digits.c
    font_digits_8x8:     8 bytes per glyph, one byte per row, bit 7 = left
                         column. 95 glyphs from ' ' (only '0'-'9' and ':' have ink).
Writes avr_classic_6x8.png, avr_classic_8x16.png, digits_8x8.png: white ink
on black, 16 cells per row, first cell = U+0020.
"""
import os
import re
import sys

from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
COLS = 16


def table(path, name):
    s = open(os.path.join(ROOT, path)).read()
    i = s.index(name)
    body = s[s.index("{", i) + 1:s.index("};", i)]
    body = re.sub(r"//[^\n]*", "", body)
    return [int(v, 16) for v in re.findall(r"0x[0-9A-Fa-f]+", body)]


def sheet(glyphs, cw, ch, pixel):
    n = len(glyphs)
    img = Image.new("RGB", (COLS * cw, ((n + COLS - 1) // COLS) * ch), (0, 0, 0))
    for i, g in enumerate(glyphs):
        ox, oy = (i % COLS) * cw, (i // COLS) * ch
        for y in range(ch):
            for x in range(cw):
                if pixel(g, x, y):
                    img.putpixel((ox + x, oy + y), (255, 255, 255))
    return img


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    os.makedirs(out, exist_ok=True)
    t = table("hardware/drivers/lcd/fonts/font_avr_classics.c", "avrclassic_font6x8")
    g6 = [t[i:i + 6] for i in range(0, len(t), 6)]
    sheet(g6, 6, 8, lambda g, x, y: (g[x] >> y) & 1).save(os.path.join(out, "avr_classic_6x8.png"))
    t = table("hardware/drivers/lcd/fonts/font_avr_classics.c", "avrclassic_font8x16")
    g16 = [t[i:i + 16] for i in range(0, len(t), 16)]
    sheet(g16, 8, 16, lambda g, x, y: (g[x + 8 * (y // 8)] >> (y % 8)) & 1).save(
        os.path.join(out, "avr_classic_8x16.png"))
    t = table("hardware/drivers/lcd/fonts/font_digits.c", "font_digits_8x8")
    g8 = [t[i:i + 8] for i in range(0, len(t), 8)]
    sheet(g8, 8, 8, lambda g, x, y: (g[y] >> (7 - x)) & 1).save(os.path.join(out, "digits_8x8.png"))
    print("glyphs: 6x8 %d, 8x16 %d, digits %d" % (len(g6), len(g16), len(g8)))


main()

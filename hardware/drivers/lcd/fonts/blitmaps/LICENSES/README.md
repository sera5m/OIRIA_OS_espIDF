# Font sources and licenses

Every bm_*.c file names its source and license in its header comment. The
license texts are in this folder. make_fonts.sh downloads the sources and
rebuilds every font here.

| Blitmap | Source | License | File |
|---|---|---|---|
| bm_avr_classic_6x8 | SSD1306xLED font6x8 by Neven Boyanov / Tinusaur (was font_avr_classics.c) | MIT | ssd1306xled.txt |
| bm_avr_classic_8x16 | SSD1306xLED font8x16 by Neven Boyanov / Tinusaur (was font_avr_classics.c) | MIT | ssd1306xled.txt |
| bm_digits_8x8 | OIRIA original (was font_digits.c) | same as this repo | none |
| bm_mono_10x16 | X11 misc-fixed 5x8 (5x8.bdf), scaled 2x | public domain | misc-fixed.txt |
| bm_dejavu_mono_12, bm_dejavu_mono_16 | DejaVu Sans Mono 2.37 | Bitstream Vera license + public domain DejaVu changes | dejavu.txt |
| bm_ter_8x16 | Terminus Font 4.49.1 (ter-u16n.bdf) by Dimitar Zhekov | SIL OFL 1.1, Reserved Font Name "Terminus Font" | terminus-OFL.txt |
| bm_micro_sp_5x9 | Tamzen 5x9 (Tamzen5x9r.bdf), fork of Tamsyn by Scott Fial | Tamsyn license (use, copy, modify, distribute) | tamzen.txt |

Vector fonts (`../../vector/`, SVG path sources for `lcd/vfont`) have their
own table and license files in `../../vector/LICENSES/`.

Naming rules that come from these licenses:

- Terminus: a modified version may not use the Reserved Font Name. The
  converted font is called `ter_8x16`, not "Terminus".
- DejaVu / Bitstream Vera: a modified version may not use "Bitstream" or
  "Vera" in its name. `dejavu_mono_*` is fine.
- The license text has to ship with the fonts (OFL, Bitstream Vera, MIT).
  Keep this folder next to the generated files.

SSD1306xLED: the copy of the 6x8 / 8x16 tables in font_avr_classics.c came
from the old bitbucket repo and carries no license line. The license here is
LICENSE.txt from https://github.com/tinusaur/ssd1306xled (MIT, checked
2026-12-08); the current font6x8.h there says "Distributed as open source
under the MIT License" and asks to keep a link to https://tinusaur.com.

tangmi/really-small-font (the subpixel font idea) has no license file, so no
code or data was taken from it. bm_micro_sp_5x9 uses Tamzen 5x9 directly
(that project also draws Tamzen 5x9, through the bitmap-font crate) with our
own subpixel mode in fb_text.c.

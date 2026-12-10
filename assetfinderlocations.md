# Asset finder locations

Useful places to look for fonts, icons, and other visual assets for OIRIA OS.
Prefer small monospaced or bitmap-style faces that convert cleanly to the existing font tools and stay readable on the ST7789 / SSD1351 panels.

## Fonts

- **The Ultimate Oldschool PC Font Pack**  
  https://int10h.org/oldschool-pc-fonts/  
  Accurate remakes of IBM PC and compatible hardware character sets (BIOS, EGA/VGA, various clones). Available as .FON, .TTF (including bitmap-embedded and aspect-corrected variants), and webfonts. Strong match for the AVR-style / 6x8 / 8x16 faces already in the tree. License is generally CC-BY-SA 4.0; check the pack notes before embedding.

- **Hoard of Bitfonts**  
  https://github.com/robhagemans/hoard-of-bitfonts  
  Collection of classic bitmap fonts from older OSes and GUIs, stored in human-readable YAFF. Easy to inspect and convert.

- **embedded-bitmap-fonts**  
  https://github.com/ecklf/embedded-bitmap-fonts  
  No-std bitmap fonts aimed at embedded graphics (Terminus and others). Feature-flagged so only the needed sizes are included.

- **retro-vault/font-vault**  
  https://github.com/retro-vault/font-vault  
  Permissively licensed 8-bit / 16-bit style fonts, including some Oldschool PC Pack conversions.

- **ianhan/BitmapFonts**  
  https://github.com/ianhan/BitmapFonts  
  Assorted demoscene-era bitmap fonts. No metadata; verify licenses before use.

- **Terminus** (often already present in embedded packs)  
  Clean monospaced bitmap face commonly used in terminal and embedded UIs. Check esp-idf-lib/pixelfont or the packs above.

## Icons and small graphics

- **Adafruit-style / open pixel icons**  
  Search for 16×16 and 32×32 BMP or PNG sets intended for small LCDs. The MASTER_TODO already notes these as acceptable for menu and toolbar use.

- **Kenney.nl** (game assets, many free)  
  https://kenney.nl/assets  
  Clean, consistent icon and UI packs. Useful starting point for toolbar and menu icons if the pixel size is scaled down.

- **OpenGameArt**  
  https://opengameart.org/  
  Filter for pixel / bitmap / icons with permissive licenses.

## Conversion notes

- Existing font tools in the tree can turn bitmap sources into the formats expected by `ui_font()` and the window environment.
- Prefer sources that ship raw bitmaps or easily extracted glyph data over anti-aliased outlines when the final size is 6–16 px.
- Always record the license next to any asset copied into `assets/` or `lcd/fonts/`.

Add more links here as useful sources are found.

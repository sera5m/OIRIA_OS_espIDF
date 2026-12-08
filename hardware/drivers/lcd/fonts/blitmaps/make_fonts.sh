#!/usr/bin/env bash
# make_fonts.sh - regenerate every font in this folder, and the vector fonts in
# ../vector, with desktop/blitmap.sh.
#
#   hardware/drivers/lcd/fonts/blitmaps/make_fonts.sh [SOURCE_DIR]
#
# Downloads the source fonts into SOURCE_DIR (default ~/.cache/oiria-fontsrc)
# the first time, then writes bm_*.h/.c and preview/ here. Needs curl, tar, bzip2
# and the blitmap.sh dependencies (see desktop/blitmap.sh). Licenses: LICENSES/.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../../../../.." && pwd)"
TOOL="$ROOT/desktop/blitmap.sh"
SRC="${1:-${XDG_CACHE_HOME:-$HOME/.cache}/oiria-fontsrc}"
mkdir -p "$SRC"

fetch() {   # fetch URL FILE
    [ -s "$SRC/$2" ] || curl -fsSL --retry 3 -o "$SRC/$2" "$1"
}

# X11 misc-fixed 5x8 (public domain).
fetch "https://gitlab.freedesktop.org/xorg/font/misc-misc/-/raw/master/5x8.bdf" 5x8.bdf
# DejaVu Sans Mono 2.37 (Bitstream Vera license + public domain changes).
fetch "https://github.com/dejavu-fonts/dejavu-fonts/releases/download/version_2_37/dejavu-fonts-ttf-2.37.tar.bz2" dejavu.tar.bz2
[ -s "$SRC/DejaVuSansMono.ttf" ] || tar -xjf "$SRC/dejavu.tar.bz2" -C "$SRC" --strip-components=2 dejavu-fonts-ttf-2.37/ttf/DejaVuSansMono.ttf
# Terminus Font 4.49.1 (SIL OFL 1.1, Reserved Font Name "Terminus Font").
fetch "https://sourceforge.net/projects/terminus-font/files/terminus-font-4.49/terminus-font-4.49.1.tar.gz/download" terminus.tar.gz
[ -s "$SRC/ter-u16n.bdf" ] || tar -xzf "$SRC/terminus.tar.gz" -C "$SRC" --strip-components=1 terminus-font-4.49.1/ter-u16n.bdf
# Tamzen 5x9 (Tamsyn license: use, copy, modify, distribute).
fetch "https://raw.githubusercontent.com/sunaku/tamzen-font/master/bdf/Tamzen5x9r.bdf" Tamzen5x9r.bdf
# Orbitron variable font (SIL OFL 1.1, Reserved Font Name "Orbitron"), for the vector display font.
fetch "https://raw.githubusercontent.com/google/fonts/main/ofl/orbitron/Orbitron%5Bwght%5D.ttf" Orbitron-wght.ttf

cd "$HERE"
PANGRAM="The quick brown fox jumps over the lazy dog."

# Converted pre-blitmap tables (src/*.png come from
# desktop/blitmap_legacy/extract_legacy_fonts.py).
"$TOOL" font -i src/avr_classic_6x8.png --cell 6x8 --first 0x20 --count 92 --fixed --baseline 7 \
    -n avr_classic_6x8 --fontdata ft_AVR_classic_6x8 \
    --license "SSD1306xLED font6x8, Neven Boyanov / Tinusaur, MIT (LICENSES/ssd1306xled.txt)"
"$TOOL" font -i src/avr_classic_8x16.png --cell 8x16 --first 0x20 --fixed --baseline 12 \
    -n avr_classic_8x16 \
    --license "SSD1306xLED font8x16, Neven Boyanov / Tinusaur, MIT (LICENSES/ssd1306xled.txt)"
"$TOOL" font -i src/digits_8x8.png --cell 8x8 --first 0x20 --fixed --ranges 0x20,0x30-0x3a \
    -n digits_8x8 --fontdata ft_digits_8x8 --fallback -1 --sample "12:34 56:78 90" \
    --license "OIRIA original (font_digits.c)"

# 10x16 mono: X11 misc-fixed 5x8 at 2x.
"$TOOL" font -i "$SRC/5x8.bdf" --scale 2 --fixed --ranges ascii,latin1,box -n mono_10x16 \
    --sample "Mono 10x16 {}[]|~? ┌─┐" --preview-text "$PANGRAM" \
    --license "X11 misc-fixed 5x8, public domain (LICENSES/misc-fixed.txt)"

# DejaVu Sans Mono, FreeType hinted monochrome rendering.
for px in 12 16; do
    "$TOOL" font -i "$SRC/DejaVuSansMono.ttf" --size "$px" --render mono --ranges ascii,latin1 \
        -n "dejavu_mono_$px" --sample "DejaVu $px {}[]|~? äé" --preview-text "$PANGRAM" \
        --license "DejaVu Sans Mono 2.37, Bitstream Vera license + public domain (LICENSES/dejavu.txt)"
done

# Terminus 8x16 (ter-u16n). Named ter_8x16: the OFL reserves the name
# "Terminus Font" for the unmodified font.
"$TOOL" font -i "$SRC/ter-u16n.bdf" --ranges ascii,latin1,box -n ter_8x16 \
    --sample "Ter 8x16 {}[]|~? ┌─┐" --preview-text "$PANGRAM" \
    --license "Derived from Terminus Font 4.49.1 by Dimitar Zhekov, SIL OFL 1.1 (LICENSES/terminus-OFL.txt)"

# Subpixel micro font: Tamzen 5x9, one font pixel per RGB subpixel.
"$TOOL" font -i "$SRC/Tamzen5x9r.bdf" --subpixel --ranges ascii -n micro_sp_5x9 \
    --preview-text "$PANGRAM 0123456789" \
    --license "Tamzen 5x9 (from Tamsyn), Tamsyn license (LICENSES/tamzen.txt)"

# Vector display font: Orbitron outlines at weight 700 as SVG paths, rasterized
# on the device by lcd/vfont at the size a screen asks for. Named vf_display:
# the OFL reserves the name "Orbitron" for the unmodified font. The golden is
# FreeType's 24 px render, which the vfont host test compares nanosvg against.
"$TOOL" vector -i "$SRC/Orbitron-wght.ttf" --wght 700 --ranges ascii -n display -o ../vector \
    --golden 24 --sample "OIRIA 12:34 Ag?" \
    --license "Derived from Orbitron by Matt McInerney / The Orbitron Project Authors, SIL OFL 1.1 (../vector/LICENSES/orbitron-OFL.txt)"

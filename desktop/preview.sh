#!/usr/bin/env bash
# preview.sh - draw an HTML or OML page the way the watch draws it.
#
# Same converter, same OML parser, same text_node_draw, same 240x280
# framebuffer. The picture is a nearest-neighbor scale of those pixels
# (default 3x) so a desktop window is readable and a watch pixel stays square.
#
# Usage:
#   preview.sh -i FILE.html [-o FILE.ppm] [-s 3] [-t html|oml]
# A .oml file, or a file that starts with <text, is parsed as OML.
# Anything else goes through html_to_mwenv first.
set -euo pipefail

ROOT="$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)"
CC="${CC:-cc}"
CXX="${CXX:-c++}"
OUT="${TMPDIR:-/tmp}/oiria_preview_cc"
OBJ="${TMPDIR:-/tmp}/oiria_preview_objs"
FONTS="$ROOT/hardware/drivers/lcd/fonts/blitmaps"
mkdir -p "$OBJ"

INC=(-I"$ROOT" -I"$ROOT/hardware/drivers/lcd/fb" \
     -I"$ROOT/hardware/drivers/lcd/fb/host_test/stubs" \
     -I"$ROOT/os_code/core/window_env")

cc_one() {
    local src="$1"
    local obj="$OBJ/$(basename "$src").o"
    "$CC" -std=gnu11 -O2 "${INC[@]}" -c "$src" -o "$obj"
    echo "$obj"
}

cxx_one() {
    local src="$1"
    local obj="$OBJ/$(basename "$src").o"
    "$CXX" -std=c++17 -O2 "${INC[@]}" -c "$src" -o "$obj"
    echo "$obj"
}

objs=()
while IFS= read -r o; do objs+=("$o"); done < <(cxx_one "$ROOT/hardware/drivers/lcd/fb/host_test/preview_cc.cpp")
while IFS= read -r o; do objs+=("$o"); done < <(cxx_one "$ROOT/os_code/applications/_deprecated/browser/html_to_mwenv.cpp")
while IFS= read -r o; do objs+=("$o"); done < <(cxx_one "$ROOT/os_code/core/window_env/text_node.cpp")
while IFS= read -r o; do objs+=("$o"); done < <(cxx_one "$ROOT/hardware/drivers/lcd/fb/fb_oml.cpp")
while IFS= read -r o; do objs+=("$o"); done < <(cc_one "$ROOT/os_code/core/window_env/ui/ui_font.c")
while IFS= read -r o; do objs+=("$o"); done < <(cc_one "$ROOT/hardware/drivers/lcd/fb/fb_block.c")
while IFS= read -r o; do objs+=("$o"); done < <(cc_one "$ROOT/hardware/drivers/lcd/fb/fb_core.c")
while IFS= read -r o; do objs+=("$o"); done < <(cc_one "$ROOT/hardware/drivers/lcd/fb/fb_draw.c")
while IFS= read -r o; do objs+=("$o"); done < <(cc_one "$ROOT/hardware/drivers/lcd/fb/fb_text.c")
while IFS= read -r o; do objs+=("$o"); done < <(cc_one "$ROOT/hardware/drivers/lcd/fb/fb_text_layout.c")
while IFS= read -r o; do objs+=("$o"); done < <(cc_one "$ROOT/hardware/drivers/lcd/fb/fb_text_raster.c")
while IFS= read -r o; do objs+=("$o"); done < <(cc_one "$ROOT/hardware/drivers/lcd/fb/fb_text_shape.c")
while IFS= read -r o; do objs+=("$o"); done < <(cc_one "$ROOT/hardware/drivers/lcd/fb/lcd_color.c")
while IFS= read -r o; do objs+=("$o"); done < <(cc_one "$ROOT/hardware/drivers/lcd/blitmap/blitmap.c")
while IFS= read -r o; do objs+=("$o"); done < <(cc_one "$ROOT/hardware/drivers/lcd/fb/host_test/stubs/al_scr_host_stub.c")
for f in bm_avr_classic_6x8 bm_avr_classic_8x16 bm_digits_8x8 bm_mono_10x16 \
         bm_dejavu_mono_12 bm_dejavu_mono_16 bm_ter_8x16 bm_micro_sp_5x9; do
    while IFS= read -r o; do objs+=("$o"); done < <(cc_one "$FONTS/$f.c")
done

"$CXX" -std=c++17 -O2 "${objs[@]}" -o "$OUT"
exec "$OUT" "$@"

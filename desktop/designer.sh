#!/usr/bin/env bash
# designer.sh - edit a window as the watch's widget tree.
#
# The page in a browser is the editor. Each change is drawn by ui_w_draw
# into the 240x280 framebuffer, so the picture is the panel, not a mock.
#
#   designer.sh
#       builds the drawer and serves the editor at http://127.0.0.1:8765/
#
#   designer.sh --render -i FILE.wdm -o FILE.ppm [-s N]
#       draw one document and exit
set -euo pipefail

ROOT="$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)"
CC="${CC:-cc}"
CXX="${CXX:-c++}"
OUT="${TMPDIR:-/tmp}/oiria_design_cc"
OBJ="${TMPDIR:-/tmp}/oiria_design_objs"
FONTS="$ROOT/hardware/drivers/lcd/fonts/blitmaps"
mkdir -p "$OBJ"

INC=(-I"$ROOT" -I"$ROOT/hardware/drivers/lcd/fb" \
     -I"$ROOT/hardware/drivers/lcd/fb/host_test/stubs" \
     -I"$ROOT/os_code/core/window_env" \
     -DSCREEN_W=640 -DSCREEN_H=640)

cc_one() {
    "$CC" -std=gnu11 -O2 "${INC[@]}" -c "$1" -o "$2" || exit 1
}

cxx_one() {
    "$CXX" -std=c++17 -O2 "${INC[@]}" -c "$1" -o "$2" || exit 1
}

objs=()
add_cxx() {
    local obj="$OBJ/$(basename "$1").o"
    cxx_one "$1" "$obj"
    objs+=("$obj")
}
add_cc() {
    local obj="$OBJ/$(basename "$1").o"
    cc_one "$1" "$obj"
    objs+=("$obj")
}

add_cxx "$ROOT/hardware/drivers/lcd/fb/host_test/design_cc.cpp"
add_cxx "$ROOT/os_code/applications/_deprecated/browser/html_to_mwenv.cpp"
add_cxx "$ROOT/os_code/core/window_env/text_node.cpp"
add_cxx "$ROOT/os_code/core/window_env/ui/ui_widget.cpp"
add_cxx "$ROOT/os_code/core/window_env/ui/ui_widgets.cpp"
add_cxx "$ROOT/hardware/drivers/lcd/fb/fb_oml.cpp"
add_cc  "$ROOT/os_code/core/window_env/ui/ui_font.c"
add_cc  "$ROOT/hardware/drivers/lcd/fb/fb_block.c"
add_cc  "$ROOT/hardware/drivers/lcd/fb/fb_core.c"
add_cc  "$ROOT/hardware/drivers/lcd/fb/fb_draw.c"
add_cc  "$ROOT/hardware/drivers/lcd/fb/fb_text.c"
add_cc  "$ROOT/hardware/drivers/lcd/fb/fb_text_layout.c"
add_cc  "$ROOT/hardware/drivers/lcd/fb/fb_text_raster.c"
add_cc  "$ROOT/hardware/drivers/lcd/fb/fb_text_shape.c"
add_cc  "$ROOT/hardware/drivers/lcd/fb/lcd_color.c"
add_cc  "$ROOT/hardware/drivers/lcd/blitmap/blitmap.c"
add_cc  "$ROOT/hardware/drivers/lcd/fb/host_test/stubs/al_scr_host_stub.c"
for f in bm_avr_classic_6x8 bm_avr_classic_8x16 bm_digits_8x8 bm_mono_10x16 \
         bm_dejavu_mono_12 bm_dejavu_mono_16 bm_ter_8x16 bm_micro_sp_5x9; do
    add_cc "$FONTS/$f.c"
done

"$CXX" -std=c++17 -O2 "${objs[@]}" -lm -o "$OUT"

if [[ "${1:-}" == "--render" ]]; then
    shift
    exec "$OUT" "$@"
fi

exec python3 "$ROOT/desktop/designer/server.py" "$OUT" "$ROOT/desktop/designer"

#!/usr/bin/env bash
# html.sh - convert HTML to OML with the firmware converter.
#
# One converter: this script builds html_to_mwenv.cpp and runs it, then
# checks the text with the device OML parser. There is no second grammar.
#
# Usage:
#   html.sh [-i FILE.html] [-o FILE.oml]
# With no -i, HTML is read from stdin. With no -o, OML is written to stdout.
# Title and links are printed on stderr.
set -euo pipefail

ROOT="$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)"
CXX="${CXX:-c++}"
OUT="${TMPDIR:-/tmp}/oiria_html_cc"

"$CXX" -std=c++17 -O2 \
    -I"$ROOT" \
    -I"$ROOT/hardware/drivers/lcd/fb" \
    -I"$ROOT/hardware/drivers/lcd/fb/host_test/stubs" \
    "$ROOT/os_code/applications/_deprecated/browser/html_to_mwenv.cpp" \
    "$ROOT/os_code/applications/_deprecated/browser/host_test/html_cc.cpp" \
    "$ROOT/hardware/drivers/lcd/fb/fb_oml.cpp" \
    "$ROOT/hardware/drivers/lcd/fb/fb_block.c" \
    -o "$OUT"

exec "$OUT" "$@"

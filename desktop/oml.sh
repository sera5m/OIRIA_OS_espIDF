#!/usr/bin/env bash
# oml.sh - compile an .oml file to a C array with the device parser.
#
# One grammar: this script builds hardware/drivers/lcd/fb/fb_oml.cpp and
# runs it. There is no second parser.
#
# Usage:
#   oml.sh -i FILE.oml -n NAME [-o DIR]
# Writes DIR/oml_NAME.h and DIR/oml_NAME.c (DIR defaults to .).
set -euo pipefail

ROOT="$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)"
CXX="${CXX:-c++}"
OUT="${TMPDIR:-/tmp}/oiria_oml_cc"

"$CXX" -std=c++17 -O2 \
    -I"$ROOT" \
    -I"$ROOT/hardware/drivers/lcd/fb" \
    -I"$ROOT/hardware/drivers/lcd/fb/host_test/stubs" \
    "$ROOT/hardware/drivers/lcd/fb/fb_oml.cpp" \
    "$ROOT/hardware/drivers/lcd/fb/fb_block.c" \
    "$ROOT/hardware/drivers/lcd/fb/host_test/oml_cc.cpp" \
    -o "$OUT"

exec "$OUT" "$@"

#!/usr/bin/env bash
# make_test_data.sh - regenerate the blitmap host test data with desktop/blitmap.sh.
#   hardware/drivers/lcd/blitmap/host_test/make_test_data.sh [SOURCE_DIR]
# SOURCE_DIR is the font cache of fonts/blitmaps/make_fonts.sh (run that
# first; it downloads DejaVuSansMono.ttf).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../../../../.." && pwd)"
TOOL="$ROOT/desktop/blitmap.sh"
SRC="${1:-${XDG_CACHE_HOME:-$HOME/.cache}/oiria-fontsrc}"
cd "$HERE/data"
"$TOOL" image -i test_arrow.pbm --ink dark -n test_arrow -o . --license "OIRIA test data"
"$TOOL" image -i test_ramp.pgm --ink light --bpp 4 -n test_ramp4 -o . --license "OIRIA test data"
"$TOOL" image -i test_ramp.pgm --ink light --bpp 2 -n test_ramp2 -o . --license "OIRIA test data"
# Inline icon sets (text step 2): 1 bpp arrow + dot at U+E000, a 4 bpp ramp at U+E100.
"$TOOL" icons -i test_arrow.pbm -i test_dot.pbm --ink dark -n test -o . --license "OIRIA test data"
"$TOOL" icons -i test_ramp.pgm --ink light --bpp 4 --first 0xE100 -n test_aa -o . --license "OIRIA test data"
# Antialiased font: exercises the 4 bpp glyph path (not used by the firmware).
"$TOOL" font -i "$SRC/DejaVuSansMono.ttf" --size 12 --bpp 4 --ranges ascii -n test_dejavu_aa_12 -o . \
    --license "DejaVu Sans Mono 2.37, Bitstream Vera license + public domain (fonts/blitmaps/LICENSES/dejavu.txt)"

#!/usr/bin/env bash
# blitmap.sh - convert fonts and 1-bit images to blitmap C data for OIRIA.
#
# Format: hardware/drivers/lcd/blitmap/blitmap.h. Notes and examples:
# hardware/drivers/lcd/blitmap/blitmap_notes.md.
#
# Dependencies (Arch Linux):
#   sudo pacman -S python python-pillow python-freetype-py
#   python-pillow       reads PNG/BMP sheets and images, writes the preview PNG.
#   python-freetype-py  FreeType bindings. One library reads TTF, OTF, BDF and
#                       PCF (also .pcf.gz), with the font's own hinting and its
#                       Unicode charmap. Only needed for those inputs.
# To use a virtualenv instead: BLITMAP_PYTHON=/path/to/venv/bin/python blitmap.sh ...
#
# Usage:
#   blitmap.sh font  -i FONT  -n NAME [options]   TTF/OTF/BDF/PCF/PNG grid -> bm_NAME.h/.c
#   blitmap.sh image -i IMAGE -n NAME [options]   PNG/BMP -> bmi_NAME.h/.c
#   blitmap.sh icons -i A.png -i B.png -n SET     PNG/BMP list -> bmis_SET.h/.c (inline text icons)
#   blitmap.sh vector -i FONT -n NAME [options]   TTF/OTF outlines -> vf_NAME.h/.c (SVG paths for
#                                                 lcd/vfont, rasterized on the device at any size)
#   blitmap.sh font --help / image --help / icons --help / vector --help for all options.
#
# Examples:
#   blitmap.sh font -i DejaVuSansMono.ttf --size 16 --ranges ascii,latin1 -n dejavu_mono_16
#   blitmap.sh font -i ter-u16n.bdf --ranges ascii,latin1,box -n ter_8x16
#   blitmap.sh font -i 5x8.bdf --scale 2 -n mono_10x16
#   blitmap.sh font -i sheet.png --cell 6x8 --first 0x20 -n my_font
#   blitmap.sh font -i Tamzen5x9r.bdf --subpixel -n micro_sp
#   blitmap.sh image -i battery.png -n battery
#   blitmap.sh icons -i battery.png -i wifi.png --height 8 --bpp 2 -n status
#   blitmap.sh vector -i Orbitron.ttf --wght 700 --ranges ascii -n display --golden 24
set -euo pipefail

PY="${BLITMAP_PYTHON:-python3}"
if ! command -v "$PY" >/dev/null 2>&1; then
    echo "blitmap: '$PY' not found. Install Python: sudo pacman -S python" >&2
    exit 2
fi

exec "$PY" - "$@" <<'PYEOF'
import sys, os, argparse, math, shlex

TOOL_VERSION = 1
FORMAT_VERSION = 1          # BLITMAP_FORMAT_VERSION in enums_blitmap.h
FLAG_CELLS, FLAG_SUBPIXEL, FLAG_FIXED = 1, 2, 4
NO_GLYPH = 0xFFFF
RANGE_ALIASES = {
    "ascii":  (0x20, 0x7E),
    "latin1": (0xA0, 0xFF),
    "box":    (0x2500, 0x257F),
    "block":  (0x2580, 0x259F),
    "arrows": (0x2190, 0x21FF),
    "digits": (0x30, 0x39),
}
DEFAULT_SAMPLE = "AaBbGgQq 0123 {}[]|~?"
FONT_EXT = (".ttf", ".otf", ".ttc", ".bdf", ".pcf", ".pcf.gz", ".otb")
IMAGE_EXT = (".png", ".bmp", ".gif", ".tga", ".pbm", ".pgm", ".ppm")


def die(msg, code=1):
    print("blitmap: " + msg, file=sys.stderr)
    sys.exit(code)


def need_pillow():
    try:
        from PIL import Image  # noqa: F401
    except ImportError:
        die("Pillow is missing. Install it: sudo pacman -S python-pillow\n"
            "         (or pip install pillow in a virtualenv, then set BLITMAP_PYTHON)", 2)


def need_freetype():
    try:
        import freetype  # noqa: F401
    except ImportError:
        die("freetype-py is missing (needed for TTF/OTF/BDF/PCF). Install it:\n"
            "         sudo pacman -S python-freetype-py\n"
            "         (or pip install freetype-py in a virtualenv, then set BLITMAP_PYTHON)", 2)


def parse_int(s):
    return int(s, 0)


def parse_ranges(spec):
    out = []
    for part in spec.split(","):
        part = part.strip().lower()
        if not part:
            continue
        if part in RANGE_ALIASES:
            out.append(RANGE_ALIASES[part])
            continue
        if "-" in part:
            a, b = part.split("-", 1)
            a, b = parse_int(a), parse_int(b)
        else:
            a = b = parse_int(part)
        if a > b or a < 0 or b > 0x10FFFF:
            die("bad range '%s'" % part)
        out.append((a, b))
    cps = sorted(set(cp for a, b in out for cp in range(a, b + 1)))
    if not cps:
        die("--ranges selects no codepoints")
    return cps


class Glyph:
    """One glyph. px: rows of coverage 0..255. top: box top above the
    baseline (pixels, positive up). x_off: box left minus pen x."""
    __slots__ = ("cp", "w", "h", "x_off", "top", "adv", "px")

    def __init__(self, cp, w, h, x_off, top, adv, px):
        self.cp, self.w, self.h, self.x_off, self.top, self.adv, self.px = cp, w, h, x_off, top, adv, px


# --------------------------------------------------------------------------
# Loaders
# --------------------------------------------------------------------------

def strike_names(strikes):
    return ", ".join(str(s.height) for s in strikes)


def select_strike(face, path, size):
    """Bitmap fonts (BDF/PCF): pick the strike that matches --size."""
    strikes = face.available_sizes
    if not strikes:
        die("%s has no bitmap strikes" % path)
    idx = 0
    if size:
        match = [i for i, s in enumerate(strikes)
                 if s.height == size or (s.y_ppem + 32) // 64 == size]
        if not match:
            die("no %d px strike in %s; it has: %s" % (size, path, strike_names(strikes)))
        idx = match[0]
    elif len(strikes) > 1:
        die("%s has several strikes (%s); pick one with --size" % (path, strike_names(strikes)))
    face.select_size(idx)


def open_face(path, args):
    import freetype
    try:
        face = freetype.Face(path)
    except Exception as e:  # FreeType raises its own error types
        die("FreeType could not open %s: %s" % (path, e))
    if face.is_scalable:
        if not args.size:
            die("--size PX is required for outline fonts (TTF/OTF)")
        face.set_pixel_sizes(0, args.size)
    else:
        select_strike(face, path, args.size)
    return face


def load_flags(face, args):
    """Bitmap fonts and --render mono: FreeType's monochrome rasterizer.
    Otherwise grayscale, cut at --threshold later."""
    import freetype
    if not face.is_scalable or args.render == "mono":
        flags = freetype.FT_LOAD_RENDER | freetype.FT_LOAD_TARGET_MONO
        if args.hinting == "none":
            flags |= freetype.FT_LOAD_NO_HINTING
        return flags
    hint = {"normal": 0, "light": freetype.FT_LOAD_TARGET_LIGHT,
            "none": freetype.FT_LOAD_NO_HINTING}[args.hinting]
    return freetype.FT_LOAD_RENDER | hint


def bitmap_coverage(bm, cp):
    """Rows of coverage 0..255 from a FreeType bitmap (mono or gray)."""
    import freetype
    pitch, buf = bm.pitch, bm.buffer
    if bm.pixel_mode == freetype.FT_PIXEL_MODE_MONO:
        def at(x, y):
            return 255 if (buf[y * pitch + (x >> 3)] >> (7 - (x & 7))) & 1 else 0
    elif bm.pixel_mode == freetype.FT_PIXEL_MODE_GRAY:
        grays = max(1, bm.num_grays - 1)
        def at(x, y):
            return buf[y * pitch + x] * 255 // grays
    else:
        die("U+%04X: FreeType pixel mode %d not handled" % (cp, bm.pixel_mode))
    return [[at(x, y) for x in range(bm.width)] for y in range(bm.rows)]


def load_freetype(path, args, cps):
    need_freetype()
    face = open_face(path, args)
    flags = load_flags(face, args)
    glyphs = {}
    missing = 0
    for cp in cps:
        if face.get_char_index(cp) == 0:
            missing += 1
            continue
        face.load_char(cp, flags)
        slot = face.glyph
        px = bitmap_coverage(slot.bitmap, cp)
        adv = (slot.advance.x + 32) >> 6
        glyphs[cp] = Glyph(cp, slot.bitmap.width, slot.bitmap.rows, slot.bitmap_left,
                           slot.bitmap_top, adv, px)
    asc = (face.size.ascender + 63) >> 6
    desc = (-face.size.descender + 63) >> 6
    return glyphs, (asc, desc), missing


def ink_of(rgba, ink_mode):
    """Coverage 0..255 of one RGBA pixel."""
    r, g, b, a = rgba
    lum = (r * 299 + g * 587 + b * 114) // 1000
    if ink_mode == "alpha":
        return a
    if ink_mode == "dark":
        v = 255 - lum
    else:
        v = lum
    return v * a // 255


def detect_ink(img):
    """'alpha' when the image has transparency, else the ink is the color
    that is not the majority (dark ink on light paper or the reverse)."""
    raw = img.tobytes()
    px = [tuple(raw[i:i + 4]) for i in range(0, len(raw), 4)]
    if any(p[3] < 255 for p in px):
        return "alpha"
    light = sum(1 for p in px if (p[0] * 299 + p[1] * 587 + p[2] * 114) // 1000 >= 128)
    return "dark" if light * 2 >= len(px) else "light"


def load_grid(path, args, cps):
    need_pillow()
    from PIL import Image
    if not args.cell:
        die("PNG/BMP font sheets need --cell WxH (and --first CP)")
    try:
        cw, ch = (int(v) for v in args.cell.lower().split("x"))
    except ValueError:
        die("--cell must look like 6x8")
    img = Image.open(path).convert("RGBA")
    cols = args.cols or img.width // cw
    rows = img.height // ch
    if cols <= 0 or rows <= 0:
        die("sheet %dx%d is smaller than one %dx%d cell" % (img.width, img.height, cw, ch))
    ink = args.ink if args.ink != "auto" else detect_ink(img)
    baseline = args.baseline if args.baseline is not None else ch
    want = set(cps)
    glyphs = {}
    count = args.count or cols * rows
    for i in range(min(count, cols * rows)):
        cp = args.first + i
        if cp not in want:
            continue
        cx, cy = (i % cols) * cw, (i // cols) * ch
        px = [[ink_of(img.getpixel((cx + x, cy + y)), ink) for x in range(cw)] for y in range(ch)]
        glyphs[cp] = Glyph(cp, cw, ch, 0, baseline, cw, px)
    missing = len(want) - len(glyphs)
    return glyphs, (baseline, ch - baseline), missing


# --------------------------------------------------------------------------
# Transforms
# --------------------------------------------------------------------------

def scale_glyph(g, n):
    px = [[v for v in row for _ in range(n)] for row in g.px for _ in range(n)]
    return Glyph(g.cp, g.w * n, g.h * n, g.x_off * n, g.top * n, g.adv * n, px)


def binarize(g, threshold):
    g.px = [[255 if v >= threshold else 0 for v in row] for row in g.px]


def trim(g):
    """Crop the box to the ink. Empty glyphs get a 0x0 box."""
    ys = [y for y in range(g.h) if any(g.px[y])]
    if not ys:
        g.w = g.h = 0
        g.px = []
        g.x_off = 0
        g.top = 0
        return
    xs = [x for x in range(g.w) if any(g.px[y][x] for y in range(g.h))]
    y0, y1, x0, x1 = ys[0], ys[-1], xs[0], xs[-1]
    g.px = [row[x0:x1 + 1] for row in g.px[y0:y1 + 1]]
    g.x_off += x0
    g.top -= y0
    g.w, g.h = x1 - x0 + 1, y1 - y0 + 1


def quantize(v, bpp):
    levels = (1 << bpp) - 1
    return (v * levels + 127) // 255


def pack_rows(px, w, h, bpp, threshold):
    """LSB-first packed rows (blitmap.h)."""
    rb = (w * bpp + 7) // 8
    out = bytearray(rb * h)
    for y in range(h):
        for x in range(w):
            v = px[y][x]
            q = (1 if v >= threshold else 0) if bpp == 1 else quantize(v, bpp)
            if q:
                bit = x * bpp
                out[y * rb + (bit >> 3)] |= q << (bit & 7)
    return bytes(out)


# --------------------------------------------------------------------------
# Font assembly
# --------------------------------------------------------------------------

class Font:
    pass


def prepare_glyphs(args, glyphs):
    """Sorted glyph list, binarized for 1 bpp and trimmed to the ink box."""
    gl = [glyphs[cp] for cp in sorted(glyphs)]
    if not gl:
        die("no glyphs found for the selected ranges")
    if args.bpp == 1:
        for g in gl:
            binarize(g, args.threshold)
    for g in gl:
        trim(g)
    return gl


def vertical_metrics(args, gl, font_metrics):
    """(ascent, line height) from the ink boxes or the font, plus overrides."""
    inked = [g for g in gl if g.h]
    if args.metrics == "font":
        asc, desc = font_metrics
    else:
        asc = max([g.top for g in inked] or [font_metrics[0]])
        desc = max([g.h - g.top for g in inked] or [font_metrics[1]])
    if args.ascent is not None:
        asc = args.ascent
    line_h = args.line_height if args.line_height else asc + desc
    if line_h <= 0 or line_h > 255 or asc < 0 or asc > 255:
        die("line height %d / ascent %d out of range 1..255" % (line_h, asc))
    return asc, line_h


def apply_advances(args, gl):
    """--fixed / --advance / --spacing / --space-width. Returns True when the
    font is fixed width."""
    if args.advance and not args.fixed:
        die("--advance needs --fixed")
    if args.fixed:
        adv = args.advance or max(g.adv for g in gl)
        for g in gl:
            g.adv = adv
    if args.spacing:
        for g in gl:
            g.adv += args.spacing
    if args.space_width is not None:
        for g in gl:
            if g.h == 0:
                g.adv = args.space_width
    return bool(args.fixed)


def check_glyph_fields(gl, asc):
    """Every glyph field has to fit its blitmap_glyph_t bit field."""
    for g in gl:
        if not (0 <= g.adv <= 255 and g.w <= 255 and g.h <= 255 and -128 <= g.x_off <= 127):
            die("U+%04X does not fit the format (advance %d, box %dx%d, x_off %d)" % (
                g.cp, g.adv, g.w, g.h, g.x_off))
        y_off = asc - g.top
        if g.h and not (-128 <= y_off <= 127):
            die("U+%04X: y offset %d out of range" % (g.cp, y_off))


def fits_cell(f, g):
    if g.h == 0:
        return True
    y_off = f.asc - g.top
    return (g.adv == f.cell_w and g.x_off >= 0 and g.x_off + g.w <= f.cell_w
            and y_off >= 0 and y_off + g.h <= f.line_h)


def choose_layout(args, f, gl):
    """"cells" when every glyph fits the cell and that is not bigger than a
    glyph table; "glyphs" otherwise. --layout forces one."""
    cells_ok = all(g.adv == f.cell_w and fits_cell(f, g) for g in gl)
    rb_cell = (f.cell_w * f.bpp + 7) // 8
    cells_bytes = len(gl) * rb_cell * f.line_h
    glyph_bytes = sum(((g.w * f.bpp + 7) // 8) * g.h for g in gl) + 8 * len(gl)
    layout = args.layout
    if layout == "cells" and not cells_ok:
        die("--layout cells: some glyphs are wider than the advance or outside the line box")
    if layout == "auto":
        layout = "cells" if cells_ok and cells_bytes <= glyph_bytes else "glyphs"
    return layout


def cell_pixels(f, g):
    """Glyph pixels placed in a full cell_w x line_h cell."""
    px = [[0] * f.cell_w for _ in range(f.line_h)]
    y_off = f.asc - g.top
    for y in range(g.h):
        for x in range(g.w):
            px[y_off + y][g.x_off + x] = g.px[y][x]
    return px


def pack_glyphs(f, gl):
    """Fills f.bitmap and f.entries: (cp, offset, adv, w, h, x_off, y_off, nbytes)."""
    bitmap = bytearray()
    f.entries = []
    for g in gl:
        if f.layout == "cells":
            data = pack_rows(cell_pixels(f, g), f.cell_w, f.line_h, f.bpp, 1)
            f.entries.append((g.cp, len(bitmap), g.adv, f.cell_w, f.line_h, 0, 0, len(data)))
        else:
            data = pack_rows(g.px, g.w, g.h, f.bpp, 1)
            f.entries.append((g.cp, len(bitmap), g.adv, g.w, g.h, g.x_off,
                              (f.asc - g.top) if g.h else 0, len(data)))
        bitmap += data
    if len(bitmap) >= 1 << 24:
        die("bitmap is %d bytes; glyph offsets are 24 bits" % len(bitmap))
    f.bitmap = bytes(bitmap)


def build_ranges(gl):
    """[first, count, glyph index] runs of consecutive codepoints."""
    if len(gl) > 0xFFFE:
        die("too many glyphs")
    ranges = []
    for i, g in enumerate(gl):
        if ranges and g.cp == ranges[-1][0] + ranges[-1][1] and ranges[-1][1] < 0xFFFF:
            ranges[-1][1] += 1
        else:
            ranges.append([g.cp, 1, i])
    return ranges


def fallback_index(args, gl):
    """Glyph index of --fallback ('?' by default, none when negative)."""
    fb = args.fallback
    idx = {g.cp: i for i, g in enumerate(gl)}
    if fb is None:
        return idx.get(0x3F, NO_GLYPH)
    if fb < 0:
        return NO_GLYPH
    if fb not in idx:
        die("--fallback U+%04X is not in the font" % fb)
    return idx[fb]


def build_font(args, glyphs, font_metrics):
    if args.subpixel and args.bpp != 1:
        die("--subpixel works with --bpp 1 only")
    f = Font()
    f.bpp = args.bpp
    f.flags = FLAG_SUBPIXEL if args.subpixel else 0
    gl = prepare_glyphs(args, glyphs)
    f.asc, f.line_h = vertical_metrics(args, gl, font_metrics)
    if apply_advances(args, gl):
        f.flags |= FLAG_FIXED
    check_glyph_fields(gl, f.asc)
    f.cell_w = max(g.adv for g in gl)
    f.glyphs = gl
    f.layout = choose_layout(args, f, gl)
    if f.layout == "cells":
        f.flags |= FLAG_CELLS
    pack_glyphs(f, gl)
    f.cell_h = f.line_h if f.layout == "cells" else max([e[4] for e in f.entries] or [0])
    f.ranges = build_ranges(gl)
    f.fallback = fallback_index(args, gl)
    return f


# --------------------------------------------------------------------------
# Reference rendering (same rules as fb_text_raster.c), used for the preview and
# the golden sample that the host test compares against.
# --------------------------------------------------------------------------

def unpack(f, e):
    cp, off, adv, w, h, x_off, y_off, n = e
    rb = (w * f.bpp + 7) // 8
    mask = (1 << f.bpp) - 1
    rows = []
    for y in range(h):
        row = []
        for x in range(w):
            bit = x * f.bpp
            row.append((f.bitmap[off + y * rb + (bit >> 3)] >> (bit & 7)) & mask)
        rows.append(row)
    return rows


def layout_text(f, text):
    """[(entry or None, pen)] and the end pen, in units (subpixels for
    subpixel fonts). Control characters advance cell_w and draw nothing;
    codepoints not in the font use the fallback glyph, or advance cell_w."""
    idx = {e[0]: e for e in f.entries}
    fallback = f.entries[f.fallback] if f.fallback != NO_GLYPH else None
    pen, out = 0, []
    for ch in text:
        cp = ord(ch)
        if cp < 0x20 or cp == 0x7F:
            pen += f.cell_w
            continue
        e = idx.get(cp, fallback)
        if e is None:
            pen += f.cell_w
            continue
        out.append((e, pen))
        pen += e[2]
    return out, pen


def render_units(f, text):
    """Coverage canvas in units: (rows, origin_x). Values 0..(1<<bpp)-1."""
    placed, end = layout_text(f, text)
    x0 = min([0] + [pen + e[5] for e, pen in placed])
    x1 = max([end] + [pen + e[5] + e[3] for e, pen in placed])
    y0 = min([0] + [e[6] for e, _ in placed if e[4]])
    y1 = max([f.line_h] + [e[6] + e[4] for e, _ in placed])
    W, H = x1 - x0, y1 - y0
    canvas = [[0] * W for _ in range(H)]
    for e, pen in placed:
        rows = unpack(f, e)
        for y, row in enumerate(rows):
            for x, v in enumerate(row):
                if v:
                    canvas[e[6] + y - y0][pen + e[5] + x - x0] = v
    return canvas, -x0, -y0


def units_to_rgb(f, canvas, ox):
    """RGB pixels (0/255 per channel) as the panel shows them at angle 0.
    Normal fonts: gray = coverage. Subpixel fonts: unit u lights channel
    u % 3 (R, G, B in reading order) of pixel u // 3."""
    levels = (1 << f.bpp) - 1
    H = len(canvas)
    Wu = len(canvas[0]) if H else 0
    if not (f.flags & FLAG_SUBPIXEL):
        return [[(v * 255 // levels,) * 3 for v in row] for row in canvas], ox
    # Pad so the pen origin is at a pixel boundary.
    pad = (-ox) % 3
    oxp = (ox + pad) // 3
    W = (Wu + pad + 2) // 3
    out = [[[0, 0, 0] for _ in range(W)] for _ in range(H)]
    for y in range(H):
        for u in range(Wu):
            if canvas[y][u]:
                s = u + pad
                out[y][s // 3][s % 3] = 255
    return [[tuple(p) for p in row] for row in out], oxp


def write_ppm(path, rgb, ox, oy, text):
    H = len(rgb)
    W = len(rgb[0]) if H else 0
    with open(path, "wb") as fh:
        fh.write(b"P6\n")
        fh.write(("# blitmap-sample-hex %s\n" % text.encode("utf-8").hex()).encode())
        fh.write(("# blitmap-origin %d %d\n" % (ox, oy)).encode())
        fh.write(("%d %d\n255\n" % (W, H)).encode())
        for row in rgb:
            for p in row:
                fh.write(bytes(p))


def glyph_box(f):
    """(min_x, min_y, w, h) in units covering every glyph and the line box."""
    min_x = min([0] + [e[5] for e in f.entries])
    max_x = max([f.cell_w] + [e[5] + e[3] for e in f.entries])
    min_y = min([0] + [e[6] for e in f.entries if e[4]])
    max_y = max([f.line_h] + [e[6] + e[4] for e in f.entries])
    return min_x, min_y, max_x - min_x, max_y - min_y


def sample_blocks(f, sample_lines):
    """[(kind, rgb rows)]: "zoom" for every line, plus "1:1" for subpixel fonts."""
    blocks = []
    for line in sample_lines:
        canvas, ox, _ = render_units(f, line)
        rgb, _ = units_to_rgb(f, canvas, ox)
        blocks.append(("zoom", rgb))
        if f.flags & FLAG_SUBPIXEL:
            blocks.append(("1:1", rgb))
    return blocks


class SampleScale:
    """Normal fonts: each panel pixel is a sz x sz square. Subpixel fonts:
    each pixel is three stripes (R, G, B, left to right), each sz wide and
    3 * sz tall."""
    def __init__(self, f, zoom):
        self.sp = bool(f.flags & FLAG_SUBPIXEL)
        self.sz = 2 if self.sp else max(1, zoom // 2)
        self.px_w = self.px_h = 3 * self.sz if self.sp else self.sz

    def block_h(self, kind, rgb):
        return len(rgb) * (self.px_h if kind == "zoom" else 1) + 6

    def block_w(self, kind, rgb):
        return (len(rgb[0]) if rgb else 0) * (self.px_w if kind == "zoom" else 1) + 12


def draw_zoomed_pixel(d, sc, x0, y0, p):
    if not sc.sp:
        d.rectangle([x0, y0, x0 + sc.sz - 1, y0 + sc.sz - 1], fill=p)
        return
    for ch in range(3):
        if p[ch]:
            col = [0, 0, 0]
            col[ch] = 255
            xs = x0 + ch * sc.sz
            d.rectangle([xs, y0, xs + sc.sz - 1, y0 + sc.px_h - 1], fill=tuple(col))


def draw_sample_block(img, d, sc, kind, rgb, y):
    for ry, row in enumerate(rgb):
        for rx, p in enumerate(row):
            if p == (0, 0, 0):
                continue
            if kind == "1:1":
                img.putpixel((6 + rx, y + ry), p)
            else:
                draw_zoomed_pixel(d, sc, 6 + rx * sc.px_w, y + ry * sc.px_h, p)


def draw_glyph_cell(d, f, e, bx, by, zoom):
    """Line box, baseline (red) and the glyph's coverage, zoom x zoom per unit."""
    levels = (1 << f.bpp) - 1
    d.rectangle([bx, by, bx + e[2] * zoom - 1, by + f.line_h * zoom - 1], fill=(36, 36, 48))
    d.line([bx, by + f.asc * zoom, bx + e[2] * zoom - 1, by + f.asc * zoom], fill=(120, 40, 40))
    for gy, row in enumerate(unpack(f, e)):
        for gx, v in enumerate(row):
            if v:
                c = v * 255 // levels
                x0 = bx + (e[5] + gx) * zoom
                y0 = by + (e[6] + gy) * zoom
                d.rectangle([x0, y0, x0 + zoom - 1, y0 + zoom - 1], fill=(c, c, c))


def write_preview(path, f, sample_lines, title):
    """Sample lines as the panel shows them, then a grid of every glyph
    (one unit = one square; subpixel fonts show subpixels as white squares)."""
    need_pillow()
    from PIL import Image, ImageDraw
    min_x, min_y, gw, gh = glyph_box(f)
    zoom = max(2, -(-48 // max(1, gh)))   # cells about 48 px tall
    cols = 16
    cell_w, cell_h = gw * zoom + 4, gh * zoom + 4
    rows = -(-len(f.entries) // cols)
    sc = SampleScale(f, zoom)
    blocks = sample_blocks(f, sample_lines)
    sample_h = sum(sc.block_h(k, r) for k, r in blocks) + 6
    sample_w = max([sc.block_w(k, r) for k, r in blocks] + [0])
    img = Image.new("RGB", (max(cols * cell_w + 1, sample_w), sample_h + rows * cell_h + 1),
                    (0, 0, 0) if sc.sp else (24, 24, 28))
    d = ImageDraw.Draw(img)
    y = 6
    for kind, rgb in blocks:
        draw_sample_block(img, d, sc, kind, rgb, y)
        y += sc.block_h(kind, rgb)
    for i, e in enumerate(f.entries):
        cx = (i % cols) * cell_w
        cy = sample_h + (i // cols) * cell_h
        d.rectangle([cx, cy, cx + cell_w, cy + cell_h], outline=(60, 60, 70))
        draw_glyph_cell(d, f, e, cx + 2 - min_x * zoom, cy + 2 - min_y * zoom, zoom)
    img.save(path)


# --------------------------------------------------------------------------
# C output
# --------------------------------------------------------------------------

def c_char(cp):
    ch = chr(cp)
    if 0x20 <= cp < 0x7F and ch not in "*/\\":
        return " '%s'" % ch
    return ""


def hex_bytes(data, indent="    ", per_line=16):
    lines = []
    for i in range(0, len(data), per_line):
        lines.append(indent + ", ".join("0x%02x" % b for b in data[i:i + per_line]) + ",")
    return lines


def comment_safe(text):
    """ASCII only, and no comment terminator, so the line is safe in a C comment."""
    text = "".join(ch if ord(ch) < 0x80 else "\\u%04X" % ord(ch) for ch in text)
    return text.replace("*/", "* /")


def header_comment(args, src, summary):
    cmd = ["blitmap.sh", args.cmd] + [a if a != args.input else os.path.basename(a) for a in sys.argv[2:]]
    out = ["/* Generated by desktop/blitmap.sh (tool %d, format %d). Do not edit;" % (TOOL_VERSION, FORMAT_VERSION),
           " * change the source or the options and run the tool again:",
           " *   " + comment_safe(shlex.join(cmd)),
           " * Source: %s" % os.path.basename(src)]
    if args.license:
        out.append(" * License: %s" % comment_safe(args.license))
    out += [" * " + s for s in summary]
    out.append(" */")
    return out


FONT_STRUCT_BYTES = 36    # sizeof(blitmap_font_t) on a 32-bit target (static assert in blitmap.c)
IMAGE_STRUCT_BYTES = 24   # sizeof(blitmap_image_t), same


def font_summary(f):
    nb, ng = len(f.bitmap), len(f.entries)
    table = 0 if f.layout == "cells" else 8 * ng
    rbytes = 8 * len(f.ranges)
    return [
        "%d glyphs in %d ranges, %d bpp%s, layout %s, cell %dx%d, line %d, baseline %d" % (
            ng, len(f.ranges), f.bpp, ", subpixel" if f.flags & FLAG_SUBPIXEL else "",
            f.layout, f.cell_w, f.cell_h, f.line_h, f.asc),
        "Flash: bitmap %d B + glyph table %d B + ranges %d B + font struct %d B = %d B" % (
            nb, table, rbytes, FONT_STRUCT_BYTES, nb + table + rbytes + FONT_STRUCT_BYTES),
    ]


def extern_c_block(decls):
    return ["#ifdef __cplusplus", 'extern "C" {', "#endif", ""] + decls + \
           ["", "#ifdef __cplusplus", "}", "#endif", ""]


def font_header_lines(args, hc, sym, ft):
    h = hc + ["#pragma once", '#include "%s"' % args.blitmap_include]
    decls = ["extern const blitmap_font_t %s;" % sym]
    if not args.no_fontdata:
        h.append('#include "%s"' % args.fontdata_include)
        decls.append("extern const fontdata %s;" % ft)
    return h + [""] + extern_c_block(decls)


def font_bitmap_lines(f, sym):
    c = ["static const uint8_t %s_bitmap[] = {" % sym]
    for e in f.entries:
        c.append("    /* U+%04X%s */" % (e[0], c_char(e[0])))
        c += hex_bytes(f.bitmap[e[1]:e[1] + e[7]])
    if not f.bitmap:
        c.append("    0x00,  /* no ink; bitmap_size is 0 */")
    return c + ["};", ""]


def glyph_table_lines(f, sym):
    if f.layout == "cells":
        return []
    c = ["static const blitmap_glyph_t %s_glyphs[] = {" % sym]
    for e in f.entries:
        c.append("    { .offset = %d, .advance = %d, .w = %d, .h = %d, .x_off = %d, .y_off = %d },  /* U+%04X%s */" % (
            e[1], e[2], e[3], e[4], e[5], e[6], e[0], c_char(e[0])))
    return c + ["};", ""]


def range_lines(f, sym):
    c = ["static const blitmap_range_t %s_ranges[] = {" % sym]
    for first, count, glyph in f.ranges:
        c.append("    { 0x%04X, %d, %d }," % (first, count, glyph))
    return c + ["};", ""]


def flag_expr(flags):
    names = [n for bit, n in ((FLAG_CELLS, "BLITMAP_FLAG_CELLS"),
                              (FLAG_SUBPIXEL, "BLITMAP_FLAG_SUBPIXEL"),
                              (FLAG_FIXED, "BLITMAP_FLAG_FIXED")) if flags & bit]
    return " | ".join(names) if names else "BLITMAP_FLAG_NONE"


def font_struct_lines(f, sym, name):
    return ["const blitmap_font_t %s = {" % sym,
            "    .version = BLITMAP_FORMAT_VERSION,",
            "    .bpp = BLITMAP_BPP_%d," % f.bpp,
            "    .flags = %s," % flag_expr(f.flags),
            "    .cell_w = %d," % f.cell_w,
            "    .cell_h = %d," % f.cell_h,
            "    .line_h = %d," % f.line_h,
            "    .baseline = %d," % f.asc,
            "    .reserved = 0,",
            "    .glyph_count = %d," % len(f.entries),
            "    .range_count = %d," % len(f.ranges),
            "    .fallback = %s," % ("BLITMAP_NO_GLYPH" if f.fallback == NO_GLYPH else str(f.fallback)),
            "    .bitmap_size = %d," % len(f.bitmap),
            "    .ranges = %s_ranges," % sym,
            "    .glyphs = %s," % ("NULL" if f.layout == "cells" else sym + "_glyphs"),
            "    .bitmap = %s_bitmap," % sym,
            '    .name = "%s",' % name,
            "};"]


def write_font_c(args, f):
    """(header text, source text, summary lines)."""
    sym = "bm_" + args.name
    ft = args.fontdata or ("ft_" + args.name)
    summary = font_summary(f)
    hc = header_comment(args, args.input, summary)
    h = font_header_lines(args, hc, sym, ft)
    c = (hc + ['#include "%s.h"' % sym, ""] + font_bitmap_lines(f, sym) + glyph_table_lines(f, sym)
         + range_lines(f, sym) + font_struct_lines(f, sym, args.name))
    if not args.no_fontdata:
        c += ["", "const fontdata %s = { &%s, false };" % (ft, sym)]
    c.append("")
    return "\n".join(h), "\n".join(c), summary


def write_text(path, text):
    with open(path, "w") as fh:
        fh.write(text)


def preview_dir(args):
    pdir = args.preview_dir or os.path.join(args.out, "preview")
    os.makedirs(pdir, exist_ok=True)
    return pdir


def load_font_source(args):
    """(glyphs, (ascent, descent), missing count), scaled by --scale."""
    src = args.input
    low = src.lower()
    cps = parse_ranges(args.ranges)
    if low.endswith(FONT_EXT):
        glyphs, metrics, missing = load_freetype(src, args, cps)
    elif low.endswith(IMAGE_EXT):
        glyphs, metrics, missing = load_grid(src, args, cps)
    else:
        die("unknown input type '%s' (fonts: %s; sheets: %s)" % (src, " ".join(FONT_EXT), " ".join(IMAGE_EXT)))
    if args.scale > 1:
        glyphs = {cp: scale_glyph(g, args.scale) for cp, g in glyphs.items()}
        metrics = (metrics[0] * args.scale, metrics[1] * args.scale)
    return glyphs, metrics, missing


def write_font_previews(args, f, pdir):
    """The preview PNG and the golden sample .ppm the host test reads."""
    sample = args.sample if args.sample is not None else DEFAULT_SAMPLE
    lines = [sample] + (args.preview_text or [])
    write_preview(os.path.join(pdir, "bm_%s.png" % args.name), f, lines, args.name)
    canvas, ox, oy = render_units(f, sample)
    rgb, oxp = units_to_rgb(f, canvas, ox)
    write_ppm(os.path.join(pdir, "bm_%s_sample.ppm" % args.name), rgb, oxp, oy, sample)


def cmd_font(args):
    glyphs, metrics, missing = load_font_source(args)
    f = build_font(args, glyphs, metrics)
    h, c, summary = write_font_c(args, f)
    os.makedirs(args.out, exist_ok=True)
    base = os.path.join(args.out, "bm_" + args.name)
    write_text(base + ".h", h)
    write_text(base + ".c", c)
    pdir = preview_dir(args)
    write_font_previews(args, f, pdir)
    print("bm_%s: %s" % (args.name, summary[0]))
    print("   %s" % summary[1])
    if missing:
        print("   %d codepoints of the ranges are not in the source (skipped)" % missing)
    print("   wrote %s.h/.c and %s/bm_%s.png" % (base, pdir, args.name))


def load_image_pixels(args):
    """Ink coverage rows (0..255) of the input image, and the ink rule used."""
    need_pillow()
    from PIL import Image
    img = Image.open(args.input).convert("RGBA")
    height = getattr(args, "height", None)
    if height:
        # Box filter: each output pixel is the mean of the source pixels it
        # covers, which keeps thin strokes as partial coverage at 2/4 bpp.
        w0, h0 = img.size
        img = img.resize((max(1, round(w0 * height / h0)), height), Image.BOX)
    ink = args.ink if args.ink != "auto" else detect_ink(img)
    w, h = img.size
    if w > 0xFFFF or h > 0xFFFF:
        die("image too large")
    px = [[ink_of(img.getpixel((x, y)), ink) for x in range(w)] for y in range(h)]
    if args.invert:
        px = [[255 - v for v in row] for row in px]
    return px, w, h, ink


def image_c_lines(args, hc, sym, data, w, h, rb):
    hh = hc + ["#pragma once", '#include "%s"' % args.blitmap_include, ""] + \
        extern_c_block(["extern const blitmap_image_t %s;" % sym])
    cc = hc + ['#include "%s.h"' % sym, "", "static const uint8_t %s_bitmap[] = {" % sym]
    for y in range(h):
        cc += hex_bytes(data[y * rb:(y + 1) * rb])
    if not data:
        cc.append("    0x00,")
    cc += ["};", "",
           "const blitmap_image_t %s = {" % sym,
           "    .version = BLITMAP_FORMAT_VERSION,",
           "    .bpp = BLITMAP_BPP_%d," % args.bpp,
           "    .flags = %s," % ("BLITMAP_FLAG_SUBPIXEL" if args.subpixel else "BLITMAP_FLAG_NONE"),
           "    .reserved = 0,",
           "    .w = %d," % w,
           "    .h = %d," % h,
           "    .row_bytes = %d," % rb,
           "    .bitmap_size = %d," % len(data),
           "    .bitmap = %s_bitmap," % sym,
           '    .name = "%s",' % args.name,
           "};", ""]
    return "\n".join(hh), "\n".join(cc)


def write_image_preview(path, data, w, h, rb, bpp):
    """Gray levels, scaled up so the long side is about 256 px."""
    from PIL import Image
    levels = (1 << bpp) - 1
    z = max(1, 256 // max(w, h, 1))
    prev = Image.new("RGB", (w * z, h * z), (24, 24, 28))
    for y in range(h):
        for x in range(w):
            bit = x * bpp
            v = (data[y * rb + (bit >> 3)] >> (bit & 7)) & levels
            if v:
                c = v * 255 // levels
                prev.paste((c, c, c), (x * z, y * z, x * z + z, y * z + z))
    prev.save(path)


def cmd_image(args):
    if args.subpixel and args.bpp != 1:
        die("--subpixel works with --bpp 1 only")
    px, w, h, ink = load_image_pixels(args)
    data = pack_rows(px, w, h, args.bpp, args.threshold)
    rb = (w * args.bpp + 7) // 8
    sym = "bmi_" + args.name
    summary = ["%dx%d, %d bpp%s, ink %s, %d bytes per row" % (w, h, args.bpp,
               ", subpixel" if args.subpixel else "", ink, rb),
               "Flash: bitmap %d B + image struct %d B = %d B" % (
                   len(data), IMAGE_STRUCT_BYTES, len(data) + IMAGE_STRUCT_BYTES)]
    hc = header_comment(args, args.input, summary)
    hh, cc = image_c_lines(args, hc, sym, data, w, h, rb)
    os.makedirs(args.out, exist_ok=True)
    base = os.path.join(args.out, sym)
    write_text(base + ".h", hh)
    write_text(base + ".c", cc)
    pdir = preview_dir(args)
    write_image_preview(os.path.join(pdir, sym + ".png"), data, w, h, rb, args.bpp)
    print("%s: %s" % (sym, summary[0]))
    print("   %s" % summary[1])
    print("   wrote %s.h/.c and %s/%s.png" % (base, pdir, sym))


ICON_CP_FIRST = 0xE000      # BLITMAP_ICON_CP_FIRST: start of the private use area
ICON_CP_LAST = 0xF8FF       # BLITMAP_ICON_CP_LAST


def icon_ident(path):
    """C identifier part from a file name: battery-full.png -> BATTERY_FULL."""
    stem = os.path.splitext(os.path.basename(path))[0]
    ident = "".join(ch if ch.isalnum() else "_" for ch in stem).upper()
    if not ident or ident[0].isdigit():
        ident = "I_" + ident
    return ident


def utf8_c_literal(cp):
    return '"' + "".join("\\x%02X" % b for b in chr(cp).encode("utf-8")) + '"'


def icon_set_lines(args, hc, icons):
    """(header text, source text). icons: [(ident, cp, data, w, h, rb)]."""
    sym = "bmis_" + args.name
    macro = sym.upper()
    defs = []
    for ident, cp, _, w, h, _ in icons:
        defs.append("#define %s_%s %s   /* U+%04X, %dx%d */" % (macro, ident, utf8_c_literal(cp), cp, w, h))
    hh = hc + ["#pragma once", '#include "%s"' % args.blitmap_include, "",
               "/* Put these in strings drawn with style.icons = &%s (fb_text.h):" % sym,
               ' *   "Battery " %s_%s " 80%%" */' % (macro, icons[0][0])] + defs + [""] + \
        extern_c_block(["extern const blitmap_icon_set_t %s;" % sym])
    cc = hc + ['#include "%s.h"' % sym, ""]
    for ident, cp, data, w, h, rb in icons:
        isym = "%s_%s" % (sym, ident.lower())
        cc += ["static const uint8_t %s_bitmap[] = {" % isym]
        for y in range(h):
            cc += hex_bytes(data[y * rb:(y + 1) * rb])
        if not data:
            cc.append("    0x00,")
        cc += ["};", "",
               "static const blitmap_image_t %s = {" % isym,
               "    .version = BLITMAP_FORMAT_VERSION,",
               "    .bpp = BLITMAP_BPP_%d," % args.bpp,
               "    .flags = BLITMAP_FLAG_NONE,",
               "    .reserved = 0,",
               "    .w = %d," % w,
               "    .h = %d," % h,
               "    .row_bytes = %d," % rb,
               "    .bitmap_size = %d," % len(data),
               "    .bitmap = %s_bitmap," % isym,
               '    .name = "%s_%s",' % (args.name, ident.lower()),
               "};", ""]
    cc += ["static const blitmap_image_t* const %s_icons[] = {" % sym]
    cc += ["    &%s_%s,   /* U+%04X */" % (sym, ident.lower(), cp) for ident, cp, *_ in icons]
    cc += ["};", "",
           "const blitmap_icon_set_t %s = {" % sym,
           "    .first_cp = 0x%04X," % args.first,
           "    .count = %d," % len(icons),
           "    .icons = %s_icons," % sym,
           '    .name = "%s",' % args.name,
           "};", ""]
    return "\n".join(hh), "\n".join(cc)


def cmd_icons(args):
    if args.first < ICON_CP_FIRST or args.first + len(args.input) - 1 > ICON_CP_LAST:
        die("--first 0x%X with %d icons leaves the private use area U+E000..U+F8FF" % (args.first, len(args.input)))
    icons, seen, total = [], set(), 0
    for i, path in enumerate(args.input):
        one = argparse.Namespace(**vars(args))
        one.input = path
        px, w, h, ink = load_image_pixels(one)
        data = pack_rows(px, w, h, args.bpp, args.threshold)
        rb = (w * args.bpp + 7) // 8
        ident = icon_ident(path)
        if ident in seen:
            die("two icons are named %s (file names must differ)" % ident)
        seen.add(ident)
        icons.append((ident, args.first + i, data, w, h, rb))
        total += len(data) + IMAGE_STRUCT_BYTES + 4
    summary = ["%d icons, %d bpp, U+%04X..U+%04X" % (len(icons), args.bpp, args.first, args.first + len(icons) - 1),
               "Flash: bitmaps + image structs + pointers %d B + set struct 16 B" % total,
               "Icons: " + ", ".join(os.path.basename(p) for p in args.input)]
    hc = header_comment(args, args.input[0], summary)
    hh, cc = icon_set_lines(args, hc, icons)
    os.makedirs(args.out, exist_ok=True)
    base = os.path.join(args.out, "bmis_" + args.name)
    write_text(base + ".h", hh)
    write_text(base + ".c", cc)
    pdir = preview_dir(args)
    for ident, cp, data, w, h, rb in icons:
        write_image_preview(os.path.join(pdir, "bmis_%s_%s.png" % (args.name, ident.lower())), data, w, h, rb, args.bpp)
    print("bmis_%s: %s" % (args.name, summary[0]))
    print("   %s" % summary[1])
    print("   wrote %s.h/.c and previews in %s" % (base, pdir))


VFONT_SRC_VERSION = 1       # VFONT_SRC_VERSION in lcd/vfont/structs_vfont.h
VECTOR_OUTLINE_EXT = (".ttf", ".otf", ".ttc")


class VectorGlyph:
    """One outline: SVG path in font units (y down, origin on the baseline at
    the pen), control box in the same space, advance in font units."""
    def __init__(self, cp, path, box, advance):
        self.cp, self.path, self.box, self.advance = cp, path, box, advance


def open_vector_face(args):
    need_freetype()
    import freetype
    face = freetype.Face(args.input)
    if not face.is_scalable:
        die("'%s' has no outlines" % args.input)
    if args.wght is not None:
        try:
            face.set_var_design_coords((args.wght,))
        except Exception as e:
            die("--wght: '%s' is not a variable font with a weight axis (%s)" % (args.input, e))
    # One pixel per font unit, in 26.6: the outline points are font units
    # times 64, with the variation applied (FT_LOAD_NO_SCALE skips it).
    face.set_char_size(face.units_per_EM * 64, 0, 72, 72)
    return face


def outline_to_path(outline):
    """FreeType outline (26.6, y up) -> SVG path string (font units, y down)."""
    parts = []
    cur = [None]

    def pt(v):
        return "%d %d" % (round(v.x / 64), -round(v.y / 64))

    def move_to(a, _):
        if parts:
            parts.append("Z")
        cur[0] = pt(a)
        parts.append("M" + cur[0])

    def line_to(a, _):
        p = pt(a)
        if p != cur[0]:          # FreeType repeats the start point; skip empty segments
            parts.append("L" + p)
        cur[0] = p

    def conic_to(c, a, _):
        cur[0] = pt(a)
        parts.append("Q" + pt(c) + " " + cur[0])

    def cubic_to(c1, c2, a, _):
        cur[0] = pt(a)
        parts.append("C" + pt(c1) + " " + pt(c2) + " " + cur[0])

    outline.decompose(None, move_to=move_to, line_to=line_to, conic_to=conic_to, cubic_to=cubic_to)
    if parts:
        parts.append("Z")
    return "".join(parts)


def load_vector_glyphs(args, face):
    """[VectorGlyph] sorted by codepoint, and the count of missing ones."""
    import freetype
    flags = freetype.FT_LOAD_NO_HINTING | freetype.FT_LOAD_NO_BITMAP
    out, missing = [], 0
    for cp in parse_ranges(args.ranges):
        if face.get_char_index(cp) == 0:
            missing += 1
            continue
        face.load_char(cp, flags)
        g = face.glyph
        path = outline_to_path(g.outline)
        if path:
            cb = g.outline.get_cbox()
            box = (math.floor(cb.xMin / 64), -math.ceil(cb.yMax / 64),
                   math.ceil(cb.xMax / 64), -math.floor(cb.yMin / 64))
        else:
            box = (0, 0, 0, 0)
        if len(path) > 0xFFFF:
            die("U+%04X: path is %d bytes (limit 65535)" % (cp, len(path)))
        out.append(VectorGlyph(cp, path, box, round(g.advance.x / 64)))
    if not out:
        die("none of the --ranges codepoints are in '%s'" % args.input)
    return sorted(out, key=lambda v: v.cp), missing


def vector_metrics(face):
    """(units_per_em, ascender, descender, line_gap) from the hhea values."""
    asc, desc = face.ascender, face.descender
    gap = max(0, face.height - (asc - desc))
    return face.units_per_EM, asc, desc, gap


def vector_fallback(args, gl):
    fb = args.fallback
    idx = {g.cp: i for i, g in enumerate(gl)}
    if fb is None:
        return idx.get(0x3F, NO_GLYPH)
    if fb < 0:
        return NO_GLYPH
    if fb not in idx:
        die("--fallback U+%04X is not in the font" % fb)
    return idx[fb]


def c_string_lines(text, indent="    "):
    """A C string literal (split for readability); path data is ASCII."""
    return [indent + '"%s"' % text[i:i + 96] for i in range(0, len(text), 96)] or [indent + '""']


def vector_c_lines(args, hc, gl, metrics, fallback):
    sym = "vf_" + args.name
    upem, asc, desc, gap = metrics
    hh = hc + ["#pragma once", '#include "%s"' % args.vfont_include, ""] + \
        extern_c_block(["extern const vfont_src_t %s;" % sym])
    cc = hc + ['#include "%s.h"' % sym, "", "static const char %s_paths[] =" % sym]
    offsets, off = [], 0
    for g in gl:
        offsets.append(off)
        if g.path:
            cc.append("    /* U+%04X%s */" % (g.cp, c_char(g.cp)))
            cc += c_string_lines(g.path)
        off += len(g.path)
    if off == 0:
        cc.append('    ""')
    cc[-1] += ";"
    cc += ["", "static const vfont_glyph_src_t %s_glyphs[] = {" % sym]
    for g, o in zip(gl, offsets):
        cc.append("    { 0x%04X, %d, %d, %d, %d, %d, %d, %d },%s" % (
            g.cp, o, len(g.path), g.advance, g.box[0], g.box[1], g.box[2], g.box[3],
            "  /* '%s' */" % chr(g.cp) if c_char(g.cp) else ""))
    cc += ["};", "",
           "const vfont_src_t %s = {" % sym,
           "    .version = VFONT_SRC_VERSION,",
           "    .reserved = { 0, 0, 0 },",
           "    .units_per_em = %d," % upem,
           "    .ascender = %d," % asc,
           "    .descender = %d," % desc,
           "    .line_gap = %d," % gap,
           "    .glyph_count = %d," % len(gl),
           "    .fallback = %s," % ("VFONT_NO_GLYPH" if fallback == NO_GLYPH else str(fallback)),
           "    .glyphs = %s_glyphs," % sym,
           "    .paths = %s_paths," % sym,
           '    .name = "%s",' % args.name,
           "};", ""]
    return "\n".join(hh), "\n".join(cc), off


def round_half_up(v):
    return math.floor(v + 0.5)


def vector_golden(face, gl, metrics, size, text):
    """FreeType's own antialiased render of text at `size` px, placed with
    the rules of vfont.c (pen advance = round(advance * size / upem),
    baseline = ceil(ascender * size / upem)): the reference the vfont host
    test compares nanosvg's render against. (gray rows, w, h, ox, oy)."""
    import freetype
    upem, asc, desc, gap = metrics
    base = math.ceil(asc * size / upem)
    line_h = base + math.ceil(-desc * size / upem) + round_half_up(gap * size / upem)
    face.set_char_size(size * 64, 0, 72, 72)
    flags = freetype.FT_LOAD_RENDER | freetype.FT_LOAD_NO_HINTING | freetype.FT_LOAD_TARGET_NORMAL
    advance = {g.cp: g.advance for g in gl}
    margin = 4
    pen, placed = margin, []
    for ch in text:
        if ord(ch) not in advance:
            die("--sample: U+%04X is not in the converted ranges" % ord(ch))
        face.load_char(ord(ch), flags)
        g = face.glyph
        bm = g.bitmap
        rows = [list(bm.buffer[r * bm.pitch:r * bm.pitch + bm.width]) for r in range(bm.rows)]
        placed.append((pen + g.bitmap_left, margin + base - g.bitmap_top, rows))
        pen += round_half_up(advance[ord(ch)] * size / upem)
    w, h = pen + margin, line_h + 2 * margin
    img = [[0] * w for _ in range(h)]
    for x0, y0, rows in placed:
        for r, row in enumerate(rows):
            for c, v in enumerate(row):
                x, y = x0 + c, y0 + r
                if 0 <= x < w and 0 <= y < h:
                    img[y][x] = max(img[y][x], v)
    face.set_char_size(upem * 64, 0, 72, 72)
    return img, w, h, margin, margin


def write_vector_golden(args, face, gl, metrics, pdir):
    size, text = args.golden, args.sample
    img, w, h, ox, oy = vector_golden(face, gl, metrics, size, text)
    path = os.path.join(pdir, "vf_%s_golden_%d.pgm" % (args.name, size))
    with open(path, "w") as fh:
        fh.write("P2\n# vfont-golden size %d\n# vfont-origin %d %d\n# vfont-text %s\n%d %d\n255\n" % (
            size, ox, oy, text.encode("ascii", "backslashreplace").decode(), w, h))
        for row in img:
            fh.write(" ".join(str(v) for v in row) + "\n")
    need_pillow()
    from PIL import Image
    z = 3
    prev = Image.new("L", (w * z, h * z))
    for y in range(h):
        for x in range(w):
            if img[y][x]:
                prev.paste(img[y][x], (x * z, y * z, x * z + z, y * z + z))
    prev.save(os.path.join(pdir, "vf_%s.png" % args.name))
    return path


def cmd_vector(args):
    if not args.input.lower().endswith(VECTOR_OUTLINE_EXT):
        die("vector needs an outline font (%s)" % " ".join(VECTOR_OUTLINE_EXT))
    face = open_vector_face(args)
    gl, missing = load_vector_glyphs(args, face)
    metrics = vector_metrics(face)
    fallback = vector_fallback(args, gl)
    summary = ["%d glyphs, %d units per em, ascender %d, descender %d, line gap %d%s" % (
        len(gl), metrics[0], metrics[1], metrics[2], metrics[3],
        ", weight %g" % args.wght if args.wght is not None else "")]
    hc = header_comment(args, args.input, summary)
    hh, cc, path_bytes = vector_c_lines(args, hc, gl, metrics, fallback)
    summary.append("Flash: paths %d B + glyph table %d B + source struct 28 B" % (path_bytes, 16 * len(gl)))
    hc = header_comment(args, args.input, summary)
    hh, cc, _ = vector_c_lines(args, hc, gl, metrics, fallback)
    os.makedirs(args.out, exist_ok=True)
    base = os.path.join(args.out, "vf_" + args.name)
    write_text(base + ".h", hh)
    write_text(base + ".c", cc)
    print("vf_%s: %s" % (args.name, summary[0]))
    print("   %s" % summary[1])
    if missing:
        print("   %d codepoints of the ranges are not in the font (skipped)" % missing)
    print("   wrote %s.h/.c" % base)
    if args.golden:
        print("   golden %s" % write_vector_golden(args, face, gl, metrics, preview_dir(args)))


def common_args(p, multi_input=False):
    if multi_input:
        p.add_argument("-i", "--input", required=True, action="append", help="source file (repeat, in codepoint order)")
    else:
        p.add_argument("-i", "--input", required=True, help="source file")
    p.add_argument("-n", "--name", required=True, help="C name: bm_NAME (fonts), bmi_NAME (images)")
    p.add_argument("-o", "--out", default=".", help="output directory (default: current)")
    p.add_argument("--preview-dir", help="preview directory (default: OUT/preview)")
    p.add_argument("--bpp", type=int, choices=(1, 2, 4), default=1,
                   help="bits per pixel: 1 (default), or 2/4 for antialiased coverage")
    p.add_argument("--threshold", type=int, default=128,
                   help="1 bpp: coverage 0..255 at or above this is ink (default 128)")
    p.add_argument("--ink", choices=("auto", "dark", "light", "alpha"), default="auto",
                   help="PNG/BMP: which pixels are ink (default: alpha if present, else the minority color)")
    p.add_argument("--subpixel", action="store_true",
                   help="one source pixel is one RGB subpixel (1 bpp only)")
    p.add_argument("--license", help="license / attribution line copied into the output")
    p.add_argument("--blitmap-include", default="hardware/drivers/lcd/blitmap/blitmap.h")


def main():
    ap = argparse.ArgumentParser(prog="blitmap.sh",
                                 description="Convert fonts and 1-bit images to blitmap C data.")
    sub = ap.add_subparsers(dest="cmd", required=True)
    pf = sub.add_parser("font", help="TTF/OTF/BDF/PCF font or PNG glyph sheet -> bm_NAME.h/.c")
    common_args(pf)
    pf.add_argument("--size", type=int, help="pixel size (required for TTF/OTF; picks the strike of BDF/PCF)")
    pf.add_argument("--ranges", default="ascii",
                    help="codepoints: 0x20-0x7e,0x2500-0x257f or aliases %s (default ascii)" % ",".join(RANGE_ALIASES))
    pf.add_argument("--render", choices=("threshold", "mono"), default="threshold",
                    help="outline fonts: 'threshold' renders grayscale and cuts at --threshold (default); "
                         "'mono' uses FreeType's hinted monochrome rasterizer")
    pf.add_argument("--hinting", choices=("normal", "light", "none"), default="normal")
    pf.add_argument("--fixed", action="store_true", help="monospace: every advance = the widest (or --advance)")
    pf.add_argument("--advance", type=int, help="with --fixed: the advance")
    pf.add_argument("--spacing", type=int, default=0, help="add to every advance")
    pf.add_argument("--space-width", type=int, help="advance of glyphs with no ink")
    pf.add_argument("--scale", type=int, default=1, help="integer upscale (nearest), e.g. 2 for 5x8 -> 10x16")
    pf.add_argument("--metrics", choices=("ink", "font"), default=None,
                    help="line box from the glyph ink (default for outline fonts) or the font's ascent/descent "
                         "(default for bitmap fonts and sheets)")
    pf.add_argument("--ascent", type=int, help="override: baseline below the line top")
    pf.add_argument("--line-height", type=int, help="override: line height")
    pf.add_argument("--layout", choices=("auto", "cells", "glyphs"), default="auto",
                    help="cells: no glyph table, full cells (monospace that fits); glyphs: per-glyph boxes; "
                         "auto: the smaller valid one")
    pf.add_argument("--fallback", type=parse_int,
                    help="codepoint drawn for missing characters (default '?' if present; -1 for none)")
    pf.add_argument("--cell", help="PNG sheet: cell size WxH")
    pf.add_argument("--first", type=parse_int, default=0x20, help="PNG sheet: codepoint of the first cell")
    pf.add_argument("--cols", type=int, help="PNG sheet: cells per row (default: image width / cell width)")
    pf.add_argument("--count", type=int, help="PNG sheet: number of cells to read")
    pf.add_argument("--baseline", type=int, help="PNG sheet: baseline row from the cell top (default: cell height)")
    pf.add_argument("--sample", help="sample text for the preview and the golden .ppm (default: %r)" % DEFAULT_SAMPLE)
    pf.add_argument("--preview-text", action="append", help="extra preview line (repeatable)")
    pf.add_argument("--fontdata", help="name of the fontdata handle (default ft_NAME)")
    pf.add_argument("--no-fontdata", action="store_true", help="do not write the fontdata handle")
    pf.add_argument("--fontdata-include", default="hardware/drivers/lcd/fonts/font_basic_types.h")
    pi = sub.add_parser("image", help="PNG/BMP image -> bmi_NAME.h/.c (same row format)")
    common_args(pi)
    pi.add_argument("--invert", action="store_true", help="swap ink and background")
    ps = sub.add_parser("icons", help="PNG/BMP images -> bmis_NAME.h/.c, an icon set for inline text icons")
    common_args(ps, multi_input=True)
    ps.add_argument("--invert", action="store_true", help="swap ink and background")
    ps.add_argument("--height", type=int, help="scale every icon to this height (box filter), e.g. the font baseline")
    ps.add_argument("--first", type=parse_int, default=ICON_CP_FIRST,
                    help="codepoint of the first icon (default 0xE000, the private use area)")
    pv = sub.add_parser("vector", help="TTF/OTF outlines -> vf_NAME.h/.c, SVG path source for lcd/vfont")
    pv.add_argument("-i", "--input", required=True, help="outline font (TTF/OTF)")
    pv.add_argument("-n", "--name", required=True, help="C name: vf_NAME")
    pv.add_argument("-o", "--out", default=".", help="output directory (default: current)")
    pv.add_argument("--preview-dir", help="preview directory (default: OUT/preview)")
    pv.add_argument("--ranges", default="ascii", help="codepoints, as for font (default ascii)")
    pv.add_argument("--wght", type=float, help="variable fonts: weight axis value, e.g. 700")
    pv.add_argument("--fallback", type=parse_int,
                    help="codepoint drawn for missing characters (default '?' if present; -1 for none)")
    pv.add_argument("--golden", type=int, help="also write FreeType's render of --sample at this pixel size "
                                               "(the vfont host test reference) and a preview PNG")
    pv.add_argument("--sample", default=DEFAULT_SAMPLE, help="golden text (default: %r)" % DEFAULT_SAMPLE)
    pv.add_argument("--license", help="license / attribution line copied into the output")
    pv.add_argument("--vfont-include", default="hardware/drivers/lcd/vfont/structs_vfont.h")
    args = ap.parse_args()
    for path in (args.input if isinstance(args.input, list) else [args.input]):
        if not os.path.exists(path):
            die("input '%s' not found" % path)
    if not args.name.replace("_", "").isalnum() or args.name[0].isdigit():
        die("--name must be a C identifier part (letters, digits, _)")
    if args.cmd == "font":
        if args.metrics is None:
            args.metrics = "ink" if args.input.lower().endswith((".ttf", ".otf", ".ttc")) else "font"
        if args.scale < 1:
            die("--scale must be >= 1")
        cmd_font(args)
    elif args.cmd == "vector":
        cmd_vector(args)
    elif args.cmd == "icons":
        if args.subpixel:
            die("icons are drawn on whole pixels: --subpixel is not supported")
        if args.height is not None and args.height < 1:
            die("--height must be >= 1")
        cmd_icons(args)
    else:
        cmd_image(args)


main()
PYEOF

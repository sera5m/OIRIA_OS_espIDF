# msvg

CBOR-encoded SVG subset. Desktop converts SVG to msvg; the device loads msvg.

This directory is the in-tree copy. The intended home is a separate repo
(`msvg`) listed as a dependency. Until that repo exists, the component
builds from here.

Schema (CBOR map):
- w, h: float canvas size
- ops: array of maps
  - c: command (1 move, 2 line, 3 cubic, 4 close, 5 rect)
  - x, y: point
  - f: fill as RGB565

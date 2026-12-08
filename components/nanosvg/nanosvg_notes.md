# nanosvg component notes

December 08, 2026, CST

Goal: compile nanosvg once and share it between the SVG image loader and the vector fonts.

Changes:
- `components/nanosvg/` is an IDF component (auto-discovered from the project `components/` dir). `nanosvg_impl.c` defines `NANOSVG_IMPLEMENTATION` and `NANOSVGRAST_IMPLEMENTATION`; the include dir is `third_party/nanosvg/src`, which stays unedited.
- `LICENSE.txt` is nanosvg's zlib license, copied from the upstream repo.
- `hardware/drivers/image/img.cpp` no longer defines the implementation macros; it includes the headers for the declarations.
- `main/CMakeLists.txt`: the `third_party/nanosvg/src` include dir is replaced by `REQUIRES nanosvg`.
- `.gitmodules` gets the `third_party/nanosvg` entry (https://github.com/memononen/nanosvg). The gitlink was in the tree (commit `239e102`) without one, so `git submodule update --init` could not fetch it.

Why: the vector fonts (`hardware/drivers/lcd/vfont`) also need the parser and rasterizer. A second `NANOSVG_IMPLEMENTATION` in another file would define every nanosvg function twice and fail to link.

Not done: this has not been through an IDF build. AnimatedGIF and PNGdec are also gitlinks without `.gitmodules` entries; they were left alone.

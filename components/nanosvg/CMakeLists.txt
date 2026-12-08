# nanosvg (https://github.com/memononen/nanosvg, zlib license: LICENSE.txt)
# as an IDF component. The source is the third_party/nanosvg submodule,
# used unedited; this component only compiles its implementation once
# (nanosvg_impl.c) and exports the include dir.
# Users: hardware/drivers/image/img.cpp (SVG images),
#        hardware/drivers/lcd/vfont (vector fonts rasterized to blitmaps).
idf_component_register(
    SRCS
        "nanosvg_impl.c"
    INCLUDE_DIRS
        "../../third_party/nanosvg/src"
)

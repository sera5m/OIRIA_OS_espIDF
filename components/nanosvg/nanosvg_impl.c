/* nanosvg_impl.c - the one translation unit that holds the nanosvg parser
 * and rasterizer implementation (third_party/nanosvg, zlib license, see
 * LICENSE.txt next to this file). Every other file includes nanosvg.h and
 * nanosvgrast.h for the declarations only.
 *
 * nanosvgrast.h needs nanosvg.h included before it. */
#include <stdio.h>
#include <string.h>
#include <math.h>

#define NANOSVG_IMPLEMENTATION
#include "nanosvg.h"
#define NANOSVGRAST_IMPLEMENTATION
#include "nanosvgrast.h"

#pragma once
/*
 * Image door. One call. The file viewer does not know formats.
 *
 * Loads into a caller RGB565 buffer and scales with nearest neighbor.
 * BMP and TGA are read here. JPEG uses the jpegdec already in the
 * component list. Other OFV_IMG types are refused until a decoder exists.
 */
#include <stdint.h>
#include <stdbool.h>

bool img_load(const char* path, uint16_t* dest, int dw, int dh);

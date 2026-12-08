#pragma once
/* enums_subpixel.h - physical order of the color stripes in one panel pixel.
 *
 * Each pixel of a color LCD is three stripes (red, green, blue) side by
 * side along framebuffer x. A subpixel blitmap font (BLITMAP_FLAG_SUBPIXEL)
 * has one bit per stripe, so the text renderer lights single stripes when
 * the panel has them and the text runs along x.
 *
 * The order is a property of the panel and how it is mounted. It lives in
 * the panel driver's config (st7789v2_cfg_t.subpixel_order) and is read
 * through al_scr: screen_get_subpixel_order().
 */

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    /* No color stripes (monochrome output such as the CRT), or not known.
       Subpixel fonts are drawn one full pixel per subpixel. */
    SUBPIXEL_ORDER_NONE = 0,
    /* Left to right: red, green, blue. */
    SUBPIXEL_ORDER_RGB,
    /* Left to right: blue, green, red. */
    SUBPIXEL_ORDER_BGR,
    SUBPIXEL_ORDER_COUNT
} subpixel_order_t;

#ifdef __cplusplus
}
#endif

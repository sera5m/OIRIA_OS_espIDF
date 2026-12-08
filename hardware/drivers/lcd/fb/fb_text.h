#pragma once
/* fb_text.h - text and blitmap images on the back buffer.
 *
 * Fonts and images are in the blitmap format
 * (hardware/drivers/lcd/blitmap/blitmap.h), made with desktop/blitmap.sh.
 * Same color contract, clip region and dirty marking as fb_draw.h: colors
 * are host order, everything is clipped to the clip region, and the box of
 * what was drawn (cut to the clip box) is marked dirty.
 *
 * Coordinates: (x, y) is the text origin, the top left of the first line at
 * angle 0. The text runs along fb_text_axes(angle).a and glyph rows along
 * .u. `size` scales every font pixel to size x size screen pixels.
 *
 * Strings are UTF-8. Control characters (below U+0020, and U+007F) advance
 * one cell and draw nothing. Codepoints the font does not have draw the
 * font's fallback glyph, or advance one cell when it has none.
 */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"
#include "enums_fb_draw.h"
#include "structs_fb_text.h"
#include "hardware/drivers/lcd/blitmap/blitmap.h"
#include "hardware/drivers/lcd/fonts/font_basic_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* transparency and maxTLenBeforeAutoWrapToNextLine are accepted and not
   used yet (as before; see ashtodo.md, text step 2). With
   drawblocksforbackground, every glyph's advance x line height cell is
   filled with blockBackground_color before the glyphs are drawn.
   ESP_ERR_INVALID_STATE without a framebuffer, ESP_ERR_INVALID_ARG for a
   NULL string or font, size 0 or a font that fails the header check. */
esp_err_t fb_draw_text(uint8_t angle, int x, int y, const char* str,
                       uint16_t color, uint8_t size,
                       uint8_t transparency, bool drawblocksforbackground,
                       uint16_t blockBackground_color,
                       uint16_t maxTLenBeforeAutoWrapToNextLine,
                       fontdata fdat);

/* Same, for len bytes of str (no terminator needed; NUL bytes are control
   characters). fb_draw_ptext uses this. */
esp_err_t fb_draw_text_n(uint8_t angle, int x, int y, const char* str, size_t len,
                         uint16_t color, uint8_t size,
                         bool drawblocksforbackground, uint16_t blockBackground_color,
                         fontdata fdat);

/* Draws a blitmap image with its top left corner at (x, y) (rotated about
   that corner like text). Set pixels take `color` (1 bpp) or are blended
   with it by coverage (2/4 bpp). */
esp_err_t fb_draw_blitmap_image(int x, int y, const blitmap_image_t* img,
                                uint16_t color, uint8_t size, uint8_t angle);

/* Advance of len bytes of str in screen pixels along the text direction,
   at size 1 (multiply by size). Subpixel fonts are 3 times narrower at
   angle 0/180 than at 90/270, and also at 0/180 when the panel reports
   SUBPIXEL_ORDER_NONE. Returns 0 for a NULL font or string. */
int fb_text_width(fontdata fdat, uint8_t angle, const char* str, size_t len);

/* Line height and nominal cell width (widest advance) in screen pixels at
   size 1, for layout code. 0 for a NULL font. */
int fb_font_line_h(fontdata fdat);
int fb_font_cell_w(fontdata fdat, uint8_t angle);

/* Text geometry. The glyph column advances by (ax, ay) and the glyph row
   by (ux, uy). */
typedef struct {
    int ax, ay;
    int ux, uy;
} fb_text_axes_t;

fb_text_axes_t fb_text_axes(uint8_t angle);

/* Inclusive screen box of the text-space rect [gx, gx + gw) x [gy, gy + gh)
   (text-space pixels at size 1) drawn from origin (x, y) at `angle` and
   `size`. Returns false when the rect is empty. */
bool fb_text_rect_aabb(uint8_t angle, int x, int y, int gx, int gy, int gw, int gh,
                       uint8_t size, int* x0, int* y0, int* x1, int* y1);

/* Renderer configuration (structs_fb_text.h). The drawing task owns it,
   like the clip region. The subpixel stripe order is not set here: it
   comes from the panel through screen_get_subpixel_order() (al_scr). */
esp_err_t fb_text_set_cfg(const fb_text_cfg_t* cfg);
fb_text_cfg_t fb_text_get_cfg(void);

#ifdef __cplusplus
}
#endif

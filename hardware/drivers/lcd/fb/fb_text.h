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
 * .u. `size` scales every font pixel to size x size screen pixels. A box
 * (w, h) is measured from the origin along the text (w) and across it (h),
 * so at 90/180/270 it turns with the text.
 *
 * Strings are UTF-8.
 *   '\n'            ends the line.
 *   other controls  (below U+0020, and U+007F) advance one cell, draw nothing.
 *   no glyph        draws the font's fallback glyph, or advances one cell.
 *   icons           codepoints of style.icons (U+E000 + i from the tool) draw
 *                   that image, bottom on the baseline, in the current color.
 *   markup          with style.markup:
 *                     FB_TXT_COLOR("F800")  ink becomes RGB565 0xF800 (4 hex digits)
 *                     FB_TXT_RESET          ink goes back to style.color
 *                   A color carries over wrapped lines. An ESC that does not
 *                   start one of these is skipped (zero width).
 *
 * Use the macros rather than writing "\x1B" "c" by hand: in C, "\x1Bc" is
 * one hex escape (0x1BC), not ESC then 'c'. The macros end the string
 * literal after the escape byte so that cannot happen.
 *
 * Passes (fb_text_internal.h): fb_text_layout() shapes the string and
 * breaks it into lines; fb_text_draw_layout() draws the lines. Both are
 * O(string length). A layout can be kept and drawn every frame as long as
 * the string, style and panel stripe order do not change.
 */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"
#include "enums_fb_draw.h"
#include "enums_fb_text.h"
#include "structs_fb_text.h"
#include "hardware/drivers/lcd/blitmap/blitmap.h"
#include "hardware/drivers/lcd/fonts/font_basic_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Markup (style.markup). Use with string literal concatenation:
   "temp " FB_TXT_COLOR("F800") "HOT" FB_TXT_RESET " ok" */
#define FB_TXT_COLOR(hex4) "\x1B" "c" hex4
#define FB_TXT_RESET       "\x1B" "r"

/* A style with every default (structs_fb_text.h) and this font and ink. */
fb_text_style_t fb_text_style(fontdata font, uint16_t color);

/* Lays out len bytes of str in a box box_w wide and box_h high (screen
   pixels at style->size; 0 = no limit). With a box width and style->wrap,
   lines wrap; without one they end only at '\n'. Lines past box_h or
   FB_TEXT_MAX_LINES are cut and out->truncated is set. out keeps a pointer
   to str. ESP_ERR_INVALID_ARG for NULL arguments, a NULL font, size 0, an
   unknown align/wrap or a font that fails the header check. */
esp_err_t fb_text_layout(const fb_text_style_t* style, const char* str, size_t len,
                         int box_w, int box_h, fb_text_layout_t* out);

/* Draws a layout with its origin at (x, y). ESP_ERR_INVALID_STATE without
   a framebuffer. */
esp_err_t fb_text_draw_layout(const fb_text_layout_t* layout, int x, int y);

/* Layout and draw in one call. fb_draw_text and fb_draw_text_n have no
   box: lines end at '\n' and align within the widest line. */
esp_err_t fb_draw_text(int x, int y, const char* str, const fb_text_style_t* style);
esp_err_t fb_draw_text_n(int x, int y, const char* str, size_t len, const fb_text_style_t* style);
esp_err_t fb_draw_text_box(int x, int y, int w, int h, const char* str, size_t len,
                           const fb_text_style_t* style);

/* Draws a blitmap image with its top left corner at (x, y) (rotated about
   that corner like text). Set pixels take `color` (1 bpp) or are blended
   with it by coverage (2/4 bpp). */
esp_err_t fb_draw_blitmap_image(int x, int y, const blitmap_image_t* img,
                                uint16_t color, uint8_t size, uint8_t angle);

/* Advance of len bytes of str in screen pixels along the text direction,
   at size 1 (multiply by size): the widest line when there are '\n's.
   No markup, no icons. Subpixel fonts are 3 times narrower at angle 0/180
   than at 90/270, and also at 0/180 when the panel reports
   SUBPIXEL_ORDER_NONE. Returns 0 for a NULL font or string. For styled
   text use fb_text_layout() and read w_px / h_px. */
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

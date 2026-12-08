#pragma once
/* enums_ui_font.h - font choices for ui_font() / ui_font_face(). */

#ifdef __cplusplus
extern "C" {
#endif

// Size request. 8 maps to 6x8, 16 maps to 8x16.
// DIGITS is the chunky watch-face set (0-9 and colon).
typedef enum {
    UI_FONT_8      = 8,
    UI_FONT_16     = 16,
    UI_FONT_DIGITS = 100
} ui_font_size_t;

// Named fonts. The size enum is the common path; this is for when
// an app wants a specific face. Fonts are in
// hardware/drivers/lcd/fonts/blitmaps (made with desktop/blitmap.sh).
typedef enum {
    UI_FACE_AVR6,          /* AVR classic 6x8 */
    UI_FACE_AVR16,         /* AVR classic 8x16 */
    UI_FACE_DIGITS,        /* 8x8 watch-face digits and colon */
    UI_FACE_MONO10x16,     /* X11 misc-fixed 5x8 at 2x: 10x16 monospace */
    UI_FACE_DEJAVU_MONO12, /* DejaVu Sans Mono 12 px, 7 px advance */
    UI_FACE_DEJAVU_MONO16, /* DejaVu Sans Mono 16 px, 10 px advance */
    UI_FACE_TER8x16,       /* Terminus 8x16 (ter-u16n) */
    UI_FACE_MICRO_SP,      /* Tamzen 5x9 on subpixels: 5/3 px advance at angle 0/180 */
    UI_FACE_COUNT
} ui_font_face_t;

#ifdef __cplusplus
}
#endif

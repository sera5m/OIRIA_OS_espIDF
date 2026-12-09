#pragma once
#include <stdint.h>
#include "ui_style_role.h"

// Small style set. Real uint16_t, host order. The driver swaps on write.
// Background, text, accents, status colors, panel tint, padding.
// Paragraph spacing (0.1 #4): para_above is pixels above a paragraph.
// para_below_half nonzero means the gap below is half a line; otherwise
// para_below is that gap in pixels.

typedef struct {
    uint16_t bg;
    uint16_t fg;
    uint16_t accent;
    uint16_t border;
    uint16_t highlight;
    uint16_t dim;
    uint16_t ok;
    uint16_t warn;
    uint16_t error;
    uint16_t accent2;
    uint16_t bg2;
    uint8_t  pad;
    uint8_t  radius;   // 0 = hard edge; used by button/title/list
    uint8_t  para_above;
    uint8_t  para_below;
    uint8_t  para_below_half;
} ui_style_t;

// Dark theme matching the phone companion: near-black, lavender, blue.
static inline ui_style_t ui_style_dark(void)
{
    ui_style_t s;
    s.bg        = 0x0000;   // black
    s.fg        = 0xD69A;   // light lavender
    s.accent    = 0x7BFF;   // blue
    s.border    = 0x2945;   // dim blue
    s.highlight = 0xF81F;   // magenta focus
    s.dim       = 0x6B4D;   // dim lavender
    s.ok        = 0x07E0;   // green
    s.warn      = 0xFD20;   // orange
    s.error     = 0xF800;   // red
    s.accent2   = 0x07FF;   // cyan
    s.bg2       = 0x1082;   // lifted black, panel tint
    s.pad       = 4;
    s.radius    = 0;
    s.para_above = 0;
    s.para_below = 0;
    s.para_below_half = 1;
    return s;
}

static inline ui_style_t ui_style_focus(const ui_style_t* base)
{
    ui_style_t s = *base;
    s.border = base->highlight;
    s.bg     = base->bg2;
    return s;
}

// Color of one role in a style. An unknown role returns bg, so a bad config
// draws in the background color instead of a random one; the caller is
// expected to validate roles first (role < UI_ROLE_COUNT).
static inline uint16_t ui_style_role_color(const ui_style_t* s, ui_style_role_t role)
{
    switch (role) {
        case UI_ROLE_BG:        return s->bg;
        case UI_ROLE_FG:        return s->fg;
        case UI_ROLE_ACCENT:    return s->accent;
        case UI_ROLE_BORDER:    return s->border;
        case UI_ROLE_HIGHLIGHT: return s->highlight;
        case UI_ROLE_DIM:       return s->dim;
        case UI_ROLE_OK:        return s->ok;
        case UI_ROLE_WARN:      return s->warn;
        case UI_ROLE_ERROR:     return s->error;
        case UI_ROLE_ACCENT2:   return s->accent2;
        case UI_ROLE_BG2:       return s->bg2;
        case UI_ROLE_COUNT:
        default:                return s->bg;
    }
}

/* Ink for a named text style id (FB_STYLE_*). Unknown ids return fg. */
static inline uint16_t ui_style_text_color(const ui_style_t* s, unsigned style_id)
{
    switch (style_id) {
        case 0: return s->fg;
        case 1: return s->accent;
        case 2: return s->dim;
        case 3: return s->ok;
        case 4: return s->warn;
        case 5: return s->error;
        case 6: return s->bg;
        case 7: return s->accent2;
        case 8: return s->bg2;
        default: return s->fg;
    }
}

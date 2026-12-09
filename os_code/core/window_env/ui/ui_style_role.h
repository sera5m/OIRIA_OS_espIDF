#pragma once
#include <stdint.h>

// Names for the color slots in ui_style_t. Configs that must follow the
// theme (the background, later panels, text styles) store a role, not an
// RGB565 value, and resolve it with ui_style_role_color() when the theme
// is applied. dim/ok/warn/error/accent2/bg2 are real fields the user sets
// (text markup spec 0.1 #2), not mixes of fg and bg.
typedef enum {
    UI_ROLE_BG = 0,
    UI_ROLE_FG,
    UI_ROLE_ACCENT,
    UI_ROLE_BORDER,
    UI_ROLE_HIGHLIGHT,
    UI_ROLE_DIM,
    UI_ROLE_OK,
    UI_ROLE_WARN,
    UI_ROLE_ERROR,
    UI_ROLE_ACCENT2,
    UI_ROLE_BG2,
    UI_ROLE_COUNT
} ui_style_role_t;

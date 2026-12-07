#pragma once
#include <stdint.h>

// Names for the color slots in ui_style_t. Configs that must follow the
// theme (the background, later panels) store a role, not an RGB565 value,
// and resolve it with ui_style_role_color() when the theme is applied.
typedef enum {
    UI_ROLE_BG = 0,
    UI_ROLE_FG,
    UI_ROLE_ACCENT,
    UI_ROLE_BORDER,
    UI_ROLE_HIGHLIGHT,
    UI_ROLE_COUNT
} ui_style_role_t;

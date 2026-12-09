#pragma once
/* Block ops and named style ids for the text block (text_markup_spec.md).
   Colors in a block are RGB565 host order. Bold/italic flag bits are stored
   and not drawn (owner decision 0.1 #3). */
#include <stdint.h>

enum {
    FB_OP_PUSH  = 1,
    FB_OP_POP   = 2,
    FB_OP_COLOR = 3,
    FB_OP_BG    = 4,
    FB_OP_SIZE  = 5,
    FB_OP_FONT  = 6,
    FB_OP_FLAGS = 7,
    FB_OP_ICON  = 8,
    FB_OP_BREAK = 9,
    FB_OP_SLOT  = 10
};

/* FLAGS bits. Underline and strike are drawn. Bold and italic are not. */
enum {
    FB_FLAG_UNDERLINE = 1,
    FB_FLAG_STRIKE    = 2,
    FB_FLAG_BOLD      = 4,
    FB_FLAG_ITALIC    = 8
};

/* SLOT flags. */
enum {
    FB_SLOT_F_MULTILINE = 1
};

/* Named styles. 0 is the theme fg. 16..255 are window-defined. */
enum {
    FB_STYLE_FG      = 0,
    FB_STYLE_ACCENT  = 1,
    FB_STYLE_DIM     = 2,
    FB_STYLE_OK      = 3,
    FB_STYLE_WARN    = 4,
    FB_STYLE_ERROR   = 5,
    FB_STYLE_BG      = 6,
    FB_STYLE_ACCENT2 = 7,
    FB_STYLE_BG2     = 8
};

/* Bound-slot scalars. Wider values use a getter (text_node_bind_get). */
enum {
    FB_SLOT_U32 = 0,
    FB_SLOT_I32 = 1,
    FB_SLOT_F32 = 2
};

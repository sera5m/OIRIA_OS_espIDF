#pragma once
/* Text node: one block, push slots, and bound slots.
   Paragraphs are sibling widgets (UI_W_TEXT children), not a second tree.
   See text_markup_spec.md 0.1 #4, #5, #7, #11. */
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "hardware/drivers/lcd/fonts/font_basic_types.h"
#include "os_code/core/window_env/ui/ui_style.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct text_node text_node_t;

/* Fills dst (cap bytes, including the NUL the drawer wants) from ctx.
   Used for values that are not a single aligned scalar. */
typedef void (*text_slot_get_fn)(char* dst, size_t cap, void* ctx);

text_node_t* text_node_create(void);
void         text_node_free(text_node_t* n);

/* Copies and validates the block. The caller's bytes can go away. */
esp_err_t text_node_set_blob(text_node_t* n, const uint8_t* blob, size_t len);

/* Push a plain value. It cannot change style: it is drawn as glyphs.
   A '\\n' is a blank (space) unless the slot is marked multiline.
   If this id is also bound, the push wins until the next poll. */
esp_err_t text_node_set_slot(text_node_t* n, uint8_t id, const char* utf8, size_t len);

/* Bound slot. ptr must be 4-byte aligned and live as long as the node.
   type is FB_SLOT_U32 / I32 / F32. period_ms 0 polls every call.
   A period that is a multiple of 1000 lines up to the wall-clock second
   (gettimeofday), not to whenever the node was created. */
esp_err_t text_node_bind(text_node_t* n, uint8_t id, const void* ptr, int type,
                         const char* fmt, uint32_t period_ms);

esp_err_t text_node_bind_get(text_node_t* n, uint8_t id, text_slot_get_fn fn, void* ctx,
                             uint32_t period_ms);

/* Drops the bind. The slot value stays at whatever was last drawn. */
void text_node_unbind(text_node_t* n, uint8_t id);

/* 0 word, 1 char, 2 none. Same values as fb_oml_doc_t.wrap. Default is word. */
void text_node_set_wrap(text_node_t* n, uint8_t wrap);

/* Last bytes of a slot, or NULL if that id is not in the block. */
const char* text_node_slot_text(const text_node_t* n, uint8_t id);

/* Reads due binds. *changed is 1 if any slot bytes changed. */
void text_node_poll(text_node_t* n, uint32_t now_ms, int* changed);

/* Scroll in lines. Only lines from scroll through scroll+page are drawn.
   page_px is the fixed width of a page (0 = the width passed to draw). */
void text_node_set_scroll(text_node_t* n, int line);
void text_node_set_page_px(text_node_t* n, int page_px);

/* x,y top-left, box_w the page width, box_h the visible height.
   align: 0 left, 1 center, 2 right. Bold/italic flags in the block are ignored. */
void text_node_draw(text_node_t* n, int x, int y, int box_w, int box_h,
                    fontdata font, const ui_style_t* style,
                    uint8_t align);

#ifdef __cplusplus
}
#endif

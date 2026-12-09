#pragma once
/* Text block codec. Valid CBOR, definite lengths only. See text_markup_spec.md. */
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "structs_fb_block.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t fb_block_validate(const uint8_t* blob, size_t len, fb_block_info_t* info);

/* Cursor walks segments after the version. fb_block_next returns
   ESP_ERR_NOT_FOUND when the block is exhausted. */
esp_err_t fb_block_open(fb_block_cursor_t* c, const uint8_t* blob, size_t len);
esp_err_t fb_block_next(fb_block_cursor_t* c, fb_block_seg_t* seg);

void      fb_bb_init(fb_block_builder_t* b, uint8_t* buf, size_t cap);
esp_err_t fb_bb_text(fb_block_builder_t* b, const char* s, size_t n);
esp_err_t fb_bb_op(fb_block_builder_t* b, uint8_t op, const uint16_t* args, uint8_t nargs);
esp_err_t fb_bb_push(fb_block_builder_t* b, uint16_t style_id);
esp_err_t fb_bb_pop(fb_block_builder_t* b);
esp_err_t fb_bb_color(fb_block_builder_t* b, uint16_t rgb565);
esp_err_t fb_bb_bg(fb_block_builder_t* b, uint16_t rgb565);
esp_err_t fb_bb_size(fb_block_builder_t* b, uint16_t n);
esp_err_t fb_bb_font(fb_block_builder_t* b, uint16_t font_id);
esp_err_t fb_bb_flags(fb_block_builder_t* b, uint16_t bits);
esp_err_t fb_bb_icon(fb_block_builder_t* b, uint16_t cp);
esp_err_t fb_bb_break(fb_block_builder_t* b);
esp_err_t fb_bb_slot(fb_block_builder_t* b, uint16_t id, uint16_t cap, uint16_t flags);
/* Closes open pushes, writes the array head, validates. */
esp_err_t fb_bb_finish(fb_block_builder_t* b, size_t* out_len);

#ifdef __cplusplus
}
#endif

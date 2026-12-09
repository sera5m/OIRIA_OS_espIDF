#pragma once
/* OML parser. One grammar for the host tool and the device.
   Writes a text block through fb_block's builder. No ui_*.
   See text_markup_spec.md sections 0.1 and 8. */
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "enums_fb_block.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Tag nesting. The block itself still rejects style depth over
   FB_BLOCK_MAX_STYLE_DEPTH (4). */
#define FB_OML_MAX_DEPTH    8
#define FB_OML_MAX_PARAS    16
#define FB_OML_NAME_LEN     24
#define FB_OML_FMT_LEN      24

typedef struct {
    const char* name;
    uint16_t    cp;     /* private-use codepoint, 0xE000..0xF8FF */
} fb_oml_icon_t;

/* Optional. NULL env means icon names must be a private-use codepoint
   (0xE000 or E000). */
typedef struct {
    const fb_oml_icon_t* icons;
    int                  icon_count;
} fb_oml_env_t;

typedef struct {
    uint8_t align;      /* 0 left, 1 center, 2 right */
    size_t  off;        /* into the output buffer */
    size_t  len;        /* one validated block */
} fb_oml_para_t;

/* Plain <slot> has type 255. <bind> has FB_SLOT_U32 / I32 / F32.
   The pointer is not in the file; the caller binds it. */
typedef struct {
    uint8_t  id;
    uint8_t  para;
    uint8_t  type;
    uint8_t  multiline;
    uint16_t cap;
    uint32_t period_ms;
    char     name[FB_OML_NAME_LEN];
    char     fmt[FB_OML_FMT_LEN];
} fb_oml_slot_t;

typedef struct {
    char    text_id[FB_OML_NAME_LEN]; /* <text id>, or empty */
    uint8_t wrap;                     /* 0 word, 1 char, 2 none */
    uint8_t pre;                      /* nonzero: keep whitespace */
    uint8_t align;                    /* <text align>, paragraphs can override */
} fb_oml_doc_t;

/* Parse src into one or more blocks packed in out.
   Paragraphs (<p>, or one implicit paragraph) are separate blocks.
   out_len is the packed size. On error it is 0 and nothing in out is a
   block the caller should keep.
   paras / slots / doc may be NULL. A NULL paras still parses; *para_count
   is set when non-NULL. More paragraphs than para_cap (when paras is
   non-NULL) or more than FB_OML_MAX_PARAS is ESP_ERR_NO_MEM.
   err_line and err_col are 1-based and may be NULL. */
esp_err_t fb_oml_parse(const char* src, size_t len, const fb_oml_env_t* env,
                       uint8_t* out, size_t cap, size_t* out_len,
                       fb_oml_para_t* paras, int para_cap, int* para_count,
                       fb_oml_slot_t* slots, int slot_cap, int* slot_count,
                       fb_oml_doc_t* doc, int* err_line, int* err_col);

#ifdef __cplusplus
}
#endif

/* Host test for the OML parser and bound-slot push rule.
   From the repo root:
     c++ -std=c++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined \
        -fno-sanitize-recover=all -Ihardware/drivers/lcd/fb/host_test/stubs -I. \
        -Ihardware/drivers/lcd/fb \
        hardware/drivers/lcd/fb/host_test/test_fb_oml.cpp \
        hardware/drivers/lcd/fb/fb_oml.cpp hardware/drivers/lcd/fb/fb_block.c \
        os_code/core/window_env/text_node.cpp \
        -o /tmp/fb_oml_test && /tmp/fb_oml_test
*/
#include "hardware/drivers/lcd/fb/fb_oml.h"
#include "hardware/drivers/lcd/fb/fb_block.h"
#include "hardware/drivers/lcd/fb/fb_text.h"
#include "os_code/core/window_env/text_node.h"

#include <stdio.h>
#include <string.h>
#include <stdint.h>

int host_log_errors = 0;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

/* text_node_draw calls these. The poll test does not draw. */
extern "C" fb_text_style_t fb_text_style(fontdata font, uint16_t color)
{
    fb_text_style_t st = FB_TEXT_STYLE_DEFAULT;
    st.font = font;
    st.color = color;
    return st;
}
extern "C" esp_err_t fb_draw_text(int, int, const char*, const fb_text_style_t*) { return ESP_OK; }
extern "C" int fb_text_width(fontdata, uint8_t, const char*, size_t len) { return (int)len * 6; }
extern "C" int fb_font_line_h(fontdata) { return 8; }

static esp_err_t parse(const char* src, uint8_t* out, size_t cap, size_t* n,
                       fb_oml_para_t* paras, int* np,
                       fb_oml_slot_t* slots, int* ns,
                       int* line, int* col)
{
    return fb_oml_parse(src, strlen(src), nullptr, out, cap, n,
                        paras, FB_OML_MAX_PARAS, np,
                        slots, FB_BLOCK_MAX_SLOTS, ns,
                        nullptr, line, col);
}

static void test_matches_builder(void)
{
    uint8_t got[128], exp[128];
    size_t gn = 0;
    fb_oml_para_t paras[4];
    fb_oml_slot_t slots[4];
    int np = 0, ns = 0, line = 0, col = 0;
    const char* src = "<text><span class=\"accent\">Hi</span> <slot id=\"time\" cap=\"8\"/></text>";
    CHECK(parse(src, got, sizeof got, &gn, paras, &np, slots, &ns, &line, &col) == ESP_OK);
    CHECK(np == 1);
    CHECK(ns == 1);
    CHECK(slots[0].id == 0);
    CHECK(strcmp(slots[0].name, "time") == 0);
    CHECK(slots[0].cap == 8);
    CHECK(slots[0].type == 255);

    fb_block_builder_t b;
    fb_bb_init(&b, exp, sizeof exp);
    CHECK(fb_bb_push(&b, FB_STYLE_ACCENT) == ESP_OK);
    CHECK(fb_bb_text(&b, "Hi", 2) == ESP_OK);
    CHECK(fb_bb_pop(&b) == ESP_OK);
    CHECK(fb_bb_text(&b, " ", 1) == ESP_OK);
    CHECK(fb_bb_slot(&b, 0, 8, 0) == ESP_OK);
    size_t en = 0;
    CHECK(fb_bb_finish(&b, &en) == ESP_OK);
    CHECK(gn == en);
    CHECK(memcmp(got, exp, gn) == 0);
}

static void test_entity_and_literal(void)
{
    uint8_t got[128], exp[128];
    size_t gn = 0;
    fb_oml_para_t paras[2];
    int np = 0, line = 0, col = 0;
    /* Entities, so the block contains the characters <| ... |> and not a tag. */
    const char* src = "a&lt;|color=0xF800|&gt;";
    CHECK(parse(src, got, sizeof got, &gn, paras, &np, nullptr, nullptr, &line, &col) == ESP_OK);
    fb_block_builder_t b;
    fb_bb_init(&b, exp, sizeof exp);
    const char* lit = "a<|color=0xF800|>";
    CHECK(fb_bb_text(&b, lit, strlen(lit)) == ESP_OK);
    size_t en = 0;
    CHECK(fb_bb_finish(&b, &en) == ESP_OK);
    CHECK(gn == en && memcmp(got, exp, gn) == 0);
}

static void test_paragraphs(void)
{
    uint8_t got[256];
    size_t gn = 0;
    fb_oml_para_t paras[4];
    int np = 0, line = 0, col = 0;
    const char* src = "<p align=\"center\">a</p><p align=\"right\">b</p>";
    CHECK(parse(src, got, sizeof got, &gn, paras, &np, nullptr, nullptr, &line, &col) == ESP_OK);
    CHECK(np == 2);
    CHECK(paras[0].align == 1);
    CHECK(paras[1].align == 2);
    fb_block_info_t info;
    CHECK(fb_block_validate(got + paras[0].off, paras[0].len, &info) == ESP_OK);
    CHECK(fb_block_validate(got + paras[1].off, paras[1].len, &info) == ESP_OK);

    fb_block_cursor_t c;
    CHECK(fb_block_open(&c, got + paras[1].off, paras[1].len) == ESP_OK);
    fb_block_seg_t s;
    CHECK(fb_block_next(&c, &s) == ESP_OK);
    CHECK(s.is_text && s.text_len == 1 && s.text[0] == 'b');
}

static void test_bold_stored(void)
{
    uint8_t got[128];
    size_t gn = 0;
    fb_oml_para_t paras[2];
    int np = 0, line = 0, col = 0;
    CHECK(parse("<b>x</b>", got, sizeof got, &gn, paras, &np, nullptr, nullptr, &line, &col) == ESP_OK);
    fb_block_cursor_t c;
    CHECK(fb_block_open(&c, got, gn) == ESP_OK);
    int saw = 0;
    for (;;) {
        fb_block_seg_t s;
        esp_err_t e = fb_block_next(&c, &s);
        if (e == ESP_ERR_NOT_FOUND) break;
        CHECK(e == ESP_OK);
        if (!s.is_text && s.op == FB_OP_FLAGS) {
            saw = 1;
            CHECK(s.args[0] == FB_FLAG_BOLD);
        }
    }
    CHECK(saw == 1);
}

static void test_errors(void)
{
    uint8_t got[64];
    size_t gn = 0;
    fb_oml_para_t paras[2];
    int np = 0, line = 0, col = 0;
    CHECK(parse("<text><b>x</i></text>", got, sizeof got, &gn, paras, &np, nullptr, nullptr, &line, &col) != ESP_OK);
    CHECK(line > 0 && col > 0);
    CHECK(gn == 0);

    line = col = 0;
    CHECK(parse("<span color=\"0x00FF00\">x</span>", got, sizeof got, &gn, paras, &np, nullptr, nullptr, &line, &col) != ESP_OK);

    line = col = 0;
    CHECK(parse("<text><nope/></text>", got, sizeof got, &gn, paras, &np, nullptr, nullptr, &line, &col) != ESP_OK);
}

static void test_bind_and_pre(void)
{
    uint8_t got[256];
    size_t gn = 0;
    fb_oml_para_t paras[2];
    fb_oml_slot_t slots[2];
    int np = 0, ns = 0, line = 0, col = 0;
    const char* src = "<bind id=\"sec\" cap=\"2\" type=\"u32\" fmt=\"%02u\" period=\"1000\"/>";
    CHECK(parse(src, got, sizeof got, &gn, paras, &np, slots, &ns, &line, &col) == ESP_OK);
    CHECK(ns == 1);
    CHECK(slots[0].type == FB_SLOT_U32);
    CHECK(slots[0].period_ms == 1000);
    CHECK(strcmp(slots[0].fmt, "%02u") == 0);

    const char* pre = "<text pre>a\nb</text>";
    fb_oml_doc_t doc;
    gn = 0;
    CHECK(fb_oml_parse(pre, strlen(pre), nullptr, got, sizeof got, &gn,
                       paras, 2, &np, nullptr, 0, nullptr, &doc, &line, &col) == ESP_OK);
    CHECK(doc.pre == 1);
    fb_block_cursor_t c;
    CHECK(fb_block_open(&c, got, gn) == ESP_OK);
    fb_block_seg_t s;
    CHECK(fb_block_next(&c, &s) == ESP_OK);
    CHECK(s.is_text && s.text_len == 3 && memcmp(s.text, "a\nb", 3) == 0);
}

static void test_push_wins(void)
{
    uint8_t buf[64];
    fb_block_builder_t b;
    fb_bb_init(&b, buf, sizeof buf);
    CHECK(fb_bb_slot(&b, 0, 8, 0) == ESP_OK);
    size_t n = 0;
    CHECK(fb_bb_finish(&b, &n) == ESP_OK);

    text_node_t* node = text_node_create();
    CHECK(node);
    CHECK(text_node_set_blob(node, buf, n) == ESP_OK);
    uint32_t v = 1;
    CHECK(text_node_bind(node, 0, &v, FB_SLOT_U32, "%u", 0) == ESP_OK);
    int ch = 0;
    text_node_poll(node, 0, &ch);
    CHECK(ch == 1);
    CHECK(strcmp(text_node_slot_text(node, 0), "1") == 0);

    CHECK(text_node_set_slot(node, 0, "a\nb", 3) == ESP_OK);
    CHECK(strcmp(text_node_slot_text(node, 0), "a b") == 0);
    v = 2;
    ch = 0;
    text_node_poll(node, 1, &ch);
    CHECK(ch == 0);
    CHECK(strcmp(text_node_slot_text(node, 0), "a b") == 0);
    text_node_poll(node, 2, &ch);
    CHECK(strcmp(text_node_slot_text(node, 0), "2") == 0);

    text_node_free(node);
}

static void test_ws_collapse(void)
{
    uint8_t got[64], exp[64];
    size_t gn = 0, en = 0;
    fb_oml_para_t paras[2];
    int np = 0, line = 0, col = 0;
    CHECK(parse("<text>  hello   there  </text>", got, sizeof got, &gn, paras, &np, nullptr, nullptr, &line, &col) == ESP_OK);
    fb_block_builder_t b;
    fb_bb_init(&b, exp, sizeof exp);
    CHECK(fb_bb_text(&b, "hello there", 11) == ESP_OK);
    CHECK(fb_bb_finish(&b, &en) == ESP_OK);
    CHECK(gn == en && memcmp(got, exp, gn) == 0);
}

int main(void)
{
    test_matches_builder();
    test_entity_and_literal();
    test_paragraphs();
    test_bold_stored();
    test_errors();
    test_bind_and_pre();
    test_push_wins();
    test_ws_collapse();
    if (failures) {
        printf("%d failed\n", failures);
        return 1;
    }
    printf("fb_oml ok\n");
    return 0;
}

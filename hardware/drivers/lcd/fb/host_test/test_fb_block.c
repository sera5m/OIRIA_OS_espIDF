/* Host test for fb_block.c. From the repo root:
     cc -std=gnu11 -O1 -g -Wall -Wextra -fsanitize=address,undefined
        -fno-sanitize-recover=all -Ihardware/drivers/lcd/fb/host_test/stubs -I.
        -Ihardware/drivers/lcd/fb
        hardware/drivers/lcd/fb/host_test/test_fb_block.c
        hardware/drivers/lcd/fb/fb_block.c -o /tmp/fb_block_test && /tmp/fb_block_test
*/
#include "hardware/drivers/lcd/fb/fb_block.h"
#include <stdio.h>
#include <string.h>

int host_log_errors = 0;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

static void test_roundtrip(void)
{
    uint8_t buf[128];
    fb_block_builder_t b;
    fb_bb_init(&b, buf, sizeof buf);
    CHECK(fb_bb_push(&b, FB_STYLE_ACCENT) == ESP_OK);
    CHECK(fb_bb_size(&b, 4) == ESP_OK);
    CHECK(fb_bb_slot(&b, 0, 8, 0) == ESP_OK);
    CHECK(fb_bb_pop(&b) == ESP_OK);
    CHECK(fb_bb_break(&b) == ESP_OK);
    CHECK(fb_bb_text(&b, "L/R=modes", 9) == ESP_OK);
    size_t n = 0;
    CHECK(fb_bb_finish(&b, &n) == ESP_OK);
    fb_block_info_t info;
    CHECK(fb_block_validate(buf, n, &info) == ESP_OK);
    CHECK(info.slot_count == 1);
    CHECK(info.slots[0].id == 0 && info.slots[0].cap == 8);
    CHECK(info.max_depth == 1);

    fb_block_cursor_t c;
    CHECK(fb_block_open(&c, buf, n) == ESP_OK);
    fb_block_seg_t s;
    int saw_text = 0, saw_slot = 0;
    for (;;) {
        esp_err_t e = fb_block_next(&c, &s);
        if (e == ESP_ERR_NOT_FOUND) break;
        CHECK(e == ESP_OK);
        if (s.is_text) {
            saw_text = 1;
            CHECK(s.text_len == 9);
            CHECK(memcmp(s.text, "L/R=modes", 9) == 0);
        }
        if (!s.is_text && s.op == FB_OP_SLOT) saw_slot = 1;
    }
    CHECK(saw_text && saw_slot);
}

static void test_rejects(void)
{
    fb_block_info_t info;
    uint8_t empty[] = { 0x80 }; /* array(0): no version */
    CHECK(fb_block_validate(empty, 1, &info) == ESP_ERR_INVALID_ARG);

    /* array(1) of version 2 */
    uint8_t badver[] = { 0x81, 0x02 };
    CHECK(fb_block_validate(badver, 2, &info) == ESP_ERR_INVALID_VERSION);

    /* non-shortest uint: uint8 encoding of 1 (0x18 0x01) as version inside array(1) */
    uint8_t longform[] = { 0x81, 0x18, 0x01 };
    CHECK(fb_block_validate(longform, 3, &info) == ESP_ERR_INVALID_ARG);

    /* trailing byte after a valid version-only block: array(1) version 1, extra */
    uint8_t trail[] = { 0x81, 0x01, 0x00 };
    CHECK(fb_block_validate(trail, 3, &info) == ESP_ERR_INVALID_ARG);

    /* pop at depth 0 */
    uint8_t buf[64];
    fb_block_builder_t b;
    fb_bb_init(&b, buf, sizeof buf);
    CHECK(fb_bb_pop(&b) == ESP_ERR_INVALID_ARG);
}

static void test_literal_lt(void)
{
    uint8_t buf[64];
    fb_block_builder_t b;
    fb_bb_init(&b, buf, sizeof buf);
    const char* t = "<|color=0xF800|>";
    CHECK(fb_bb_text(&b, t, strlen(t)) == ESP_OK);
    size_t n = 0;
    CHECK(fb_bb_finish(&b, &n) == ESP_OK);
    fb_block_cursor_t c;
    fb_block_seg_t s;
    CHECK(fb_block_open(&c, buf, n) == ESP_OK);
    CHECK(fb_block_next(&c, &s) == ESP_OK);
    CHECK(s.is_text);
    CHECK(s.text_len == strlen(t));
    CHECK(memcmp(s.text, t, s.text_len) == 0);
    CHECK(fb_block_next(&c, &s) == ESP_ERR_NOT_FOUND);
}

int main(void)
{
    test_roundtrip();
    test_rejects();
    test_literal_lt();
    if (failures) {
        printf("%d failures\n", failures);
        return 1;
    }
    printf("fb_block ok\n");
    return 0;
}

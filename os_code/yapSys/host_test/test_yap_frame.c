#include "os_code/yapSys/yap_frame.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "fail %d %s\n", __LINE__, #c); fails++; } } while (0)

int main(void)
{
    uint8_t buf[256];
    const char* body = "hello";
    const uint8_t att[] = { 0x00, '|', '|', '>', '>', '>', 0xff };
    yap_piece_t parts[2];
    yap_span_t spans[4];
    int n;

    parts[0].name = "body.md";
    parts[0].data = (const uint8_t*)body;
    parts[0].len = 5;
    parts[1].name = "x.bin";
    parts[1].data = att;
    parts[1].len = sizeof(att);

    n = yap_frame(buf, sizeof(buf), parts, 2);
    CHECK(n > 0);
    CHECK(yap_unframe(buf, (size_t)n, spans, 4) == 2);
    CHECK(strcmp(spans[0].name, "body.md") == 0);
    CHECK(spans[0].len == 5 && memcmp(spans[0].data, "hello", 5) == 0);
    CHECK(strcmp(spans[1].name, "x.bin") == 0);
    CHECK(spans[1].len == sizeof(att) && memcmp(spans[1].data, att, sizeof(att)) == 0);

    parts[0].name = "bad|name";
    CHECK(yap_frame(buf, sizeof(buf), parts, 1) < 0);
    CHECK(yap_frame(buf, 8, parts, 1) < 0);
    CHECK(yap_unframe((const uint8_t*)"nope", 4, spans, 4) < 0);

    if (fails) {
        fprintf(stderr, "%d failed\n", fails);
        return 1;
    }
    printf("yap frame checks passed\n");
    return 0;
}

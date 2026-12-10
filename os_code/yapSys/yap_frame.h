#pragma once
/* One message on the wire. The body is part 0. The rest are attachments.
   ||>>>name<<<||<len>\n
   <len bytes>
   ||<<<end>>||
   The length is there so a binary attachment can contain the markers. */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char* name;          /* null becomes "part" */
    const uint8_t* data;
    size_t len;
} yap_piece_t;

typedef struct {
    char name[32];
    const uint8_t* data;       /* points into the frame */
    size_t len;
} yap_span_t;

/* Bytes written, or -1 if it does not fit or a name is illegal. */
int yap_frame(uint8_t* dst, size_t cap, const yap_piece_t* parts, int n);
/* Parts found, or -1 if the frame is not ours. */
int yap_unframe(const uint8_t* frame, size_t n, yap_span_t* out, int max);

#ifdef __cplusplus
}
#endif

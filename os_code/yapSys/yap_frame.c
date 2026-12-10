#include "yap_frame.h"
#include <stdio.h>
#include <string.h>

static int legal_name(const char* s, char* dst)
{
    const char* src = (s && s[0]) ? s : "part";
    size_t i = 0;
    for (; src[i] && i < 31; ++i) {
        char c = src[i];
        if (c == '|' || c == '\n' || c == '\r' || c == '<' || c == '>') return 0;
        dst[i] = c;
    }
    if (src[i]) return 0;
    dst[i] = 0;
    return 1;
}

int yap_frame(uint8_t* dst, size_t cap, const yap_piece_t* parts, int n)
{
    size_t used = 0;
    if (!dst || n < 0 || (n > 0 && !parts)) return -1;
    for (int i = 0; i < n; ++i) {
        char name[32];
        char hdr[64];
        int h;
        if (!legal_name(parts[i].name, name)) return -1;
        if (parts[i].len && !parts[i].data) return -1;
        h = snprintf(hdr, sizeof(hdr), "||>>>%s<<<||%u\n", name, (unsigned)parts[i].len);
        if (h < 0 || (size_t)h >= sizeof(hdr)) return -1;
        if (used + (size_t)h + parts[i].len > cap) return -1;
        memcpy(dst + used, hdr, (size_t)h);
        used += (size_t)h;
        if (parts[i].len) memcpy(dst + used, parts[i].data, parts[i].len);
        used += parts[i].len;
    }
    if (used + 12 > cap) return -1;
    memcpy(dst + used, "||<<<end>>||", 12);
    return (int)(used + 12);
}

static int take_len(const uint8_t* p, size_t n, size_t* used, size_t* len)
{
    size_t i = 0;
    size_t v = 0;
    if (!n || p[0] < '0' || p[0] > '9') return 0;
    while (i < n && p[i] >= '0' && p[i] <= '9') {
        v = v * 10u + (size_t)(p[i] - '0');
        ++i;
        if (v > 1024u * 1024u) return 0;
    }
    if (i >= n || p[i] != '\n') return 0;
    *len = v;
    *used = i + 1;
    return 1;
}

int yap_unframe(const uint8_t* frame, size_t n, yap_span_t* out, int max)
{
    size_t i = 0;
    int count = 0;
    if (!frame || !out || max <= 0) return -1;
    while (i + 12 <= n && memcmp(frame + i, "||<<<end>>||", 12) != 0) {
        size_t k, len, nu;
        if (i + 5 > n || memcmp(frame + i, "||>>>", 5) != 0) return -1;
        i += 5;
        k = i;
        while (k + 5 <= n && memcmp(frame + k, "<<<||", 5) != 0) ++k;
        if (k + 5 > n || k - i >= 32) return -1;
        if (count < max) {
            memset(out[count].name, 0, sizeof(out[count].name));
            memcpy(out[count].name, frame + i, k - i);
        }
        i = k + 5;
        if (!take_len(frame + i, n - i, &nu, &len)) return -1;
        i += nu;
        if (i + len > n) return -1;
        if (count < max) {
            out[count].data = frame + i;
            out[count].len = len;
        }
        i += len;
        ++count;
    }
    if (i + 12 > n || memcmp(frame + i, "||<<<end>>||", 12) != 0) return -1;
    return count;
}

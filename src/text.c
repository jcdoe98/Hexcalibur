/*
 * text.c - message text decoding and control-line parsing.
 */
#include <string.h>
#include "internal.h"

/*
 * Text routine at ARAGON 97D6h: byte c >= 94h expands to
 *   "acehinrst"[(c-94h)/12] + " adehilnorst"[(c-94h)%12]
 * except for 11 bytes that the game replaces with fixed strings.
 */
static const char *override_token(unsigned char c)
{
    switch (c) {
    case 0xA2: return "ve";
    case 0xA6: return "ll";
    case 0xA7: return "on";
    case 0xA9: return "or";
    case 0xAA: return "ou";
    case 0xB8: return "y ";
    case 0xBA: return "d ";
    case 0xBC: return "ing";
    case 0xBE: return "ly ";
    case 0xBF: return "and ";
    case 0xC3: return "of ";
    default:   return NULL;
    }
}

void soa_decode_text(const char *raw, int len, char *out, size_t outlen)
{
    static const char L[] = "acehinrst";
    static const char R[] = " adehilnorst";
    size_t n = 0;
    for (int i = 0; i < len && n + 5 < outlen; i++) {
        unsigned char c = (unsigned char)raw[i];
        if (c < 0x80) { out[n++] = (char)c; continue; }
        const char *o = override_token(c);
        if (o) { while (*o && n + 1 < outlen) out[n++] = *o++; continue; }
        if (c >= 0x94) {
            int k = c - 0x94;
            out[n++] = L[k / 12];
            out[n++] = R[k % 12];
        } else {
            out[n++] = '?';
        }
    }
    out[n] = 0;
}

/* A line is message text if it contains a lowercase ASCII letter. */
int soa_is_text_line(const char *raw, int len)
{
    for (int i = 0; i < len; i++)
        if (raw[i] >= 'a' && raw[i] <= 'z') return 1;
    return 0;
}

/*
 * Control-line parser, a port of ARAGON 7AC8h.
 * Base-96 digits: (byte - 32) AND 127. A byte with the high bit set ends a
 * number. If a number's first digit is >= 48 it is negative (48 subtracted).
 */
int soa_parse_ctl(const char *raw, int len, int *vals, int maxvals)
{
    int n = 0, first = 1, neg = 0;
    long acc = 0;
    for (int i = 0; i < len; i++) {
        unsigned char c = (unsigned char)raw[i];
        int v = (c - 32) & 0x7f;
        if (first) {
            neg = v >= 48;
            if (neg) v -= 48;
            first = 0;
            acc = 0;
        }
        if (c & 0x80) {
            long num = acc * 96 + v;
            if (n < maxvals) vals[n] = (int)(neg ? -num : num);
            n++;
            first = 1;
        } else {
            acc = acc * 96 + v;
        }
    }
    return n < maxvals ? n : maxvals;
}

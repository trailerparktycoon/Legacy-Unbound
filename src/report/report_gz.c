/* One gzip member (RFC 1952) of a report's file: deflate (RFC 1951) in a
 * single block with the fixed codes, matches found through a hash of the
 * next three bytes with a short chain. Logs and crash reports are text
 * that repeats itself, so this gets most of what a full compressor would,
 * in a page of code and no library. */
#include "gdl_report.h"

#include <stdlib.h>
#include <string.h>

uint32_t gdl_report_crc32(const unsigned char *data, size_t n)
{
    static uint32_t table[256];
    static int ready;
    uint32_t c = 0xFFFFFFFFu;
    size_t i;

    if (!ready) {
        for (uint32_t k = 0; k < 256; k++) {
            uint32_t v = k;
            for (int b = 0; b < 8; b++)
                v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            table[k] = v;
        }
        ready = 1;
    }
    for (i = 0; i < n; i++)
        c = table[(c ^ data[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

typedef struct Bits {
    unsigned char *buf;
    size_t len, cap;
    uint32_t acc;
    int nacc;
    int failed;
} Bits;

static void put_byte(Bits *b, unsigned char v)
{
    if (b->len == b->cap) {
        size_t cap = b->cap ? b->cap * 2 : 4096;
        unsigned char *nb = (unsigned char *)realloc(b->buf, cap);
        if (!nb) {
            b->failed = 1;
            return;
        }
        b->buf = nb;
        b->cap = cap;
    }
    b->buf[b->len++] = v;
}

/* n bits of v, least significant first, as deflate packs them. */
static void put_bits(Bits *b, uint32_t v, int n)
{
    b->acc |= v << b->nacc;
    b->nacc += n;
    while (b->nacc >= 8) {
        put_byte(b, (unsigned char)b->acc);
        b->acc >>= 8;
        b->nacc -= 8;
    }
}

/* A Huffman code of n bits, which deflate stores most significant first. */
static void put_code(Bits *b, uint32_t code, int n)
{
    uint32_t r = 0;
    for (int i = 0; i < n; i++)
        r |= ((code >> i) & 1u) << (n - 1 - i);
    put_bits(b, r, n);
}

static void put_sym(Bits *b, int sym)
{
    if (sym < 144)
        put_code(b, 0x30u + (uint32_t)sym, 8);
    else if (sym < 256)
        put_code(b, 0x190u + (uint32_t)(sym - 144), 9);
    else if (sym < 280)
        put_code(b, (uint32_t)(sym - 256), 7);
    else
        put_code(b, 0xC0u + (uint32_t)(sym - 280), 8);
}

static const unsigned short len_base[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                            31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const unsigned char len_extra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                            2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const unsigned short dist_base[30] = {1,   2,   3,   4,    5,    7,    9,    13,   17,    25,
                                             33,  49,  65,  97,   129,  193,  257,  385,  513,   769,
                                             1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const unsigned char dist_extra[30] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                             6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

static void put_match(Bits *b, int len, int dist)
{
    int i = 28, d = 29;

    while (len_base[i] > len)
        i--;
    put_sym(b, 257 + i);
    if (len_extra[i])
        put_bits(b, (uint32_t)(len - len_base[i]), len_extra[i]);
    while (dist_base[d] > dist)
        d--;
    put_code(b, (uint32_t)d, 5);
    if (dist_extra[d])
        put_bits(b, (uint32_t)(dist - dist_base[d]), dist_extra[d]);
}

#define WIN 32768
#define HBITS 15
#define CHAIN 48
#define MAXLEN 258

static uint32_t hash3(const unsigned char *p)
{
    return ((uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2]) * 2654435761u >> (32 - HBITS);
}

int gdl_report_gzip(const unsigned char *data, size_t n, unsigned char **out, size_t *outn)
{
    static const unsigned char head[10] = {0x1F, 0x8B, 8, 0, 0, 0, 0, 0, 0, 0xFF};
    int32_t *heads = (int32_t *)malloc(sizeof(int32_t) << HBITS);
    int32_t *prev = (int32_t *)malloc(sizeof(int32_t) * WIN);
    uint32_t crc = gdl_report_crc32(data, n);
    Bits b;
    size_t i = 0;

    memset(&b, 0, sizeof b);
    *out = NULL;
    *outn = 0;
    if (!heads || !prev) {
        free(heads);
        free(prev);
        return -1;
    }
    memset(heads, 0xFF, sizeof(int32_t) << HBITS);
    for (int k = 0; k < 10; k++)
        put_byte(&b, head[k]);
    put_bits(&b, 1, 1); /* the last block */
    put_bits(&b, 1, 2); /* fixed codes */
    while (i < n) {
        int best = 0, best_d = 0;
        if (i + 3 <= n) {
            uint32_t h = hash3(data + i);
            int32_t cand = heads[h];
            size_t lim = n - i < MAXLEN ? n - i : MAXLEN;
            for (int chain = 0; cand >= 0 && i - (size_t)cand <= WIN - 1 && chain < CHAIN; chain++) {
                const unsigned char *a = data + cand, *c = data + i;
                int l = 0;
                if (a[best] == c[best]) {
                    while ((size_t)l < lim && a[l] == c[l])
                        l++;
                    if (l > best) {
                        best = l;
                        best_d = (int)(i - (size_t)cand);
                        if ((size_t)l == lim)
                            break;
                    }
                }
                cand = prev[cand & (WIN - 1)];
            }
        }
        if (best >= 3) {
            put_match(&b, best, best_d);
            for (int k = 0; k < best; k++, i++) {
                if (i + 3 <= n) {
                    uint32_t h = hash3(data + i);
                    prev[i & (WIN - 1)] = heads[h];
                    heads[h] = (int32_t)i;
                }
            }
        } else {
            if (i + 3 <= n) {
                uint32_t h = hash3(data + i);
                prev[i & (WIN - 1)] = heads[h];
                heads[h] = (int32_t)i;
            }
            put_sym(&b, data[i]);
            i++;
        }
    }
    put_sym(&b, 256);
    if (b.nacc)
        put_bits(&b, 0, 8 - b.nacc);
    for (int k = 0; k < 4; k++)
        put_byte(&b, (unsigned char)(crc >> (8 * k)));
    for (int k = 0; k < 4; k++)
        put_byte(&b, (unsigned char)((uint32_t)n >> (8 * k)));
    free(heads);
    free(prev);
    if (b.failed) {
        free(b.buf);
        return -1;
    }
    *out = b.buf;
    *outn = b.len;
    return 0;
}

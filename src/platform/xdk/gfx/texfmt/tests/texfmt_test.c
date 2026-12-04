/* Known-answer tests for the Xbox texture format library. Headless, CPU
 * only. Every pixel here is built by hand. */
#include "xdk/d3d8_formats.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fail;

#define CHECK(c)                                                         \
    do {                                                                 \
        if (!(c)) {                                                      \
            fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #c); \
            g_fail++;                                                    \
        }                                                                \
    } while (0)

static int px_eq(const uint32_t *out, int i, int r, int g, int b, int a)
{
    const unsigned char *p = (const unsigned char *)&out[i];
    if (p[0] == r && p[1] == g && p[2] == b && p[3] == a)
        return 1;
    fprintf(stderr, "  texel %d is %d,%d,%d,%d, want %d,%d,%d,%d\n", i, p[0], p[1], p[2],
            p[3], r, g, b, a);
    return 0;
}

static int px_near(const uint32_t *out, int i, int r, int g, int b, int a)
{
    const unsigned char *p = (const unsigned char *)&out[i];
    if (abs(p[0] - r) <= 2 && abs(p[1] - g) <= 2 && abs(p[2] - b) <= 2 && p[3] == a)
        return 1;
    fprintf(stderr, "  texel %d is %d,%d,%d,%d, want about %d,%d,%d,%d\n", i, p[0], p[1],
            p[2], p[3], r, g, b, a);
    return 0;
}

/* Decodes one texel of a 1x1 swizzled or linear image. */
static uint32_t one(uint32_t fmt, const void *src)
{
    uint32_t out = 0xDEADBEEFu;
    CHECK(gdl_texfmt_decode(fmt, src, 1, 1, 0, NULL, &out) == 0);
    return out;
}

static void test_swizzle_offsets(void)
{
    /* 4x4: x takes bit 0, y bit 1, x bit 2, y bit 3. */
    CHECK(gdl_texfmt_swizzle_offset(1, 0, 4, 4) == 1);
    CHECK(gdl_texfmt_swizzle_offset(0, 1, 4, 4) == 2);
    CHECK(gdl_texfmt_swizzle_offset(1, 1, 4, 4) == 3);
    CHECK(gdl_texfmt_swizzle_offset(2, 0, 4, 4) == 4);
    CHECK(gdl_texfmt_swizzle_offset(0, 2, 4, 4) == 8);
    CHECK(gdl_texfmt_swizzle_offset(3, 3, 4, 4) == 15);
    /* 8x2: y runs out after one bit, x's upper bits follow. */
    CHECK(gdl_texfmt_swizzle_offset(0, 1, 8, 2) == 2);
    CHECK(gdl_texfmt_swizzle_offset(2, 0, 8, 2) == 4);
    CHECK(gdl_texfmt_swizzle_offset(4, 0, 8, 2) == 8);
    CHECK(gdl_texfmt_swizzle_offset(7, 1, 8, 2) == 15);
    /* 2x8: the other way round. */
    CHECK(gdl_texfmt_swizzle_offset(1, 0, 2, 8) == 1);
    CHECK(gdl_texfmt_swizzle_offset(0, 1, 2, 8) == 2);
    CHECK(gdl_texfmt_swizzle_offset(0, 2, 2, 8) == 4);
    CHECK(gdl_texfmt_swizzle_offset(0, 4, 2, 8) == 8);
    /* 1xN and Nx1 are linear. */
    CHECK(gdl_texfmt_swizzle_offset(0, 5, 1, 8) == 5);
    CHECK(gdl_texfmt_swizzle_offset(5, 0, 8, 1) == 5);
}

static void test_swizzle_roundtrip(void)
{
    static const int sizes[][2] = {{1, 1}, {2, 2}, {4, 4}, {8, 2}, {2, 8}, {16, 4},
                                   {1, 16}, {32, 1}, {64, 32}, {32, 128}, {256, 256}};
    static const int bpts[] = {1, 2, 4};
    size_t s, b;
    for (s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
        const int w = sizes[s][0], h = sizes[s][1];
        for (b = 0; b < 3; b++) {
            const int bpt = bpts[b], pitch = w * bpt + 8; /* padded rows */
            const size_t n = (size_t)w * h * bpt, ln = (size_t)pitch * h;
            unsigned char *lin = malloc(ln), *sw = malloc(n), *back = malloc(ln);
            unsigned char *seen = calloc((size_t)w * h, 1);
            size_t i;
            int x, y, ok = 1;
            for (i = 0; i < ln; i++)
                lin[i] = (unsigned char)(i * 31 + 7);
            memset(back, 0, ln);
            CHECK(gdl_texfmt_swizzle(lin, sw, w, h, pitch, bpt) == 0);
            CHECK(gdl_texfmt_unswizzle(sw, back, w, h, pitch, bpt) == 0);
            for (y = 0; y < h; y++)
                if (memcmp(lin + (size_t)y * pitch, back + (size_t)y * pitch,
                           (size_t)w * bpt) != 0)
                    ok = 0;
            /* swizzle_offset agrees with swizzle() and is a bijection. */
            for (y = 0; y < h; y++)
                for (x = 0; x < w; x++) {
                    uint32_t o = gdl_texfmt_swizzle_offset(x, y, w, h);
                    if (o >= (uint32_t)(w * h) || seen[o] ||
                        memcmp(sw + (size_t)o * bpt, lin + (size_t)y * pitch + (size_t)x * bpt,
                               (size_t)bpt) != 0)
                        ok = 0;
                    else
                        seen[o] = 1;
                }
            if (!ok)
                fprintf(stderr, "  swizzle round trip %dx%d bpt %d\n", w, h, bpt);
            CHECK(ok);
            free(lin);
            free(sw);
            free(back);
            free(seen);
        }
    }
    {
        unsigned char a[12], c[12];
        CHECK(gdl_texfmt_swizzle(a, c, 3, 4, 0, 1) == -1);
        CHECK(gdl_texfmt_unswizzle(a, c, 4, 3, 0, 1) == -1);
    }
}

struct kat {
    uint32_t fmt;
    unsigned char in[4];
    unsigned char want[4];
};

/* One texel per row. 16-bit inputs are little-endian words; 32-bit
 * D3DCOLOR 0xAARRGGBB is stored as bytes B,G,R,A. */
static const struct kat k_kats[] = {
    {D3DFMT_R5G6B5, {0x00, 0xF8}, {255, 0, 0, 255}},
    {D3DFMT_R5G6B5, {0xE0, 0x07}, {0, 255, 0, 255}},
    {D3DFMT_LIN_R5G6B5, {0x1F, 0x00}, {0, 0, 255, 255}},
    {D3DFMT_R5G6B5, {0x10, 0x84}, {132, 130, 132, 255}},
    {D3DFMT_A1R5G5B5, {0x00, 0xFC}, {255, 0, 0, 255}},
    {D3DFMT_A1R5G5B5, {0xFF, 0x7F}, {255, 255, 255, 0}},
    {D3DFMT_LIN_A1R5G5B5, {0x1F, 0x80}, {0, 0, 255, 255}},
    {D3DFMT_X1R5G5B5, {0xE0, 0x03}, {0, 255, 0, 255}},
    {D3DFMT_LIN_X1R5G5B5, {0x1F, 0x00}, {0, 0, 255, 255}},
    {D3DFMT_A4R4G4B4, {0x34, 0x12}, {0x22, 0x33, 0x44, 0x11}},
    {D3DFMT_LIN_A4R4G4B4, {0x0F, 0xF0}, {0, 0, 255, 255}},
    {D3DFMT_A8R8G8B8, {0x10, 0x20, 0x30, 0x40}, {0x30, 0x20, 0x10, 0x40}},
    {D3DFMT_LIN_A8R8G8B8, {0x10, 0x20, 0x30, 0x40}, {0x30, 0x20, 0x10, 0x40}},
    {D3DFMT_X8R8G8B8, {0x10, 0x20, 0x30, 0x40}, {0x30, 0x20, 0x10, 255}},
    {D3DFMT_LIN_X8R8G8B8, {0x10, 0x20, 0x30, 0x40}, {0x30, 0x20, 0x10, 255}},
    {D3DFMT_A8B8G8R8, {0x10, 0x20, 0x30, 0x40}, {0x10, 0x20, 0x30, 0x40}},
    {D3DFMT_LIN_B8G8R8A8, {0x10, 0x20, 0x30, 0x40}, {0x20, 0x30, 0x40, 0x10}},
    {D3DFMT_R8G8B8A8, {0x10, 0x20, 0x30, 0x40}, {0x40, 0x30, 0x20, 0x10}},
    {D3DFMT_L8, {0x7F}, {0x7F, 0x7F, 0x7F, 255}},
    {D3DFMT_LIN_L8, {0x7F}, {0x7F, 0x7F, 0x7F, 255}},
    {D3DFMT_AL8, {0x7F}, {0x7F, 0x7F, 0x7F, 0x7F}},
    {D3DFMT_LIN_AL8, {0x7F}, {0x7F, 0x7F, 0x7F, 0x7F}},
    {D3DFMT_A8, {0x7F}, {0, 0, 0, 0x7F}},
    {D3DFMT_LIN_A8, {0x7F}, {0, 0, 0, 0x7F}},
    /* A8L8: low byte luminance, high byte alpha. */
    {D3DFMT_A8L8, {0x7F, 0xC0}, {0x7F, 0x7F, 0x7F, 0xC0}},
    {D3DFMT_LIN_A8L8, {0x7F, 0xC0}, {0x7F, 0x7F, 0x7F, 0xC0}},
    {D3DFMT_L16, {0x7F, 0xC0}, {0xC0, 0xC0, 0xC0, 255}},
};

static void test_simple_formats(void)
{
    size_t i;
    for (i = 0; i < sizeof(k_kats) / sizeof(k_kats[0]); i++) {
        const struct kat *k = &k_kats[i];
        uint32_t o = one(k->fmt, k->in);
        if (!px_eq(&o, 0, k->want[0], k->want[1], k->want[2], k->want[3])) {
            fprintf(stderr, "  format %s\n", gdl_texfmt_name(k->fmt));
            g_fail++;
        }
    }
}

static void test_swizzled_layout(void)
{
    /* A 4x2 swizzled L8 image whose texel (x, y) holds y*4+x. Swizzled
     * order: (0,0) (1,0) (0,1) (1,1) (2,0) (3,0) (2,1) (3,1). */
    static const unsigned char l8[8] = {0, 1, 4, 5, 2, 3, 6, 7};
    /* The same layout in R5G6B5, with blue = y*4+x. */
    static const unsigned char rgb[16] = {0, 0, 1, 0, 4, 0, 5, 0, 2, 0, 3, 0, 6, 0, 7, 0};
    uint32_t out[8];
    int i;
    CHECK(gdl_texfmt_decode(D3DFMT_L8, l8, 4, 2, 0, NULL, out) == 0);
    for (i = 0; i < 8; i++)
        CHECK(px_eq(out, i, i, i, i, 255));
    CHECK(gdl_texfmt_decode(D3DFMT_R5G6B5, rgb, 4, 2, 0, NULL, out) == 0);
    for (i = 0; i < 8; i++)
        CHECK(px_eq(out, i, 0, 0, (i << 3) | (i >> 2), 255));
    /* Swizzled sizes must be powers of two. */
    CHECK(gdl_texfmt_decode(D3DFMT_L8, l8, 3, 2, 0, NULL, out) == -1);
    /* The linear variant of the same bytes reads row-major. */
    CHECK(gdl_texfmt_decode(D3DFMT_LIN_L8, l8, 4, 2, 0, NULL, out) == 0);
    for (i = 0; i < 8; i++)
        CHECK(px_eq(out, i, l8[i], l8[i], l8[i], 255));
}

static void test_linear_pitch(void)
{
    /* 3x2 LIN_A8R8G8B8 with a 16-byte pitch; the padding is junk. */
    unsigned char src[32];
    uint32_t out[6];
    int x, y;
    memset(src, 0xEE, sizeof(src));
    for (y = 0; y < 2; y++)
        for (x = 0; x < 3; x++) {
            unsigned char *p = src + y * 16 + x * 4;
            p[0] = (unsigned char)(x + 1), p[1] = (unsigned char)(y + 1), p[2] = 0x55, p[3] = 0xFF;
        }
    CHECK(gdl_texfmt_decode(D3DFMT_LIN_A8R8G8B8, src, 3, 2, 16, NULL, out) == 0);
    for (y = 0; y < 2; y++)
        for (x = 0; x < 3; x++)
            CHECK(px_eq(out, y * 3 + x, 0x55, y + 1, x + 1, 255));
}

static void test_palette(void)
{
    uint32_t pal[256], out[4];
    /* 2x2 swizzled is the same as linear. */
    static const unsigned char idx[4] = {0, 5, 255, 5};
    int i;
    for (i = 0; i < 256; i++)
        pal[i] = 0xFF000000u | (uint32_t)i;
    pal[5] = 0x80112233u;
    pal[255] = 0x00FFFFFFu;
    CHECK(gdl_texfmt_decode(D3DFMT_P8, idx, 2, 2, 0, pal, out) == 0);
    CHECK(px_eq(out, 0, 0, 0, 0, 255));
    CHECK(px_eq(out, 1, 0x11, 0x22, 0x33, 0x80));
    CHECK(px_eq(out, 2, 255, 255, 255, 0));
    CHECK(px_eq(out, 3, 0x11, 0x22, 0x33, 0x80));
    CHECK(gdl_texfmt_decode(D3DFMT_P8, idx, 2, 2, 0, NULL, out) == -1);
}

static void test_dxt1(void)
{
    /* c0 = blue 0x001F <= c1 = red 0xF800: 3 colours plus transparent.
     * Each row's indices are 0,1,2,3 (byte 0xE4). */
    static const unsigned char alpha_blk[8] = {0x1F, 0x00, 0x00, 0xF8, 0xE4, 0xE4, 0xE4, 0xE4};
    /* c0 = red > c1 = blue: 4 colours, all opaque. */
    static const unsigned char opaque_blk[8] = {0x00, 0xF8, 0x1F, 0x00, 0xE4, 0xE4, 0xE4, 0xE4};
    uint32_t out[16];
    int r;
    CHECK(gdl_texfmt_decode(D3DFMT_DXT1, alpha_blk, 4, 4, 0, NULL, out) == 0);
    for (r = 0; r < 4; r++) {
        CHECK(px_eq(out, r * 4 + 0, 0, 0, 255, 255));
        CHECK(px_eq(out, r * 4 + 1, 255, 0, 0, 255));
        CHECK(px_eq(out, r * 4 + 2, 127, 0, 127, 255));
        CHECK(px_eq(out, r * 4 + 3, 0, 0, 0, 0));
    }
    CHECK(gdl_texfmt_decode(D3DFMT_DXT1, opaque_blk, 4, 4, 0, NULL, out) == 0);
    CHECK(px_eq(out, 0, 255, 0, 0, 255));
    CHECK(px_eq(out, 1, 0, 0, 255, 255));
    CHECK(px_eq(out, 2, 170, 0, 85, 255));
    CHECK(px_eq(out, 3, 85, 0, 170, 255));
}

static void test_dxt1_partial_and_pitch(void)
{
    /* A 5x3 DXT1 image is 2x1 blocks; a pitch of 24 leaves 8 junk bytes
     * per block row. Block 0 is solid red, block 1 solid green. */
    unsigned char src[24];
    uint32_t out[15];
    int x, y;
    memset(src, 0xAB, sizeof(src));
    memcpy(src, "\x00\xF8\x00\xF8\x00\x00\x00\x00", 8);
    memcpy(src + 8, "\xE0\x07\xE0\x07\x00\x00\x00\x00", 8);
    CHECK(gdl_texfmt_decode(D3DFMT_DXT1, src, 5, 3, 24, NULL, out) == 0);
    for (y = 0; y < 3; y++)
        for (x = 0; x < 5; x++)
            CHECK(x < 4 ? px_eq(out, y * 5 + x, 255, 0, 0, 255)
                        : px_eq(out, y * 5 + x, 0, 255, 0, 255));
}

static void test_dxt3(void)
{
    /* Alpha nibbles 0..15 in texel order; colour white, index 0. */
    static const unsigned char blk[16] = {0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE,
                                          0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0};
    uint32_t out[16];
    int i;
    CHECK(gdl_texfmt_decode(D3DFMT_DXT3, blk, 4, 4, 0, NULL, out) == 0);
    for (i = 0; i < 16; i++)
        CHECK(px_eq(out, i, 255, 255, 255, i * 17));
    CHECK(gdl_texfmt_level_size(D3DFMT_DXT2, 4, 4) == 16);
}

static void test_dxt5(void)
{
    /* 8x4: block 0 has a0=255 > a1=0 (8 levels), block 1 a0=0 <= a1=255
     * (6 levels plus 0 and 255). Indices run 0..7 twice per block:
     * 0|1<<3|2<<6|...|7<<21 = 0xFAC688. Colour: c0 = red, index 0. */
    static const unsigned char blk[32] = {
        255, 0, 0x88, 0xC6, 0xFA, 0x88, 0xC6, 0xFA, 0x00, 0xF8, 0x00, 0x00, 0, 0, 0, 0,
        0, 255, 0x88, 0xC6, 0xFA, 0x88, 0xC6, 0xFA, 0xE0, 0x07, 0x00, 0x00, 0, 0, 0, 0};
    static const int a8[8] = {255, 0, 218, 182, 145, 109, 72, 36};
    static const int a6[8] = {0, 255, 51, 102, 153, 204, 0, 255};
    uint32_t out[32];
    int i;
    CHECK(gdl_texfmt_decode(D3DFMT_DXT5, blk, 8, 4, 0, NULL, out) == 0);
    for (i = 0; i < 16; i++) {
        const int x = i & 3, y = i >> 2;
        CHECK(px_eq(out, y * 8 + x, 255, 0, 0, a8[i & 7]));
        CHECK(px_eq(out, y * 8 + 4 + x, 0, 255, 0, a6[i & 7]));
    }
    CHECK(strcmp(gdl_texfmt_name(D3DFMT_DXT4), "DXT5") == 0);
}

static void test_yuv(void)
{
    /* YUY2: Y0 U Y1 V. White and black, then red-ish (BT.601 studio). */
    static const unsigned char yuy2[8] = {235, 128, 16, 128, 81, 90, 81, 240};
    static const unsigned char uyvy[8] = {128, 235, 128, 16, 90, 81, 240, 81};
    uint32_t out[4];
    CHECK(gdl_texfmt_decode(D3DFMT_YUY2, yuy2, 4, 1, 0, NULL, out) == 0);
    CHECK(px_near(out, 0, 255, 255, 255, 255));
    CHECK(px_near(out, 1, 0, 0, 0, 255));
    CHECK(px_near(out, 2, 255, 0, 0, 255));
    CHECK(gdl_texfmt_decode(D3DFMT_UYVY, uyvy, 4, 1, 0, NULL, out) == 0);
    CHECK(px_near(out, 0, 255, 255, 255, 255));
    CHECK(px_near(out, 1, 0, 0, 0, 255));
    CHECK(px_near(out, 3, 255, 0, 0, 255));
}

static void test_info_and_sizes(void)
{
    int bpp = -1, sw = -1, comp = -1, pal = -1;
    CHECK(gdl_texfmt_info(D3DFMT_P8, &bpp, &sw, &comp, &pal) == 1);
    CHECK(bpp == 8 && sw == 1 && comp == 0 && pal == 1);
    CHECK(gdl_texfmt_info(D3DFMT_DXT1, &bpp, &sw, &comp, &pal) == 1);
    CHECK(bpp == 4 && sw == 0 && comp == 1 && pal == 0);
    CHECK(gdl_texfmt_info(D3DFMT_LIN_A8R8G8B8, &bpp, &sw, &comp, &pal) == 1);
    CHECK(bpp == 32 && sw == 0 && comp == 0 && pal == 0);
    CHECK(gdl_texfmt_info(D3DFMT_A8L8, NULL, &sw, NULL, NULL) == 1 && sw == 1);

    CHECK(gdl_texfmt_level_size(D3DFMT_DXT1, 1, 1) == 8);
    CHECK(gdl_texfmt_level_size(D3DFMT_DXT1, 2, 2) == 8);
    CHECK(gdl_texfmt_level_size(D3DFMT_DXT1, 5, 3) == 16);
    CHECK(gdl_texfmt_level_size(D3DFMT_DXT1, 256, 256) == 32768);
    CHECK(gdl_texfmt_level_size(D3DFMT_DXT3, 1, 2) == 16);
    CHECK(gdl_texfmt_level_size(D3DFMT_DXT5, 7, 9) == 2 * 3 * 16);
    CHECK(gdl_texfmt_level_size(D3DFMT_A8R8G8B8, 3, 5) == 60);
    CHECK(gdl_texfmt_level_size(D3DFMT_A8R8G8B8, 1, 1) == 4);
    CHECK(gdl_texfmt_level_size(D3DFMT_P8, 1, 1) == 1);
    CHECK(gdl_texfmt_level_size(D3DFMT_P8, 128, 64) == 8192);
    CHECK(gdl_texfmt_level_size(D3DFMT_R5G6B5, 0, 0) == 2);
    CHECK(gdl_texfmt_level_size(D3DFMT_YUY2, 3, 1) == 8);

    CHECK(strcmp(gdl_texfmt_name(D3DFMT_A8R8G8B8), "A8R8G8B8") == 0);
    CHECK(strcmp(gdl_texfmt_name(D3DFMT_LIN_L8), "LIN_L8") == 0);
    CHECK(strcmp(gdl_texfmt_name(D3DFMT_DXT2), "DXT3") == 0);
}

static void test_unknown(void)
{
    static const unsigned char b[64] = {0};
    uint32_t out[16];
    int bpp = 1234;
    static const uint32_t bad[] = {0x08, 0x09, 0x0A, 0x0D, 0x14, 0x42, 0xFF, 0x7FFFFFFF};
    size_t i;
    for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        CHECK(gdl_texfmt_info(bad[i], &bpp, NULL, NULL, NULL) == 0);
        CHECK(gdl_texfmt_level_size(bad[i], 4, 4) == 0);
        CHECK(gdl_texfmt_decode(bad[i], b, 4, 4, 0, NULL, out) == -1);
        CHECK(gdl_texfmt_name(bad[i]) == NULL);
    }
    CHECK(bpp == 1234);
    /* Known but not decodable: depth. Bad arguments. */
    CHECK(gdl_texfmt_info(D3DFMT_D24S8, NULL, NULL, NULL, NULL) == 1);
    CHECK(gdl_texfmt_decode(D3DFMT_D24S8, b, 4, 4, 0, NULL, out) == -1);
    CHECK(gdl_texfmt_decode(D3DFMT_L8, NULL, 4, 4, 0, NULL, out) == -1);
    CHECK(gdl_texfmt_decode(D3DFMT_L8, b, 0, 4, 0, NULL, out) == -1);
}

static void test_xgswizzlerect(void)
{
    /* The game's call: Pitch 0, no rect, no point, 16x8 of 2-byte texels. */
    static unsigned char lin[16 * 8 * 2], want[sizeof(lin)], got[sizeof(lin)];
    static const int32_t rect[4] = {1, 2, 3, 5}; /* left, top, right, bottom: 2x3 */
    static const int32_t point[2] = {2, 4};
    uint32_t src[4 * 8], dst[4 * 8];
    size_t i;
    int x, y, ok = 1;
    for (i = 0; i < sizeof(lin); i++)
        lin[i] = (unsigned char)(i * 7 + 3);
    CHECK(gdl_texfmt_swizzle(lin, want, 16, 8, 0, 2) == 0);
    memset(got, 0, sizeof(got));
    XGSwizzleRect(lin, 0, NULL, got, 16, 8, NULL, 2);
    CHECK(memcmp(want, got, sizeof(got)) == 0);

    /* A 2x3 rect of a 4-byte, 16-byte-pitch 4x8 source, placed at (2, 4)
     * in a 4x8 destination; everything else stays untouched (0xCC). */
    for (i = 0; i < 32; i++)
        src[i] = 0x1000u + (uint32_t)i;
    memset(dst, 0xCC, sizeof(dst));
    XGSwizzleRect(src, 16, rect, dst, 4, 8, point, 4);
    for (y = 0; y < 8; y++)
        for (x = 0; x < 4; x++) {
            uint32_t v = dst[gdl_texfmt_swizzle_offset(x, y, 4, 8)];
            uint32_t e = 0xCCCCCCCCu;
            if (x >= 2 && y >= 4 && y < 7)
                e = src[(y - 4 + 2) * 4 + (x - 2 + 1)];
            if (v != e)
                ok = 0;
        }
    CHECK(ok);
}

static void test_hash(void)
{
    /* Published FNV-1a 64 test vectors. */
    CHECK(gdl_texfmt_hash64(GDL_TEXFMT_FNV64_INIT, "", 0) == 0xCBF29CE484222325ull);
    CHECK(gdl_texfmt_hash64(GDL_TEXFMT_FNV64_INIT, "a", 1) == 0xAF63DC4C8601EC8Cull);
    CHECK(gdl_texfmt_hash64(GDL_TEXFMT_FNV64_INIT, "foobar", 6) == 0x85944171F73967E8ull);
    /* Chaining equals hashing the concatenation. */
    CHECK(gdl_texfmt_hash64(gdl_texfmt_hash64(GDL_TEXFMT_FNV64_INIT, "foo", 3), "bar", 3) ==
          0x85944171F73967E8ull);
}

/* The fast paths (P8, A8R8G8B8, swizzled and linear) against the generic
 * decoder, on random texels, palettes, sizes and pitches. */
static void test_fast_paths(void)
{
    static const uint32_t fmts[] = {D3DFMT_P8, D3DFMT_A8R8G8B8, D3DFMT_LIN_A8R8G8B8};
    static unsigned char src[128 * 128 * 4 + 64 * 4];
    static uint32_t pal[256], a[128 * 128], b[128 * 128];
    unsigned seed = 12345;

    for (size_t i = 0; i < sizeof(src); i++) {
        seed = seed * 1103515245u + 12345u;
        src[i] = (unsigned char)(seed >> 16);
    }
    for (int i = 0; i < 256; i++) {
        seed = seed * 1103515245u + 12345u;
        pal[i] = seed ^ (seed << 13);
    }
    for (unsigned f = 0; f < sizeof(fmts) / sizeof(fmts[0]); f++)
        for (int w = 1; w <= 128; w *= 2)
            for (int h = 1; h <= 128; h *= 2)
                for (int extra = 0; extra <= 8; extra += 8) {
                    int pitch = fmts[f] == D3DFMT_LIN_A8R8G8B8 ? w * 4 + extra : 0;
                    int ra, rb;
                    if (extra && fmts[f] != D3DFMT_LIN_A8R8G8B8)
                        continue;
                    memset(a, 0x5A, sizeof(a));
                    memset(b, 0xA5, sizeof(b));
                    ra = gdl_texfmt_decode(fmts[f], src, w, h, pitch, pal, a);
                    rb = gdl_texfmt_decode_reference(fmts[f], src, w, h, pitch, pal, b);
                    CHECK(ra == 0 && rb == 0);
                    CHECK(memcmp(a, b, (size_t)w * h * 4) == 0);
                }
}

int main(void)
{
    test_swizzle_offsets();
    test_swizzle_roundtrip();
    test_simple_formats();
    test_swizzled_layout();
    test_linear_pitch();
    test_palette();
    test_dxt1();
    test_dxt1_partial_and_pitch();
    test_dxt3();
    test_dxt5();
    test_yuv();
    test_info_and_sizes();
    test_unknown();
    test_xgswizzlerect();
    test_hash();
    test_fast_paths();
    if (g_fail) {
        fprintf(stderr, "texfmt: %d check(s) failed\n", g_fail);
        return 1;
    }
    printf("texfmt: all checks passed\n");
    return 0;
}

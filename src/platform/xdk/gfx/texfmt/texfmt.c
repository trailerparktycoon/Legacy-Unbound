/* Xbox texture formats to RGBA8 (include/xdk/d3d8_formats.h).
 *
 * Written from the public descriptions of the formats: the Xbox format
 * codes, Morton-order swizzling, and the DXT1/3/5 block layouts (S3TC).
 * Byte order is little-endian, as on the Xbox, whatever the host.
 */
#include "xdk/d3d8_formats.h"

#include <string.h>

/* Layouts the decoder knows. */
enum kind {
    K_NONE,
    K_L8,
    K_AL8,
    K_A8,
    K_A8L8,
    K_L16,
    K_P8,
    K_565,
    K_X1555,
    K_A1555,
    K_A4444,
    K_ARGB8,   /* bytes B,G,R,A */
    K_XRGB8,   /* bytes B,G,R,X */
    K_ABGR8,   /* bytes R,G,B,A */
    K_BGRA8,   /* bytes A,R,G,B */
    K_RGBA8,   /* bytes A,B,G,R */
    K_DXT1,
    K_DXT3,
    K_DXT5,
    K_YUY2,
    K_UYVY,
    K_NODECODE /* known, sized, but not decoded (depth, bump formats) */
};

struct fmtinfo {
    uint32_t code;
    const char *name;
    unsigned char bpp;
    unsigned char swizzled;
    unsigned char kind;
};

static const struct fmtinfo k_formats[] = {
    {0x00, "L8", 8, 1, K_L8},
    {0x01, "AL8", 8, 1, K_AL8},
    {0x02, "A1R5G5B5", 16, 1, K_A1555},
    {0x03, "X1R5G5B5", 16, 1, K_X1555},
    {0x04, "A4R4G4B4", 16, 1, K_A4444},
    {0x05, "R5G6B5", 16, 1, K_565},
    {0x06, "A8R8G8B8", 32, 1, K_ARGB8},
    {0x07, "X8R8G8B8", 32, 1, K_XRGB8},
    {0x0B, "P8", 8, 1, K_P8},
    {0x0C, "DXT1", 4, 0, K_DXT1},
    {0x0E, "DXT3", 8, 0, K_DXT3},
    {0x0F, "DXT5", 8, 0, K_DXT5},
    {0x10, "LIN_A1R5G5B5", 16, 0, K_A1555},
    {0x11, "LIN_R5G6B5", 16, 0, K_565},
    {0x12, "LIN_A8R8G8B8", 32, 0, K_ARGB8},
    {0x13, "LIN_L8", 8, 0, K_L8},
    {0x16, "LIN_R8B8", 16, 0, K_NODECODE},
    {0x17, "LIN_G8B8", 16, 0, K_NODECODE},
    {0x19, "A8", 8, 1, K_A8},
    {0x1A, "A8L8", 16, 1, K_A8L8},
    {0x1B, "LIN_AL8", 8, 0, K_AL8},
    {0x1C, "LIN_X1R5G5B5", 16, 0, K_X1555},
    {0x1D, "LIN_A4R4G4B4", 16, 0, K_A4444},
    {0x1E, "LIN_X8R8G8B8", 32, 0, K_XRGB8},
    {0x1F, "LIN_A8", 8, 0, K_A8},
    {0x20, "LIN_A8L8", 16, 0, K_A8L8},
    {0x24, "YUY2", 16, 0, K_YUY2},
    {0x25, "UYVY", 16, 0, K_UYVY},
    {0x27, "R6G5B5", 16, 1, K_NODECODE},
    {0x28, "G8B8", 16, 1, K_NODECODE},
    {0x29, "R8B8", 16, 1, K_NODECODE},
    {0x2A, "D24S8", 32, 1, K_NODECODE},
    {0x2B, "F24S8", 32, 1, K_NODECODE},
    {0x2C, "D16", 16, 1, K_NODECODE},
    {0x2D, "F16", 16, 1, K_NODECODE},
    {0x2E, "LIN_D24S8", 32, 0, K_NODECODE},
    {0x2F, "LIN_F24S8", 32, 0, K_NODECODE},
    {0x30, "LIN_D16", 16, 0, K_NODECODE},
    {0x31, "LIN_F16", 16, 0, K_NODECODE},
    {0x32, "L16", 16, 1, K_L16},
    {0x35, "LIN_L16", 16, 0, K_L16},
    {0x37, "LIN_R6G5B5", 16, 0, K_NODECODE},
    {0x3A, "A8B8G8R8", 32, 1, K_ABGR8},
    {0x3B, "B8G8R8A8", 32, 1, K_BGRA8},
    {0x3C, "R8G8B8A8", 32, 1, K_RGBA8},
    {0x3F, "LIN_A8B8G8R8", 32, 0, K_ABGR8},
    {0x40, "LIN_B8G8R8A8", 32, 0, K_BGRA8},
    {0x41, "LIN_R8G8B8A8", 32, 0, K_RGBA8},
};

static const struct fmtinfo *find(uint32_t fmt)
{
    size_t i;
    for (i = 0; i < sizeof(k_formats) / sizeof(k_formats[0]); i++)
        if (k_formats[i].code == fmt)
            return &k_formats[i];
    return NULL;
}

static int is_dxt(int kind)
{
    return kind == K_DXT1 || kind == K_DXT3 || kind == K_DXT5;
}

static int is_pow2(int v)
{
    return v > 0 && (v & (v - 1)) == 0;
}

int gdl_texfmt_info(uint32_t fmt, int *bits_per_pixel, int *swizzled, int *compressed,
                    int *paletted)
{
    const struct fmtinfo *f = find(fmt);
    if (!f)
        return 0;
    if (bits_per_pixel)
        *bits_per_pixel = f->bpp;
    if (swizzled)
        *swizzled = f->swizzled;
    if (compressed)
        *compressed = is_dxt(f->kind);
    if (paletted)
        *paletted = f->kind == K_P8;
    return 1;
}

const char *gdl_texfmt_name(uint32_t fmt)
{
    const struct fmtinfo *f = find(fmt);
    return f ? f->name : NULL;
}

uint32_t gdl_texfmt_level_size(uint32_t fmt, int w, int h)
{
    const struct fmtinfo *f = find(fmt);
    uint32_t uw, uh;
    if (!f)
        return 0;
    uw = w < 1 ? 1u : (uint32_t)w;
    uh = h < 1 ? 1u : (uint32_t)h;
    if (is_dxt(f->kind))
        return ((uw + 3) / 4) * ((uh + 3) / 4) * (f->kind == K_DXT1 ? 8u : 16u);
    if (f->kind == K_YUY2 || f->kind == K_UYVY)
        uw = (uw + 1) & ~1u;
    return uw * uh * f->bpp / 8;
}

/* ---- swizzle ---------------------------------------------------------- */

/* Bit masks of the swizzled offset that hold x and y. */
static void swizzle_masks(uint32_t w, uint32_t h, uint32_t *mx, uint32_t *my)
{
    uint32_t bit = 1, x = 0, y = 0, u = 1, v = 1;
    while (u < w || v < h) {
        if (u < w) {
            x |= bit;
            bit <<= 1;
            u <<= 1;
        }
        if (v < h) {
            y |= bit;
            bit <<= 1;
            v <<= 1;
        }
    }
    *mx = x;
    *my = y;
}

/* Spreads the low bits of v into the set bits of mask (bit deposit). */
static uint32_t deposit(uint32_t v, uint32_t mask)
{
    uint32_t out = 0, bit;
    for (bit = 1; mask; bit <<= 1) {
        uint32_t low = mask & (~mask + 1);
        if (v & bit)
            out |= low;
        mask &= mask - 1;
    }
    return out;
}

uint32_t gdl_texfmt_swizzle_offset(uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
    uint32_t mx, my;
    swizzle_masks(w, h, &mx, &my);
    return deposit(x, mx) | deposit(y, my);
}

/* Walks the image in linear order, stepping the swizzled x and y parts by
 * masked increment: ((v | ~mask) + 1) & mask is the next value under mask.
 * Copies sw -> lin when to_linear, else lin -> sw (the callers cast away
 * const only on the side that is read). */
static int swizzle_copy(unsigned char *sw, unsigned char *lin, int w, int h, int pitch,
                        int bpt, int to_linear)
{
    uint32_t mx, my, sx, sy;
    int x, y;
    if (!is_pow2(w) || !is_pow2(h) || bpt <= 0)
        return -1;
    if (pitch <= 0)
        pitch = w * bpt;
    swizzle_masks((uint32_t)w, (uint32_t)h, &mx, &my);
    sy = 0;
    for (y = 0; y < h; y++) {
        unsigned char *row = lin + (size_t)y * (size_t)pitch;
        sx = 0;
        for (x = 0; x < w; x++) {
            const size_t so = (size_t)(sx | sy) * (size_t)bpt;
            if (to_linear)
                memcpy(row + (size_t)x * bpt, sw + so, (size_t)bpt);
            else
                memcpy(sw + so, row + (size_t)x * bpt, (size_t)bpt);
            sx = ((sx | ~mx) + 1) & mx;
        }
        sy = ((sy | ~my) + 1) & my;
    }
    return 0;
}

int gdl_texfmt_unswizzle(const void *swizzled, void *linear, int w, int h, int pitch,
                         int bytes_per_texel)
{
    if (!swizzled || !linear)
        return -1;
    return swizzle_copy((unsigned char *)(uintptr_t)swizzled, (unsigned char *)linear, w, h,
                        pitch, bytes_per_texel, 1);
}

int gdl_texfmt_swizzle(const void *linear, void *swizzled, int w, int h, int pitch,
                       int bytes_per_texel)
{
    if (!swizzled || !linear)
        return -1;
    return swizzle_copy((unsigned char *)swizzled, (unsigned char *)(uintptr_t)linear, w, h,
                        pitch, bytes_per_texel, 0);
}

static int32_t rd32(const void *p, int i)
{
    int32_t v;
    memcpy(&v, (const unsigned char *)p + 4 * i, 4);
    return v;
}

void __stdcall XGSwizzleRect(const void *pSource, uint32_t Pitch, const void *pRect,
                             void *pDest, uint32_t Width, uint32_t Height,
                             const void *pPoint, uint32_t BytesPerPixel)
{
    const unsigned char *src = (const unsigned char *)pSource;
    unsigned char *dst = (unsigned char *)pDest;
    int32_t left = 0, top = 0, rw = (int32_t)Width, rh = (int32_t)Height, px = 0, py = 0;
    uint32_t mx, my;
    int32_t x, y;
    if (!src || !dst || BytesPerPixel == 0 || !is_pow2((int)Width) || !is_pow2((int)Height))
        return;
    if (pRect) {
        left = rd32(pRect, 0);
        top = rd32(pRect, 1);
        rw = rd32(pRect, 2) - left;
        rh = rd32(pRect, 3) - top;
    }
    if (pPoint) {
        px = rd32(pPoint, 0);
        py = rd32(pPoint, 1);
    }
    if (rw <= 0 || rh <= 0)
        return;
    if (Pitch == 0)
        Pitch = (uint32_t)rw * BytesPerPixel;
    swizzle_masks(Width, Height, &mx, &my);
    for (y = 0; y < rh; y++) {
        const int32_t dy = py + y;
        const unsigned char *row = src + (size_t)(top + y) * Pitch + (size_t)left * BytesPerPixel;
        uint32_t sy;
        if (dy < 0 || dy >= (int32_t)Height)
            continue;
        sy = deposit((uint32_t)dy, my);
        for (x = 0; x < rw; x++) {
            const int32_t dx = px + x;
            if (dx < 0 || dx >= (int32_t)Width)
                continue;
            memcpy(dst + (size_t)(deposit((uint32_t)dx, mx) | sy) * BytesPerPixel,
                   row + (size_t)x * BytesPerPixel, BytesPerPixel);
        }
    }
}

/* ---- texel decoders --------------------------------------------------- */

static void put(unsigned char *o, unsigned r, unsigned g, unsigned b, unsigned a)
{
    o[0] = (unsigned char)r;
    o[1] = (unsigned char)g;
    o[2] = (unsigned char)b;
    o[3] = (unsigned char)a;
}

/* n-bit channel to 8 bits by bit replication (31 -> 255, 0 -> 0). */
static unsigned ex5(unsigned v) { return (v << 3) | (v >> 2); }
static unsigned ex6(unsigned v) { return (v << 2) | (v >> 4); }
static unsigned ex4(unsigned v) { return v * 17; }

static void texel(int kind, const unsigned char *p, const uint32_t *pal, unsigned char *o)
{
    unsigned v;
    switch (kind) {
    case K_L8:
        put(o, p[0], p[0], p[0], 255);
        break;
    case K_AL8:
        put(o, p[0], p[0], p[0], p[0]);
        break;
    case K_A8:
        put(o, 0, 0, 0, p[0]);
        break;
    case K_A8L8: /* low byte luminance, high byte alpha */
        put(o, p[0], p[0], p[0], p[1]);
        break;
    case K_L16: /* 16-bit luminance, top 8 bits kept */
        put(o, p[1], p[1], p[1], 255);
        break;
    case K_P8: {
        uint32_t c = pal[p[0]];
        put(o, (c >> 16) & 255, (c >> 8) & 255, c & 255, c >> 24);
        break;
    }
    case K_565:
        v = p[0] | (p[1] << 8);
        put(o, ex5(v >> 11), ex6((v >> 5) & 63), ex5(v & 31), 255);
        break;
    case K_X1555:
    case K_A1555:
        v = p[0] | (p[1] << 8);
        put(o, ex5((v >> 10) & 31), ex5((v >> 5) & 31), ex5(v & 31),
            kind == K_X1555 ? 255 : ((v >> 15) ? 255 : 0));
        break;
    case K_A4444:
        v = p[0] | (p[1] << 8);
        put(o, ex4((v >> 8) & 15), ex4((v >> 4) & 15), ex4(v & 15), ex4(v >> 12));
        break;
    case K_ARGB8:
        put(o, p[2], p[1], p[0], p[3]);
        break;
    case K_XRGB8:
        put(o, p[2], p[1], p[0], 255);
        break;
    case K_ABGR8:
        put(o, p[0], p[1], p[2], p[3]);
        break;
    case K_BGRA8:
        put(o, p[1], p[2], p[3], p[0]);
        break;
    case K_RGBA8:
        put(o, p[3], p[2], p[1], p[0]);
        break;
    default:
        put(o, 0, 0, 0, 0);
        break;
    }
}

/* ---- DXT -------------------------------------------------------------- */

static void rgb565(unsigned v, unsigned c[3])
{
    c[0] = ex5(v >> 11);
    c[1] = ex6((v >> 5) & 63);
    c[2] = ex5(v & 31);
}

/* Colour part of a block (8 bytes) into 16 RGBA texels. DXT1 uses the
 * 3-colour + transparent mode when c0 <= c1; DXT3/5 always use 4 colours. */
static void dxt_colour(const unsigned char *b, int dxt1, unsigned char out[16][4])
{
    unsigned c0 = b[0] | (b[1] << 8), c1 = b[2] | (b[3] << 8);
    uint32_t bits = (uint32_t)b[4] | ((uint32_t)b[5] << 8) | ((uint32_t)b[6] << 16) |
                    ((uint32_t)b[7] << 24);
    unsigned pal[4][4];
    int i, k;
    rgb565(c0, pal[0]);
    rgb565(c1, pal[1]);
    pal[0][3] = pal[1][3] = 255;
    if (!dxt1 || c0 > c1) {
        for (k = 0; k < 3; k++) {
            pal[2][k] = (2 * pal[0][k] + pal[1][k]) / 3;
            pal[3][k] = (pal[0][k] + 2 * pal[1][k]) / 3;
        }
        pal[2][3] = pal[3][3] = 255;
    } else {
        for (k = 0; k < 3; k++) {
            pal[2][k] = (pal[0][k] + pal[1][k]) / 2;
            pal[3][k] = 0;
        }
        pal[2][3] = 255;
        pal[3][3] = 0;
    }
    for (i = 0; i < 16; i++) {
        const unsigned *c = pal[(bits >> (2 * i)) & 3];
        out[i][0] = (unsigned char)c[0];
        out[i][1] = (unsigned char)c[1];
        out[i][2] = (unsigned char)c[2];
        out[i][3] = (unsigned char)c[3];
    }
}

static void dxt_block(int kind, const unsigned char *b, unsigned char out[16][4])
{
    int i;
    if (kind == K_DXT1) {
        dxt_colour(b, 1, out);
        return;
    }
    dxt_colour(b + 8, 0, out);
    if (kind == K_DXT3) {
        for (i = 0; i < 16; i++)
            out[i][3] = (unsigned char)ex4((b[i / 2] >> ((i & 1) * 4)) & 15);
    } else {
        unsigned a[8], a0 = b[0], a1 = b[1];
        uint64_t bits = 0;
        a[0] = a0;
        a[1] = a1;
        if (a0 > a1) {
            for (i = 1; i < 7; i++)
                a[i + 1] = ((7 - i) * a0 + i * a1) / 7;
        } else {
            for (i = 1; i < 5; i++)
                a[i + 1] = ((5 - i) * a0 + i * a1) / 5;
            a[6] = 0;
            a[7] = 255;
        }
        for (i = 0; i < 6; i++)
            bits |= (uint64_t)b[2 + i] << (8 * i);
        for (i = 0; i < 16; i++)
            out[i][3] = (unsigned char)a[(bits >> (3 * i)) & 7];
    }
}

/* ---- YUV 4:2:2 -------------------------------------------------------- */

static unsigned char clamp8(int v)
{
    return (unsigned char)(v < 0 ? 0 : v > 255 ? 255 : v);
}

/* BT.601 studio range to full-range RGB, fixed point (16.16). */
static void yuv(int y, int u, int v, unsigned char *o)
{
    int c = (y - 16) * 76309, d = u - 128, e = v - 128;
    o[0] = clamp8((c + 104597 * e + 32768) >> 16);
    o[1] = clamp8((c - 25675 * d - 53279 * e + 32768) >> 16);
    o[2] = clamp8((c + 132201 * d + 32768) >> 16);
    o[3] = 255;
}

/* ---- decode ----------------------------------------------------------- */

static int decode(uint32_t fmt, const void *src, int w, int h, int pitch, const uint32_t *palette_argb,
                  uint32_t *rgba_out, int fast);

int gdl_texfmt_decode(uint32_t fmt, const void *src, int w, int h, int pitch,
                      const uint32_t *palette_argb, uint32_t *rgba_out)
{
    return decode(fmt, src, w, h, pitch, palette_argb, rgba_out, 1);
}

int gdl_texfmt_decode_reference(uint32_t fmt, const void *src, int w, int h, int pitch,
                                const uint32_t *palette_argb, uint32_t *rgba_out)
{
    return decode(fmt, src, w, h, pitch, palette_argb, rgba_out, 0);
}

/* The game's P8 and A8R8G8B8 textures, a texel at a time without the
 * per-texel switch: P8 through its palette as output words, A8R8G8B8 as
 * texel() swaps it. Byte for byte what texel() writes
 * (gdl_texfmt_decode_reference; texfmt_test.c compares the two). */
static void fast_texels(int kind, const unsigned char *s, int w, int h, int pitch, int swizzled, uint32_t mx,
                        uint32_t my, const uint32_t *pal, unsigned char *out)
{
    uint32_t lut[256];
    const int bpt = kind == K_P8 ? 1 : 4;
    uint32_t sy = 0, sx;
    int x, y;

    if (kind == K_P8)
        for (x = 0; x < 256; x++) {
            unsigned char o[4];
            uint32_t c = pal[x];
            put(o, (c >> 16) & 255, (c >> 8) & 255, c & 255, c >> 24);
            memcpy(&lut[x], o, 4);
        }
    for (y = 0; y < h; y++) {
        unsigned char *o = out + (size_t)y * w * 4;
        const unsigned char *row = s + (size_t)y * pitch;
        sx = 0;
        for (x = 0; x < w; x++, o += 4) {
            const unsigned char *p;
            if (swizzled) {
                p = s + (size_t)(sx | sy) * bpt;
                sx = ((sx | ~mx) + 1) & mx;
            } else {
                p = row + (size_t)x * bpt;
            }
            if (kind == K_P8) {
                memcpy(o, &lut[p[0]], 4);
            } else {
                o[0] = p[2];
                o[1] = p[1];
                o[2] = p[0];
                o[3] = p[3];
            }
        }
        sy = ((sy | ~my) + 1) & my;
    }
}

static int decode(uint32_t fmt, const void *src, int w, int h, int pitch, const uint32_t *palette_argb,
                  uint32_t *rgba_out, int fast)
{
    const struct fmtinfo *f = find(fmt);
    const unsigned char *s = (const unsigned char *)src;
    unsigned char *out = (unsigned char *)rgba_out;
    int x, y, kind;

    if (!f || !src || !rgba_out || w <= 0 || h <= 0)
        return -1;
    kind = f->kind;
    if (kind == K_NONE || kind == K_NODECODE)
        return -1;
    if (kind == K_P8 && !palette_argb)
        return -1;

    if (is_dxt(kind)) {
        const int bw = (w + 3) / 4, bh = (h + 3) / 4;
        const int bsize = kind == K_DXT1 ? 8 : 16;
        int bx, by, i;
        if (pitch <= 0)
            pitch = bw * bsize;
        for (by = 0; by < bh; by++) {
            for (bx = 0; bx < bw; bx++) {
                unsigned char blk[16][4];
                dxt_block(kind, s + (size_t)by * pitch + (size_t)bx * bsize, blk);
                for (i = 0; i < 16; i++) {
                    x = bx * 4 + (i & 3);
                    y = by * 4 + (i >> 2);
                    if (x < w && y < h)
                        memcpy(out + ((size_t)y * w + x) * 4, blk[i], 4);
                }
            }
        }
        return 0;
    }

    if (kind == K_YUY2 || kind == K_UYVY) {
        /* Each 4-byte word holds two texels: Y0 U Y1 V (YUY2) or
         * U Y0 V Y1 (UYVY). An odd last texel uses the first half. */
        const int yo = kind == K_YUY2 ? 0 : 1, co = kind == K_YUY2 ? 1 : 0;
        if (pitch <= 0)
            pitch = ((w + 1) & ~1) * 2;
        for (y = 0; y < h; y++) {
            const unsigned char *row = s + (size_t)y * pitch;
            for (x = 0; x < w; x++) {
                const unsigned char *q = row + (size_t)(x >> 1) * 4;
                yuv(q[yo + 2 * (x & 1)], q[co], q[co + 2], out + ((size_t)y * w + x) * 4);
            }
        }
        return 0;
    }

    {
        const int bpt = f->bpp / 8;
        uint32_t mx = 0, my = 0, sy = 0, sx;
        if (f->swizzled) {
            if (!is_pow2(w) || !is_pow2(h))
                return -1;
            swizzle_masks((uint32_t)w, (uint32_t)h, &mx, &my);
        } else if (pitch <= 0) {
            pitch = w * bpt;
        }
        if (fast && (kind == K_P8 || kind == K_ARGB8)) {
            fast_texels(kind, s, w, h, pitch, f->swizzled, mx, my, palette_argb, out);
            return 0;
        }
        for (y = 0; y < h; y++) {
            sx = 0;
            for (x = 0; x < w; x++) {
                const unsigned char *p;
                if (f->swizzled) {
                    p = s + (size_t)(sx | sy) * bpt;
                    sx = ((sx | ~mx) + 1) & mx;
                } else {
                    p = s + (size_t)y * pitch + (size_t)x * bpt;
                }
                texel(kind, p, palette_argb, out + ((size_t)y * w + x) * 4);
            }
            sy = ((sy | ~my) + 1) & my;
        }
    }
    return 0;
}

uint64_t gdl_texfmt_hash64(uint64_t h, const void *data, size_t n)
{
    const unsigned char *p = (const unsigned char *)data;
    size_t i;
    for (i = 0; i < n; i++) {
        h ^= p[i];
        h *= 0x100000001B3ull;
    }
    return h;
}

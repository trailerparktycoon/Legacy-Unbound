/* Xbox Direct3D 8 texture formats and decoders to RGBA8.
 *
 * The Xbox D3DFORMAT codes are not the PC Direct3D ones: on Xbox the value
 * is the GPU's (NV2A) texture colour-format number, so D3DFMT_A8R8G8B8 is
 * 0x06, not 21. The values below are facts from public descriptions of the
 * NV2A texture format register; the ones marked "observed" were also seen
 * as immediates in the game's own calls (docs/texture-formats.md):
 *
 *   sXlatTexture -> D3DXCreateTexture: P8 (0x0B), A1R5G5B5 (0x02),
 *                   A8R8G8B8 (0x06)
 *   CWMVPlayer::OpenFile, PlayVQMovie -> D3DDevice_CreateTexture: YUY2 (0x24)
 *
 * Swizzled formats store texels in Morton (Z) order and need power-of-two
 * sizes; LIN_ formats are row-major with a pitch; DXT formats are 4x4
 * blocks in row-major block order (never swizzled on Xbox).
 *
 * The library is pure C with no GPU or SDL dependency (gdl_xdk_texfmt in
 * src/platform/xdk/gfx/texfmt/). The functions never read xdk_types.h, so
 * tools can use this header alone.
 */
#ifndef GDL_XDK_D3D8_FORMATS_H
#define GDL_XDK_D3D8_FORMATS_H

#include "port_compat.h" /* __stdcall on every host */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum _D3DFORMAT {
    /* Swizzled colour formats. */
    D3DFMT_L8 = 0x00,
    D3DFMT_AL8 = 0x01,       /* 8-bit, the value is both luminance and alpha */
    D3DFMT_A1R5G5B5 = 0x02,  /* observed */
    D3DFMT_X1R5G5B5 = 0x03,
    D3DFMT_A4R4G4B4 = 0x04,
    D3DFMT_R5G6B5 = 0x05,
    D3DFMT_A8R8G8B8 = 0x06,  /* observed */
    D3DFMT_X8R8G8B8 = 0x07,
    D3DFMT_P8 = 0x0B,        /* observed */
    D3DFMT_A8 = 0x19,
    D3DFMT_A8L8 = 0x1A,
    D3DFMT_R6G5B5 = 0x27,
    D3DFMT_G8B8 = 0x28,
    D3DFMT_R8B8 = 0x29,
    D3DFMT_L16 = 0x32,
    D3DFMT_A8B8G8R8 = 0x3A,
    D3DFMT_B8G8R8A8 = 0x3B,
    D3DFMT_R8G8B8A8 = 0x3C,

    /* Block compressed, 4x4 blocks, not swizzled. DXT2 and DXT4 are the
     * premultiplied-alpha names for the same codes as DXT3 and DXT5. */
    D3DFMT_DXT1 = 0x0C,
    D3DFMT_DXT2 = 0x0E,
    D3DFMT_DXT3 = 0x0E,
    D3DFMT_DXT4 = 0x0F,
    D3DFMT_DXT5 = 0x0F,

    /* Linear colour formats. */
    D3DFMT_LIN_A1R5G5B5 = 0x10,
    D3DFMT_LIN_R5G6B5 = 0x11,
    D3DFMT_LIN_A8R8G8B8 = 0x12,
    D3DFMT_LIN_L8 = 0x13,
    D3DFMT_LIN_R8B8 = 0x16,
    D3DFMT_LIN_G8B8 = 0x17,
    D3DFMT_LIN_AL8 = 0x1B,
    D3DFMT_LIN_X1R5G5B5 = 0x1C,
    D3DFMT_LIN_A4R4G4B4 = 0x1D,
    D3DFMT_LIN_X8R8G8B8 = 0x1E,
    D3DFMT_LIN_A8 = 0x1F,
    D3DFMT_LIN_A8L8 = 0x20,
    D3DFMT_LIN_L16 = 0x35,
    D3DFMT_LIN_R6G5B5 = 0x37,
    D3DFMT_LIN_A8B8G8R8 = 0x3F,
    D3DFMT_LIN_B8G8R8A8 = 0x40,
    D3DFMT_LIN_R8G8B8A8 = 0x41,

    /* Linear YUV 4:2:2, two texels per 32-bit word. */
    D3DFMT_YUY2 = 0x24,      /* observed */
    D3DFMT_UYVY = 0x25,

    /* Depth formats (swizzled, then linear). Not decoded. */
    D3DFMT_D24S8 = 0x2A,
    D3DFMT_F24S8 = 0x2B,
    D3DFMT_D16 = 0x2C,
    D3DFMT_F16 = 0x2D,
    D3DFMT_LIN_D24S8 = 0x2E,
    D3DFMT_LIN_F24S8 = 0x2F,
    D3DFMT_LIN_D16 = 0x30,
    D3DFMT_LIN_F16 = 0x31,

    D3DFMT_UNKNOWN = 0x7FFFFFFF
} D3DFORMAT;

/* Facts about a format. Returns 1 if known, 0 if unknown (outputs are then
 * left untouched). Any output pointer may be NULL. bits_per_pixel is the
 * stored size of one texel (4 for DXT1, 8 for DXT3/5). */
int gdl_texfmt_info(uint32_t fmt, int *bits_per_pixel, int *swizzled, int *compressed,
                    int *paletted);

/* Bytes of one w x h mip level as stored on Xbox, tightly packed. Sizes
 * below 1 count as 1. DXT levels round up to whole 4x4 blocks, so any
 * level smaller than 4x4 still takes one block (8 bytes DXT1, 16 DXT3/5).
 * YUY2/UYVY round the width up to even. A LIN_ texture created with a
 * larger pitch takes pitch * h instead. 0 for an unknown format. */
uint32_t gdl_texfmt_level_size(uint32_t fmt, int w, int h);

/* Decodes one w x h level at src to rgba_out (w*h*4 bytes, R,G,B,A bytes
 * in memory order, rows top to bottom, tightly packed).
 *   pitch: bytes per row for linear formats, bytes per row of 4x4 blocks
 *          for DXT; 0 or less means tightly packed. Ignored for swizzled
 *          formats, which must have power-of-two w and h.
 *   palette_argb: 256 D3DCOLOR (0xAARRGGBB) entries, required for P8.
 * Returns 0 on success, -1 for an unknown or undecodable format (depth),
 * bad arguments or a swizzled size that is not a power of two. */
int gdl_texfmt_decode(uint32_t fmt, const void *src, int w, int h, int pitch,
                      const uint32_t *palette_argb, uint32_t *rgba_out);
/* The same, a texel at a time through the generic decoder: for checking
 * the fast paths (texfmt_test.c). */
int gdl_texfmt_decode_reference(uint32_t fmt, const void *src, int w, int h, int pitch,
                                const uint32_t *palette_argb, uint32_t *rgba_out);

/* Name without the D3DFMT_ prefix ("A8R8G8B8", "LIN_L8", "DXT3"), or NULL
 * for an unknown code. Shared codes give DXT1, DXT3 and DXT5. */
const char *gdl_texfmt_name(uint32_t fmt);

/* Swizzle addressing. The texel index of (x, y) in a swizzled w x h image
 * (both powers of two): the bits of x and y interleave, x taking the lower
 * bit of each pair, until the smaller dimension runs out of bits; the
 * larger dimension's remaining bits then follow in order. */
uint32_t gdl_texfmt_swizzle_offset(uint32_t x, uint32_t y, uint32_t w, uint32_t h);

/* Swizzled to linear and back for texels of bytes_per_texel (1, 2 or 4,
 * any size works). pitch is the linear image's bytes per row (0 = tight).
 * Return 0, or -1 if w or h is not a power of two. */
int gdl_texfmt_unswizzle(const void *swizzled, void *linear, int w, int h, int pitch,
                         int bytes_per_texel);
int gdl_texfmt_swizzle(const void *linear, void *swizzled, int w, int h, int pitch,
                       int bytes_per_texel);

/* XGraphics XGSwizzleRect (_XGSwizzleRect@32), which the game calls
 * directly from sXlatTexture with Pitch 0 and NULL pRect and pPoint.
 * Copies a rectangle of a linear image into a swizzled Width x Height
 * image (powers of two) of BytesPerPixel texels.
 *   pSource: the linear image; Pitch its bytes per row, 0 meaning tightly
 *            packed rows of the rectangle's width.
 *   pRect:   a RECT (LONG left, top, right, bottom) in the source; NULL is
 *            the whole Width x Height image at (0, 0).
 *   pPoint:  a POINT (LONG x, y), where the rectangle lands in the
 *            destination; NULL is (0, 0).
 * Texels outside the destination are skipped. Does nothing for a size
 * that is not a power of two. */
void __stdcall XGSwizzleRect(const void *pSource, uint32_t Pitch, const void *pRect,
                             void *pDest, uint32_t Width, uint32_t Height,
                             const void *pPoint, uint32_t BytesPerPixel);

/* 64-bit FNV-1a over raw bytes, for texture keys built from the Xbox bytes
 * before any unswizzle or decode (docs/lessons, texture dumps and packs).
 * Start with GDL_TEXFMT_FNV64_INIT and chain calls to hash several buffers
 * (pixels, then palette). */
#define GDL_TEXFMT_FNV64_INIT 0xCBF29CE484222325ull
uint64_t gdl_texfmt_hash64(uint64_t h, const void *data, size_t n);

#ifdef __cplusplus
}
#endif

#endif /* GDL_XDK_D3D8_FORMATS_H */

# Xbox texture formats

The D3D8 layer (`src/platform/xdk/gfx/`) gets texture bytes in the Xbox's
own layout and hands the GPU RGBA8. The conversion lives in a small pure-C
library, `gdl_xdk_texfmt` (`src/platform/xdk/gfx/texfmt/`), declared in
`include/xdk/d3d8_formats.h`. It has no SDL or GL dependency, so tools and
tests can use it on their own.

## Format codes

Xbox `D3DFORMAT` values are not the PC Direct3D ones. On Xbox the value is
the GPU's (NV2A) texture colour-format number, so `D3DFMT_A8R8G8B8` is
`0x06` rather than PC's 21. The table in the header comes from public
descriptions of the NV2A texture format register. The codes the game
itself uses were confirmed in its own code (below).

The codes come in three layouts:

- **Swizzled** (`L8`, `A8R8G8B8`, `P8`, ...): texels in Morton (Z) order.
  The sizes must be powers of two. Non-square images interleave the x and
  y bits, x taking the lower bit of each pair, until the smaller dimension
  runs out of bits; the larger one's remaining bits follow. For example, in
  an 8x2 image texel (4, 0) is at index 8 and (0, 1) at index 2.
- **Linear** (`LIN_*`, `YUY2`, `UYVY`): row-major with a pitch in bytes.
- **Compressed** (`DXT1`, `DXT3`, `DXT5`): S3TC 4x4 blocks in row-major
  block order. Xbox does not swizzle them. `DXT2` and `DXT4` (premultiplied
  alpha) share the codes of `DXT3` and `DXT5`, and they decode the same way.

## Decoding

`gdl_texfmt_decode` writes R, G, B, A bytes in memory order, tightly
packed and top to bottom.

| Format | Stored as | Decoded |
| --- | --- | --- |
| A8R8G8B8, X8R8G8B8 | `0xAARRGGBB` little-endian, so the bytes are B,G,R,A | X variants give A = 255 |
| R5G6B5, X1R5G5B5, A1R5G5B5, A4R4G4B4 | 16-bit little-endian words | channels widened by bit replication (31 becomes 255); 1-bit alpha becomes 0 or 255 |
| L8 | luminance | L,L,L,255 |
| AL8 | one byte used for both luminance and alpha | L,L,L,L |
| A8 | alpha only | 0,0,0,A, the D3D rule for missing colour channels |
| A8L8 | low byte L, high byte A | L,L,L,A |
| L16 | 16-bit luminance | the high byte, L,L,L,255 |
| P8 | 8-bit index into a 256-entry `D3DCOLOR` palette | palette entry |
| A8B8G8R8, B8G8R8A8, R8G8B8A8 | 32-bit, named high bits first | |
| DXT1 | 8-byte blocks; `c0 <= c1` selects 3 colours plus transparent black | |
| DXT3 | 64 bits of 4-bit alpha, then a DXT1-style colour block, always 4 colours | |
| DXT5 | two alpha endpoints and 3-bit indices (8 levels if `a0 > a1`, else 6 plus 0 and 255), then colour | |
| YUY2, UYVY | 4:2:2, two texels per 32-bit word | BT.601 studio range to full-range RGB |

The library lists the depth formats and `R6G5B5`, `G8B8` and `R8B8`
(bump-map formats), with their sizes, but does not decode them:
`gdl_texfmt_decode` returns -1 for them. The game doesn't use them as
textures.

## Mip-level sizes

`gdl_texfmt_level_size(fmt, w, h)` gives the bytes of one level as the
Xbox stores it. Sizes below 1 count as 1, since each mip level halves its
dimensions down to 1.

- Uncompressed formats take `w * h * bpp / 8`. A swizzled 1x1 P8 level is 1 byte.
- DXT rounds up to whole 4x4 blocks: `ceil(w/4) * ceil(h/4)` blocks of 8
  bytes (DXT1) or 16 bytes (DXT3/5). So the 2x2 and 1x1 levels each still
  take one full block, and a 5x3 DXT1 level takes two blocks (16 bytes).
- YUY2 and UYVY round the width up to even.
- A linear texture created with a padded pitch takes `pitch * h`. The
  caller passes that pitch to `gdl_texfmt_decode`.

## XGSwizzleRect

The game calls XGraphics `XGSwizzleRect` itself, from `sXlatTexture`, to fill
the textures it creates, so the library also defines it (stdcall, 32 argument
bytes). It copies a rectangle of a linear image into a swizzled one; a NULL
rect means the whole image and a NULL point means (0, 0), which is how the
game calls it.

## Texture keys

`gdl_texfmt_hash64` is 64-bit FNV-1a over the raw Xbox bytes, taken before
any unswizzle or decode. A key built from it stays the same across decoder
fixes (docs/lessons, texture dumps and packs). Chain the hash for P8 to
cover the palette as well.

## What the game uses

These were observed in the player's own `default.xbe`, at the call sites
of the D3D library functions named in `decomp/config/xbox/symbols.txt`.
Only the names are recorded here:

| Caller | Call | Formats |
| --- | --- | --- |
| `sXlatTexture` | `D3DXCreateTexture` (1 level, usage 0, pool 0) | P8 (for 4- and 8-bit source images of at least 8x8), A1R5G5B5 (16-bit source), A8R8G8B8 (everything else) |
| `sXlatPalette` | `D3DDevice_CreatePalette` | 256 entries, or 32 for source palettes of up to 32 colours |
| `CWMVPlayer::OpenFile`, `PlayVQMovie` | `D3DDevice_CreateTexture` | YUY2 |

So at runtime the game only creates swizzled P8, A1R5G5B5 and A8R8G8B8
textures, plus linear YUY2 for movies. Nothing it loads uses DXT. The
disc's `TEXTURES.PS2` files keep the console-neutral source images (linear
indexed pixels with RGBA palettes whose alpha is in the PS2 range, 0x80 for
opaque). `sXlatTexture` and `sXlatPalette` turn them into the D3D formats
above at load time. This library still decodes the other formats, for
the render targets and for anything the D3D layer reads back.

A 32-entry palette (`D3DPALETTE_32`, size code 3) still has to reach
`gdl_texfmt_decode` as 256 entries. The D3D layer pads it, for example
with zeroes; indices past 31 never occur in a texture built for it.

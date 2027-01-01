# gfx: Xbox Direct3D 8 on OpenGL 3.3 core

`src/platform/xdk/gfx` and `src/platform/gl` provide the D3D8 and D3DX8 functions
the game calls ([platform-api.md](platform-api.md), gfx table), drawn with OpenGL.
`include/xdk/d3d8.h` declares them. Texture formats are in
[texture-formats.md](texture-formats.md).

It is written from API names, public D3D8 and OpenGL documentation, and what the
retail XBE does. No XDK headers, samples or emulator code.

## How it works

### Device and frames

- `Direct3D_CreateDevice` makes a back buffer (an FBO). Every draw and clear goes
  there.
- `D3DDevice_Swap` ends the frame. The back buffer is copied to the window,
  letterboxed, then the sound, timers and clock advance. One Xbox Swap is one port
  frame.

### State

Render and texture state live in the same global arrays the game's own code writes
(below). At each draw, the state that changes the shader is packed into a
`GdlShaderKey`, and a table maps each key to a generated GLSL program. Other state
goes through a cache that skips repeated GL calls.

### Draws

Vertices are read from the game's memory at draw time and streamed into ring
buffers (`gl_d3d.c`). Quads become indexed triangles, and polygons become fans.

**Batching.** The game makes about 4,800 small draws a frame, and most use the same
state as the one before. Draws in a row with the same state become one.

- A batch is drawn when the state changes, and before anything that changes or
  reads what it uses (`gdl_glb_flush`).
- Draws that differ only in stage 0's texture share a batch too: up to 8 textures
  in up to 16 runs. The vertex shader finds its run from `gl_VertexID`.
- It halved the time of a replay on the Switch, and the pictures are identical.
- `GDL_GFX_BATCH=0` turns it off. `GDL_GFX_BATCH_TEX=0` turns off only the sharing
  between textures.

Programmable shaders are refused with a warning. The game doesn't use them.

### Textures

Textures, surfaces, palettes and buffers start with the Xbox's own header, and the
port's fields come after it. Lock gives the game memory in the Xbox layout. The
texture is decoded and uploaded at its next draw. A paletted texture is uploaded
again when its palette changes.

### Overlay and movies

While `EnableOverlay` is on, `UpdateOverlay`'s picture is shown in place of the back
buffer, in 4:3. The port's movie player draws through it ([movies.md](movies.md)).

`WmvCreateDecoder` fails on purpose. On the boot path that makes the game's own
player skip every movie.

## Findings from the retail XBE

### Game code writes D3D globals directly (the open risk)

The XDK's inline `SetRenderState` and `SetTextureStageState` write these arrays from
game code:

| Global | Address | Size |
| --- | --- | --- |
| `D3D__DirtyFlags` | 0xD0190 | |
| `D3D__TextureState` | 0xD0198 | 4 stages of 32 DWORDs |
| `D3D__RenderState` | 0xD0398 | 146 DWORDs |

Written by `g3ddx8hal::Enable/DisableRenderState`, `InitializeDisplay`, `main`,
`pbBlitSetupDrawRegs`, `_pbBlitSetDrawRegs`, `sSetGFXEnv`, `setPrimInfo`,
`_SetMultiPassTextureParams` and `sDrawGeom`.

The port defines them as real arrays and reads them at draw time. Game code never
touches `g_pDevice` or the push buffer, so nothing else is needed.

### SetRenderState_Simple

`@D3DDevice_SetRenderState_Simple@8` takes a push-buffer header in ECX and the value
in EDX. The header is `(1 << 18) | method`, where the method is an NV2A register
offset. The caller then stores the value in `D3D__RenderState` itself.

| Method | Index | State |
| --- | --- | --- |
| 0x300 | 60 | alpha test enable |
| 0x304 | 59 | blend enable |
| 0x33C | 58 | alpha func |
| 0x340 | 61 | alpha ref |
| 0x344 | 62 | source blend |
| 0x348 | 63 | destination blend |
| 0x354 | 57 | depth func |
| 0x35C | 64 | depth write |

The others in `d3d_state.c` follow the public NV097 method names and are
unconfirmed.

Values are GL enums: compares 0x200-0x207, blend factors 0x300-0x308,
cull/front faces 0x900/0x901, stencil ops 0x1E00..., shade mode 0x1D01.

### Render-state and texture-state indices

- **Render states 57-64** are observed directly (above). 92 is lighting. The
  device's start-up table (`g_InitialRenderStates`) fixes 57-116 by its defaults.
- **From 117 on** (fill mode, cull mode, texture factor) the numbers are inferred
  from that table: fill at 120-121, front face at 127, cull at 128, texture factor
  at 129. The game reaches them only through their own functions, so the numbers
  don't affect it.
- **Texture stages:** 0-1 address, 3-5 filters, 12, 14 and 15 colour, 16, 18 and 19
  alpha, 28 TEXCOORDINDEX.
- **Texture ops** match the public D3D8 numbers up to 12. From 13 the Xbox has
  BLENDCURRENTALPHA, BLENDTEXTUREALPHA, BLENDFACTORALPHA and BLENDTEXTUREALPHAPM.
  Levels use 0xE, and only BLENDTEXTUREALPHA draws them right.

### Calls the symbol map doesn't name

The port also provides these, which are reached from unnamed code:

| Address | Called from | What it is |
| --- | --- | --- |
| 0xC47E0 | InitializeDisplay | `return 1` with one argument: `Direct3DCreate8`, folded with `D3DBaseTexture_GetLevelCount` in the symbol map |
| 0xC3A20 | HAL init at 0x11230 (unnamed) | `D3DDevice_CreateVertexBuffer(0x1FFB80, 8, 0x242, 1, &vb)` |
| 0xC4540 | same | `D3DDevice_SetVertexShader(0x242)` (XYZ, DIFFUSE, TEX2: 32 bytes) |
| 0xC28D0 | main | `D3DDevice_GetViewport` (copies 6 DWORDs) |
| 0xC28F0 | CWMVPlayer::Initialize | `D3DDevice_AddRef` |
| 0xC2910 | PlayVQMovie | `D3DDevice_BlockUntilVerticalBlank` |
| 0xC2790 | CWMVPlayer::OpenFile, PlayVQMovie | `D3DDevice_CreateTexture(w, h, 1, 0, YUY2, 0, &tex)` |
| 0xC39F0 | sXlatPalette, sXlatTexture | `D3DPalette_Lock(palette, &colors, flags)` |
| 0xD31E4 | sXlatTexture | `XGSwizzleRect` (texfmt module) |

The game draws only through `D3DDevice_DrawVertices` (count of vertices,
not primitives) from a single dynamic vertex buffer; it uses no index
buffers. Primitive types seen in `g3ddx8hal::BeginPrimitive`: 1 points,
2 lines, 5 triangle list, 6 strip, 7 fan, 8 quad list, 9 quad strip.

### Struct layouts

- `D3DResource`: Common, Data, Lock (12 bytes). Common's low 16 bits are
  the reference count and bits 16-18 the type; `D3DResource_Release`
  frees a surface's parent texture first (type 5).
- `D3DPRESENT_PARAMETERS` is 17 DWORDs; InitializeDisplay fills 640x480,
  A8R8G8B8, 1 back buffer, swap effect 1, auto depth D24S8 (0x2A).
- `D3DVIEWPORT8` is 6 DWORDs; `D3DLOCKED_RECT` is Pitch, pBits. The WMV
  player copies `height * Pitch` bytes into a locked YUY2 texture, so Pitch
  must be the tight row size of a linear format (what texfmt returns).
- `D3DLIGHT8` is the public 104-byte layout (SetLightState builds one on
  the stack).
- Not checked yet: whether any game code reads `Format`/`Size` of a
  texture header, or the device object's fields (`g3ddx8hal` keeps its own
  copies of what it needs).

## Open items

- **Pretransformed z.** The shader divides `XYZRHW` z by 2^24-1, on the assumption
  that the Xbox's screen space uses the depth buffer's range. `GDL_D3D_RHW_ZSCALE`
  overrides it. Not confirmed in xemu yet.
- **Not emulated:** fill mode, polygon offset, texture transforms and texgen, bump
  mapping, point sprites, other render targets, and programmable shaders.
- `BlockUntilVerticalBlank` does nothing. Swap paces the game.

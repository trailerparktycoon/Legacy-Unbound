# gfx: Xbox Direct3D 8 on OpenGL 3.3 core

`src/platform/xdk/gfx` (with `src/platform/gl`) implements the D3D8 and
D3DX8 functions the game calls ([platform-api.md](platform-api.md), gfx
table) on a GL 3.3 core context, and `include/xdk/d3d8.h` declares them.
Texture formats and decoders come from the texfmt module
(`include/xdk/d3d8_formats.h`).

Everything here was written from the API names, the decorated names, public
D3D8 and OpenGL documentation and observation of the retail XBE (call sites
and the globals game code touches, read with capstone). No XDK headers,
samples or emulator code. The findings below came from the player's
`default.xbe` and `shell3D.pdb` and name addresses, not bytes.

## How it works

- **Device.** `Direct3D_CreateDevice` keeps the present parameters and
  creates a back buffer FBO (RGBA8 colour texture, D24S8 renderbuffer) at
  the back buffer size. Every draw and clear goes there.
- **Present.** `D3DDevice_Swap` calls `gdl_d3d_swap_hook`, which is
  `gdl_platform_end_frame`: the frame end calls `gdl_gl_begin_frame`
  (src/platform/gl/gl.c), which blits the FBO to the window letterboxed,
  then swaps, advances audio, timers and the clock. So one Xbox Swap is one
  port frame, and src/platform/sdl is unchanged. Without a device the frame
  end clears as before.
- **State.** Render and texture-stage state live in `D3D__RenderState`,
  `D3D__TextureState` and `D3D__DirtyFlags`, the same globals the game's
  inline D3D code writes (below). At each draw the state that changes the
  program (FVF, lighting and lights, material sources, fog, alpha test,
  texture-stage ops and arguments, which stages sample a texture) is packed
  into a `GdlShaderKey`; a hash table maps keys to generated GLSL programs.
  Blend, depth, cull, stencil and colour mask are GL state behind a cache
  that skips redundant calls; samplers are cached per texture.
- **Draws.** Vertices are read from the game's host memory at draw time
  and streamed into ring buffers (`gl_d3d.c`: a vertex and an index ring,
  each orphaned when it wraps; uniforms are only sent when they change).
  The game draws a few vertices at a time, about 4,800 draws a frame, and
  69% of them are in the same state as the draw before, so consecutive
  non-indexed triangle draws in identical state (shader key, uniforms,
  render and texture state, textures, palettes) are gathered into one
  indexed triangle list. The batch is drawn when the state changes, and
  before anything that changes or reads what it uses (`gdl_glb_flush`:
  clear, viewport, present, read-back, texture and palette locks, a
  resource's release). Both 3,000-frame replays stay pixel-identical. On
  the owner's Switch it halved the pad replay (392 s to 192 s uncapped),
  and on the PC it went from 31.8 s to 18.1 s. `GDL_GFX_BATCH=0` turns
  batching off. About half of what still broke a batch was stage 0's
  texture (or palette) alone, so a batch now also takes draws that differ
  only there: up to 8 textures, each on its own unit (slot 0 on unit 0,
  the others after the four stages'), in up to 16 runs of draws. Its key
  has `tex0_slots` set; the vertex shader finds its run from
  `gl_VertexID` against the runs' first vertices, and the fragment shader
  samples that slot's texture with `textureGrad` (derivatives taken
  before the branch). A texture already in the batch under another
  palette ends it, since a texture has one upload at a time. On A1 with
  `GDL_INTERPOLATE` it took the GL submits from about 430 a frame to 230,
  pictures unchanged; `GDL_GFX_BATCH_TEX=0` turns it off. Quad lists and quad strips become indexed
  triangles (`gdl_prim_expand`), polygons become fans. Pretransformed
  (`XYZRHW`) vertices are mapped from pixels to clip space in the shader.
  The common Xbox set is there: DrawVertices, DrawIndexedVertices,
  DrawVerticesUP, DrawIndexedVerticesUP, SetIndices, SetVertexShader with
  FVF codes (programmable shaders are refused with a warning).
- **Textures.** Textures, surfaces, palettes and buffers keep the Xbox
  resource header first (`D3DResource`, `D3DPixelContainer`, `D3DSurface`,
  with `GDL_XDK_SIZE` checks) and host fields after it. Lock hands out host
  memory in the Xbox layout (swizzled, linear, DXT or P8, as the game
  writes it); a locked texture is marked dirty and decoded with
  `gdl_texfmt_decode` and uploaded on its next draw. P8 textures re-upload
  when their palette changes.
- **Overlay and movies.** `UpdateOverlay`, while `EnableOverlay` is on,
  copies the surface's texels (level 0 of its texture, through
  `gdl_texfmt_decode`) into a GL texture of the overlay's own, and every
  frame end then shows that in place of the back buffer: the destination
  rectangle in the game's 640x480 is the 4:3 picture, pillarboxed in a
  wider window. `EnableOverlay(FALSE)`, or freeing the texture, turns it
  off. The 64-bit builds' movie player draws through it
  ([movies.md](movies.md)). `WmvCreateDecoder` fails with `E_FAIL`:
  `CWMVPlayer::OpenFile` calls it as `(path, 0, 1, 0, &decoder)` and
  returns at once on a negative result, before touching the decoder, so
  the boot path's x86 player skips every movie. VQ movies use ordinary
  textures.

## Findings from the retail XBE

### Game code writes D3D globals directly (the open risk)

Yes. The XDK headers' inline `SetRenderState` and `SetTextureStageState`
write the D3D shadow arrays from game code. From the PDB publics:
`D3D__DirtyFlags` is at 0xD0190, `D3D__TextureState` at 0xD0198 (4 stages
of 32 DWORDs), `D3D__RenderState` at 0xD0398 (146 DWORDs), next to
`g_pDevice` (0xD0170) and `g_pPushBuffer` (0xD0174). Writers:
`g3ddx8hal::Enable/DisableRenderState`, `InitializeDisplay`, `main`,
`pbBlitSetupDrawRegs`, `_pbBlitSetDrawRegs`, `sSetGFXEnv`, `setPrimInfo`,
`_SetMultiPassTextureParams`, `sDrawGeom`. Game code never reads or writes
`g_pDevice` or the push buffer, so no fault handler is needed: the port
defines the three globals as real arrays and reads them at draw time. The
game's own code (once built) must reach them under these names, so the
decomp should declare them as `extern DWORD D3D__RenderState[]` etc. (see
handoff.md).

### SetRenderState_Simple

`@D3DDevice_SetRenderState_Simple@8` takes a push-buffer header in ECX and
the value in EDX: `(1 << 18) | method`, where the method is an NV2A Kelvin
register offset. The inline caller then stores the value in
`D3D__RenderState` itself. Observed pairs (method -> shadow index):
0x300 -> 60 alpha test enable, 0x304 -> 59 blend enable, 0x33C -> 58
alpha func, 0x340 -> 61 alpha ref, 0x344 -> 62 src blend, 0x348 -> 63 dest
blend, 0x354 -> 57 depth func, 0x35C -> 64 depth write. The port maps the
method to the index (the others in `d3d_state.c` follow the public NV097
method names and are unconfirmed).

Values are GL enums: compares 0x200-0x207, blend factors 0x300-0x308,
cull/front faces 0x900/0x901, stencil ops 0x1E00..., shade mode 0x1D01.

### Render-state and texture-state indices

- 57-64 are observed directly (above), 92 is lighting (written with dirty
  flag 0x1200). The device's start-up table (`g_InitialRenderStates`)
  begins at index 57 and its defaults fix 57-116: ZFUNC LEQUAL, ALPHAFUNC
  ALWAYS, ..., BLENDOP 0x8006, SWATHWIDTH 4, FOGEND/FOGDENSITY 1.0,
  LIGHTING 1, LOCALVIEWER 1, COLORVERTEX 1, material sources 2,1,0,0,
  POINTSIZE 1.0, POINTSIZE_MAX 64.0, SWAPFILTER unset.
- Complex states (117 on: fill mode, cull mode, texture factor, ...) are
  inferred from that table (fill 0x1B02 at 120-121, front face 0x900 and
  cull 0x901 at 127-128, texture factor 0xFFFFFFFF at 129) and only reached
  through their own functions, so the exact numbers don't affect the game.
- Texture stages: InitializeDisplay writes indices 0-1 (address 1 = wrap),
  3-5 (filters 2 = linear), 12/14/15 (color op 4 = modulate, texture,
  diffuse) and 16/18/19 for alpha, and stage 1 ops 12 and 16 = 1 (disable);
  `_SetMultiPassTextureParams` uses ops 5 and 0xE. TEXCOORDINDEX is 28.
- Texture ops match the public D3D8 numbering up to 12 (1-5 confirmed by
  the writes); from 13 the Xbox has BLENDCURRENTALPHA, BLENDTEXTUREALPHA,
  BLENDFACTORALPHA, BLENDTEXTUREALPHAPM. Found in the boot path: the
  levels draw stage 1 with op 0xE, CURRENT and TFACTOR (0), which is the
  whole world as BLENDTEXTUREALPHA and black as BLENDFACTORALPHA.

### Calls the symbol map doesn't name

The platform-api counts miss these D3D calls, reached from unnamed code or
folded symbols; the port implements them:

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

- Pretransformed z: the shader divides `XYZRHW` z by the depth buffer's
  integer range (2^24-1 for D24S8), on the assumption that the Xbox screen
  space uses it. `GDL_D3D_RHW_ZSCALE` overrides it. Confirm in xemu.
- Not yet emulated: fill mode, polygon offset (ZBIAS), texture transforms
  and texgen, bump mapping, point sprites, the overlay, render targets
  other than the back buffer, programmable vertex and pixel shaders.
- Swap paces through the platform frame end; `BlockUntilVerticalBlank` is
  a no-op.

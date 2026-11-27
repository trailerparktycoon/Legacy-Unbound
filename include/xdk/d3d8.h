/* Xbox Direct3D 8 and D3DX8 as the game calls them, on OpenGL 3.3 core
 * (src/platform/xdk/gfx, docs/gfx.md).
 *
 * Written clean-room. Function names and argument sizes come from the
 * decorated names in docs/platform-api.md; struct layouts, enum values and
 * render-state indices come from observing the retail XBE's game code (the
 * call sites and the globals it writes, see docs/gfx.md), from the public
 * Direct3D 8 documentation, and from the public OpenGL enum values the Xbox
 * uses for compare, blend and stencil states. Each group says which.
 *
 * Xbox D3D8 is flat functions, not COM: `D3DDevice_Clear(...)` is a plain
 * stdcall function (one fastcall: D3DDevice_SetRenderState_Simple).
 */
#ifndef GDL_XDK_D3D8_H
#define GDL_XDK_D3D8_H

#include "xdk/xdk_types.h"

#ifdef GDL_HAVE_TEXFMT
#include "xdk/d3d8_formats.h" /* D3DFORMAT and the texture decoders (texfmt lane) */
#else
/* Until the texfmt module lands: the format type and its three functions.
 * gfx carries a stub decoder for A8R8G8B8 (src/platform/xdk/gfx/texfmt_stub.c). */
typedef DWORD D3DFORMAT;
int gdl_texfmt_info(uint32_t fmt, int *bits_per_pixel, int *swizzled, int *compressed, int *paletted);
uint32_t gdl_texfmt_level_size(uint32_t fmt, int w, int h);
int gdl_texfmt_decode(uint32_t fmt, const void *src, int w, int h, int pitch,
                      const uint32_t *palette_argb, uint32_t *rgba_out);
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Basic types ---- */

#ifndef GDL_D3DVECTOR_DEFINED /* shared with xdk/dsound.h */
#define GDL_D3DVECTOR_DEFINED
typedef struct _D3DVECTOR {
    FLOAT x, y, z;
} D3DVECTOR;
#endif

typedef DWORD D3DCOLOR;

typedef struct _D3DCOLORVALUE {
    FLOAT r, g, b, a;
} D3DCOLORVALUE;

/* Row-major, row vectors (v' = v * M), as in public D3D8. */
typedef struct _D3DMATRIX {
    FLOAT m[4][4];
} D3DMATRIX;

typedef struct _D3DRECT {
    LONG x1, y1, x2, y2;
} D3DRECT;

/* Six DWORDs: InitializeDisplay fills X=Y=0, the size, MinZ 0, MaxZ 1.0. */
typedef struct _D3DVIEWPORT8 {
    DWORD X, Y, Width, Height;
    FLOAT MinZ, MaxZ;
} D3DVIEWPORT8;

typedef struct _D3DLIGHT8 {
    DWORD Type; /* D3DLIGHTTYPE */
    D3DCOLORVALUE Diffuse, Specular, Ambient;
    D3DVECTOR Position, Direction;
    FLOAT Range, Falloff, Attenuation0, Attenuation1, Attenuation2, Theta, Phi;
} D3DLIGHT8;

typedef struct _D3DMATERIAL8 {
    D3DCOLORVALUE Diffuse, Ambient, Specular, Emissive;
    FLOAT Power;
} D3DMATERIAL8;

typedef struct _D3DLOCKED_RECT {
    INT Pitch;
    void *pBits;
} D3DLOCKED_RECT;

typedef struct _D3DSURFACE_DESC {
    D3DFORMAT Format;
    DWORD Type, Usage;
    UINT Size;
    DWORD MultiSampleType;
    UINT Width, Height;
} D3DSURFACE_DESC;

/* 17 DWORDs (68 bytes): InitializeDisplay zeroes 0x11 DWORDs, then sets
 * 640, 480, A8R8G8B8, 1 back buffer, swap effect 1, auto depth 1, depth
 * format 0x2A and, on PAL60, refresh 60. */
typedef struct _D3DPRESENT_PARAMETERS {
    UINT BackBufferWidth;
    UINT BackBufferHeight;
    D3DFORMAT BackBufferFormat;
    UINT BackBufferCount;
    DWORD MultiSampleType;
    DWORD SwapEffect;
    HANDLE hDeviceWindow;
    BOOL Windowed;
    BOOL EnableAutoDepthStencil;
    D3DFORMAT AutoDepthStencilFormat;
    DWORD Flags;
    UINT FullScreen_RefreshRateInHz;
    UINT FullScreen_PresentationInterval;
    void *BufferSurfaces[3];
    void *DepthStencilSurface;
} D3DPRESENT_PARAMETERS;

/* ---- Resources ----
 * The header layouts the XDK code works on, as seen from D3DResource_Release
 * and the game's own D3D code: Common holds the reference count in its low
 * 16 bits and the resource type in bits 16-18. The port's objects carry the
 * same header first and host fields after it (not visible to the game). */
#define D3DCOMMON_REFCOUNT_MASK 0x0000FFFFu
#define D3DCOMMON_TYPE_MASK 0x00070000u
#define D3DCOMMON_TYPE_VERTEXBUFFER 0x00000000u
#define D3DCOMMON_TYPE_INDEXBUFFER 0x00010000u
#define D3DCOMMON_TYPE_PUSHBUFFER 0x00020000u
#define D3DCOMMON_TYPE_PALETTE 0x00030000u
#define D3DCOMMON_TYPE_TEXTURE 0x00040000u
#define D3DCOMMON_TYPE_SURFACE 0x00050000u /* Release frees Parent first */
#define D3DCOMMON_TYPE_FIXUP 0x00060000u

typedef struct D3DResource {
    DWORD Common;
    DWORD Data;
    DWORD Lock;
} D3DResource;

typedef struct D3DPixelContainer {
    D3DResource r;
    DWORD Format; /* packed: format code in bits 8-15, levels in 16-19, log2 sizes above */
    DWORD Size;   /* linear formats: width-1, height-1, pitch/64-1 */
} D3DPixelContainer;

typedef D3DPixelContainer D3DBaseTexture;
typedef D3DPixelContainer D3DTexture;
typedef D3DPixelContainer D3DCubeTexture;
typedef D3DPixelContainer D3DVolumeTexture;

typedef struct D3DSurface {
    D3DPixelContainer c;
    D3DBaseTexture *Parent;
} D3DSurface;

typedef D3DResource D3DVertexBuffer;
typedef D3DResource D3DIndexBuffer;
typedef D3DResource D3DPalette;

GDL_XDK_SIZE(D3DResource, 12);
GDL_XDK_SIZE(D3DPixelContainer, 20);
GDL_XDK_SIZE(D3DSurface, 24);
GDL_XDK_SIZE(D3DVIEWPORT8, 24);
GDL_XDK_SIZE(D3DLIGHT8, 104);
GDL_XDK_SIZE(D3DPRESENT_PARAMETERS, 68);
GDL_XDK_SIZE(D3DLOCKED_RECT, 8);

typedef struct D3DDevice D3DDevice; /* opaque to the game */
typedef struct Direct3D Direct3D;
typedef D3DDevice IDirect3DDevice8, *LPDIRECT3DDEVICE8;
typedef D3DTexture IDirect3DTexture8, *LPDIRECT3DTEXTURE8;
typedef D3DSurface IDirect3DSurface8, *LPDIRECT3DSURFACE8;
typedef D3DVertexBuffer IDirect3DVertexBuffer8, *LPDIRECT3DVERTEXBUFFER8;
typedef D3DIndexBuffer IDirect3DIndexBuffer8, *LPDIRECT3DINDEXBUFFER8;
typedef D3DPalette IDirect3DPalette8, *LPDIRECT3DPALETTE8;

/* ---- Enums ---- */

/* Observed: BeginPrimitive's counts per type (points 1, lines 2, triangle
 * list 5, strip 6, fan 7, quads 8, quad strip 9). */
typedef enum _D3DPRIMITIVETYPE {
    D3DPT_POINTLIST = 1,
    D3DPT_LINELIST = 2,
    D3DPT_LINELOOP = 3,
    D3DPT_LINESTRIP = 4,
    D3DPT_TRIANGLELIST = 5,
    D3DPT_TRIANGLESTRIP = 6,
    D3DPT_TRIANGLEFAN = 7,
    D3DPT_QUADLIST = 8,
    D3DPT_QUADSTRIP = 9,
    D3DPT_POLYGON = 10
} D3DPRIMITIVETYPE;

/* Observed: SetTransform(0 / 1 / 6) for view, projection, world. */
typedef enum _D3DTRANSFORMSTATETYPE {
    D3DTS_VIEW = 0,
    D3DTS_PROJECTION = 1,
    D3DTS_TEXTURE0 = 2,
    D3DTS_TEXTURE1 = 3,
    D3DTS_TEXTURE2 = 4,
    D3DTS_TEXTURE3 = 5,
    D3DTS_WORLD = 6,
    D3DTS_WORLD1 = 7,
    D3DTS_WORLD2 = 8,
    D3DTS_WORLD3 = 9,
    D3DTS_MAX = 10
} D3DTRANSFORMSTATETYPE;

#define D3DLIGHT_POINT 1
#define D3DLIGHT_SPOT 2
#define D3DLIGHT_DIRECTIONAL 3

/* Observed: Clear(0, NULL, 0xF3, ...) clears everything. */
#define D3DCLEAR_ZBUFFER 0x01u
#define D3DCLEAR_STENCIL 0x02u
#define D3DCLEAR_TARGET_R 0x10u
#define D3DCLEAR_TARGET_G 0x20u
#define D3DCLEAR_TARGET_B 0x40u
#define D3DCLEAR_TARGET_A 0x80u
#define D3DCLEAR_TARGET 0xF0u

/* GL face values (observed: CullMode(0x900); default 0x901). */
#define D3DCULL_NONE 0
#define D3DCULL_CW 0x900
#define D3DCULL_CCW 0x901

#define D3DZB_FALSE 0
#define D3DZB_TRUE 1
#define D3DZB_USEW 2

/* Compare and blend values are the OpenGL enums on Xbox (observed:
 * ZFUNC 0x203, ALPHAFUNC 0x206, SRCBLEND 0x302, DESTBLEND 0x303). */
#define D3DCMP_NEVER 0x200
#define D3DCMP_LESS 0x201
#define D3DCMP_EQUAL 0x202
#define D3DCMP_LESSEQUAL 0x203
#define D3DCMP_GREATER 0x204
#define D3DCMP_NOTEQUAL 0x205
#define D3DCMP_GREATEREQUAL 0x206
#define D3DCMP_ALWAYS 0x207
#define D3DBLEND_ZERO 0
#define D3DBLEND_ONE 1
#define D3DBLEND_SRCCOLOR 0x300
#define D3DBLEND_INVSRCCOLOR 0x301
#define D3DBLEND_SRCALPHA 0x302
#define D3DBLEND_INVSRCALPHA 0x303
#define D3DBLEND_DESTALPHA 0x304
#define D3DBLEND_INVDESTALPHA 0x305
#define D3DBLEND_DESTCOLOR 0x306
#define D3DBLEND_INVDESTCOLOR 0x307
#define D3DBLEND_SRCALPHASAT 0x308

/* Flexible vertex format bits (public D3D8 values; observed: the HAL's
 * FVF 0x242 has a 32-byte stride with diffuse at 12 and two UV sets at 16
 * and 24). */
#define D3DFVF_POSITION_MASK 0x00E
#define D3DFVF_XYZ 0x002
#define D3DFVF_XYZRHW 0x004
#define D3DFVF_XYZB1 0x006
#define D3DFVF_XYZB2 0x008
#define D3DFVF_XYZB3 0x00A
#define D3DFVF_XYZB4 0x00C
#define D3DFVF_NORMAL 0x010
#define D3DFVF_PSIZE 0x020
#define D3DFVF_DIFFUSE 0x040
#define D3DFVF_SPECULAR 0x080
#define D3DFVF_TEXCOUNT_MASK 0xF00
#define D3DFVF_TEXCOUNT_SHIFT 8
#define D3DFVF_TEX0 0x000
#define D3DFVF_TEX1 0x100
#define D3DFVF_TEX2 0x200
#define D3DFVF_TEX3 0x300
#define D3DFVF_TEX4 0x400
#define D3DFVF_TEXTUREFORMAT1 3
#define D3DFVF_TEXTUREFORMAT2 0
#define D3DFVF_TEXTUREFORMAT3 1
#define D3DFVF_TEXTUREFORMAT4 2
#define D3DFVF_TEXCOORDSIZE(set, fmt) ((DWORD)(fmt) << ((set) * 2 + 16))

/* ---- Render states ----
 * Indices into D3D__RenderState, the shadow the Xbox's inline
 * SetRenderState writes. Observed (docs/gfx.md): the game writes indices
 * 57-64 right after calling SetRenderState_Simple with the matching
 * push-buffer method, and 92 (lighting) with a dirty flag; the default
 * table the device starts from fixes the rest of the 57-116 block. The
 * complex-state indices (117 on) are inferred from that table and the game
 * never writes them directly: it calls their functions. */
typedef enum _D3DRENDERSTATETYPE {
    D3DRS_PS_FIRST = 0, /* 0-56: pixel-shader states, unused by the game */
    D3DRS_ZFUNC = 57,
    D3DRS_ALPHAFUNC = 58,
    D3DRS_ALPHABLENDENABLE = 59,
    D3DRS_ALPHATESTENABLE = 60,
    D3DRS_ALPHAREF = 61,
    D3DRS_SRCBLEND = 62,
    D3DRS_DESTBLEND = 63,
    D3DRS_ZWRITEENABLE = 64,
    D3DRS_DITHERENABLE = 65,
    D3DRS_SHADEMODE = 66,
    D3DRS_COLORWRITEENABLE = 67,
    D3DRS_STENCILZFAIL = 68,
    D3DRS_STENCILPASS = 69,
    D3DRS_STENCILFUNC = 70,
    D3DRS_STENCILREF = 71,
    D3DRS_STENCILMASK = 72,
    D3DRS_STENCILWRITEMASK = 73,
    D3DRS_BLENDOP = 74,
    D3DRS_BLENDCOLOR = 75,
    D3DRS_SWATHWIDTH = 76,
    D3DRS_POLYGONOFFSETZSLOPESCALE = 77,
    D3DRS_POLYGONOFFSETZOFFSET = 78,
    D3DRS_POINTOFFSETENABLE = 79,
    D3DRS_WIREFRAMEOFFSETENABLE = 80,
    D3DRS_SOLIDOFFSETENABLE = 81,
    D3DRS_FOGENABLE = 82, /* deferred states: shadow plus D3D__DirtyFlags */
    D3DRS_FOGTABLEMODE = 83,
    D3DRS_FOGSTART = 84,
    D3DRS_FOGEND = 85,
    D3DRS_FOGDENSITY = 86,
    D3DRS_RANGEFOGENABLE = 87,
    D3DRS_WRAP0 = 88,
    D3DRS_WRAP1 = 89,
    D3DRS_WRAP2 = 90,
    D3DRS_WRAP3 = 91,
    D3DRS_LIGHTING = 92,
    D3DRS_SPECULARENABLE = 93,
    D3DRS_LOCALVIEWER = 94,
    D3DRS_COLORVERTEX = 95,
    D3DRS_BACKSPECULARMATERIALSOURCE = 96,
    D3DRS_BACKDIFFUSEMATERIALSOURCE = 97,
    D3DRS_BACKAMBIENTMATERIALSOURCE = 98,
    D3DRS_BACKEMISSIVEMATERIALSOURCE = 99,
    D3DRS_SPECULARMATERIALSOURCE = 100,
    D3DRS_DIFFUSEMATERIALSOURCE = 101,
    D3DRS_AMBIENTMATERIALSOURCE = 102,
    D3DRS_EMISSIVEMATERIALSOURCE = 103,
    D3DRS_BACKAMBIENT = 104,
    D3DRS_AMBIENT = 105,
    D3DRS_POINTSIZE = 106,
    D3DRS_POINTSIZE_MIN = 107,
    D3DRS_POINTSPRITEENABLE = 108,
    D3DRS_POINTSCALEENABLE = 109,
    D3DRS_POINTSCALE_A = 110,
    D3DRS_POINTSCALE_B = 111,
    D3DRS_POINTSCALE_C = 112,
    D3DRS_POINTSIZE_MAX = 113,
    D3DRS_PATCHEDGESTYLE = 114,
    D3DRS_PATCHSEGMENTS = 115,
    D3DRS_SWAPFILTER = 116,
    D3DRS_PSTEXTUREMODES = 117, /* complex states: inferred, see docs/gfx.md */
    D3DRS_VERTEXBLEND = 118,
    D3DRS_FOGCOLOR = 119,
    D3DRS_FILLMODE = 120,
    D3DRS_BACKFILLMODE = 121,
    D3DRS_TWOSIDEDLIGHTING = 122,
    D3DRS_NORMALIZENORMALS = 123,
    D3DRS_ZENABLE = 124,
    D3DRS_STENCILENABLE = 125,
    D3DRS_STENCILFAIL = 126,
    D3DRS_FRONTFACE = 127,
    D3DRS_CULLMODE = 128,
    D3DRS_TEXTUREFACTOR = 129,
    D3DRS_ZBIAS = 130,
    D3DRS_MAX = 146 /* D3D__RenderState is 146 DWORDs in the retail image */
} D3DRENDERSTATETYPE;

#define D3DMCS_MATERIAL 0
#define D3DMCS_COLOR1 1
#define D3DMCS_COLOR2 2

#define D3DFOG_NONE 0
#define D3DFOG_EXP 1
#define D3DFOG_EXP2 2
#define D3DFOG_LINEAR 3

/* ---- Texture stage states ----
 * D3D__TextureState is 4 stages of 32 DWORDs. Observed: InitializeDisplay
 * writes stage 0 indices 0-1 (address 1 = wrap), 3-5 (filters 2 = linear),
 * 12/14/15 (color op 4 with texture and diffuse), 16/18/19 (the same for
 * alpha) and stage 1 ops 12 and 16 (1 = disable). */
typedef enum _D3DTEXTURESTAGESTATETYPE {
    D3DTSS_ADDRESSU = 0,
    D3DTSS_ADDRESSV = 1,
    D3DTSS_ADDRESSW = 2,
    D3DTSS_MAGFILTER = 3,
    D3DTSS_MINFILTER = 4,
    D3DTSS_MIPFILTER = 5,
    D3DTSS_MIPMAPLODBIAS = 6,
    D3DTSS_MAXMIPLEVEL = 7,
    D3DTSS_MAXANISOTROPY = 8,
    D3DTSS_COLORKEYOP = 9,
    D3DTSS_COLORSIGN = 10,
    D3DTSS_ALPHAKILL = 11,
    D3DTSS_COLOROP = 12,
    D3DTSS_COLORARG0 = 13,
    D3DTSS_COLORARG1 = 14,
    D3DTSS_COLORARG2 = 15,
    D3DTSS_ALPHAOP = 16,
    D3DTSS_ALPHAARG0 = 17,
    D3DTSS_ALPHAARG1 = 18,
    D3DTSS_ALPHAARG2 = 19,
    D3DTSS_RESULTARG = 20,
    D3DTSS_TEXTURETRANSFORMFLAGS = 21,
    D3DTSS_BUMPENVMAT00 = 22,
    D3DTSS_BUMPENVMAT01 = 23,
    D3DTSS_BUMPENVMAT10 = 24,
    D3DTSS_BUMPENVMAT11 = 25,
    D3DTSS_BUMPENVLSCALE = 26,
    D3DTSS_BUMPENVLOFFSET = 27,
    D3DTSS_TEXCOORDINDEX = 28,
    D3DTSS_BORDERCOLOR = 29,
    D3DTSS_COLORKEYCOLOR = 30,
    D3DTSS_MAX = 32
} D3DTEXTURESTAGESTATETYPE;

/* Texture ops: public D3D8 numbering, which matches what the game writes
 * for 1-5 (docs/gfx.md lists the ones still to confirm). */
#define D3DTOP_DISABLE 1
#define D3DTOP_SELECTARG1 2
#define D3DTOP_SELECTARG2 3
#define D3DTOP_MODULATE 4
#define D3DTOP_MODULATE2X 5
#define D3DTOP_MODULATE4X 6
#define D3DTOP_ADD 7
#define D3DTOP_ADDSIGNED 8
#define D3DTOP_ADDSIGNED2X 9
#define D3DTOP_SUBTRACT 10
#define D3DTOP_ADDSMOOTH 11
/* The Xbox orders the blend ops differently from PC D3D8: current alpha
 * comes right after diffuse. Observed: the levels draw stage 1 with op 14,
 * CURRENT and TFACTOR (0), which is black as BLENDFACTORALPHA and the
 * textured world as BLENDTEXTUREALPHA (docs/boot.md). */
#define D3DTOP_BLENDDIFFUSEALPHA 12
#define D3DTOP_BLENDCURRENTALPHA 13
#define D3DTOP_BLENDTEXTUREALPHA 14
#define D3DTOP_BLENDFACTORALPHA 15
#define D3DTOP_BLENDTEXTUREALPHAPM 16
#define D3DTOP_PREMODULATE 17
#define D3DTOP_MODULATEALPHA_ADDCOLOR 18
#define D3DTOP_MODULATECOLOR_ADDALPHA 19
#define D3DTOP_MODULATEINVALPHA_ADDCOLOR 20
#define D3DTOP_MODULATEINVCOLOR_ADDALPHA 21
#define D3DTOP_BUMPENVMAP 22
#define D3DTOP_BUMPENVMAPLUMINANCE 23
#define D3DTOP_DOTPRODUCT3 24
#define D3DTOP_MULTIPLYADD 25
#define D3DTOP_LERP 26

#define D3DTA_SELECTMASK 0x0F
#define D3DTA_DIFFUSE 0x00
#define D3DTA_CURRENT 0x01
#define D3DTA_TEXTURE 0x02
#define D3DTA_TFACTOR 0x03
#define D3DTA_SPECULAR 0x04
#define D3DTA_TEMP 0x05
#define D3DTA_COMPLEMENT 0x10
#define D3DTA_ALPHAREPLICATE 0x20

#define D3DTEXF_NONE 0
#define D3DTEXF_POINT 1
#define D3DTEXF_LINEAR 2
#define D3DTEXF_ANISOTROPIC 3

#define D3DTADDRESS_WRAP 1
#define D3DTADDRESS_MIRROR 2
#define D3DTADDRESS_CLAMP 3
#define D3DTADDRESS_BORDER 4
#define D3DTADDRESS_CLAMPTOEDGE 5

#define D3DLOCK_READONLY 0x10
#define D3DLOCK_NOOVERWRITE 0x20

#define D3DPALETTE_256 0
#define D3DPALETTE_128 1
#define D3DPALETTE_64 2
#define D3DPALETTE_32 3

#define D3DBACKBUFFER_TYPE_MONO 0
#define D3DDEVTYPE_HAL 1
#define D3DCREATE_HARDWARE_VERTEXPROCESSING 0x40

#define D3DERR_INVALIDCALL ((HRESULT)0x8876086C)
#define D3DERR_NOTFOUND ((HRESULT)0x88760866)

/* ---- Globals the game's inline D3D code writes (observed) ---- */
#if GDL_XDK_STATE_PTRS
/* The 64-bit recompiled build keeps these in the game's own memory, at
 * their original addresses, and points the lane at them there
 * (docs/recomp.md). They start at the lane's own copies. */
extern DWORD *gdl_d3d_render_state;
extern DWORD (*gdl_d3d_texture_state)[D3DTSS_MAX];
extern DWORD *gdl_d3d_dirty_flags;
#define D3D__RenderState gdl_d3d_render_state
#define D3D__TextureState gdl_d3d_texture_state
#define D3D__DirtyFlags (*gdl_d3d_dirty_flags)
#else
extern DWORD D3D__RenderState[D3DRS_MAX];
extern DWORD D3D__TextureState[4][D3DTSS_MAX];
extern DWORD D3D__DirtyFlags;
#endif

/* ---- Functions the game calls (docs/platform-api.md, gfx table) ---- */
HRESULT WINAPI Direct3D_CreateDevice(UINT Adapter, DWORD DeviceType, void *hFocusWindow,
                                     DWORD BehaviorFlags, D3DPRESENT_PARAMETERS *pPresentationParameters,
                                     D3DDevice **ppReturnedDeviceInterface);
void __fastcall D3DDevice_SetRenderState_Simple(DWORD Method, DWORD Value);
HRESULT WINAPI D3DDevice_Clear(DWORD Count, const D3DRECT *pRects, DWORD Flags, D3DCOLOR Color,
                               float Z, DWORD Stencil);
HRESULT WINAPI D3DDevice_SetTransform(DWORD State, const D3DMATRIX *pMatrix);
ULONG WINAPI D3DResource_Release(D3DResource *pThis);
void WINAPI D3DDevice_SetRenderState_CullMode(DWORD Value);
void WINAPI D3DDevice_Swap(DWORD Flags);
void WINAPI D3DDevice_DrawVertices(DWORD PrimitiveType, UINT StartVertex, UINT VertexCount);
void WINAPI D3DDevice_SetRenderState_ZEnable(DWORD Value);
HRESULT WINAPI D3DDevice_SetViewport(const D3DVIEWPORT8 *pViewport);
HRESULT WINAPI D3DTexture_LockRect(D3DTexture *pThis, UINT Level, D3DLOCKED_RECT *pLockedRect,
                                   const RECT *pRect, DWORD Flags);
void WINAPI D3DDevice_EnableOverlay(BOOL Enable);
HRESULT WINAPI D3DDevice_SetPalette(DWORD Stage, D3DPalette *pPalette);
HRESULT WINAPI D3DDevice_SetTexture(DWORD Stage, D3DBaseTexture *pTexture);
void WINAPI D3DDevice_SetTextureState_TexCoordIndex(DWORD Stage, DWORD Value);
DWORD WINAPI D3DBaseTexture_GetLevelCount(D3DBaseTexture *pThis);
HRESULT WINAPI D3DDevice_CreatePalette(DWORD Size, D3DPalette **ppPalette);
HRESULT WINAPI D3DDevice_GetBackBuffer(INT BackBuffer, DWORD Type, D3DSurface **ppBackBuffer);
HRESULT WINAPI D3DDevice_GetDepthStencilSurface(D3DSurface **ppZStencilSurface);
HRESULT WINAPI D3DDevice_LightEnable(DWORD Index, BOOL Enable);
HRESULT WINAPI D3DDevice_SetLight(DWORD Index, const D3DLIGHT8 *pLight);
void WINAPI D3DDevice_SetRenderState_TextureFactor(DWORD Value);
HRESULT WINAPI D3DDevice_SetStreamSource(UINT StreamNumber, D3DVertexBuffer *pStreamData, UINT Stride);
void WINAPI D3DDevice_UpdateOverlay(D3DSurface *pSurface, const RECT *SrcRect, const RECT *DstRect,
                                    BOOL EnableColorKey, D3DCOLOR ColorKey);
HRESULT WINAPI D3DTexture_GetSurfaceLevel(D3DTexture *pThis, UINT Level, D3DSurface **ppSurfaceLevel);
HRESULT WINAPI D3DVertexBuffer_Lock(D3DVertexBuffer *pThis, UINT OffsetToLock, UINT SizeToLock,
                                    BYTE **ppbData, DWORD Flags);
HRESULT WINAPI D3DXCreateTexture(D3DDevice *pDevice, UINT Width, UINT Height, UINT MipLevels, DWORD Usage,
                                 D3DFORMAT Format, DWORD Pool, D3DTexture **ppTexture);

/* Reached from game code the symbol map doesn't name yet (docs/gfx.md). */
Direct3D *WINAPI Direct3DCreate8(UINT SDKVersion);
ULONG WINAPI D3DDevice_AddRef(void);
void WINAPI D3DDevice_GetViewport(D3DVIEWPORT8 *pViewport);
void WINAPI D3DDevice_BlockUntilVerticalBlank(void);
HRESULT WINAPI D3DDevice_CreateTexture(UINT Width, UINT Height, UINT Levels, DWORD Usage, D3DFORMAT Format,
                                       DWORD Pool, D3DTexture **ppTexture);
HRESULT WINAPI D3DDevice_CreateVertexBuffer(UINT Length, DWORD Usage, DWORD FVF, DWORD Pool,
                                            D3DVertexBuffer **ppVertexBuffer);
HRESULT WINAPI D3DDevice_SetVertexShader(DWORD Handle);
HRESULT WINAPI D3DPalette_Lock(D3DPalette *pThis, D3DCOLOR **ppColors, DWORD Flags);

/* The rest of the common Xbox set, for paths not yet observed. */
ULONG WINAPI D3DResource_AddRef(D3DResource *pThis);
HRESULT WINAPI D3DDevice_CreateIndexBuffer(UINT Length, DWORD Usage, D3DFORMAT Format, DWORD Pool,
                                           D3DIndexBuffer **ppIndexBuffer);
HRESULT WINAPI D3DIndexBuffer_Lock(D3DIndexBuffer *pThis, UINT OffsetToLock, UINT SizeToLock,
                                   BYTE **ppbData, DWORD Flags);
HRESULT WINAPI D3DDevice_SetIndices(D3DIndexBuffer *pIndexData, UINT BaseVertexIndex);
void WINAPI D3DDevice_DrawIndexedVertices(DWORD PrimitiveType, UINT VertexCount, const WORD *pIndexData);
void WINAPI D3DDevice_DrawVerticesUP(DWORD PrimitiveType, UINT VertexCount, const void *pVertexStreamZeroData,
                                     UINT VertexStreamZeroStride);
void WINAPI D3DDevice_DrawIndexedVerticesUP(DWORD PrimitiveType, UINT VertexCount, const void *pIndexData,
                                            const void *pVertexStreamZeroData, UINT VertexStreamZeroStride);
HRESULT WINAPI D3DDevice_SetMaterial(const D3DMATERIAL8 *pMaterial);
HRESULT WINAPI D3DDevice_GetTransform(DWORD State, D3DMATRIX *pMatrix);
void WINAPI D3DDevice_SetRenderState_FogColor(DWORD Value);
void WINAPI D3DDevice_SetRenderState_NormalizeNormals(DWORD Value);
void WINAPI D3DDevice_SetRenderState_StencilEnable(DWORD Value);
void WINAPI D3DDevice_SetRenderState_FrontFace(DWORD Value);
void WINAPI D3DDevice_SetRenderState_ZBias(DWORD Value);
HRESULT WINAPI D3DDevice_GetDisplayMode(void *pMode);

/* XMV/WMV decoder (WMVDEC): stubbed, movies are skipped (docs/gfx.md). */
HRESULT WINAPI WmvCreateDecoder(const char *szFileName, void *pDevice, DWORD dwFlags, void *pAllocator,
                                void **ppDecoder);

/* ---- Port hooks ---- */
/* Called by D3DDevice_Swap once the back buffer is ready: ends the frame.
 * Defaults to gdl_platform_end_frame; tests set it to NULL. */
extern void (*gdl_d3d_swap_hook)(void);
/* Releases the device and every GL object (tests and shutdown). */
void gdl_d3d_shutdown(void);

#ifdef __cplusplus
}
#endif

#endif /* GDL_XDK_D3D8_H */

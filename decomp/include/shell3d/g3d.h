// shell3d\g3d.h, g3dhal.h and dx8\g3dhaldx8.h: the renderer classes
// code\g3dmain.cpp builds on, with the PDB's layouts (t.txt), and a model of
// the XDK's inline D3D state setters (d3d8.h) that they expand.
#ifndef SHELL3D_G3D_H
#define SHELL3D_G3D_H

#include "xdk/xdk.h"
#include "bigape/g3dmath3d.h"
#include "shell3d/g3d_c.h"

struct D3DVertexBuffer;
struct Direct3D;
struct vec2_s; // include/mb/g3d_prims.h
struct vec3_s;

enum g3dlighttype { G3D_LIGHTPOINT, G3D_LIGHTSPOT, G3D_LIGHTDIRECTIONAL };

enum g3drenderstate {
    G3D_ALPHABLENDING,
    G3D_ALPHATEST,
    G3D_ZBUFFERING,
    G3D_ZBUFFERWRITES,
    G3D_FACECULLING,
    G3D_LIGHTING
};

enum g3derror { G3DERR_NONE = 0, G3DERR_INITFAILED = 2 };

enum g3dprimitive {
    G3D_POINTLIST,
    G3D_LINELIST,
    G3D_TRIANGLELIST,
    G3D_TRIANGLESTRIP,
    G3D_TRIANGLEFAN
};

struct g3dlight_t {
    g3dlighttype mType;
    vec4_s mDiffuse;
    vec4_s mSpecular;
    vec4_s mAmbient;
    vec4_s mPosition;
    vec4_s mDirection;
    float mRange;
    float mFalloff;
    float mConstantAtten;
    float mLinearAtten;
    float mQuadraticAtten;
    float mSpotInnerAngle;
    float mSpotOuterAngle;
}; // 0x70

class g3dlight : public g3dlight_t {
public:
    g3dlight();
    ~g3dlight();
    void Initialize(const g3dlighttype &type, const vec4_s &diffuse, const vec4_s &specular,
                    const vec4_s &ambient, const vec4_s &position, const vec4_s &direction,
                    const float &range, const float &falloff, const float &constatten,
                    const float &linatten, const float &quadatten, const float &innerangle,
                    const float &outerangle);
};

struct g3dhwtexture {
    int mNext;
    void *mHWHandle;
};

struct g3dhwlight {
    int mNext;
    g3dlight_t mLightDesc;
}; // 0x74

struct D3DCOLORVALUE {
    float r, g, b, a;
};

struct D3DVECTOR {
    float x, y, z;
};

struct D3DLIGHT8 {
    DWORD Type;
    D3DCOLORVALUE Diffuse;
    D3DCOLORVALUE Specular;
    D3DCOLORVALUE Ambient;
    D3DVECTOR Position;
    D3DVECTOR Direction;
    float Range;
    float Falloff;
    float Attenuation0;
    float Attenuation1;
    float Attenuation2;
    float Theta;
    float Phi;
};

struct D3DPRESENT_PARAMETERS {
    unsigned int BackBufferWidth;
    unsigned int BackBufferHeight;
    DWORD BackBufferFormat;
    unsigned int BackBufferCount;
    DWORD MultiSampleType;
    DWORD SwapEffect;
    void *hDeviceWindow;
    BOOL Windowed;
    BOOL EnableAutoDepthStencil;
    DWORD AutoDepthStencilFormat;
    DWORD Flags;
    unsigned int FullScreen_RefreshRateInHz;
    unsigned int FullScreen_PresentationInterval;
    D3DSurface *BufferSurfaces[3];
    D3DSurface *DepthStencilSurface;
}; // 0x44

struct D3DMATRIX {
    float m[4][4];
};

struct D3DVIEWPORT8 {
    DWORD X;
    DWORD Y;
    DWORD Width;
    DWORD Height;
    float MinZ;
    float MaxZ;
};

// The XDK's layouts (DWORD 4 bytes on every build): the platform's D3D
// reads these.
typedef char D3DLIGHT8_size_check[sizeof(D3DLIGHT8) == 0x68 ? 1 : -1];
typedef char D3DPRESENT_PARAMETERS_size_check[sizeof(D3DPRESENT_PARAMETERS) ==
                                              (sizeof(void *) == 4 ? 0x44 : 0x58) ? 1 : -1];
typedef char D3DVIEWPORT8_size_check[sizeof(D3DVIEWPORT8) == 0x18 ? 1 : -1];

class g3dhal {
public:
    g3dhal();
    unsigned char mDirtyCompositeMatrixFlags;
    mat44 mCompositeMatrices[4];
    mat44 mCameraMatrix;
    mat44 mScreenMatrix;
    mat44 mWorldMatrices[4];
    int m_iVertXYZOffset;
    int m_iVertRGBAOffset;
    int m_iVertNormalOffset;
    int m_iVertUV0Offset;
    int m_iVertUV1Offset;
    int m_iVertUV2Offset;
    int m_iVertUV3Offset;
    int m_iCurrentVertexType;
    int m_iCurrentVertStride;
    void *m_pCurrentWriteStreamVert;
    int m_iRetainedVertStride;
    void *m_pRetainedWriteStreamVert;
    int m_iImmediateVertStride;
    void *m_pImmediateWriteStreamVert;
}; // 0x2BC

class g3ddx8hal : public g3dhal {
public:
    g3ddx8hal();
    D3DDevice *m_pd3dDevice;
    Direct3D *m_pD3D;
    D3DPRESENT_PARAMETERS m_d3dpp;
    D3DSurface *m_pBackBuffer;
    D3DSurface *m_pDepthBuffer;
    D3DVertexBuffer *m_pVertexBuffers[1];
    D3DVertexBuffer *m_pCurrentVertexBuffer;
    int m_iFrameToggle;
    char m_bInImmediateMode;
    int m_iImmediateBaseVertexOffset;
    int m_iImmediateTopVertexOffset;
    int m_iImmediatePrimitiveCount;
    void *m_pImmediateVertexBuffer;
    int m_iRetainedBaseVertexOffset;
    int m_iRetainedTopVertexOffset;
    int m_iRetainedPrimitiveCount;
    void *m_pRetainedVertexBuffer;
    int m_iCurrentBaseVertexOffset;
    int m_iCurrentTopVertexOffset;
    int m_iCurPrimitiveCount;
    DWORD m_iCurrentHWVertexType;
    DWORD m_iCurPrimitiveType;
    void *m_pCurrentPrimitiveVerts;
    int iTopSavedMode;
    char bSavedModes[0x10];

    void SetLightState(int lightIndex, bool onoff, const g3dlight_t &light);
    void InitializeVertexBuffers();
    void DisableRenderState(const g3drenderstate &state);
    void EnableRenderState(const g3drenderstate &state);
    void BeginPrimitive(g3dprimitive type, int count);
    g3derror InitializeDisplay(int width, int height, int renderBitsPerPixel, int depthBitsPerPixel,
                               int stencilBitsPerPixel);

private:    // code\mb\mb_blit.cpp's out-of-line copy (src/code/mb/mb_blit.5.cpp)
    void *AllocateAndLockVertexBuffer(int vcount);
}; // 0x36C

class g3d {
public:
    unsigned int mCurrentRenderStateFlags;
    g3dhwtexture mTextureCache[2];
    int mFreeTextureList;
    int mUsedTextureList;
    int mCurrentTexture;
    g3dhwlight mLightCache[8];
    int mUsedLightList;
    int mFreeLightList;

    int AddLight(const g3dlight_t &light);
    void EnableRenderState(const g3drenderstate &stateflag);
    void DisableRenderState(const g3drenderstate &stateflag);
    // code\mb\mb_blit.cpp's out-of-line copies (src/code/mb/mb_blit.5.cpp).
    void BeginPrimitive(const g3dprimitive &primType, const int &vertexCount);
    void SetVertexXYZ(const vec3_s &position);
    void SetVertexUV(const vec2_s &uvw);
    void EndPrimitive();
};

extern "C" g3ddx8hal g_3dhal; // src/bss/shell3d/g3d.c
// The bss unit is C and defines it with g3d_c.h's struct; same size here.
typedef char g3ddx8hal_c_size_check[sizeof(g3ddx8hal) == sizeof(struct g3ddx8hal_c) ? 1 : -1];

// ---- XDK D3D, as g3dmain.cpp's callers see it ----
extern "C" {
HRESULT __stdcall D3DDevice_SetLight(DWORD Index, const D3DLIGHT8 *pLight);
HRESULT __stdcall D3DDevice_LightEnable(DWORD Index, BOOL bEnable);
HRESULT __stdcall D3DDevice_CreateVertexBuffer(unsigned int Length, DWORD Usage, DWORD FVF, DWORD Pool,
                                               D3DVertexBuffer **ppVertexBuffer);
HRESULT __stdcall D3DDevice_SetStreamSource(unsigned int StreamNumber, D3DVertexBuffer *pStreamData,
                                            unsigned int Stride);
HRESULT __stdcall D3DDevice_SetVertexShader(DWORD Handle);
Direct3D *__stdcall Direct3DCreate8(unsigned int SDKVersion);
HRESULT __stdcall Direct3D_CreateDevice(unsigned int Adapter, DWORD DeviceType, void *hFocusWindow,
                                        DWORD BehaviorFlags, D3DPRESENT_PARAMETERS *pPresentationParameters,
                                        D3DDevice **ppReturnedDeviceInterface);
HRESULT __stdcall D3DDevice_GetDepthStencilSurface(D3DSurface **ppZStencilSurface);
HRESULT __stdcall D3DDevice_GetBackBuffer(int BackBuffer, DWORD Type, D3DSurface **ppBackBuffer);
HRESULT __stdcall D3DDevice_SetViewport(const D3DVIEWPORT8 *pViewport);
void __fastcall D3DDevice_SetRenderState_Simple(DWORD Method, DWORD Value);
void __stdcall D3DDevice_SetRenderState_ZEnable(DWORD Value);
void __stdcall D3DDevice_SetRenderState_CullMode(DWORD Value);
void __stdcall D3DDevice_SetRenderState_TextureFactor(DWORD Value);
HRESULT __stdcall D3DDevice_SetTransform(DWORD State, const D3DMATRIX *pMatrix);
HRESULT __stdcall D3DDevice_GetViewport(D3DVIEWPORT8 *pViewport);
DWORD __stdcall XGetVideoStandard(void);
DWORD __stdcall XGetVideoFlags(void);
void __stdcall OutputDebugStringA(const char *lpOutputString);
__declspec(noreturn) void exit(int status);

extern DWORD D3D__DirtyFlags;
extern DWORD D3D__TextureState[4][32];
extern DWORD D3D__RenderState[146];
}

enum D3DRENDERSTATETYPE {
    D3DRS_ZFUNC = 0x39,
    D3DRS_ALPHAFUNC = 0x3A,
    D3DRS_ALPHABLENDENABLE = 0x3B,
    D3DRS_ALPHATESTENABLE = 0x3C,
    D3DRS_ALPHAREF = 0x3D,
    D3DRS_SRCBLEND = 0x3E,
    D3DRS_DESTBLEND = 0x3F,
    D3DRS_ZWRITEENABLE = 0x40,
    D3DRS_SIMPLE_MAX = 0x52,
    D3DRS_LIGHTING = 0x5C,
    D3DRS_DEFERRED_MAX = 0x7F, // any value past LIGHTING; only LIGHTING is used
    D3DRS_ZENABLE = 0x100,     // complex states: these two are called directly
    D3DRS_CULLMODE = 0x101,
    D3DRS_TEXTUREFACTOR = 0x102
};

enum D3DTEXTURESTAGESTATETYPE {
    D3DTSS_ADDRESSU = 0,
    D3DTSS_ADDRESSV = 1,
    D3DTSS_MAGFILTER = 3,
    D3DTSS_MINFILTER = 4,
    D3DTSS_MIPFILTER = 5,
    D3DTSS_DEFERRED_TEXTURE_STATE_MAX = 0xC,
    D3DTSS_COLOROP = 0xC,
    D3DTSS_COLORARG1 = 0xE,
    D3DTSS_COLORARG2 = 0xF,
    D3DTSS_ALPHAOP = 0x10,
    D3DTSS_ALPHAARG1 = 0x12,
    D3DTSS_ALPHAARG2 = 0x13,
    D3DTSS_DEFERRED_MAX = 0x16
};

#define D3DDIRTYFLAG_TEXTURE_STATE_0 0x1
#define D3DDIRTYFLAG_LIGHTING 0x1200
#define D3DDIRTYFLAG_COMBINERS 0x800

// The push-buffer method (NV2A register, one dword) of each simple state.
static __forceinline DWORD D3DSimpleRenderStateMethod(D3DRENDERSTATETYPE State)
{
    switch (State) {
    case D3DRS_ZFUNC: return 0x40354;
    case D3DRS_ALPHAFUNC: return 0x4033C;
    case D3DRS_ALPHABLENDENABLE: return 0x40304;
    case D3DRS_ALPHATESTENABLE: return 0x40300;
    case D3DRS_ALPHAREF: return 0x40340;
    case D3DRS_SRCBLEND: return 0x40344;
    case D3DRS_DESTBLEND: return 0x40348;
    case D3DRS_ZWRITEENABLE: return 0x4035C;
    }
    return 0;
}

// Simple states go to the push buffer at once, deferred ones set a dirty
// flag, and the complex ones have a call each; all keep a shadow copy.
static __forceinline void D3DDevice_SetRenderState(D3DRENDERSTATETYPE State, DWORD Value)
{
    if (State < D3DRS_SIMPLE_MAX) {
        D3DDevice_SetRenderState_Simple(D3DSimpleRenderStateMethod(State), Value);
        D3D__RenderState[State] = Value;
    } else if (State < D3DRS_DEFERRED_MAX) {
        D3D__DirtyFlags |= D3DDIRTYFLAG_LIGHTING;
        D3D__RenderState[State] = Value;
    } else if (State == D3DRS_ZENABLE) {
        D3DDevice_SetRenderState_ZEnable(Value);
    } else if (State == D3DRS_CULLMODE) {
        D3DDevice_SetRenderState_CullMode(Value);
    } else if (State == D3DRS_TEXTUREFACTOR) {
        D3DDevice_SetRenderState_TextureFactor(Value);
    }
}

static __forceinline void D3DDevice_SetTextureStageState(DWORD Stage, D3DTEXTURESTAGESTATETYPE Type, DWORD Value)
{
    if (Type < D3DTSS_DEFERRED_TEXTURE_STATE_MAX)
        D3D__DirtyFlags |= D3DDIRTYFLAG_TEXTURE_STATE_0 << Stage;
    else
        D3D__DirtyFlags |= D3DDIRTYFLAG_COMBINERS;
    D3D__TextureState[Stage][Type] = Value;
}

#endif

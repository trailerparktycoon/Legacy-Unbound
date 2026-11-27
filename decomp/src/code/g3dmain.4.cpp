// code\g3dmain.cpp, main (.text 0x11C10-0x12340), built with /GX
// (config/xbox/cflags.txt): its g3dlight array is built and torn down with
// the EH vector iterators ??_L and ??_M. The vector and matrix
// constructors are calls to the bodies the retail link folded
// (symbols_manual.txt), and g3d's render-state setters are expanded inline.
//
// The display check goes through a named g3derror: compared directly, cl
// tests eax and saves esi, ebx and edi together after the check, where the
// original keeps 0 in esi for the compare and saves ebx and edi later. The
// unit owns main's unwind funclet and handler (.text$x 0xC06E0) and its
// unwind map and FuncInfo (.rdata$x 0x1162A4).
#define G3DMATH3D_CALLS
#include "shell3d/g3d.h"
#include "shell3d/gcontrolpads.h"

extern "C" {
extern g3d lbl_00130498;     // g_3d
extern float lbl_00132B2C;   // k2PI
extern float lbl_00132AC8[4][4]; // OrthoMtx
extern char lbl_00132B28[1]; // main's three empty arguments
extern char lbl_00132B29[1];
extern char lbl_00132B2A[1];
extern char lbl_001164A4[11]; // main's program name
void sceVu0CopyMatrix(float (*dst)[4], float (*src)[4]);
void GauntletMain(int argc, char **argv);
extern D3DVIEWPORT8 DefaultViewport;
}

// g3d.h's inline render-state setters, which keep a bit per state.
static __forceinline void EnableRenderState(const g3drenderstate &stateflag)
{
    bool off = !((lbl_00130498.mCurrentRenderStateFlags >> stateflag) & 1);

    if (off) {
        lbl_00130498.mCurrentRenderStateFlags |= 1 << stateflag;
        g_3dhal.EnableRenderState(stateflag);
    }
}

static __forceinline void DisableRenderState(const g3drenderstate &stateflag)
{
    unsigned int flag = lbl_00130498.mCurrentRenderStateFlags & (1 << stateflag);

    if (flag) {
        lbl_00130498.mCurrentRenderStateFlags &= ~flag;
        g_3dhal.DisableRenderState(stateflag);
    }
}

struct name_s {
    char c[11];
};

/* Ports supply their own main and call this one as gdl_xbox_main. */
#ifndef _MSC_VER
#define main gdl_xbox_main
#endif

int main()
{
    g3derror err = g_3dhal.InitializeDisplay(640, 480, 32, 24, 8);

    if (err != G3DERR_NONE)
        return 0;

    g3dlight testLights[8];

    testLights[0].Initialize(G3D_LIGHTPOINT, vec4(1.0f, 1.0f, 1.0f, 0.0f), vec4(0.0f, 0.0f, 0.0f, 0.0f),
                             vec4(0.0f, 0.0f, 0.0f, 0.0f), vec4(0.0f, 0.0f, 128.0f), vec4(0.0f, 0.0f, -1.0f),
                             1200.0f, 0.1f, 0.5f, 0.0f, 0.0f, lbl_00132B2C * 0.125f,
                             lbl_00132B2C * (1.0f / 7.0f));
    testLights[1].Initialize(G3D_LIGHTPOINT, vec4(1.0f, 1.0f, 1.0f, 0.0f), vec4(0.0f, 0.0f, 0.0f, 0.0f),
                             vec4(0.0f, 0.0f, 0.0f, 0.0f), vec4(0.0f, 64.0f, 128.0f),
                             vec4(0.0f, -0.777f, -0.777f), 1200.0f, 0.1f, 0.7f, 0.0f, 0.0f,
                             lbl_00132B2C * 0.125f, lbl_00132B2C * (1.0f / 7.0f));
    testLights[2].Initialize(G3D_LIGHTPOINT, vec4(1.0f, 1.0f, 1.0f, 0.0f), vec4(0.0f, 0.0f, 0.0f, 0.0f),
                             vec4(0.0f, 0.0f, 0.0f, 0.0f), vec4(0.0f, -64.0f, -128.0f),
                             vec4(0.0f, -0.777f, -0.777f), 1200.0f, 0.1f, 0.7f, 0.0f, 0.0f,
                             lbl_00132B2C * 0.125f, lbl_00132B2C * (1.0f / 7.0f));
    lbl_00130498.AddLight(testLights[0]);
    lbl_00130498.AddLight(testLights[1]);
    lbl_00130498.AddLight(testLights[2]);

    mat44 cameraMatrix;
    mat44 orthoScreenMatrix;
    mat44 perspScreenMatrix;

    perspScreenMatrix.identity();
    perspScreenMatrix = Math3D_B::CreateFrustum(-1.33333337f, 1.33333337f, -1.0f, 1.0f, 1.0f, 1000.0f);
    orthoScreenMatrix.identity();
    orthoScreenMatrix = Math3D_B::CreateOrtho(-1.0f, 1.0f, -1.0f, 1.0f, 1.0f, -1.0f);
    cameraMatrix.identity();
    cameraMatrix.row[3] = vec4(0.0f, 0.0f, -10.0f, 1.0f);

    EnableRenderState(G3D_ALPHABLENDING);
    EnableRenderState(G3D_ALPHATEST);
    DisableRenderState(G3D_FACECULLING);

    GetTickCount();
    lbl_00132D18.Initialize();

    mat44 IDMat;

    IDMat.identity();
    sceVu0CopyMatrix(lbl_00132AC8, IDMat.r);
    D3DDevice_SetTransform(0, (const D3DMATRIX *)&IDMat); // D3DTS_VIEW
    D3DDevice_SetTransform(1, (const D3DMATRIX *)&IDMat); // D3DTS_PROJECTION
    D3DDevice_SetTransform(6, (const D3DMATRIX *)&IDMat); // D3DTS_WORLD
    DisableRenderState(G3D_ALPHABLENDING);
    DisableRenderState(G3D_ALPHATEST);
    DisableRenderState(G3D_FACECULLING);
    DisableRenderState(G3D_LIGHTING);
    EnableRenderState(G3D_ZBUFFERING);
    D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAOP, 4); // D3DTOP_MODULATE
    D3DDevice_SetTextureStageState(0, D3DTSS_COLOROP, 5); // D3DTOP_MODULATE2X
    D3DDevice_SetTextureStageState(0, D3DTSS_MAGFILTER, 2); // D3DTEXF_LINEAR
    D3DDevice_SetTextureStageState(1, D3DTSS_MAGFILTER, 2);
    D3DDevice_SetTextureStageState(0, D3DTSS_MINFILTER, 2);
    D3DDevice_SetTextureStageState(1, D3DTSS_MINFILTER, 2);
    D3DDevice_SetRenderState(D3DRS_TEXTUREFACTOR, 0);
    D3DDevice_GetViewport(&DefaultViewport);

    name_s name = *(name_s *)lbl_001164A4;
    char param1[1], param2[1], param3[1];

    param1[0] = lbl_00132B28[0];
    param2[0] = lbl_00132B29[0];
    param3[0] = lbl_00132B2A[0];

    char *strtab[4] = {name.c, param1, param2, param3};

    GauntletMain(1, strtab);
    return 0;
}

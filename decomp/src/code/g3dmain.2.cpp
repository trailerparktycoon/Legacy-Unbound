// code\g3dmain.cpp, g3ddx8hal::InitializeDisplay and
// gcontrolpadmanager::Initialize: the run after the pad manager's
// constructor and destructor (parked), up to main.
#include "shell3d/g3d.h"
#include "shell3d/gcontrolpads.h"

extern "C" void *memset(void *, int, unsigned int);
#pragma intrinsic(memset)

extern "C" char lbl_001164C4[]; // InitializeDisplay's CreateDevice failure message

g3derror g3ddx8hal::InitializeDisplay(int width, int height, int renderBitsPerPixel, int depthBitsPerPixel,
                                      int stencilBitsPerPixel)
{
    D3DVIEWPORT8 vp;

    m_pD3D = 0;
    m_pd3dDevice = 0;
    m_pDepthBuffer = 0;
    m_pBackBuffer = 0;
    memset(&m_d3dpp, 0, sizeof(m_d3dpp));
    if (XGetVideoStandard() == 3 && (XGetVideoFlags() & 0x40)) // PAL-I at 60 Hz
        m_d3dpp.FullScreen_RefreshRateInHz = 60;
    m_d3dpp.BackBufferWidth = 640;
    m_d3dpp.BackBufferHeight = 480;
    m_d3dpp.BackBufferFormat = 6; // D3DFMT_A8R8G8B8
    m_d3dpp.BackBufferCount = 1;
    m_d3dpp.EnableAutoDepthStencil = 1;
    m_d3dpp.AutoDepthStencilFormat = 0x2A; // D3DFMT_D24S8
    m_d3dpp.SwapEffect = 1;                // D3DSWAPEFFECT_DISCARD
    m_pD3D = Direct3DCreate8(0);
    if (m_pD3D == 0)
        return G3DERR_INITFAILED;
    if (Direct3D_CreateDevice(0, 1, 0, 0x40, &m_d3dpp, &m_pd3dDevice) < 0) {
        OutputDebugStringA(lbl_001164C4);
        return G3DERR_INITFAILED;
    }
    D3DDevice_GetDepthStencilSurface(&m_pDepthBuffer);
    D3DDevice_GetBackBuffer(0, 0, &m_pBackBuffer);

    vp.X = 0;
    vp.Y = 0;
    vp.Width = width;
    vp.Height = height;
    vp.MinZ = 0.0f;
    vp.MaxZ = 1.0f;
    D3DDevice_SetViewport(&vp);
    D3DDevice_Clear(0, 0, 0xF3, 0, 1.0f, 0);
    D3DDevice_Swap(0);
    D3DDevice_Clear(0, 0, 0xF3, 0, 1.0f, 0);
    D3DDevice_Swap(0);
    vp.X += 32;
    vp.Y += 16;
    vp.Width -= 60;
    vp.Height -= 32;
    D3DDevice_SetViewport(&vp);
    D3DDevice_Clear(0, 0, 0xF3, 0, 1.0f, 0);
    D3DDevice_Swap(0);

    InitializeVertexBuffers();
    D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
    D3DDevice_SetTextureStageState(0, D3DTSS_COLOROP, 4); // D3DTOP_MODULATE
    D3DDevice_SetTextureStageState(0, D3DTSS_COLORARG1, 2); // D3DTA_TEXTURE
    D3DDevice_SetTextureStageState(0, D3DTSS_COLORARG2, 0); // D3DTA_DIFFUSE
    D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAOP, 4);
    D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAARG1, 2);
    D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAARG2, 0);
    D3DDevice_SetTextureStageState(1, D3DTSS_COLOROP, 1); // D3DTOP_DISABLE
    D3DDevice_SetTextureStageState(1, D3DTSS_ALPHAOP, 1);
    D3DDevice_SetTextureStageState(0, D3DTSS_MINFILTER, 2); // D3DTEXF_LINEAR
    D3DDevice_SetTextureStageState(0, D3DTSS_MAGFILTER, 2);
    D3DDevice_SetTextureStageState(0, D3DTSS_MIPFILTER, 2);
    D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSU, 1); // D3DTADDRESS_WRAP
    D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSV, 1);
    D3DDevice_SetRenderState(D3DRS_LIGHTING, 0);
    D3DDevice_SetRenderState(D3DRS_ZENABLE, 1);
    D3DDevice_SetRenderState(D3DRS_SRCBLEND, 0x302);  // D3DBLEND_SRCALPHA
    D3DDevice_SetRenderState(D3DRS_DESTBLEND, 0x303); // D3DBLEND_INVSRCALPHA
    D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 1);
    D3DDevice_SetRenderState(D3DRS_ALPHAREF, 8);
    D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, 0x206); // D3DCMP_GREATEREQUAL
    return G3DERR_NONE;
}

void gcontrolpadmanager::Initialize()
{
    unsigned long dwDeviceMask;
    unsigned long i, dwTime;

    mNumActiveControlPads = 0;
    XInitDevices(m_dwNumInputDeviceTypes, m_InputDeviceTypes);
    dwDeviceMask = XGetDevices(XDEVICE_TYPE_GAMEPAD);
    for (i = 0; i < 4; i++) {
        memset(&mGamePads[i], 0, sizeof(XBGAMEPAD));
        if (dwDeviceMask & (1 << i)) {
            mGamePads[i].hDevice = XInputOpen(XDEVICE_TYPE_GAMEPAD, i, 0, 0);
            XInputGetCapabilities(mGamePads[i].hDevice, mGamePads[i].caps);
        }
        mNumActiveControlPads++;
    }
    dwTime = GetTickCount() + 1000;
    while (dwTime > GetTickCount())
        ReadControlPadStates();
}

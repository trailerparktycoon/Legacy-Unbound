/* shell3d\g3dhaldx8.h's g3ddx8hal as a plain C struct, for the .bss unit
 * that defines g_3dhal (src/bss/shell3d/g3d.c), which is C. The fields
 * follow the classes in shell3d/g3d.h one for one (DWORD is gdl_ulong32,
 * D3D object pointers are void *); g3d.h checks that both have the same
 * size, so a 64-bit build sizes g_3dhal for its wider pointers. */
#ifndef SHELL3D_G3D_C_H
#define SHELL3D_G3D_C_H

#include "shared/gdl_int.h"

struct g3dhal_c {
    unsigned char mDirtyCompositeMatrixFlags;
    float mCompositeMatrices[4][4][4];  /* mat44_s[4] */
    float mCameraMatrix[4][4];
    float mScreenMatrix[4][4];
    float mWorldMatrices[4][4][4];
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
}; /* 0x2BC on Xbox */

struct D3DPRESENT_PARAMETERS_c {
    unsigned int BackBufferWidth;
    unsigned int BackBufferHeight;
    gdl_ulong32 BackBufferFormat;
    unsigned int BackBufferCount;
    gdl_ulong32 MultiSampleType;
    gdl_ulong32 SwapEffect;
    void *hDeviceWindow;
    int Windowed;
    int EnableAutoDepthStencil;
    gdl_ulong32 AutoDepthStencilFormat;
    gdl_ulong32 Flags;
    unsigned int FullScreen_RefreshRateInHz;
    unsigned int FullScreen_PresentationInterval;
    void *BufferSurfaces[3];
    void *DepthStencilSurface;
}; /* 0x44 on Xbox */

struct g3ddx8hal_c {
    struct g3dhal_c base;
    void *m_pd3dDevice;
    void *m_pD3D;
    struct D3DPRESENT_PARAMETERS_c m_d3dpp;
    void *m_pBackBuffer;
    void *m_pDepthBuffer;
    void *m_pVertexBuffers[1];
    void *m_pCurrentVertexBuffer;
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
    gdl_ulong32 m_iCurrentHWVertexType;
    gdl_ulong32 m_iCurPrimitiveType;
    void *m_pCurrentPrimitiveVerts;
    int iTopSavedMode;
    char bSavedModes[0x10];
}; /* 0x36C on Xbox */

#endif

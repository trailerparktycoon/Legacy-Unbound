// shell3d\g3d.cpp: the g3dhal and g3ddx8hal constructors. The matrix members'
// empty constructors are calls to the folded out-of-line copy.
#define G3DMATH3D_CALLS
#include "shell3d/g3d.h"

g3dhal::g3dhal()
{
}

g3ddx8hal::g3ddx8hal()
{
    m_pd3dDevice = 0;
    m_pD3D = 0;
    m_pBackBuffer = 0;
    m_pDepthBuffer = 0;
    m_pCurrentVertexBuffer = 0;
    m_iFrameToggle = 0;
    m_iCurrentBaseVertexOffset = 0;
    m_iCurrentTopVertexOffset = 0;
    m_iCurPrimitiveCount = 0;
    m_pCurrentPrimitiveVerts = 0;
    iTopSavedMode = 0;
    m_iImmediateBaseVertexOffset = 0;
    m_iImmediateTopVertexOffset = 0;
    m_iImmediatePrimitiveCount = 0;
    m_iRetainedBaseVertexOffset = 0;
    m_iRetainedTopVertexOffset = 0;
    m_iRetainedPrimitiveCount = 0;
    m_bInImmediateMode = 1;
}

// code\mb\mb_blit.cpp, MBBlitGetTex to MBBlitSetColor4, then the g3d primitive
// members the file's blit drawing expands out of line.
extern "C" {
#include "shared/mb_node.h"
#include "mb/mb_font.h"
#include "mb/pb_modules.h"
}

#include "mb/g3d_prims.h"

#undef Errorf
#define Errorf ((void (*)(...))AudioEndGame)

// A temp quad's slot; the PDB has no type for TempQuadList (0x24 bytes per
// entry), though the code writes a blitinst through it.
struct tempquad { unsigned int w[9]; };

extern "C" {
struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
// Called with the texture index only in this file.
ROMTEX *MBGetRomTexture(unsigned int texidx);

extern float unitmat[4][4];
extern int MBKeepTempBlits;
extern int DidTempBlits;
extern int DidTempQuads;
extern int NumTempQuads;
extern int NumTempBlits;
extern int NumBlitInsts;
extern blitinst BlitInstanceList[0x180];
extern tempquad TempQuadList[0x100];
extern struct mbnode *MBBlitFirstNode;
extern struct mbnode *MBBlitDefaultNode;
extern struct mbnode *MBBlitLastNode;

extern char lbl_0012CA60[];
extern char lbl_0012CA8C[];
}

extern "C" int MBBlitGetTex(blitinst *blit)
{
    return blit->tex_idx;
}

extern "C" void MBBlitSetColor(blitinst *blit, unsigned int color)
{
    blit->flags &= ~0x10;
    blit->argb[0] = ((color >> 1) & 0x7f7f7f) + 0x10101 | (blit->argb[0] & 0xff000000);
}

extern "C" void MBBlitSetAlpha(blitinst *blit, unsigned int alpha)
{
    blit->flags &= ~0x10;
    ((unsigned char *)blit->argb)[3] = 0;
    blit->argb[0] |= (0x80 - (alpha >> 1)) << 24;
}

extern "C" void MBBlitSetColor4(blitinst *blit, unsigned int color0, unsigned int color1,
                                unsigned int color2, unsigned int color3)
{
    blit->flags |= 0x10;
    blit->argb[0] = color0;
    blit->argb[1] = color1;
    blit->argb[2] = color2;
    blit->argb[3] = color3;
}

void *g3ddx8hal::AllocateAndLockVertexBuffer(int vcount)
{
    void *rtnv;
    int size = m_iCurrentVertStride * vcount;

    m_iCurrentTopVertexOffset += size;
    if (m_iCurrentTopVertexOffset >= m_iCurrentVertStride * 0xFFDC) {
        m_iCurrentTopVertexOffset = size;
        m_iCurrentBaseVertexOffset = 0;
        m_iFrameToggle = 0;
        m_pCurrentVertexBuffer = m_pVertexBuffers[m_iFrameToggle];
        D3DDevice_SetStreamSource(0, m_pCurrentVertexBuffer, m_iCurrentVertStride);
    }
    D3DVertexBuffer_Lock(m_pCurrentVertexBuffer, m_iCurrentBaseVertexOffset,
                         m_iCurrentTopVertexOffset - m_iCurrentBaseVertexOffset, (BYTE **)&rtnv, 0x20);
    return rtnv;
}

void g3ddx8hal::BeginPrimitive(g3dprimitive primType, int vertexCount)
{
    switch (primType) {
    case G3D_POINTLIST:
        m_iCurPrimitiveType = 1;
        m_iCurPrimitiveCount = vertexCount;
        break;
    case G3D_LINELIST:
        m_iCurPrimitiveType = 2;
        m_iCurPrimitiveCount = vertexCount - 1;
        break;
    case G3D_TRIANGLELIST:
        m_iCurPrimitiveType = 5;
        m_iCurPrimitiveCount = vertexCount / 3;
        break;
    case G3D_TRIANGLESTRIP:
        m_iCurPrimitiveType = 6;
        m_iCurPrimitiveCount = vertexCount - 2;
        break;
    case G3D_TRIANGLEFAN:
        m_iCurPrimitiveType = 7;
        m_iCurPrimitiveCount = vertexCount - 2;
        break;
    case G3D_QUADLIST:
        m_iCurPrimitiveType = 8;
        m_iCurPrimitiveCount = vertexCount / 4;
        break;
    case G3D_QUADSTRIP:
        m_iCurPrimitiveType = 9;
        m_iCurPrimitiveCount = (vertexCount - 2) / 2;
        break;
    }
    m_pCurrentPrimitiveVerts = AllocateAndLockVertexBuffer(vertexCount);
    m_pCurrentWriteStreamVert = m_pCurrentPrimitiveVerts;
    m_iCurrentVertStride = 0x20;
}

void g3d::BeginPrimitive(const g3dprimitive &primType, const int &vertexCount)
{
    g_3dhal.BeginPrimitive(primType, vertexCount);
}

void g3d::SetVertexXYZ(const vec3_s &position)
{
    g3dhalSetVertexXYZ(&g_3dhal, (float *)&position);
    g3dhalSelectNextWriteStreamVertex(&g_3dhal);
}

void g3d::SetVertexUV(const vec2_s &uvw)
{
    g3dhalSetVertexUV(&g_3dhal, (float *)&uvw);
}

void g3d::EndPrimitive()
{
    D3DDevice_DrawVertices(g_3dhal.m_iCurPrimitiveType,
                           g_3dhal.m_iCurrentBaseVertexOffset / g_3dhal.m_iCurrentVertStride,
                           D3DPRIMITIVETOVERTEXCOUNT[g_3dhal.m_iCurPrimitiveType][0] * g_3dhal.m_iCurPrimitiveCount +
                               D3DPRIMITIVETOVERTEXCOUNT[g_3dhal.m_iCurPrimitiveType][1]);
    g_3dhal.m_iCurrentBaseVertexOffset = g_3dhal.m_iCurrentTopVertexOffset;
}

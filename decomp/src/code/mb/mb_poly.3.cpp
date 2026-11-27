// code\mb\mb_poly.cpp, between the two runs: DoPolyInstSub, which draws one
// polygon instance as a triangle fan through the g3d immediate-mode calls.
// Both texture coordinates are divided by TexWidth, as in the original:
// TexHeight is only written by pbGetCurrentTextureDim.
extern "C" {
#include "shared/mb_node.h"
#include "mb/mb_poly.h"
#include "mb/pb_modules.h"
#include "mb/pb_window.h"
}

#include "mb/g3d_prims.h"

// shell3d's vector types; the constructors are out of line.
class vec2 : public vec2_s {
public:
    vec2(float, float);
};

class vec3 : public vec3_s {
public:
    vec3(float, float, float);
};

struct g3dcolor_t {
    union {
        unsigned char rgba[4];
        unsigned int raw;
    };
};

// The screen-space vertex the polygon is staged in. The PDB types VertBuf
// as sVertInfo *, but the retail code steps it by 0x14 bytes: UV, then the
// position.
struct sPolyVert {
    float UV[2];                       // 0x00
    float Pt3d[3];                     // 0x08
};

extern "C" {
extern g3d lbl_00130498;
extern sPolyVert *lbl_0011500C;        // VertBuf's buffer

void pbBlitSetTexture(unsigned int texidx);
void pbBlitSetDrawRegs(unsigned int flags, unsigned int zflags, unsigned int k);
void pbGetCurrentTextureDim(int *Width, int *Height);
void SetMultiPassTextureParams(int Style);
void SetCullMode(int Style);
void SetPerspectiveMode(int Style);
void SetViewportHeight(float PercentageOfFull);
void SetVertexFormat(int Style);
}
#define g_3d lbl_00130498

// g3d.h's, g3dhal.h's and g3dhaldx8.h's inline members, as static helpers
// so no copy is emitted.
static inline g3dcolor_t g3dcolor(unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
    g3dcolor_t c;

    c.rgba[0] = r;
    c.rgba[1] = g;
    c.rgba[2] = b;
    c.rgba[3] = a;
    return c;
}

static inline void g3d_EnableRenderState(g3d *t, const g3drenderstate &stateflag)
{
    if (!(t->mCurrentRenderStateFlags & (1 << stateflag))) {
        t->mCurrentRenderStateFlags |= 1 << stateflag;
        g_3dhal.EnableRenderState(stateflag);
    }
}

static inline void g3d_BeginPrimitive(const g3dprimitive &primType, const int &vertexCount)
{
    g_3dhal.BeginPrimitive(primType, vertexCount);
}

static inline void hal_SetVertexXYZ(const vec3_s &position)
{
    *(vec3_s *)((char *)g_3dhal.m_pCurrentWriteStreamVert + g_3dhal.m_iVertXYZOffset) = position;
    g_3dhal.m_pCurrentWriteStreamVert = (char *)g_3dhal.m_pCurrentWriteStreamVert + g_3dhal.m_iCurrentVertStride;
}

static inline void hal_SetVertexRGBA(const g3dcolor_t &color)
{
    *(g3dcolor_t *)((char *)g_3dhal.m_pCurrentWriteStreamVert + g_3dhal.m_iVertRGBAOffset) = color;
}

static inline void hal_SetVertexUV(const vec2_s &uvw)
{
    ((float *)((char *)g_3dhal.m_pCurrentWriteStreamVert + g_3dhal.m_iVertUV0Offset))[0] = uvw.r[0];
    ((float *)((char *)g_3dhal.m_pCurrentWriteStreamVert + g_3dhal.m_iVertUV0Offset))[1] = uvw.r[1];
}

static inline void hal_EndPrimitive()
{
    D3DDevice_DrawVertices(g_3dhal.m_iCurPrimitiveType,
                           g_3dhal.m_iCurrentBaseVertexOffset / g_3dhal.m_iCurrentVertStride,
                           D3DPRIMITIVETOVERTEXCOUNT[g_3dhal.m_iCurPrimitiveType][0] * g_3dhal.m_iCurPrimitiveCount +
                               D3DPRIMITIVETOVERTEXCOUNT[g_3dhal.m_iCurPrimitiveType][1]);
    g_3dhal.m_iCurrentBaseVertexOffset = g_3dhal.m_iCurrentTopVertexOffset;
}

extern "C" int DoPolyInstSub(polyinst *poly, int noregs)
{
    PBGLOBAL *pbg_p = pbg;
    sPolyVert *VertBuf;
    int TexWidth, TexHeight;
    int r, g, b, a;
    int z;
    PolyVert *v;
    int i;

    if (poly->nverts < 3)
        return 0;
    SetMultiPassTextureParams(0);
    SetVertexFormat(0);
    SetCullMode(0);
    SetPerspectiveMode(0);
    SetViewportHeight(1.0f);
    g3d_EnableRenderState(&g_3d, G3D_ALPHABLENDING);
    VertBuf = lbl_0011500C;
    if (noregs == 0) {
        pbBlitSetTexture(poly->texidx);
        pbBlitSetDrawRegs(0, 0, 0);
    }
    r = (poly->argb >> 16) & 0xff;
    g = (poly->argb >> 8) & 0xff;
    b = poly->argb & 0xff;
    a = (poly->argb >> 24) * 2;
    if (a > 0xff)
        a = 0xff;
    pbGetCurrentTextureDim(&TexWidth, &TexHeight);
    for (i = 0; i < poly->nverts; i++) {
        v = &poly->verts[i];
        z = v->z;
        if (z <= 0)
            return 0;
        VertBuf[i].Pt3d[0] = (v->x * 2 - 0xD800) / (float)pbg_p->blit_p->screen_width - 1.0f;
        VertBuf[i].Pt3d[1] = 1.0f - (v->y * 2 - 0xE400) / (float)pbg_p->blit_p->screen_height;
        VertBuf[i].Pt3d[2] = (float)z / pbg_p->frame_p->zmax;
        VertBuf[i].UV[0] = (float)v->s / TexWidth * 0.0625f;
        VertBuf[i].UV[1] = (float)v->t / TexWidth * 0.0625f;
    }
    g3d_BeginPrimitive(G3D_TRIANGLEFAN, poly->nverts);
    for (i = 0; i < poly->nverts; i++) {
        hal_SetVertexRGBA(g3dcolor(b, g, r, a));
        hal_SetVertexUV(vec2(VertBuf[i].UV[0], VertBuf[i].UV[1]));
        hal_SetVertexXYZ(vec3(VertBuf[i].Pt3d[0], VertBuf[i].Pt3d[1], VertBuf[i].Pt3d[2]));
    }
    hal_EndPrimitive();
    return 1;
}

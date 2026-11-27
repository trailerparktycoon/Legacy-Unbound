// The immediate-mode primitive members of shell3d's g3d and g3ddx8hal that
// code\mb\mb_blit.cpp draws blits with: g3dhal.h's inline vertex writers,
// the vector types they take (PDB t.txt vec2_s, vec3_s) and the XDK calls
// that d3d8.h's inline DrawPrimitive and Lock expand to.
#ifndef MB_G3D_PRIMS_H
#define MB_G3D_PRIMS_H

#include "shell3d/g3d.h"

// g3dprimitive's last two values (PDB t.txt), past what g3d.h lists.
#define G3D_QUADLIST ((g3dprimitive)5)
#define G3D_QUADSTRIP ((g3dprimitive)6)

#ifndef G3D_VEC3_S_DEFINED
#define G3D_VEC3_S_DEFINED
struct vec3_s {
    union {
        struct {
            float x, y, z;
        } s;
        float r[3];
    };
};

struct vec2_s {
    union {
        struct {
            float x, y;
        } s;
        float r[2];
    };
};
#endif

extern "C" {
HRESULT __stdcall D3DVertexBuffer_Lock(D3DVertexBuffer *pVB, unsigned int OffsetToLock, unsigned int SizeToLock,
                                       BYTE **ppbData, DWORD Flags);
void __stdcall D3DDevice_DrawVertices(DWORD PrimitiveType, unsigned int StartVertex, unsigned int VertexCount);

// Each D3D primitive type's vertex count for n primitives: n * [0] + [1]
// (PDB D3DPRIMITIVETOVERTEXCOUNT, 0x114510). Left unnamed: pb_objregs_whole.cpp
// uses lbl_00114510 too.
extern const DWORD lbl_00114510[11][2];
#define D3DPRIMITIVETOVERTEXCOUNT lbl_00114510
}

// g3dhal.h's inline SetVertexXYZ, SetVertexUV and SelectNextWriteStreamVertex,
// as static helpers so no unit emits them out of line.
static __forceinline void g3dhalSetVertexXYZ(g3dhal *hal, float *xyz)
{
    *(vec3_s *)((char *)hal->m_pCurrentWriteStreamVert + hal->m_iVertXYZOffset) = *(vec3_s *)xyz;
}

static __forceinline void g3dhalSetVertexUV(g3dhal *hal, float *uv)
{
    ((float *)((char *)hal->m_pCurrentWriteStreamVert + hal->m_iVertUV0Offset))[0] = uv[0];
    ((float *)((char *)hal->m_pCurrentWriteStreamVert + hal->m_iVertUV0Offset))[1] = uv[1];
}

static __forceinline void g3dhalSelectNextWriteStreamVertex(g3dhal *hal)
{
    hal->m_pCurrentWriteStreamVert = (char *)hal->m_pCurrentWriteStreamVert + hal->m_iCurrentVertStride;
}

#endif
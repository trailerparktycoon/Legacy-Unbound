/* FVF layout math and Xbox primitive types on GL core. No GL here. */
#include "d3d_internal.h"

#include <string.h>

int gdl_fvf_layout(DWORD fvf, GdlFvfLayout *o)
{
    int off = 0, i;
    DWORD pos = fvf & D3DFVF_POSITION_MASK;

    memset(o, 0, sizeof(*o));
    o->normal_off = o->psize_off = o->diffuse_off = o->specular_off = -1;
    o->pos_off = 0;
    if (pos == D3DFVF_XYZRHW) {
        o->pos_comps = 4;
        o->rhw = 1;
        off = 16;
    } else if (pos >= D3DFVF_XYZ) {
        /* XYZ, then 0-4 blend weights (XYZB1..XYZB4), skipped. */
        o->pos_comps = 3;
        off = 12 + (pos >= D3DFVF_XYZB1 ? ((int)(pos - D3DFVF_XYZRHW) / 2) * 4 : 0);
    }
    if (fvf & D3DFVF_NORMAL) {
        o->normal_off = off;
        off += 12;
    }
    if (fvf & D3DFVF_PSIZE) {
        o->psize_off = off;
        off += 4;
    }
    if (fvf & D3DFVF_DIFFUSE) {
        o->diffuse_off = off;
        off += 4;
    }
    if (fvf & D3DFVF_SPECULAR) {
        o->specular_off = off;
        off += 4;
    }
    o->ntex = (int)((fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT);
    if (o->ntex > 8)
        o->ntex = 8;
    for (i = 0; i < o->ntex; i++) {
        static const int comps[4] = {2, 3, 4, 1}; /* D3DFVF_TEXTUREFORMAT2, 3, 4, 1 */
        o->tex_off[i] = off;
        o->tex_comps[i] = comps[(fvf >> (16 + 2 * i)) & 3];
        off += o->tex_comps[i] * 4;
    }
    o->stride = off;
    return off;
}

int gdl_fvf_stride(DWORD fvf)
{
    GdlFvfLayout l;
    return gdl_fvf_layout(fvf, &l);
}

int gdl_prim_gl_mode(DWORD prim, unsigned *gl_mode, int *needs_expand)
{
    /* GL values: points 0, lines 1, loop 2, strip 3, triangles 4, strip 5, fan 6 */
    *needs_expand = 0;
    switch (prim) {
    case D3DPT_POINTLIST: *gl_mode = 0; return 0;
    case D3DPT_LINELIST: *gl_mode = 1; return 0;
    case D3DPT_LINELOOP: *gl_mode = 2; return 0;
    case D3DPT_LINESTRIP: *gl_mode = 3; return 0;
    case D3DPT_TRIANGLELIST: *gl_mode = 4; return 0;
    case D3DPT_TRIANGLESTRIP: *gl_mode = 5; return 0;
    case D3DPT_TRIANGLEFAN: *gl_mode = 6; return 0;
    case D3DPT_POLYGON: *gl_mode = 6; return 0; /* convex: a fan */
    case D3DPT_QUADLIST:
    case D3DPT_QUADSTRIP:
        *gl_mode = 4;
        *needs_expand = 1;
        return 0;
    default:
        return -1;
    }
}

int gdl_prim_expanded_count(DWORD prim, int count)
{
    if (prim == D3DPT_QUADLIST)
        return (count / 4) * 6;
    if (prim == D3DPT_QUADSTRIP)
        return count >= 4 ? ((count - 2) / 2) * 6 : 0;
    return 0;
}

int gdl_prim_expand(DWORD prim, int count, const uint32_t *in, uint32_t *out)
{
    int n = 0, q;

#define IDX(i) (in ? in[i] : (uint32_t)(i))
    if (prim == D3DPT_QUADLIST) {
        /* Quad a b c d -> triangles a b c, a c d (same winding). */
        for (q = 0; q + 3 < count; q += 4) {
            out[n++] = IDX(q);
            out[n++] = IDX(q + 1);
            out[n++] = IDX(q + 2);
            out[n++] = IDX(q);
            out[n++] = IDX(q + 2);
            out[n++] = IDX(q + 3);
        }
        return n;
    }
    if (prim == D3DPT_QUADSTRIP) {
        /* Quad k uses 2k, 2k+1, 2k+3, 2k+2 (vertices go across the strip). */
        for (q = 0; q + 3 < count; q += 2) {
            out[n++] = IDX(q);
            out[n++] = IDX(q + 1);
            out[n++] = IDX(q + 3);
            out[n++] = IDX(q);
            out[n++] = IDX(q + 3);
            out[n++] = IDX(q + 2);
        }
        return n;
    }
#undef IDX
    {
        unsigned mode;
        int ex;
        return gdl_prim_gl_mode(prim, &mode, &ex) == 0 ? 0 : -1;
    }
}

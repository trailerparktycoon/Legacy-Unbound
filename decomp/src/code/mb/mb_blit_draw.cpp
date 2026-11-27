// code\mb\mb_blit.cpp: the blit drawing functions, corner_hilite, then
// pbBlitSetupDrawRegs to DrawBlitFlatQuad. Not a unit itself: corner_hilite
// and pbBlitSetupDrawRegs are statics their callers reach in this translation
// unit (corner_hilite takes x in ecx, y in eax), so the units include this
// file and cc.py drops the functions outside each range. corner_hilite stays
// asm (parked, docs/matching.md); the copy here only sets how DrawBlit calls it.
extern "C" {
#include "shared/mb_node.h"
#include "mb/mb_font.h"
#include "mb/pb_modules.h"
#include "mb/pb_window.h"
}

#include "mb/g3d_prims.h"

// pb_texture.cpp's block (src/code/mb/pb_texture_rest.cpp); only mip_k here.
struct PBGLOBAL_TEXTURE {
    char pad[0x358];
    void *last_tex;                    // 0x358 (ROMTEX *); keeps mip_k in place on 64-bit builds
    int mip_k;                         // 0x35C
};

// shell3d's vector and colour types; the vector constructors are out of line.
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

extern "C" {
extern g3d lbl_00130498;
extern int nBlit;
extern float HILITE_END_INV;   // mb_blit.6.cpp's statics (statics.txt)
extern float HILITE_FRAC;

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
// so no copy is emitted. The sprite path of DrawBlit calls the out-of-line
// g3d::SetVertexXYZ and g3d::EndPrimitive (mb_blit.5.cpp) as the original
// does; everything else is expanded.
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

// The hilite sweep's brightness at a screen position (0 to 127).
static int corner_hilite(int x, int y)
{
    float s = (x + y) * HILITE_END_INV;
    float t = HILITE_FRAC * 7.0;
    float v;
    double r;

    if (s < 0.5) {
        if (t < 1.0)
            v = t - s * 4.0;
        else if (t < 2.0)
            v = (t - 3.0) * s * 2.0 + 1.0;
        else if (t < 3.0)
            v = ((3.0 - t) * (0.5 - s) + (t - 2.0) * s) * 2.0;
        else if (t < 4.0)
            v = (3.0 - t) * (0.5 - s) * 2.0 + s * 2.0f;
        else if (t < 5.0)
            v = ((3.0 - t) * (0.5 - s) + (5.0 - t) * s) * 2.0;
        else
            v = 0.0f;
    } else {
        s = 1.0 - s;
        if (t < 2.0)
            v = 0.0f;
        else if (t < 3.0)
            v = ((0.5 - s) * (t - 4.0) + s * (t - 2.0)) * 2.0;
        else if (t < 4.0)
            v = ((0.5 - s) * (t - 4.0) + s) * 2.0;
        else if (t < 5.0)
            v = ((0.5 - s) * (t - 4.0) + s * (5.0 - t)) * 2.0;
        else if (t < 6.0)
            v = s * (4.0 - t) * 2.0 + 1.0;
        else
            v = (7.0 - t) - s * 4.0;
    }
    r = v * 127.0;
    if (r < 0.0)
        r = 0.0;
    else if (r > 127.0)
        r = 127.0;
    return (int)r;
}

extern "C" {
extern g3d lbl_00130498;        // g_3d
extern int blit_lastflags;      // mb_blit.6.cpp's statics (statics.txt)
extern int blit_lastzflags;
}

// libgraph's GS ALPHA register: (A - B) * C + D, each 0 = source, 1 = dest,
// 2 = zero. The Xbox port still builds it and turns it into D3D blends.
struct sceGsAlpha {
    unsigned __int64 A : 2;
    unsigned __int64 B : 2;
    unsigned __int64 C : 2;
    unsigned __int64 D : 2;
    unsigned __int64 pad8 : 24;
    unsigned __int64 FIX : 8;
    unsigned __int64 pad40 : 24;
};

struct BLIT_DRAWREGS;
extern "C" void *__cdecl memset(void *, int, unsigned int);
#pragma intrinsic(memset)

enum {
    D3DBLEND_ZERO = 0,
    D3DBLEND_ONE = 1,
    D3DBLEND_SRCALPHA = 0x302,
    D3DBLEND_INVSRCALPHA = 0x303,
    D3DBLEND_DESTALPHA = 0x304,
    D3DBLEND_DESTCOLOR = 0x306,
    D3DBLEND_INVDESTCOLOR = 0x307,
    D3DCMP_EQUAL = 0x202,
    D3DCMP_LESSEQUAL = 0x203,
    D3DCMP_GREATER = 0x204,
    D3DCMP_ALWAYS = 0x207
};

static BLIT_DRAWREGS *pbBlitSetupDrawRegs(unsigned int addr)
{
    g3drenderstate state;

    D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    state = G3D_ALPHATEST;
    if (!(lbl_00130498.mCurrentRenderStateFlags & (1 << G3D_ALPHATEST))) {
        lbl_00130498.mCurrentRenderStateFlags |= 1 << G3D_ALPHATEST;
        g_3dhal.EnableRenderState(state);
    }
    D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
    D3DDevice_SetRenderState(D3DRS_ALPHAREF, 2);
    state = G3D_ZBUFFERING;
    if (!(lbl_00130498.mCurrentRenderStateFlags & (1 << G3D_ZBUFFERING))) {
        lbl_00130498.mCurrentRenderStateFlags |= 1 << G3D_ZBUFFERING;
        g_3dhal.EnableRenderState(state);
    }
    D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    return 0;
}

extern "C" void pbBlitSetDrawRegs(unsigned int flags, unsigned int zflags, unsigned int k)
{
    sceGsAlpha alpha;

    if (flags == blit_lastflags && zflags == blit_lastzflags)
        return;
    pbBlitSetupDrawRegs(0);
    // A memset, not an assignment: cl folds `alpha = 0` into the field
    // writes, where the original masks esi:edi for each blend mode.
    memset(&alpha, 0, sizeof alpha);
    blit_lastzflags = zflags;
    blit_lastflags = flags;
    if (flags & 0x10000) {
        D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_EQUAL);
        D3DDevice_SetRenderState(D3DRS_ALPHAREF, 0);
        D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    } else if (flags & 0x20000) {
        D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_EQUAL);
        D3DDevice_SetRenderState(D3DRS_ALPHAREF, 0xFF);
        D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    } else if (flags & 0x40000) {
        D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_ALWAYS);
        D3DDevice_SetRenderState(D3DRS_ALPHAREF, 2);
        D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ZERO);
    } else {
        D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
        D3DDevice_SetRenderState(D3DRS_ALPHAREF, 2);
        if (zflags & 0x800000) {
            alpha.A = 0;
            alpha.B = 2;
            alpha.D = 1;
            D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
            D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
        } else if (flags & 0x200000) {
            alpha.A = 1;
            alpha.B = 2;
            alpha.D = 2;
            D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ZERO);
            D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_SRCALPHA);
        } else {
            alpha.A = 0;
            alpha.B = 1;
            alpha.D = 1;
            D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
            D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        }
        if (flags & 0x100000) {
            switch (alpha.A) {
            case 0:
                switch (alpha.B) {
                case 1:
                    switch (alpha.D) {
                    case 1:
                        D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
                        D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ZERO);
                        break;
                    case 2:
                        D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
                        D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVDESTCOLOR);
                        break;
                    }
                    break;
                case 2:
                    switch (alpha.D) {
                    case 1:
                        D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
                        D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
                        break;
                    case 2:
                        D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
                        D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ZERO);
                        break;
                    }
                    break;
                }
                break;
            case 1:
                switch (alpha.B) {
                case 1:
                    switch (alpha.D) {
                    case 1:
                        D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ZERO);
                        D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
                        break;
                    case 2:
                        D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ZERO);
                        D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ZERO);
                        break;
                    }
                    break;
                case 2:
                    switch (alpha.D) {
                    case 1:
                        D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_DESTCOLOR);
                        D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
                        break;
                    case 2:
                        D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ZERO);
                        D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
                        break;
                    }
                    break;
                }
                break;
            }
        }
    }
    if (zflags & 0x80)
        lbl_00130498.DisableRenderState(G3D_ZBUFFERWRITES);
    else
        lbl_00130498.EnableRenderState(G3D_ZBUFFERWRITES);
    if ((zflags & 0x40) || (flags & 0x2000))
        D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_ALWAYS);
    else
        D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
}

extern "C" void DrawBlit(blitinst *blit)
{
    PBGLOBAL *pbg_p = pbg;
    int flags;
    int left, top, right, bot;
    int TexWidth, TexHeight;
    float LeftU, RightU, TopV, BottomV;
    float TopRight[4], BotRight[4], BotLeft[4];
    int h;
    int y;
    int r, g, b, a;
    int k;

    if (pbg_p->model_p->info[(int)blit->tex_idx >> 16].unready)
        return;
    k = pbg_p->texture_p->mip_k;
    flags = blit->flags;
    pbBlitSetTexture(blit->tex_idx);
    pbBlitSetDrawRegs(flags, 0, k);
    left = blit->x + pbg_p->blit_p->screen_left;
    right = left + blit->width;
    top = blit->y + pbg_p->blit_p->screen_top;
    bot = top + blit->height;
    SetMultiPassTextureParams(0);
    SetCullMode(0);
    SetPerspectiveMode(0);
    SetViewportHeight(1.0f);
    g3d_EnableRenderState(&g_3d, G3D_ALPHABLENDING);
    pbGetCurrentTextureDim(&TexWidth, &TexHeight);
    LeftU = (blit->s_left + 8) / (float)TexWidth * 0.0625f;
    RightU = (blit->s_right - 4) / (float)TexWidth * 0.0625f;
    TopV = (blit->t_top + 8) / (float)TexHeight * 0.0625f;
    BottomV = (blit->t_bot - 4) / (float)TexHeight * 0.0625f;
    BotLeft[0] = (blit->x * 2) / (float)pbg_p->blit_p->screen_width - 1.0f;
    TopRight[1] = 1.0f - (blit->y * 2) / (float)pbg_p->blit_p->screen_height;
    BotRight[0] = ((blit->x + blit->width) * 2) / (float)pbg_p->blit_p->screen_width - 1.0f;
    BotRight[1] = 1.0f - ((blit->y + blit->height) * 2) / (float)pbg_p->blit_p->screen_height;
    BotRight[2] = (float)blit->z / pbg_p->frame_p->zmax;

    if (flags & 0x10) {
        h = 0;
        SetVertexFormat(h);
        g3d_BeginPrimitive(G3D_TRIANGLESTRIP, 4);

        if (flags & 0x4000) {
            y = pbg_p->blit_p->screen_top + pbg_p->blit_p->screen_height - top;
            h = corner_hilite(left - pbg_p->blit_p->screen_left, y);
        }
        b = ((blit->argb[0] >> 16) & 0xff) + h;
        g = ((blit->argb[0] >> 8) & 0xff) + h;
        r = (blit->argb[0] & 0xff) + h;
        a = (blit->argb[0] >> 24) * 2;
        if (a > 0xff)
            a = 0xff;
        hal_SetVertexRGBA(g3dcolor(r, g, b, a));
        hal_SetVertexUV(vec2(LeftU, TopV));
        hal_SetVertexXYZ(vec3(BotLeft[0], TopRight[1], BotRight[2]));

        if (flags & 0x4000)
            h = corner_hilite(right - pbg_p->blit_p->screen_left, y);
        b = ((blit->argb[1] >> 16) & 0xff) + h;
        g = ((blit->argb[1] >> 8) & 0xff) + h;
        r = (blit->argb[1] & 0xff) + h;
        a = (blit->argb[1] >> 24) * 2;
        if (a > 0xff)
            a = 0xff;
        hal_SetVertexRGBA(g3dcolor(r, g, b, a));
        hal_SetVertexUV(vec2(RightU, TopV));
        hal_SetVertexXYZ(vec3(BotRight[0], TopRight[1], BotRight[2]));

        if (flags & 0x4000) {
            y = pbg_p->blit_p->screen_top + pbg_p->blit_p->screen_height - bot;
            h = corner_hilite(left - pbg_p->blit_p->screen_left, y);
        }
        b = ((blit->argb[2] >> 16) & 0xff) + h;
        g = ((blit->argb[2] >> 8) & 0xff) + h;
        r = (blit->argb[2] & 0xff) + h;
        a = (blit->argb[2] >> 24) * 2;
        if (a > 0xff)
            a = 0xff;
        hal_SetVertexRGBA(g3dcolor(r, g, b, a));
        hal_SetVertexUV(vec2(LeftU, BottomV));
        hal_SetVertexXYZ(vec3(BotLeft[0], BotRight[1], BotRight[2]));

        if (flags & 0x4000)
            h = corner_hilite(right - pbg_p->blit_p->screen_left, y);
        b = ((blit->argb[3] >> 16) & 0xff) + h;
        g = ((blit->argb[3] >> 8) & 0xff) + h;
        r = (blit->argb[3] & 0xff) + h;
        a = (blit->argb[3] >> 24) * 2;
        if (a > 0xff)
            a = 0xff;
        hal_SetVertexRGBA(g3dcolor(r, g, b, a));
        hal_SetVertexUV(vec2(RightU, BottomV));
        hal_SetVertexXYZ(vec3(BotRight[0], BotRight[1], BotRight[2]));
    } else {
        g3dcolor_t SpriteColor;

        SetVertexFormat(2);
        b = (blit->argb[0] >> 16) & 0xff;
        g = (blit->argb[0] >> 8) & 0xff;
        r = blit->argb[0] & 0xff;
        a = (blit->argb[0] >> 24) * 2;
        if (a == 0x100)
            a = 0xff;
        SpriteColor = g3dcolor(r, g, b, a);
        g3d_BeginPrimitive(G3D_TRIANGLESTRIP, 4);
        hal_SetVertexRGBA(SpriteColor);
        hal_SetVertexUV(vec2(LeftU, TopV));
        g_3d.SetVertexXYZ(vec3(BotLeft[0], TopRight[1], BotRight[2]));
        hal_SetVertexRGBA(SpriteColor);
        hal_SetVertexUV(vec2(LeftU, BottomV));
        g_3d.SetVertexXYZ(vec3(BotLeft[0], BotRight[1], BotRight[2]));
        hal_SetVertexRGBA(SpriteColor);
        hal_SetVertexUV(vec2(RightU, TopV));
        g_3d.SetVertexXYZ(vec3(BotRight[0], TopRight[1], BotRight[2]));
        hal_SetVertexRGBA(SpriteColor);
        hal_SetVertexUV(vec2(RightU, BottomV));
        g_3d.SetVertexXYZ(vec3(BotRight[0], BotRight[1], BotRight[2]));
    }
    g_3d.EndPrimitive();
    nBlit++;
}

extern "C" void DrawBlitFlatQuad(blitinst *blit)
{
    PBGLOBAL *pbg_p = pbg;
    float TopRight[4], BotRight[4], BotLeft[4];

    SetMultiPassTextureParams(3);
    SetCullMode(0);
    SetPerspectiveMode(0);
    SetViewportHeight(1.0f);
    SetVertexFormat(3);
    g3d_EnableRenderState(&g_3d, G3D_ALPHABLENDING);
    BotLeft[0] = (blit->x * 2) / (float)pbg_p->blit_p->screen_width - 1.0f;
    TopRight[1] = 1.0f - (blit->y * 2) / (float)pbg_p->blit_p->screen_height;
    BotRight[0] = ((blit->x + blit->width) * 2) / (float)pbg_p->blit_p->screen_width - 1.0f;
    BotRight[1] = 1.0f - ((blit->y + blit->height) * 2) / (float)pbg_p->blit_p->screen_height;
    BotRight[2] = (float)blit->z / pbg_p->frame_p->zmax;
    g3d_BeginPrimitive(G3D_TRIANGLESTRIP, 4);
    hal_SetVertexXYZ(vec3(BotLeft[0], TopRight[1], BotRight[2]));
    hal_SetVertexXYZ(vec3(BotLeft[0], BotRight[1], BotRight[2]));
    hal_SetVertexXYZ(vec3(BotRight[0], TopRight[1], BotRight[2]));
    hal_SetVertexXYZ(vec3(BotRight[0], BotRight[1], BotRight[2]));
    hal_EndPrimitive();
}

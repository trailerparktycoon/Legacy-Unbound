// code\mb\pb_objregs.cpp: the whole retail object, setLmapInfo to pbSetDORegs.
// The file statics take register arguments (cl's custom convention for
// statics it sees every call of), so they only build as they did with their
// callers in one unit.

#include "shared/gdl_static.h"
#include "shell3d/g3d.h"

extern "C" {
#include "mb/pb_modules.h"
#include "mb/pb_window.h"
#include "mb/pb_objregs.h"
}
#include "shared/mb_node.h"

struct LMPINFO {
    unsigned int lm_test;              // 0x00
    unsigned int lm_alpha;             // 0x04
    DBLWORD lm_tex0;                   // 0x08
};

struct PRMINFO {
    float node_red;                    // 0x00
    float node_green;                  // 0x04
    float node_blue;                   // 0x08
    float node_alpha;                  // 0x0C
    float tx_shift_muls;               // 0x10
    float tx_shift_mult;               // 0x14
    float tx_shift_adds;               // 0x18
    float tx_shift_addt;               // 0x1C
    DBLWORD alpha;                     // 0x20
    float zmod;                        // 0x28
    unsigned int pad;                  // 0x2C
    unsigned int test;                 // 0x30
    unsigned int prim;                 // 0x34
    float ambient_add;                 // 0x38
    float intensity;                   // 0x3C
};

struct TEXINFO {
    DBLWORD tex1;                      // 0x00
    unsigned int nregs;                // 0x08
    unsigned int pad;                  // 0x0C
    DBLWORD tex0;                      // 0x10
    unsigned int jump0;                // 0x18
    unsigned int jump1;                // 0x1C
};

struct OBJINFO {
    unsigned int nlights;              // 0x00
    uintptr_t light_ptr;               // 0x04
    unsigned int ctrl;                 // 0x08
    unsigned int dbmode;               // 0x0C
    struct mbnode *node;               // 0x10
};

struct OBJECTINFO {
    LMPINFO lmap;                      // 0x00
    PRMINFO prim;                      // 0x10
    TEXINFO tex;                       // 0x50
    OBJINFO obj;                       // 0x70
    unsigned __int64 regs[5];          // 0x88
    unsigned char reg_nums[8];         // 0xB0
    int nregs;                         // 0xB8
    int send_prim;                     // 0xBC
    int o_zmod;                        // 0xC0
    int o_texidx;                      // 0xC4
    int o_lodk;                        // 0xC8
    int o_lm_m_idx;                    // 0xCC
    int o_zatr_flags;                  // 0xD0
    int o_clamp;                       // 0xD4
    unsigned __int64 *o_clamp_ptr;     // 0xD8
    float o_ambient_add;               // 0xDC
    int o_chrome_mtx;                  // 0xE0
    int o_alt_tex;                     // 0xE4
    int o_texshift;                    // 0xE8
    ROMTEXSHIFT *o_texsh_tex;          // 0xEC
    ROMTEXSHIFT *o_texsh_obj;          // 0xF0
};
typedef char OBJECTINFO_rdb_check[sizeof(OBJECTINFO) <= PB_RDB_QWORDS * 8 ? 1 : -1];

/* pb_objregs' chrome and tex-shift debug block (hdb) */
struct PBCHROMEDEBUG {
    int enable;                        // 0x00
    int chrome_all;                    // 0x04
    int chrome_barrel;                 // 0x08
    int barrel_target;                 // 0x0C
    int chrome_powerups;               // 0x10
    int texshift_per_camera;           // 0x14
    int texshift_per_obj;              // 0x18
    int lookat_per_obj;                // 0x1C
    int use_inverse_mtx;               // 0x20
    int renormalize;                   // 0x24
    int use_acos_approx;               // 0x28
    float pitch_mul;                   // 0x2C
    float yaw_mul;                     // 0x30
    float tex_muls;                    // 0x34
    float tex_mult;                    // 0x38
    int print_enable;                  // 0x3C
    int print_mask;                    // 0x40
    int print_count;                   // 0x44
};

struct PBGLOBAL_TEXTURE {
    char pad[0x358];
    void *last_tex;                    // 0x358 (ROMTEX *); keeps the filters in place on 64-bit builds
    int mip_k;                         // 0x35C
    int mip_l;                         // 0x360
    int mip_minfilter;                 // 0x364
    int mip_magfilter;                 // 0x368
};

/* shell3d's vector and colour types and the g3d inlines the file expands */
struct vec2_s {
    float r[2];
};
struct vec3_s {
    float r[3];
};
class vec2 : public vec2_s {
public:
    vec2(float, float);
};
class vec3 : public vec3_s {
public:
    vec3(float, float, float);
};
union g3dcolor_t {
    unsigned char rgba[4];
    unsigned int raw;
};
static __forceinline void hal_SetVertexRGBA(g3dhal *h, unsigned char *rgba)
{
    g3dcolor_t c;
    c.rgba[0] = rgba[2];
    c.rgba[1] = rgba[1];
    c.rgba[2] = rgba[0];
    c.rgba[3] = rgba[3];
    *(unsigned int *)((char *)h->m_pCurrentWriteStreamVert + h->m_iVertRGBAOffset) = c.raw;
}

static __forceinline void hal_SetVertexUV(g3dhal *h, float *uv)
{
    *(float *)((char *)h->m_pCurrentWriteStreamVert + h->m_iVertUV0Offset) = uv[0];
    *(float *)((char *)h->m_pCurrentWriteStreamVert + h->m_iVertUV0Offset + 4) = uv[1];
}

static __forceinline void hal_SetVertexUV1(g3dhal *h, float *uv)
{
    *(float *)((char *)h->m_pCurrentWriteStreamVert + h->m_iVertUV1Offset) = uv[0];
    *(float *)((char *)h->m_pCurrentWriteStreamVert + h->m_iVertUV1Offset + 4) = uv[1];
}

static __forceinline void hal_SetVertexXYZ(g3dhal *h, float *xyz)
{
    *(vec3_s *)((char *)h->m_pCurrentWriteStreamVert + h->m_iVertXYZOffset) = *(vec3_s *)xyz;
}

static __forceinline void hal_SelectNextWriteStreamVertex(g3dhal *h)
{
    h->m_pCurrentWriteStreamVert = (char *)h->m_pCurrentWriteStreamVert + h->m_iCurrentVertStride;
}

extern "C" int lbl_00114510[][2];      /* per primitive type: vertices per primitive, extra */
extern "C" HRESULT __stdcall D3DDevice_DrawVertices(DWORD PrimitiveType, unsigned int StartVertex,
                                                    unsigned int VertexCount);

static __forceinline void hal_EndPrimitive(g3ddx8hal *h)
{
    D3DDevice_DrawVertices(h->m_iCurPrimitiveType, h->m_iCurrentBaseVertexOffset / h->m_iCurrentVertStride,
                           lbl_00114510[h->m_iCurPrimitiveType][0] * h->m_iCurPrimitiveCount +
                               lbl_00114510[h->m_iCurPrimitiveType][1]);
    h->m_iCurrentBaseVertexOffset = h->m_iCurrentTopVertexOffset;
}

extern "C" g3d lbl_00130498;
#define g_3d lbl_00130498

static __forceinline void g3d_EnableRenderState(g3d *t, const g3drenderstate &stateflag)
{
    if (!(t->mCurrentRenderStateFlags & (1 << stateflag))) {
        t->mCurrentRenderStateFlags |= 1 << stateflag;
        g_3dhal.EnableRenderState(stateflag);
    }
}

static __forceinline void g3d_DisableRenderState(g3d *t, const g3drenderstate &stateflag)
{
    unsigned int flag = t->mCurrentRenderStateFlags & (1 << stateflag);

    if (flag) {
        t->mCurrentRenderStateFlags &= ~flag;
        g_3dhal.DisableRenderState(stateflag);
    }
}

#ifdef PB_OBJREGS_BSS
/* The object's .bss, in address order: the unit that defines
 * PB_OBJREGS_BSS owns it, and statics.txt exports its statics. The
 * statics nothing here uses (rdb, ac_prmodecont, spidxobj) stay external,
 * since cl would not emit them. */
extern "C" {
static DBLWORD sAlpha = {0};
static float sChromeT[4] = {0};
unsigned short BlitId = 0;
int BlitTex = 0;
unsigned short LastId = 0;
static DBLWORD sObjTex1 = {0};
int BlitModel = 0;
sGFXEnvironment_t sNextEnv = {0};
static unsigned int sLightMapAlpha = 0;
sGFXEnvironment_t sEnv = {0};
static float sZMod = 0;
unsigned __int64 rdb[PB_RDB_QWORDS] = {0};      /* struct OBJECTINFOw */
static float sTest = 0;
static float sChromeS[4] = {0};
static float sColor[4] = {0};
sGFXEnvironment_t sNextLMEnv = {0};
sGFXEnvironment_t sLMEnv = {0};
int LastTex = 0;
static float sZMod1 = 0;
int LastModel = 0;
static DBLWORD sObjTex0 = {0};
static unsigned int sLightMapTest = 0;
static unsigned int sPrim = 0;
static DBLWORD sLightMapTex0 = {0};
static sVertInfo sVertBuffer[0xc8] = {0};
int ValidObj = 0;
int lbl_0015090C = 0;
int lbl_00150910 = 0;
int lbl_00150914 = 0;
int ac_prmodecont = 0;
int spidxobj = 0;
static char sLightMapOn = 0;
static char sDoChrome = 0;
static PBPOSLIGHTVU *sPointLights = 0;
static int sNumPointLights = 0;
static float sAmbientAdd = 0;
static int sCtrl = 0;
int pb_show_light_lines = 0;
int pb_show_norm_lines = 0;
static volatile unsigned short LowChunk = 0;
static volatile unsigned short LowVert = 0;
float k2PI_00150944 = 0;
PBPOSLIGHTVU lbl_00150948[PB_NPOSLIGHTS] = {0};
int lbl_00150AC8 = 0;
}
#endif

/* file statics and globals: the .bss ones by their names, the .data ones * keep their lbl_ names (PDB names here) */
extern "C" unsigned int lbl_0012F628;
#define pb_lm_tex_alpha_reg lbl_0012F628
extern "C" OBJECTINFO *lbl_0012F62C;
#define pb_obj_info lbl_0012F62C
extern "C" PBCHROMEDEBUG *lbl_0012F738;
#define pb_debug_chrome lbl_0012F738
extern "C" int lbl_0012F760;
#define sActualZTestFunc lbl_0012F760
extern "C" unsigned char lbl_0012F950[4];
#define clampval lbl_0012F950          /* setTexInfo's GDL_STATIC */
extern "C" ROMTEXSHIFT lbl_0012F954;
#define texsh_def lbl_0012F954         /* setTexShift's GDL_STATIC */
#ifndef PB_OBJREGS_BSS
extern "C" int lbl_00150910;
#endif
#define CurVertexFormat lbl_00150910
#ifndef PB_OBJREGS_BSS
extern "C" int lbl_00150914;
#endif
#define CurCullMode lbl_00150914
extern "C" DWORD lbl_0012F964[3];
#define CullModes lbl_0012F964         /* SetCullMode's static D3DCULL table */
#ifndef PB_OBJREGS_BSS
extern "C" int lbl_00150AC8;
#endif
#define CurMode lbl_00150AC8           /* SetPerspectiveMode's static */
extern "C" float lbl_00132AC8[4][4];   /* the orthographic projection */
extern "C" float lbl_0012F970;
#define CurPercentage lbl_0012F970     /* SetViewportHeight's static */
#ifndef PB_OBJREGS_BSS
extern "C" int lbl_0015090C;
#endif
#define CurStyle lbl_0015090C          /* SetMultiPassTextureParams' static */

#ifndef PB_OBJREGS_BSS
extern "C" sGFXEnvironment_t sNextEnv, sEnv, sNextLMEnv, sLMEnv;
extern "C" int LastModel, LastTex, BlitModel, BlitTex;
extern "C" unsigned short LastId, BlitId;
extern "C" float sChromeS[4], sChromeT[4];
#endif

extern "C" char lbl_0012F764[], lbl_0012F788[], lbl_0012F7B0[], lbl_0012F7B4[], lbl_0012F7B8[],
    lbl_0012F7D8[], lbl_0012F7F8[], lbl_0012F81C[], lbl_0012F83C[], lbl_0012F860[], lbl_0012F880[],
    lbl_0012F8A4[], lbl_0012F8C4[], lbl_0012F8E8[], lbl_0012F908[], lbl_0012F92C[];

extern "C" ROMTEXSHIFT MB_tex_shift_tex[0x40];
extern "C" ROMTEXSHIFT MB_tex_shift_node[0x40];
extern "C" int pb_default_tex_idx;
extern "C" float ScreenHeightScale;
extern "C" float PersMat[4][4];
extern "C" D3DVIEWPORT8 DefaultViewport;

extern "C" void FatalErrorC(char *fmt, int code);
extern "C" void AudioEndGame(void); /* the folded empty debug print */
#define pbPrintf ((void (*)(const char *, ...))AudioEndGame)

extern "C" void sceVu0InversMatrix(float (*m0)[4], float (*m1)[4]);
extern "C" void sceVu0CopyVector(float *v0, float *v1);
extern "C" void sceVu0SubVector(float *v0, float *v1, float *v2);
extern "C" void sceVu0OuterProduct(float *v0, float *v1, float *v2);
extern "C" void sceVu0Normalize(float *v0, float *v1);
extern "C" void pbApplySRMatrix(float *v0, float *v1, float (*m)[4]);
extern "C" void pbApplyMatrix(float *v0, float *v1, float (*m)[4]);
extern "C" float pbVec3LenSq(float *v);
void pbSetTexture(unsigned int texidx, unsigned char lm);

extern "C" void __stdcall D3DDevice_SetTextureState_TexCoordIndex(DWORD Stage, DWORD Value);

extern "C" double atan(double);
extern "C" double atan2(double, double);
extern "C" double sqrt(double);
#pragma intrinsic(atan, atan2, sqrt)

GDL_STATIC void setLmapInfo(OBJECTINFO *oi, int model, int lmidx)
{
    oi->lmap.lm_test = 0x5c000;
    oi->lmap.lm_alpha = 0x89;
    oi->prim.alpha.u32[0] = pb_lm_tex_alpha_reg;
    sNextLMEnv.TexIdx = (model << 16) | (lmidx & 0xffff);
    sNextLMEnv.AlphaTestOn = 0;
    sNextLMEnv.AlphaTestVal = 0;
    sNextLMEnv.SrcAlpha = 0;
    sNextLMEnv.DstAlpha = 0x302;
    sNextLMEnv.AlphaTestFunc = 0x200;
    sNextLMEnv.ZTestOn = 1;
    sNextLMEnv.ZTestFunc = 0x203;
    sNextEnv.SrcAlpha = 0x302;
    sNextEnv.DstAlpha = 0x303;
}

GDL_STATIC void setTexInfo(OBJECTINFO *oi, const unsigned int texidx, int lodk)
{
    PBGLOBAL *pbg_p = pbg;
    MODELHEADER *h = pbg_p->model_p->info[texidx >> 16].header;
    unsigned int idx = texidx & 0xffff;
    ROMTEX *rt = &h->romtexs[idx];
    int n = oi->nregs;
    unsigned int bits;
    int clamp;

    if (rt->Flags & 0x100) {
        h = pbg_p->model_p->info[0].header;
        rt = &h->romtexs[pb_default_tex_idx];
        bits = h->texbits[pb_default_tex_idx];
    } else {
        bits = h->texbits[idx];
    }
    if (!bits)
        FatalErrorC(lbl_0012F764, 0x800000);
    oi->reg_nums[n] = 0x3f;
    sNextEnv.TexIdx = texidx;
    n++;
    clamp = clampval[(rt->Flags >> 2) & 3];
    if (oi->o_clamp != clamp) {
        oi->o_clamp = clamp;
        oi->o_clamp_ptr = &oi->regs[n];
        *oi->o_clamp_ptr = clamp;
        oi->reg_nums[n] = 8;
        n++;
    }
    oi->tex.tex1.u32[0] =
        ((pbg_p->texture_p->mip_minfilter & 1) << 1 | pbg_p->texture_p->mip_magfilter) << 5;
    oi->nregs = n;
    if (rt->Flags & 0x40) {
        oi->send_prim = 4;
        oi->o_texsh_tex = &MB_tex_shift_tex[rt->TexShiftIdx];
    } else if (oi->o_texsh_tex) {
        oi->send_prim = 4;
        oi->o_texsh_tex = 0;
    }
}

GDL_STATIC void setTexShift(OBJECTINFO *oi, ROMTEXSHIFT *t, ROMTEXSHIFT *o, int chrome)
{
    PBGLOBAL *g = pbg;
    int n_texshift = 1;
    int mask = 0;
    float u, v;

    if (pb_debug_chrome->print_count == 0)
        mask = pb_debug_chrome->print_mask;
    if (!t) {
        if (!o) {
            if (!chrome) {
                if (!oi->o_texshift)
                    return;
                n_texshift = 0;
            }
            t = &texsh_def;
        } else {
            t = o;
        }
    }
    if (chrome) {
        if (!pb_debug_chrome->texshift_per_camera && !pb_debug_chrome->texshift_per_obj) {
            g->cwin_p->cam_yaw = 0;
            g->cwin_p->cam_pitch = 0;
        }
        u = pb_debug_chrome->tex_muls * t->uscale * 0.5f;
        v = pb_debug_chrome->tex_mult * t->vscale * 0.5f;
        oi->prim.tx_shift_muls = u;
        oi->prim.tx_shift_mult = v;
        oi->prim.tx_shift_adds = g->cwin_p->cam_yaw * pb_debug_chrome->yaw_mul + t->uadd + u;
        oi->prim.tx_shift_addt = g->cwin_p->cam_pitch * pb_debug_chrome->pitch_mul + t->vadd + v;
        if (mask & 0x800)
            pbPrintf(lbl_0012F788, oi->prim.tx_shift_muls, oi->prim.tx_shift_mult,
                     oi->prim.tx_shift_adds, oi->prim.tx_shift_addt);
        if (mask & 0x1000)
            pbPrintf(lbl_0012F7B0);
    } else {
        oi->prim.tx_shift_muls = t->uscale * 256.0f;
        oi->prim.tx_shift_mult = t->vscale * 256.0f;
        oi->prim.tx_shift_adds = t->uadd;
        oi->prim.tx_shift_addt = t->vadd;
    }
    oi->o_texshift = n_texshift;
}

GDL_STATIC void setPrimColor(OBJECTINFO *oi, int zatr_flags, struct mbnode *node)
{
    PBGLOBAL_ATTRIBUTE *att = pbg->attribute_p;
    PB_LIGHTMOD *lm;
    float add = 1.0f;
    float scale;

    if (zatr_flags & 0x2000) {
        lm = &att->lmod_lmap;
    } else if (zatr_flags & 0x5000) {
        lm = &att->lmod_noshade;
        oi->obj.ctrl |= 1;
    } else {
        lm = &att->lmod_dlights;
        add = 0.0f;
        oi->obj.ctrl &= ~1;
    }
    oi->prim.ambient_add = node->ambient_add + lm->ambient_add + add;
    if (zatr_flags & 0x100) {
        scale = lm->scale * (128.0f / 255.0f);
        oi->prim.node_red = (unsigned char)(node->color >> 16) * scale;
        oi->prim.node_green = ((unsigned char *)&node->color)[1] * scale;
        oi->prim.node_blue = (node->color & 0xff) * scale;
        oi->obj.ctrl |= 8;
        oi->send_prim = 4;
    } else {
        scale = lm->scale * 128.0f;
        oi->obj.ctrl &= ~8;
        oi->prim.node_red = scale;
        oi->send_prim = 4;
        oi->prim.node_blue = scale;
        oi->prim.node_green = scale;
    }
}

GDL_STATIC void setPrimAlpha(OBJECTINFO *oi, int zatr_flags, struct mbnode *node)
{
    if (zatr_flags & 0x100600) {
        oi->prim.node_alpha = node->alpha;
        oi->obj.ctrl |= 0x10;
        oi->send_prim = 4;
    } else {
        oi->obj.ctrl &= ~0x10;
        oi->prim.node_alpha = 255.0f;
        oi->send_prim = 4;
    }
}

GDL_STATIC unsigned int *setChrome(OBJECTINFO *oi, unsigned int *ptr, struct mbnode *node, float (*mtx)[4])
{
    PBGLOBAL *g = pbg;
    float world_up[4];
    float right[4];
    float look[4];
    float world_right[4];
    float imtx[4][4];
    float world_look[4];
    float up[4];
    int print = 0;

    sceVu0InversMatrix(imtx, mtx);
    if (pb_debug_chrome->print_enable) {
        if (++pb_debug_chrome->print_count > 20) {
            pb_debug_chrome->print_count = 0;
            print = pb_debug_chrome->print_mask;
            if (print)
                pbPrintf(lbl_0012F7B4);
        }
    } else {
        pb_debug_chrome->print_count = 1;
    }
    if (pb_debug_chrome->lookat_per_obj) {
        sceVu0SubVector(look, g->cwin_p->cam_pos, mtx[3]);
        sceVu0OuterProduct(right, look, g->cwin_p->cam_up);
        sceVu0OuterProduct(up, right, look);
        if (print) {
            if (print & 1)
                pbPrintf(lbl_0012F7B8, look[0], look[1], look[2]);
            if (print & 0x40)
                pbPrintf(lbl_0012F7D8, up[0], up[1], up[2]);
            if (print & 2)
                pbPrintf(lbl_0012F7F8, right[0], right[1], right[2]);
        }
    } else {
        right[0] = 1.0f;
        right[1] = 0;
        right[2] = 0;
        up[0] = 0;
        up[1] = 1.0f;
        up[2] = 0;
        if (pb_debug_chrome->use_inverse_mtx) {
            pbApplySRMatrix(right, right, g->cwin_p->icamera);
            pbApplySRMatrix(up, up, g->cwin_p->icamera);
        } else {
            pbApplySRMatrix(right, right, g->cwin_p->camera);
            pbApplySRMatrix(up, up, g->cwin_p->camera);
        }
        if (print) {
            if (print & 0x80)
                pbPrintf(lbl_0012F81C, up[0], up[1], up[2]);
            if (print & 4)
                pbPrintf(lbl_0012F83C, right[0], right[1], right[2]);
        }
    }
    if (pb_debug_chrome->renormalize) {
        sceVu0Normalize(right, right);
        sceVu0Normalize(up, up);
        sceVu0Normalize(look, look);
    }
    if (pb_debug_chrome->texshift_per_obj) {
        sceVu0CopyVector(world_right, right);
        sceVu0CopyVector(world_up, up);
        sceVu0CopyVector(world_look, look);
    }
    if (pb_debug_chrome->use_inverse_mtx) {
        pbApplySRMatrix(right, right, imtx);
        pbApplySRMatrix(up, up, imtx);
    } else {
        pbApplySRMatrix(right, right, mtx);
        pbApplySRMatrix(up, up, mtx);
    }
    if (print) {
        if (print & 0x100)
            pbPrintf(lbl_0012F860, up[0], up[1], up[2]);
        if (print & 8)
            pbPrintf(lbl_0012F880, right[0], right[1], right[2]);
    }
    sceVu0Normalize(right, right);
    sceVu0Normalize(up, up);
    if (print) {
        if (print & 0x200)
            pbPrintf(lbl_0012F8A4, up[0], up[1], up[2]);
        if (print & 0x10)
            pbPrintf(lbl_0012F8C4, right[0], right[1], right[2]);
        if (print & 0x400)
            pbPrintf(lbl_0012F8E8, up[0], up[1], up[2]);
        if (print & 0x20)
            pbPrintf(lbl_0012F908, right[0], right[1], right[2]);
    }
    sceVu0CopyVector(sChromeS, right);
    sceVu0CopyVector(sChromeT, up);
    if (oi->o_clamp) {
        if (oi->o_clamp_ptr) {
            *oi->o_clamp_ptr = 0;
        } else {
            oi->o_clamp_ptr = &oi->regs[oi->nregs];
            *oi->o_clamp_ptr = 0;
            oi->reg_nums[oi->nregs] = 8;
            oi->nregs++;
        }
        oi->o_clamp = 0;
    }
    oi->send_prim = 4;
    if (pb_debug_chrome->texshift_per_obj) {
        g->cwin_p->cam_pitch = (float)atan(world_look[1] / (float)sqrt(world_look[0] * world_look[0] +
                                                                world_look[2] * world_look[2]));
        g->cwin_p->cam_yaw = (float)atan2(world_look[0], world_look[2]);
        if (print & 0x2000)
            pbPrintf(lbl_0012F92C, (int)(g->cwin_p->cam_yaw * 57.29577950560105),
                     (int)(g->cwin_p->cam_pitch * 57.29577950560105));
        g->cwin_p->cam_pitch *= 0.31830988614222805;
        g->cwin_p->cam_yaw *= 0.15915494307111402;
    }
    return 0;
}

GDL_STATIC void setupKeepA(OBJECTINFO *oi, int altidx)
{
    oi->lmap.lm_test = 0x5c000;
    oi->lmap.lm_alpha = 0x44;
    int model = altidx >> 16;

    sNextLMEnv.TexIdx = (model << 16) | (altidx & 0xffff);
    sNextLMEnv.AlphaTestOn = 0;
    sNextLMEnv.AlphaTestVal = 0;
    sNextLMEnv.SrcAlpha = 0x302;
    sNextLMEnv.DstAlpha = 0x303;
    sNextLMEnv.AlphaTestFunc = 0x200;
    sNextLMEnv.ZTestOn = 1;
    sNextLMEnv.ZTestFunc = 0x203;
}

#ifndef PB_OBJREGS_BSS
extern "C" PBPOSLIGHTVU lbl_00150948[PB_NPOSLIGHTS]; /* pbSetupPosLights' static list */
#endif

extern "C" int pbSetupPosLights(unsigned int *ptr, struct mbnode *node, float (*mtx)[4],
                                float bnd_rad)
{
    PBGLOBAL *g = pbg;
    float imtx[4][4];
    int cnt;
    int i;
    PBPOSLIGHTVU *src;
    OBJECTINFO *oi;
    float dist, r;

    sceVu0InversMatrix(imtx, mtx);
    cnt = 0;
    i = 0;
    if (i < g->attribute_p->nplights) {
        for (; i < g->attribute_p->nplights; i++) {
            src = &g->attribute_p->plights_vu[i];
            pbApplyMatrix(lbl_00150948[cnt].pos, src->pos, imtx);
            dist = pbVec3LenSq(lbl_00150948[cnt].pos);
            r = bnd_rad + g->attribute_p->plights_radius[i];
            if (dist < r * r) {
                sceVu0CopyVector(lbl_00150948[cnt].color, src->color);
                lbl_00150948[cnt].pos[3] = src->pos[3];
                cnt++;
            }
            if (cnt >= PB_NPOSLIGHTS)
                break;
        }
    }
    if (cnt) {
        oi = pb_obj_info;
        oi->obj.light_ptr = (uintptr_t)lbl_00150948;
        oi->obj.nlights = cnt;
        return 0;
    }
    oi = pb_obj_info;
    oi->obj.light_ptr = 0;
    oi->obj.nlights = 0;
    return 0;
}

extern "C" void pbResetDORegs(void)
{
    OBJECTINFO *oi = pb_obj_info;

    oi->o_texidx = -1;
    oi->o_lodk = -256;
    oi->o_lm_m_idx = -1;
    oi->o_zatr_flags = -1;
    oi->o_clamp = -1;
    oi->o_clamp_ptr = 0;
    oi->o_texshift = 1;
    oi->o_ambient_add = 0;
    oi->o_zmod = 0;
    oi->o_chrome_mtx = 0;
    oi->o_alt_tex = 0;
    oi->send_prim = 4;
    oi->prim.node_red = 128.0f;
    oi->prim.node_blue = 128.0f;
    oi->prim.node_green = 128.0f;
    oi->prim.tx_shift_muls = 256.0f;
    oi->prim.tx_shift_mult = 256.0f;
    oi->prim.node_alpha = 255.0f;
    oi->prim.tx_shift_adds = 0;
    oi->prim.tx_shift_addt = 0;
    oi->prim.alpha.u32[0] = -1;
    oi->prim.alpha.u32[1] = -1;
    oi->prim.test = -1;
    oi->prim.zmod = 0;
    oi->prim.pad = 0;
    oi->prim.ambient_add = 0;
    oi->prim.intensity = 1.0f;
    oi->prim.prim = 0x302c4000;
    oi->obj.nlights = 0;
    oi->obj.light_ptr = 0;
    oi->obj.ctrl = 0;
    oi->obj.dbmode = 0;
    oi->obj.node = 0;
    oi->lmap.lm_test = -1;
    oi->lmap.lm_alpha = -1;
    oi->lmap.lm_tex0.u32[0] = -1;
    oi->lmap.lm_tex0.u32[1] = -1;
    oi->tex.tex0.u32[0] = -1;
    oi->tex.tex0.u32[1] = -1;
    oi->tex.tex1.u32[0] = -1;
    oi->tex.tex1.u32[1] = -1;
    oi->tex.nregs = 0;
    oi->tex.pad = 0;
}

extern "C" void pbInitDORegs(void)
{
    pbResetDORegs();
}

extern "C" void SetVertexFormat(int Style)
{
    if (Style != CurVertexFormat)
        CurVertexFormat = Style;
}

static void setPrimInfo(OBJECTINFO *oi, int zatr_flags, int zatr_xor, struct mbnode *node)
{
    if (zatr_xor & 0x80) {
        unsigned __int64 zbuf = pbg->cfrm_p->c1_zbuf[0] & 0xffffffff;
        g3drenderstate s;

        if (zatr_flags & 0x80)
            zbuf |= (unsigned __int64)1 << 32;
        s = G3D_ZBUFFERWRITES;
        if (zatr_flags & 0x80)
            g3d_DisableRenderState(&g_3d, s);
        else
            g3d_EnableRenderState(&g_3d, s);
        D3DDevice_SetRenderState(D3DRS_ZFUNC, sActualZTestFunc);
        oi->regs[oi->nregs] = zbuf;
        oi->reg_nums[oi->nregs] = 0x4e;
        oi->nregs++;
    }
    if (zatr_xor & 0x40) {
        int f = zatr_flags & 0x40;

        oi->prim.test = f ? 0x3001d : 0x5001d;
        oi->send_prim = 4;
        sNextEnv.AlphaTestOn = 1;
        sNextEnv.AlphaTestVal = 2;
        sNextEnv.ZTestOn = 1;
        sNextEnv.AlphaTestFunc = 0x204;
        sNextEnv.ZTestFunc = (f != 0) * 4 + 0x203;
    }
    if (!(oi->obj.ctrl & 2)) {
        int f = zatr_flags & 0x800000;
        unsigned __int64 a = (f != 0) * 4 + 0x44;

        if (oi->prim.alpha.d != a) {
            sNextEnv.SrcAlpha = 0x302;
            sNextEnv.DstAlpha = 1;
            if (!f)
                sNextEnv.DstAlpha = 0x303;
            oi->prim.alpha.d = a;
            oi->send_prim = 4;
        }
    }
}

/* the D3D8 inline: combiner stages set the combiners dirty flag */
static __forceinline void SetTSS(DWORD Stage, int Type, DWORD Value)
{
    D3D__DirtyFlags |= 0x800;
    D3D__TextureState[Stage][Type] = Value;
}

extern "C" void SetMultiPassTextureParams(int Style)
{
    int OldStyle;
    unsigned char Stage;

    if (Style == CurStyle)
        return;
    OldStyle = CurStyle;
    CurStyle = Style;
    Stage = 1;
    switch (Style) {
    case 1:
        SetTSS(1, 14, 1);
        SetTSS(1, 15, 3);
        SetTSS(1, 12, 14);
        SetTSS(1, 16, 3);
        D3DDevice_SetTextureState_TexCoordIndex(1, 1);
        Stage = 2;
        break;
    case 2:
        SetTSS(1, 14, 2);
        SetTSS(1, 15, 0);
        SetTSS(1, 12, 5);
        SetTSS(1, 16, 4);
        D3DDevice_SetTextureState_TexCoordIndex(1, 0);
        Stage = 2;
        break;
    case 3:
        SetTSS(0, 16, 3);
        SetTSS(0, 12, 3);
        break;
    }
    if (OldStyle == 3) {
        SetTSS(0, 16, 4);
        SetTSS(0, 12, 5);
    }
    SetTSS(Stage, 16, 1);
    SetTSS(Stage, 12, 1);
}

extern "C" void SetCullMode(int Style)
{
    if (Style != CurCullMode) {
        CurCullMode = Style;
        D3DDevice_SetRenderState_CullMode(CullModes[Style]);
    }
}

extern "C" void SetPerspectiveMode(int Style)
{
    if (Style != CurMode) {
        CurMode = Style;
        if (Style == 0)
            D3DDevice_SetTransform(1, (const D3DMATRIX *)lbl_00132AC8);
        else
            D3DDevice_SetTransform(1, (const D3DMATRIX *)PersMat);
    }
}

extern "C" void SetViewportHeight(float PercentageOfFull)
{
    D3DVIEWPORT8 Viewport;

    if (PercentageOfFull != CurPercentage) {
        CurPercentage = PercentageOfFull;
        Viewport = DefaultViewport;
        Viewport.Height = (DWORD)(DefaultViewport.Height * PercentageOfFull);
        D3DDevice_SetViewport(&Viewport);
    }
}

GDL_STATIC void sSetGFXEnv(const sGFXEnvironment_t *Env)
{
    pbSetTexture(Env->TexIdx, 0);
    if (Env->ZTestOn)
        g3d_EnableRenderState(&g_3d, G3D_ZBUFFERING);
    else
        g3d_DisableRenderState(&g_3d, G3D_ZBUFFERING);
    if (Env->AlphaTestOn)
        g3d_EnableRenderState(&g_3d, G3D_ALPHATEST);
    else
        g3d_DisableRenderState(&g_3d, G3D_ALPHATEST);
    if (Env->AlphaBlendOn)
        g3d_EnableRenderState(&g_3d, G3D_ALPHABLENDING);
    else
        g3d_DisableRenderState(&g_3d, G3D_ALPHABLENDING);
    D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, Env->AlphaTestFunc);
    D3DDevice_SetRenderState(D3DRS_ALPHAREF, Env->AlphaTestVal);
    D3DDevice_SetRenderState(D3DRS_ZFUNC, Env->ZTestFunc);
    char blend = Env->AlphaBlendOn;
    sActualZTestFunc = Env->ZTestFunc;
    if (blend) {
        D3DDevice_SetRenderState(D3DRS_SRCBLEND, Env->SrcAlpha);
        D3DDevice_SetRenderState(D3DRS_DESTBLEND, Env->DstAlpha);
    }
}

GDL_STATIC void sFlushSubVertBuffer(int NumVerts, sVertInfo *Buffer)
{
    int i;

    if (NumVerts < 3)
        return;
    SetCullMode((unsigned char)Buffer->IsAFrontFace + 1);
    g_3dhal.BeginPrimitive(G3D_TRIANGLESTRIP, NumVerts);
    for (i = 0; i < NumVerts; i++) {
        hal_SetVertexRGBA(&g_3dhal, Buffer[i].Color);
        hal_SetVertexUV(&g_3dhal, vec2(Buffer[i].UV[0][0], Buffer[i].UV[0][1]).r);
        if (CurVertexFormat == 1)
            hal_SetVertexUV1(&g_3dhal, vec2(Buffer[i].UV[1][0], Buffer[i].UV[1][1]).r);
        hal_SetVertexXYZ(&g_3dhal, vec3(Buffer[i].Pt3d[0], Buffer[i].Pt3d[1], Buffer[i].Pt3d[2]).r);
        hal_SelectNextWriteStreamVertex(&g_3dhal);
    }
    hal_EndPrimitive(&g_3dhal);
}

GDL_STATIC void sFlushVertBuffer(int NumVerts, sVertInfo *Buffer)
{
    int Start = 0;
    int i;

    for (i = 0; i < NumVerts; i++) {
        if (Buffer[i].Cull && i - Start > 1) {
            sFlushSubVertBuffer(i - Start, &Buffer[Start]);
            Start = i - 1;
        }
    }
    sFlushSubVertBuffer(NumVerts - Start, &Buffer[Start]);
}

/* sDrawGeom's file statics and the fakeps2/optmath calls it makes */
#ifndef PB_OBJREGS_BSS
extern "C" DBLWORD sObjTex0, sObjTex1, sAlpha, sLightMapTex0;
extern "C" float sZMod, sZMod1, sTest, sAmbientAdd;
extern "C" unsigned int sPrim, sLightMapTest, sLightMapAlpha;
extern "C" float sColor[4];
extern "C" sVertInfo sVertBuffer[0xc8];
extern "C" int ValidObj;
extern "C" char sLightMapOn, sDoChrome;
extern "C" PBPOSLIGHTVU *sPointLights;
extern "C" int sNumPointLights;
extern "C" int sCtrl;
extern "C" volatile unsigned short LowChunk, LowVert;
#endif
extern "C" volatile unsigned short lbl_0012F940, lbl_0012F944, lbl_0012F948, lbl_0012F94C;
#define LowId lbl_0012F940
#define HighId lbl_0012F944
#define HighChunk lbl_0012F948
#define HighVert lbl_0012F94C
extern "C" float lbl_0012F73C[4], lbl_0012F74C[4], lbl_0012F75C;
#define sTextureMult lbl_0012F73C
#define sTextureAdd lbl_0012F74C
#define sIntensity lbl_0012F75C
#ifndef PB_OBJREGS_BSS
extern "C" float ColorMat_00150AD0[4][4], LightDir_00150B10[4][4], Local2Cam_00150B50[4][4];
#define ColorMat ColorMat_00150AD0     /* sDrawGeom's static locals */
#define LightDir LightDir_00150B10
#define Local2Cam Local2Cam_00150B50
#endif
extern "C" float CameraMatrix[4][4], pbw_LightDir[4][4], pbw_LightColor[4][4];
extern "C" int nBlit;

extern "C" void sceVu0MulVector(float *v0, float *v1, float *v2);
extern "C" void sceVu0MulVectorXYZ(float *v0, float *v1, float *v2);
extern "C" void sceVu0AddVector(float *v0, float *v1, float *v2);
extern "C" void sceVu0ScaleVector(float *v0, float *v1, float s);
extern "C" void sceVu0ScaleVectorXYZ(float *v0, float *v1, float s);
extern "C" void sceVu0DivVector(float *v0, float *v1, float q);
extern "C" void sceVu0DivVectorXYZ(float *v0, float *v1, float q);
extern "C" void sceVu0ClampVector(float *v0, float *v1, float min, float max);
extern "C" void sceVu0FTOI0Vector(int *v0, float *v1);
extern "C" float sceVu0InnerProduct(float *v0, float *v1);
extern "C" void OptMathTransposeMatrix4By3Out(float (*m0)[4], float (*m1)[4]);
extern "C" void OptMathTransformTransMatrix3By4Thru3By4(float (*m0)[4], float (*m1)[4], float (*m2)[4]);
extern "C" void OptMathApplyTransMatrix3By4XYZ(float *v0, float (*m)[4], float *v1);

#pragma auto_inline(off)
#pragma optimize("a", on)
static void sDrawGeom(unsigned int *geom, float (*Mtx)[4], OBJECTINFO *oi, int jmp_idx)
{
    float RGBA[4];
    char IsAFrontFace;
    unsigned int NumVerts;
    unsigned short *VColor;
    int UVSize;
    unsigned int *VertsOffset;
    sGFXEnvironment_t TempEnv;
    int Chunk;
    unsigned short *Nrm;
    sGFXEnvironment_t TempLMEnv;
    char Blacken;
    char AltTex;
    int VertSize;
    unsigned int Size;
    unsigned int nVert;
    unsigned int Offset;
    int UVFormat;
    int VertFormat;
    char BlackenChunk;
    float TextureUV[4];
    int Color[4];
    float FloatVert[4];
    float Pt3d[4];
    char BlackenVert;
    float VertColor[4];
    float Normal[4];
#ifdef PB_OBJREGS_BSS
    static float Local2Cam[4][4];
    static float LightDir[4][4];
    static float ColorMat[4][4];
#endif

    sEnv.TexIdx = sNextEnv.TexIdx;
    sObjTex0 = oi->tex.tex0;
    sObjTex1 = oi->tex.tex1;
    AltTex = (oi->obj.ctrl >> 7) & 1;
    sNextEnv.AlphaBlendOn = 1;
    sNextEnv.UpdateDstColor = 1;
    sNextEnv.UpdateDstAlpha = 0;
    if (jmp_idx & 4) {
        sZMod = oi->prim.zmod;
        sTest = (float)oi->prim.test;
        sTextureAdd[0] = oi->prim.tx_shift_adds;
        sAmbientAdd = oi->prim.ambient_add;
        sTextureAdd[1] = oi->prim.tx_shift_addt;
        sIntensity = oi->prim.intensity;
        sPrim = oi->prim.prim;
        sAlpha = oi->prim.alpha;
        sceVu0CopyVector(sColor, &oi->prim.node_red);
        sTextureMult[0] = oi->prim.tx_shift_muls;
        sTextureMult[1] = oi->prim.tx_shift_mult;
        sEnv = sNextEnv;
    }
    if (jmp_idx & 8) {
        sLightMapTest = oi->lmap.lm_test;
        sLightMapAlpha = oi->lmap.lm_alpha;
        sLightMapTex0 = oi->lmap.lm_tex0;
        sLMEnv = sNextLMEnv;
    }
    if (Mtx) {
        float ObjMat[4][4];
        float DirectionalLightAmb[4];

        OptMathTransposeMatrix4By3Out(ObjMat, Mtx);
        OptMathTransformTransMatrix3By4Thru3By4(Local2Cam, CameraMatrix, ObjMat);
        OptMathTransformTransMatrix3By4Thru3By4(LightDir, pbw_LightDir, ObjMat);
        sceVu0CopyVector(ColorMat[0], pbw_LightColor[0]);
        sceVu0CopyVector(ColorMat[3], sColor);
        sPointLights = (PBPOSLIGHTVU *)oi->obj.light_ptr;
        sCtrl = oi->obj.ctrl;
        sNumPointLights = oi->obj.nlights;
        sDoChrome = (oi->obj.ctrl >> 5) & 1;
        sZMod1 = sZMod;
        sceVu0CopyVector(DirectionalLightAmb, pbw_LightColor[3]);
        sceVu0MulVector(ColorMat[0], ColorMat[0], ColorMat[3]);
        sLightMapOn = (oi->obj.ctrl >> 1) & 1;
        if (!sLightMapOn) {
            DirectionalLightAmb[0] += sAmbientAdd;
            DirectionalLightAmb[1] += sAmbientAdd;
            DirectionalLightAmb[2] += sAmbientAdd;
            if (!(oi->obj.ctrl & 1)) {
                sceVu0MulVectorXYZ(ColorMat[3], ColorMat[3], DirectionalLightAmb);
            } else {
                sceVu0ScaleVectorXYZ(ColorMat[3], ColorMat[3], sAmbientAdd);
                sceVu0SubVector(ColorMat[0], ColorMat[0], ColorMat[0]);
            }
        } else {
            sceVu0ScaleVectorXYZ(ColorMat[3], ColorMat[3], sAmbientAdd);
            sceVu0DivVectorXYZ(ColorMat[3], ColorMat[3], 248.0f);
        }
    }
    BlitModel = LastModel;
    BlitTex = LastTex;
    BlitId = LastId;
    if (AltTex || sLightMapOn) {
        TempEnv = sEnv;
        TempLMEnv = sLMEnv;
    }
    if (sLightMapOn) {
        SetMultiPassTextureParams(1);
        SetVertexFormat(1);
    } else if (AltTex) {
        SetMultiPassTextureParams(2);
        SetVertexFormat(0);
    } else {
        SetMultiPassTextureParams(0);
        SetVertexFormat(0);
    }
    if (AltTex || sLightMapOn)
        pbSetTexture(sLMEnv.TexIdx, 1);
    sSetGFXEnv(&sEnv);

    Offset = 2;
    Chunk = 0;
    Blacken = 0;
    if (BlitId >= LowId && BlitId < HighId)
        Blacken = 1;
    Size = (geom[0] & 0xffff) * 4 + 4;
    while (Offset < Size) {
        unsigned char *Verts;
        unsigned char *UV;
        unsigned int w;

        BlackenChunk = Blacken;
        if (Chunk < LowChunk || Chunk >= HighChunk)
            BlackenChunk = 0;
        if (geom[Offset] == 0)
            break;
        NumVerts = geom[Offset + 1];
        IsAFrontFace = 1;
        if (*(float *)&geom[Offset + 3] != 1.0f)
            IsAFrontFace = 0;
        VertFormat = ((unsigned char *)&geom[Offset + 5])[3];
        Offset += 5;
        VertsOffset = &geom[Offset + 1];
        if (VertFormat == 0x69) {
            VertSize = 6;
            Offset += ((NumVerts * 48 + 0x4f) >> 5) + 1;
        } else if (VertFormat == 0x6a) {
            VertSize = 3;
            Offset += ((NumVerts * 24 + 0x37) >> 5) + 1;
        } else {
            VertSize = 12;
            Offset += NumVerts * 3 + 4;
        }
        Nrm = (unsigned short *)&geom[Offset + 1];
        Offset += ((NumVerts * 16 + 0x1f) >> 5) + 1;
        VColor = 0;
        if ((geom[Offset] & 0xfff) == 3) {
            VColor = (unsigned short *)&geom[Offset + 1];
            Offset += ((NumVerts * 16 + 0x1f) >> 5) + 1;
        }
        UV = (unsigned char *)&geom[Offset + 1];
        UVFormat = ((unsigned char *)&geom[Offset])[3];
        if (UVFormat == 0x6d) {
            UVSize = 8;
            Offset += NumVerts * 2 + 1;
        } else if (UVFormat == 0x66) {
            UVSize = 2;
            Offset += ((NumVerts * 16 + 0x1f) >> 5) + 1;
        } else {
            UVSize = 4;
            Offset += NumVerts + 1;
        }
        Offset++;
        Chunk++;
        Verts = (unsigned char *)VertsOffset;
        for (nVert = 0; nVert < NumVerts; nVert++) {
            BlackenVert = BlackenChunk;
            if (nVert < LowVert || nVert >= HighVert)
                BlackenVert = 0;
            if (UVFormat == 0x6d) {
                TextureUV[0] = ((unsigned short *)UV)[0];
                TextureUV[1] = ((unsigned short *)UV)[1];
                TextureUV[2] = ((unsigned short *)UV)[2];
                TextureUV[3] = ((unsigned short *)UV)[3];
            } else if (UVFormat == 0x66) {
                TextureUV[0] = UV[0];
                TextureUV[1] = UV[1];
            } else {
                TextureUV[0] = ((unsigned short *)UV)[0];
                TextureUV[1] = ((unsigned short *)UV)[1];
            }
            sceVu0DivVector(TextureUV, TextureUV, 32768.0f);
            w = *Nrm;
            Normal[3] = 0;
            Normal[0] = (int)((w & 0x1f) - 15) * (1.0f / 15.0f);
            Normal[1] = (int)(((w >> 5) & 0x1f) - 15) * (1.0f / 15.0f);
            Normal[2] = (int)(((w >> 10) & 0x1f) - 15) * (1.0f / 15.0f);
            if (VColor) {
                VertColor[0] = (unsigned short)((*VColor & 0x1f) << 3);
                VertColor[1] = (*VColor >> 2) & 0xf8;
                VertColor[2] = (*VColor >> 7) & 0xf8;
                VColor++;
            }
            if (sDoChrome) {
                float ChromeS[4];
                float ChromeT[4];

                sceVu0MulVector(ChromeS, sChromeS, Normal);
                sceVu0MulVector(ChromeT, sChromeT, Normal);
                TextureUV[0] = ChromeS[2] + ChromeS[1] + ChromeS[0];
                TextureUV[1] = ChromeT[2] + ChromeT[1] + ChromeT[0];
                if (sCtrl & 0x40) {
                    TextureUV[0] = (TextureUV[0] * TextureUV[0] * 0.4f + 0.6f) * TextureUV[0];
                    TextureUV[1] = (TextureUV[1] * TextureUV[1] * 0.4f + 0.6f) * TextureUV[1];
                }
            }
            TextureUV[0] = TextureUV[0] * sTextureMult[0] + sTextureAdd[0];
            TextureUV[1] = TextureUV[1] * sTextureMult[1] + sTextureAdd[1];
            if (VertFormat == 0x69) {
                FloatVert[0] = ((short *)Verts)[0];
                FloatVert[1] = ((short *)Verts)[1];
                FloatVert[2] = ((short *)Verts)[2];
            } else if (VertFormat == 0x6a) {
                FloatVert[0] = ((signed char *)Verts)[0];
                FloatVert[1] = ((signed char *)Verts)[1];
                FloatVert[2] = ((signed char *)Verts)[2];
            } else {
                FloatVert[0] = ((int *)Verts)[0];
                FloatVert[1] = ((int *)Verts)[1];
                FloatVert[2] = ((int *)Verts)[2];
            }
            sceVu0DivVectorXYZ(FloatVert, FloatVert, 128.0f);
            OptMathApplyTransMatrix3By4XYZ(Pt3d, Local2Cam, FloatVert);
            Pt3d[2] -= sZMod1 * 1.19207485e-07f;
            if (sLightMapOn) {
                sceVu0CopyVector(RGBA, ColorMat[3]);
                sceVu0MulVectorXYZ(RGBA, RGBA, VertColor);
            } else {
                float ColorDot;

                ColorDot = Normal[2] * LightDir[2][0] + Normal[1] * LightDir[1][0] + Normal[0] * LightDir[0][0];
                if (ColorDot < 0)
                    ColorDot = 0;
                else if (ColorDot > 1.0f)
                    ColorDot = 1.0f;
                sceVu0ScaleVector(RGBA, ColorMat[0], ColorDot);
                sceVu0AddVector(RGBA, RGBA, ColorMat[3]);
            }
            sceVu0ClampVector(RGBA, RGBA, 0, 255.0f);
            if (BlackenVert) {
                RGBA[2] = 0;
                RGBA[1] = 0;
                RGBA[0] = 0;
                RGBA[3] = 255.0f;
            }
            if (sPointLights) {
                int i;

                for (i = 0; i < sNumPointLights; i++) {
                    PBPOSLIGHTVU *Light = &sPointLights[i];
                    float Dif[4];
                    float LightColor[4];
                    float DistSq;
                    float Intensity;
                    float Falloff;

                    sceVu0SubVector(Dif, Light->pos, FloatVert);
                    Intensity = sceVu0InnerProduct(Dif, Normal);
                    DistSq = sceVu0InnerProduct(Dif, Dif);
                    Falloff = 1.0f - DistSq * Light->pos[3];
                    if (Intensity > 0 && Falloff > 0) {
                        Intensity = Light->color[3] / DistSq * Falloff * Intensity;
                        if (Intensity > 1.0f)
                            Intensity = 1.0f;
                        sceVu0ScaleVector(LightColor, Light->color, Intensity);
                        LightColor[3] = 0;
                        sceVu0AddVector(RGBA, RGBA, LightColor);
                    }
                }
                sceVu0ClampVector(RGBA, RGBA, 0, 255.0f);
            }
            sceVu0FTOI0Vector(Color, RGBA);
            sVertBuffer[nVert].Color[0] = Color[0];
            sVertBuffer[nVert].Color[1] = Color[1];
            sVertBuffer[nVert].Color[2] = Color[2];
            sVertBuffer[nVert].Color[3] = Color[3];
            sVertBuffer[nVert].UV[0][0] = TextureUV[0];
            sVertBuffer[nVert].UV[0][1] = TextureUV[1];
            sVertBuffer[nVert].UV[1][0] = TextureUV[2];
            sVertBuffer[nVert].UV[1][1] = TextureUV[3];
            sVertBuffer[nVert].Pt3d[0] = Pt3d[0];
            sVertBuffer[nVert].Pt3d[1] = Pt3d[1];
            sVertBuffer[nVert].Pt3d[2] = -Pt3d[2];
            sVertBuffer[nVert].Cull = (w >> 15) & 1;
            IsAFrontFace = !IsAFrontFace;
            sVertBuffer[nVert].IsAFrontFace = IsAFrontFace;
            Verts += VertSize;
            UV += UVSize;
            Nrm++;
        }
        sFlushVertBuffer(NumVerts, sVertBuffer);
    }
    if (AltTex || sLightMapOn) {
        sEnv = TempEnv;
        sLMEnv = TempLMEnv;
    }
    if (nBlit == 0)
        ValidObj = -1;
    nBlit++;
}
#pragma optimize("", on)
#pragma auto_inline(on)

extern "C" int pbSetDORegs(unsigned int *base, unsigned int texidx, int lodk, unsigned int lmidx,
                           unsigned int zatr_flags, int model, float (*mtx)[4], unsigned int *geom,
                           struct mbnode *node)
{
    PBGLOBAL *pbg_p = pbg;
    int *pnregs = &pb_obj_info->nregs;
    OBJECTINFO *oi = pb_obj_info;
    int send_lmap;
    unsigned int zatr_xor;
    int lm;
    int nregs;
    int jmp_idx;

    *pnregs = 0;
    oi->o_clamp_ptr = 0;
    send_lmap = 0;
    LastModel = model;
    LastTex = texidx;
    if (node)
        LastId = node->id;
    if (oi->o_texidx != texidx || oi->o_lodk != lodk) {
        oi->o_texidx = texidx;
        oi->o_lodk = lodk;
        setTexInfo(oi, texidx, lodk);
    }
    if (node) {
        oi->obj.node = node;
        if (pbg_p->attribute_p->chrome_acos_mode)
            oi->obj.ctrl |= 0x40;
        else
            oi->obj.ctrl &= ~0x40;
        if (lmidx && !(zatr_flags & 0x4000)) {
            oi->obj.ctrl |= 2;
            lm = (model << 16) | (lmidx & 0xffff);
            if (oi->o_lm_m_idx != lm) {
                oi->o_lm_m_idx = lm;
                setLmapInfo(oi, model, lmidx);
                send_lmap = 8;
            }
            zatr_flags |= 0x2000;
        } else {
            oi->obj.ctrl &= ~2;
            oi->o_lm_m_idx = -1;
        }
        if (oi->o_zatr_flags == -1)
            zatr_xor = 0x189af7c0;
        else
            zatr_xor = ((oi->o_zatr_flags | zatr_flags) & 0x181a0700) | (oi->o_zatr_flags ^ zatr_flags);
        oi->o_zatr_flags = zatr_flags;
        if (node->ambient_add != oi->o_ambient_add || (zatr_xor & 0x7100)) {
            oi->o_ambient_add = node->ambient_add;
            zatr_xor &= ~0x7100;
            setPrimColor(oi, zatr_flags, node);
        }
        if (zatr_xor & 0x100600) {
            zatr_xor &= ~0x100600;
            setPrimAlpha(oi, zatr_flags, node);
        }
        if (zatr_xor & 0x10000000) {
            zatr_xor &= ~0x10000000;
            if (zatr_flags & 0x10000000) {
                oi->o_texsh_obj = &MB_tex_shift_node[node->tex_shift_idx];
                oi->send_prim = 4;
            } else if (oi->o_texsh_obj) {
                oi->o_texsh_obj = 0;
                oi->send_prim = 4;
            }
        }
        if (zatr_xor & 0xa0000) {
            zatr_xor &= ~0xa0000;
            if (zatr_flags & 0xa0000) {
                oi->o_chrome_mtx = 1;
                oi->obj.ctrl |= 0x20;
                setChrome(oi, 0, node, mtx);
                oi->o_lm_m_idx = -1;
                oi->o_zatr_flags = -1;
            } else {
                oi->obj.ctrl &= ~0x20;
                oi->o_chrome_mtx = 0;
            }
        }
        if (zatr_xor & 0x8000000) {
            zatr_xor &= ~0x8000000;
            if (zatr_flags & 0x8000000) {
                oi->o_alt_tex = node->texaltidx;
                setupKeepA(oi, node->texaltidx);
                oi->o_lm_m_idx = -1;
                oi->obj.ctrl |= 0x80;
                send_lmap = 8;
            } else {
                oi->obj.ctrl &= ~0x80;
                oi->o_alt_tex = 0;
            }
        }
        if (oi->o_zmod != node->zmod) {
            oi->o_zmod = node->zmod;
            oi->prim.zmod = node->zmod * pbg_p->attribute_p->zmod_multiplier;
            oi->send_prim = 4;
        }
        if (zatr_xor)
            setPrimInfo(oi, zatr_flags, zatr_xor, node);
    } else if (oi->o_alt_tex) {
        setupKeepA(oi, oi->o_alt_tex);
        send_lmap = 8;
    } else if (lmidx) {
        lm = (model << 16) | (lmidx & 0xffff);
        if (oi->o_lm_m_idx != lm) {
            oi->o_lm_m_idx = lm;
            setLmapInfo(oi, model, lmidx);
            send_lmap = 8;
        }
    }
    nregs = *pnregs;
    if (oi->send_prim) {
        setTexShift(oi, oi->o_texsh_tex, oi->o_texsh_obj, oi->obj.ctrl & 0x20);
        send_lmap += oi->send_prim;
        oi->send_prim = 0;
    }
    jmp_idx = send_lmap + (mtx ? 2 : 0) + (nregs != 0);
    oi->tex.nregs = nregs;
    SetPerspectiveMode(1);
    SetViewportHeight(ScreenHeightScale);
    sDrawGeom(geom, mtx, oi, jmp_idx);
    return 0;
}

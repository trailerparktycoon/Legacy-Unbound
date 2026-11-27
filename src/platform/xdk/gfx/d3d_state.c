/* Render-state shadow, SetRenderState_Simple, and the fixed-function shader
 * key built from the shadow at draw time. No GL here. */
#include "d3d_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The globals the game's inline D3D code writes (observed: they sit at
 * 0xD0190 DirtyFlags, 0xD0198 TextureState and 0xD0398 RenderState in the
 * retail image; the game stores to them directly, docs/gfx.md). */
#if GDL_XDK_STATE_PTRS
static DWORD lane_render_state[D3DRS_MAX];
static DWORD lane_texture_state[4][D3DTSS_MAX];
static DWORD lane_dirty_flags;
DWORD *gdl_d3d_render_state = lane_render_state;
DWORD (*gdl_d3d_texture_state)[D3DTSS_MAX] = lane_texture_state;
DWORD *gdl_d3d_dirty_flags = &lane_dirty_flags;
#else
DWORD D3D__RenderState[D3DRS_MAX];
DWORD D3D__TextureState[4][D3DTSS_MAX];
DWORD D3D__DirtyFlags;
#endif

#define F1 0x3F800000u /* 1.0f */

void gdl_state_reset_defaults(void)
{
    /* Defaults by meaning: public D3D8 defaults in the Xbox's GL-valued
     * encoding, matching the start-up table the retail device uses for
     * the 57-116 block (docs/gfx.md). */
    DWORD *rs = D3D__RenderState;
    int s;

    memset(D3D__RenderState, 0, D3DRS_MAX * sizeof(DWORD));
    memset(D3D__TextureState, 0, 4 * D3DTSS_MAX * sizeof(DWORD));
    rs[D3DRS_ZFUNC] = D3DCMP_LESSEQUAL;
    rs[D3DRS_ALPHAFUNC] = D3DCMP_ALWAYS;
    rs[D3DRS_SRCBLEND] = D3DBLEND_ONE;
    rs[D3DRS_DESTBLEND] = D3DBLEND_ZERO;
    rs[D3DRS_ZWRITEENABLE] = 1;
    rs[D3DRS_SHADEMODE] = 0x1D01; /* GL_SMOOTH */
    rs[D3DRS_COLORWRITEENABLE] = 0x01010101;
    rs[D3DRS_STENCILZFAIL] = 0x1E00; /* GL_KEEP */
    rs[D3DRS_STENCILPASS] = 0x1E00;
    rs[D3DRS_STENCILFUNC] = D3DCMP_ALWAYS;
    rs[D3DRS_STENCILMASK] = 0xFFFFFFFF;
    rs[D3DRS_STENCILWRITEMASK] = 0xFFFFFFFF;
    rs[D3DRS_BLENDOP] = 0x8006; /* GL_FUNC_ADD */
    rs[D3DRS_SWATHWIDTH] = 4;
    rs[D3DRS_FOGEND] = F1;
    rs[D3DRS_FOGDENSITY] = F1;
    rs[D3DRS_LIGHTING] = 1;
    rs[D3DRS_LOCALVIEWER] = 1;
    rs[D3DRS_COLORVERTEX] = 1;
    rs[D3DRS_BACKSPECULARMATERIALSOURCE] = D3DMCS_COLOR2;
    rs[D3DRS_BACKDIFFUSEMATERIALSOURCE] = D3DMCS_COLOR1;
    rs[D3DRS_SPECULARMATERIALSOURCE] = D3DMCS_COLOR2;
    rs[D3DRS_DIFFUSEMATERIALSOURCE] = D3DMCS_COLOR1;
    rs[D3DRS_POINTSIZE] = F1;
    rs[D3DRS_POINTSCALE_A] = F1;
    rs[D3DRS_POINTSIZE_MAX] = 0x42800000; /* 64.0f */
    rs[D3DRS_PATCHSEGMENTS] = F1;
    rs[D3DRS_FILLMODE] = 0x1B02; /* GL_FILL */
    rs[D3DRS_BACKFILLMODE] = 0x1B02;
    rs[D3DRS_ZENABLE] = D3DZB_TRUE;
    rs[D3DRS_STENCILFAIL] = 0x1E00;
    rs[D3DRS_FRONTFACE] = D3DCULL_CW;
    rs[D3DRS_CULLMODE] = D3DCULL_CCW;
    rs[D3DRS_TEXTUREFACTOR] = 0xFFFFFFFF;

    for (s = 0; s < GDL_MAX_STAGES; s++) {
        DWORD *ts = D3D__TextureState[s];
        ts[D3DTSS_ADDRESSU] = D3DTADDRESS_WRAP;
        ts[D3DTSS_ADDRESSV] = D3DTADDRESS_WRAP;
        ts[D3DTSS_ADDRESSW] = D3DTADDRESS_WRAP;
        ts[D3DTSS_MAGFILTER] = D3DTEXF_POINT;
        ts[D3DTSS_MINFILTER] = D3DTEXF_POINT;
        ts[D3DTSS_MIPFILTER] = D3DTEXF_NONE;
        ts[D3DTSS_MAXANISOTROPY] = 1;
        ts[D3DTSS_COLOROP] = s == 0 ? D3DTOP_MODULATE : D3DTOP_DISABLE;
        ts[D3DTSS_COLORARG1] = D3DTA_TEXTURE;
        ts[D3DTSS_COLORARG2] = D3DTA_CURRENT;
        ts[D3DTSS_ALPHAOP] = s == 0 ? D3DTOP_SELECTARG1 : D3DTOP_DISABLE;
        ts[D3DTSS_ALPHAARG1] = D3DTA_TEXTURE;
        ts[D3DTSS_ALPHAARG2] = D3DTA_CURRENT;
        ts[D3DTSS_RESULTARG] = D3DTA_CURRENT;
        ts[D3DTSS_TEXCOORDINDEX] = (DWORD)s;
    }
    D3D__DirtyFlags = 0;
}

/* SetRenderState_Simple gets a push-buffer header in ECX and the value in
 * EDX and writes both to the push buffer; the inline wrapper in the game
 * then stores the value in D3D__RenderState itself. The header is
 * (count << 18) | method, with count 1 and the method an NV2A Kelvin
 * (NV097) register offset. Observed pairs (call site -> shadow index):
 * 0x300 -> 60, 0x304 -> 59, 0x33C -> 58, 0x340 -> 61, 0x344 -> 62,
 * 0x348 -> 63, 0x354 -> 57, 0x35C -> 64. The others follow the public
 * NV097 method names (envytools) and are not yet seen in the game. */
static const struct {
    uint16_t method;
    uint8_t state;
} simple_methods[] = {
    {0x300, D3DRS_ALPHATESTENABLE},   /* observed */
    {0x304, D3DRS_ALPHABLENDENABLE},  /* observed */
    {0x310, D3DRS_DITHERENABLE},
    {0x33C, D3DRS_ALPHAFUNC},         /* observed */
    {0x340, D3DRS_ALPHAREF},          /* observed */
    {0x344, D3DRS_SRCBLEND},          /* observed */
    {0x348, D3DRS_DESTBLEND},         /* observed */
    {0x34C, D3DRS_BLENDCOLOR},
    {0x350, D3DRS_BLENDOP},
    {0x354, D3DRS_ZFUNC},             /* observed */
    {0x358, D3DRS_COLORWRITEENABLE},
    {0x35C, D3DRS_ZWRITEENABLE},      /* observed */
    {0x360, D3DRS_STENCILWRITEMASK},
    {0x364, D3DRS_STENCILFUNC},
    {0x368, D3DRS_STENCILREF},
    {0x36C, D3DRS_STENCILMASK},
    {0x374, D3DRS_STENCILZFAIL},
    {0x378, D3DRS_STENCILPASS},
    {0x37C, D3DRS_SHADEMODE},
};

int gdl_simple_method_state(DWORD method)
{
    size_t i;

    method &= 0x1FFC; /* drop count and subchannel */
    for (i = 0; i < sizeof(simple_methods) / sizeof(simple_methods[0]); i++)
        if (simple_methods[i].method == method)
            return simple_methods[i].state;
    return -1;
}

void __fastcall D3DDevice_SetRenderState_Simple(DWORD Method, DWORD Value)
{
    int state = gdl_simple_method_state(Method);
    static DWORD warned[8];
    static int nwarned;

    if (state >= 0) {
        D3D__RenderState[state] = Value;
        return;
    }
    if (nwarned < 8) {
        int i;
        for (i = 0; i < nwarned; i++)
            if (warned[i] == Method)
                return;
        warned[nwarned++] = Method;
        fprintf(stderr, "gdl: SetRenderState_Simple: unknown method 0x%x (value 0x%x)\n", (unsigned)Method,
                (unsigned)Value);
    }
}

void WINAPI D3DDevice_SetRenderState_CullMode(DWORD Value)
{
    D3D__RenderState[D3DRS_CULLMODE] = Value;
}

void WINAPI D3DDevice_SetRenderState_ZEnable(DWORD Value)
{
    D3D__RenderState[D3DRS_ZENABLE] = Value;
}

void WINAPI D3DDevice_SetRenderState_TextureFactor(DWORD Value)
{
    D3D__RenderState[D3DRS_TEXTUREFACTOR] = Value;
}

void WINAPI D3DDevice_SetRenderState_FogColor(DWORD Value)
{
    D3D__RenderState[D3DRS_FOGCOLOR] = Value;
}

void WINAPI D3DDevice_SetRenderState_NormalizeNormals(DWORD Value)
{
    D3D__RenderState[D3DRS_NORMALIZENORMALS] = Value;
}

void WINAPI D3DDevice_SetRenderState_StencilEnable(DWORD Value)
{
    D3D__RenderState[D3DRS_STENCILENABLE] = Value;
}

void WINAPI D3DDevice_SetRenderState_FrontFace(DWORD Value)
{
    D3D__RenderState[D3DRS_FRONTFACE] = Value;
}

void WINAPI D3DDevice_SetRenderState_ZBias(DWORD Value)
{
    D3D__RenderState[D3DRS_ZBIAS] = Value;
}

void WINAPI D3DDevice_SetTextureState_TexCoordIndex(DWORD Stage, DWORD Value)
{
    if (Stage < GDL_MAX_STAGES)
        D3D__TextureState[Stage][D3DTSS_TEXCOORDINDEX] = Value;
}

/* ---- Shader key ---- */

static uint8_t stage_arg(DWORD a)
{
    return (uint8_t)(a & (D3DTA_SELECTMASK | D3DTA_COMPLEMENT | D3DTA_ALPHAREPLICATE));
}

static int arg_uses(DWORD op, DWORD a0, DWORD a1, DWORD a2, DWORD sel)
{
    int n = 2;
    if (op == D3DTOP_SELECTARG1)
        return (a1 & D3DTA_SELECTMASK) == sel;
    if (op == D3DTOP_SELECTARG2)
        return (a2 & D3DTA_SELECTMASK) == sel;
    if (op == D3DTOP_MULTIPLYADD || op == D3DTOP_LERP)
        n = 3;
    return (a1 & D3DTA_SELECTMASK) == sel || (a2 & D3DTA_SELECTMASK) == sel ||
           (n == 3 && (a0 & D3DTA_SELECTMASK) == sel);
}

void gdl_build_shader_key(const GdlKeyInput *in, GdlShaderKey *key)
{
    const DWORD *rs = in->rs;
    GdlFvfLayout lay;
    int s, i, ntex;

    memset(key, 0, sizeof(*key));
    key->fvf = in->fvf & (D3DFVF_POSITION_MASK | D3DFVF_NORMAL | D3DFVF_PSIZE | D3DFVF_DIFFUSE |
                          D3DFVF_SPECULAR | D3DFVF_TEXCOUNT_MASK | 0xFFFF0000u);
    gdl_fvf_layout(in->fvf, &lay);
    ntex = lay.ntex;
    /* Texture coordinate sizes above the count don't matter. */
    key->fvf &= ~(0xFFFF0000u << (ntex * 2));

    if (rs[D3DRS_LIGHTING] && !lay.rhw) {
        key->lighting = 1;
        key->specular = rs[D3DRS_SPECULARENABLE] != 0;
        key->colorvertex = rs[D3DRS_COLORVERTEX] != 0;
        key->normalize = rs[D3DRS_NORMALIZENORMALS] != 0;
        key->localviewer = rs[D3DRS_LOCALVIEWER] != 0;
        if (key->colorvertex) {
            key->diffuse_src = (uint8_t)rs[D3DRS_DIFFUSEMATERIALSOURCE];
            key->ambient_src = (uint8_t)rs[D3DRS_AMBIENTMATERIALSOURCE];
            key->specular_src = (uint8_t)rs[D3DRS_SPECULARMATERIALSOURCE];
            key->emissive_src = (uint8_t)rs[D3DRS_EMISSIVEMATERIALSOURCE];
        }
        for (i = 0; i < GDL_MAX_LIGHTS; i++)
            if (in->light_enabled[i])
                key->light_type[key->nlights++] = (uint8_t)in->light_type[i];
    } else {
        key->specular = rs[D3DRS_SPECULARENABLE] != 0;
    }
    if (rs[D3DRS_FOGENABLE])
        key->fog_mode = (uint8_t)(rs[D3DRS_FOGTABLEMODE] <= 3 ? rs[D3DRS_FOGTABLEMODE] + 1 : 1);
    if (rs[D3DRS_ALPHATESTENABLE] && rs[D3DRS_ALPHAFUNC] >= 0x200 && rs[D3DRS_ALPHAFUNC] <= 0x207 &&
        rs[D3DRS_ALPHAFUNC] != D3DCMP_ALWAYS)
        key->alpha_func = (uint8_t)(1 + rs[D3DRS_ALPHAFUNC] - 0x200);

    for (s = 0; s < GDL_MAX_STAGES; s++) {
        const DWORD *ts = in->ts[s];
        GdlStageKey *k = &key->stage[s];
        DWORD cop = ts[D3DTSS_COLOROP], aop = ts[D3DTSS_ALPHAOP];
        DWORD tci;

        if (cop == D3DTOP_DISABLE || cop == 0 || cop > D3DTOP_LERP)
            break;
        k->colorop = (uint8_t)cop;
        k->colorarg1 = stage_arg(ts[D3DTSS_COLORARG1]);
        k->colorarg2 = stage_arg(ts[D3DTSS_COLORARG2]);
        if (cop == D3DTOP_MULTIPLYADD || cop == D3DTOP_LERP)
            k->colorarg0 = stage_arg(ts[D3DTSS_COLORARG0]);
        if (aop > D3DTOP_LERP)
            aop = D3DTOP_DISABLE;
        k->alphaop = (uint8_t)aop;
        if (aop != D3DTOP_DISABLE) {
            k->alphaarg1 = stage_arg(ts[D3DTSS_ALPHAARG1]);
            k->alphaarg2 = stage_arg(ts[D3DTSS_ALPHAARG2]);
            if (aop == D3DTOP_MULTIPLYADD || aop == D3DTOP_LERP)
                k->alphaarg0 = stage_arg(ts[D3DTSS_ALPHAARG0]);
        }
        k->resultarg = ts[D3DTSS_RESULTARG] == D3DTA_TEMP ? D3DTA_TEMP : D3DTA_CURRENT;
        /* Only stages that read their texture sample it. */
        if (arg_uses(cop, ts[D3DTSS_COLORARG0], ts[D3DTSS_COLORARG1], ts[D3DTSS_COLORARG2], D3DTA_TEXTURE) ||
            (aop != D3DTOP_DISABLE &&
             arg_uses(aop, ts[D3DTSS_ALPHAARG0], ts[D3DTSS_ALPHAARG1], ts[D3DTSS_ALPHAARG2], D3DTA_TEXTURE)) ||
            cop == D3DTOP_BLENDTEXTUREALPHA || cop == D3DTOP_BLENDTEXTUREALPHAPM ||
            aop == D3DTOP_BLENDTEXTUREALPHA || aop == D3DTOP_BLENDTEXTUREALPHAPM) {
            tci = ts[D3DTSS_TEXCOORDINDEX] & 0xFFFF;
            k->has_tex = in->has_texture[s] ? 1 : 0;
            k->texcoord = (uint8_t)(tci < (DWORD)ntex ? tci : 0);
            k->texcomps = (uint8_t)(ntex ? lay.tex_comps[k->texcoord] : 0);
            if (!ntex)
                k->has_tex = 0;
        }
    }
}

uint32_t gdl_shader_key_hash(const GdlShaderKey *key)
{
    const uint8_t *p = (const uint8_t *)key;
    uint32_t h = 2166136261u;
    size_t i;

    for (i = 0; i < sizeof(*key); i++)
        h = (h ^ p[i]) * 16777619u;
    return h;
}

void *gdl_prog_cache_get(GdlProgCache *c, const GdlShaderKey *key, GdlProgMake make, void *user)
{
    uint32_t h = gdl_shader_key_hash(key);
    int i;

    if (c->count * 2 >= c->cap) {
        GdlProgCache bigger;
        int j, ncap = c->cap ? c->cap * 2 : 64;
        bigger.entries = (GdlProgEntry *)calloc((size_t)ncap, sizeof(GdlProgEntry));
        if (!bigger.entries)
            return NULL;
        bigger.cap = ncap;
        bigger.count = c->count;
        for (j = 0; j < c->cap; j++) {
            GdlProgEntry *e = &c->entries[j];
            if (e->used) {
                int k = (int)(e->hash & (uint32_t)(ncap - 1));
                while (bigger.entries[k].used)
                    k = (k + 1) & (ncap - 1);
                bigger.entries[k] = *e;
            }
        }
        free(c->entries);
        c->entries = bigger.entries;
        c->cap = ncap;
    }
    i = (int)(h & (uint32_t)(c->cap - 1));
    while (c->entries[i].used) {
        if (c->entries[i].hash == h && memcmp(&c->entries[i].key, key, sizeof(*key)) == 0) {
            c->hits++;
            return c->entries[i].prog;
        }
        i = (i + 1) & (c->cap - 1);
    }
    c->misses++;
    c->entries[i].used = 1;
    c->entries[i].hash = h;
    c->entries[i].key = *key;
    c->entries[i].prog = make(key, user);
    c->count++;
    return c->entries[i].prog;
}

void gdl_prog_cache_clear(GdlProgCache *c, void (*destroy)(void *prog, void *user), void *user)
{
    int i;

    for (i = 0; i < c->cap; i++)
        if (c->entries[i].used && c->entries[i].prog && destroy)
            destroy(c->entries[i].prog, user);
    free(c->entries);
    memset(c, 0, sizeof(*c));
}

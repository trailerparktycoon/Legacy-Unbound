/* The Direct3D device: creation, surfaces, viewport, transforms, lights,
 * streams and draws, swap, plus the overlay and WMV decoder stubs. */
#include "d3d_internal.h"
#include "gdl_rt.h"
#include "gdl_platform.h"

#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct D3DDevice g_dev;
void (*gdl_d3d_swap_hook)(void) = gdl_platform_end_frame;

struct D3DDevice *gdl_d3d_device(void)
{
    return &g_dev;
}

static const D3DMATRIX identity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

void gdl_mat_mul(const D3DMATRIX *a, const D3DMATRIX *b, D3DMATRIX *out)
{
    D3DMATRIX r;
    int i, j;

    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++)
            r.m[i][j] = a->m[i][0] * b->m[0][j] + a->m[i][1] * b->m[1][j] + a->m[i][2] * b->m[2][j] +
                        a->m[i][3] * b->m[3][j];
    *out = r;
}

void gdl_color_to_vec4(D3DCOLOR c, float out[4])
{
    out[0] = (float)((c >> 16) & 0xFF) / 255.0f;
    out[1] = (float)((c >> 8) & 0xFF) / 255.0f;
    out[2] = (float)(c & 0xFF) / 255.0f;
    out[3] = (float)((c >> 24) & 0xFF) / 255.0f;
}

/* ---- Creation ---- */

Direct3D *WINAPI Direct3DCreate8(UINT SDKVersion)
{
    static int dummy;
    (void)SDKVersion;
    return (Direct3D *)&dummy; /* the game only checks it for NULL */
}

static GdlSurface *device_surface(int w, int h, uint32_t fmt)
{
    GdlSurface *s = (GdlSurface *)gdl_xdk_calloc(1, sizeof(*s));

    if (!s)
        return NULL;
    gdl_resource_init(&s->h.c.r, D3DCOMMON_TYPE_SURFACE);
    s->h.c.Format = (2u << 4) | ((fmt & 0xFF) << 8);
    s->width = w;
    s->height = h;
    s->fmt = fmt;
    s->level = 0;
    return s;
}

HRESULT WINAPI Direct3D_CreateDevice(UINT Adapter, DWORD DeviceType, void *hFocusWindow, DWORD BehaviorFlags,
                                     D3DPRESENT_PARAMETERS *pp, D3DDevice **ppDevice)
{
    struct D3DDevice *d = &g_dev;
    int i, w, h;

    (void)Adapter;
    (void)DeviceType;
    (void)hFocusWindow;
    (void)BehaviorFlags;
    if (!pp || !ppDevice)
        return D3DERR_INVALIDCALL;
    if (d->created) {
        d->refs++;
        *ppDevice = d;
        return S_OK;
    }
    memset(d, 0, sizeof(*d));
    d->pp = *pp;
    w = pp->BackBufferWidth ? (int)pp->BackBufferWidth : 640;
    h = pp->BackBufferHeight ? (int)pp->BackBufferHeight : 480;
    d->pp.BackBufferWidth = (UINT)w;
    d->pp.BackBufferHeight = (UINT)h;
    d->backbuffer = device_surface(w, h, (uint32_t)pp->BackBufferFormat);
    if (pp->EnableAutoDepthStencil)
        d->depth = device_surface(w, h, (uint32_t)pp->AutoDepthStencilFormat);
    d->gen++;
    d->viewport.Width = (DWORD)w;
    d->viewport.Height = (DWORD)h;
    d->viewport.MaxZ = 1.0f;
    for (i = 0; i < D3DTS_MAX; i++)
        d->transform[i] = identity;
    gdl_state_reset_defaults();
    D3D__RenderState[D3DRS_ZENABLE] = pp->EnableAutoDepthStencil ? D3DZB_TRUE : D3DZB_FALSE;
    d->refs = 1;
    d->created = 1;
    gdl_glb_device_init(w, h);
    gdl_glb_viewport(&d->viewport);
    *ppDevice = d;
    return S_OK;
}

ULONG WINAPI D3DDevice_AddRef(void)
{
    return ++g_dev.refs;
}

void gdl_d3d_shutdown(void)
{
    struct D3DDevice *d = &g_dev;

    if (!d->created)
        return;
    gdl_glb_device_shutdown();
    if (d->backbuffer)
        gdl_resource_destroy(&d->backbuffer->h.c.r);
    if (d->depth)
        gdl_resource_destroy(&d->depth->h.c.r);
    memset(d, 0, sizeof(*d));
}

HRESULT WINAPI D3DDevice_GetBackBuffer(INT BackBuffer, DWORD Type, D3DSurface **ppBackBuffer)
{
    (void)BackBuffer; /* -1 is the front buffer; both are the one FBO here */
    (void)Type;
    if (!ppBackBuffer || !g_dev.backbuffer)
        return D3DERR_INVALIDCALL;
    D3DResource_AddRef(&g_dev.backbuffer->h.c.r);
    *ppBackBuffer = &g_dev.backbuffer->h;
    return S_OK;
}

HRESULT WINAPI D3DDevice_GetDepthStencilSurface(D3DSurface **ppZStencilSurface)
{
    if (!ppZStencilSurface)
        return D3DERR_INVALIDCALL;
    if (!g_dev.depth) {
        *ppZStencilSurface = NULL;
        return D3DERR_NOTFOUND;
    }
    D3DResource_AddRef(&g_dev.depth->h.c.r);
    *ppZStencilSurface = &g_dev.depth->h;
    return S_OK;
}

HRESULT WINAPI D3DDevice_GetDisplayMode(void *pMode)
{
    /* D3DDISPLAYMODE: Width, Height, RefreshRate, Flags, Format */
    DWORD *m = (DWORD *)pMode;

    if (!m)
        return D3DERR_INVALIDCALL;
    m[0] = g_dev.pp.BackBufferWidth ? g_dev.pp.BackBufferWidth : 640;
    m[1] = g_dev.pp.BackBufferHeight ? g_dev.pp.BackBufferHeight : 480;
    m[2] = 60;
    m[3] = 0;
    m[4] = g_dev.pp.BackBufferFormat;
    return S_OK;
}

/* ---- Viewport, transforms, lights, material ---- */

HRESULT WINAPI D3DDevice_SetViewport(const D3DVIEWPORT8 *vp)
{
    if (!vp)
        return D3DERR_INVALIDCALL;
    if (memcmp(&g_dev.viewport, vp, sizeof(*vp)) != 0)
        g_dev.gen++;
    g_dev.viewport = *vp;
    gdl_glb_viewport(vp);
    return S_OK;
}

void WINAPI D3DDevice_GetViewport(D3DVIEWPORT8 *pViewport)
{
    if (pViewport)
        *pViewport = g_dev.viewport;
}

HRESULT WINAPI D3DDevice_SetTransform(DWORD State, const D3DMATRIX *pMatrix)
{
    if (State >= D3DTS_MAX || !pMatrix)
        return D3DERR_INVALIDCALL;
    if (memcmp(&g_dev.transform[State], pMatrix, sizeof(*pMatrix)) != 0) {
        g_dev.transform[State] = *pMatrix;
        g_dev.gen++;
    }
    return S_OK;
}

HRESULT WINAPI D3DDevice_GetTransform(DWORD State, D3DMATRIX *pMatrix)
{
    if (State >= D3DTS_MAX || !pMatrix)
        return D3DERR_INVALIDCALL;
    *pMatrix = g_dev.transform[State];
    return S_OK;
}

HRESULT WINAPI D3DDevice_SetLight(DWORD Index, const D3DLIGHT8 *pLight)
{
    if (Index >= GDL_MAX_LIGHTS || !pLight)
        return D3DERR_INVALIDCALL;
    if (memcmp(&g_dev.light[Index], pLight, sizeof(*pLight)) != 0) {
        g_dev.light[Index] = *pLight;
        g_dev.gen++;
    }
    return S_OK;
}

HRESULT WINAPI D3DDevice_LightEnable(DWORD Index, BOOL Enable)
{
    if (Index >= GDL_MAX_LIGHTS)
        return D3DERR_INVALIDCALL;
    if (g_dev.light_enabled[Index] != (Enable != 0)) {
        g_dev.light_enabled[Index] = Enable != 0;
        g_dev.gen++;
    }
    return S_OK;
}

HRESULT WINAPI D3DDevice_SetMaterial(const D3DMATERIAL8 *pMaterial)
{
    if (!pMaterial)
        return D3DERR_INVALIDCALL;
    if (memcmp(&g_dev.material, pMaterial, sizeof(*pMaterial)) != 0) {
        g_dev.material = *pMaterial;
        g_dev.gen++;
    }
    return S_OK;
}

/* ---- Clear and swap ---- */

/* Rollback (src/game/rollback.c, platform.c): a replayed frame is never
 * shown, so it draws nothing, and nothing of it goes into the in-between
 * picture's two frames (d3d_interp.c): those stay the frames shown. */
extern int gdl_frame_replaying;
extern int gdl_frame_unshown; /* platform.c: catching up, the same */

HRESULT WINAPI D3DDevice_Clear(DWORD Count, const D3DRECT *pRects, DWORD Flags, D3DCOLOR Color, float Z,
                               DWORD Stencil)
{
    if (gdl_frame_replaying || gdl_frame_unshown)
        return S_OK;
    if (!gdl_rt_posting())
        gdl_interp_record_clear(&g_dev.viewport, Count, pRects, Flags, Color, Z, Stencil);
    gdl_glb_clear(Count, pRects, Flags, Color, Z, Stencil);
    return S_OK;
}

void WINAPI D3DDevice_Swap(DWORD Flags)
{
    (void)Flags;
    g_dev.swaps++;
    /* The back buffer is presented by gdl_gl_begin_frame inside the frame end. */
    if (gdl_d3d_swap_hook)
        gdl_d3d_swap_hook();
}

void WINAPI D3DDevice_BlockUntilVerticalBlank(void)
{
    /* Frames are paced by the platform clock and vsync at Swap. */
}

void gdl_state_now(GdlStateView *sv)
{
    sv->rs = D3D__RenderState;
    sv->ts = (const DWORD *)D3D__TextureState;
    sv->tex = g_dev.texture;
    sv->pal = g_dev.palette;
    sv->vp = &g_dev.viewport;
}

/* ---- Streams and vertex shaders ---- */

HRESULT WINAPI D3DDevice_SetStreamSource(UINT StreamNumber, D3DVertexBuffer *pStreamData, UINT Stride)
{
    if (StreamNumber != 0) /* fixed-function FVF draws read stream 0 only */
        return StreamNumber < 16 ? S_OK : D3DERR_INVALIDCALL;
    g_dev.stream = (GdlBuffer *)pStreamData;
    g_dev.stream_stride = Stride;
    return S_OK;
}

HRESULT WINAPI D3DDevice_SetVertexShader(DWORD Handle)
{
    static int warned;

    /* FVF codes are even; programmable shader handles have bit 0 set. */
    if (Handle & 1) {
        if (!warned++)
            fprintf(stderr, "gdl: programmable vertex shader 0x%x not supported\n", (unsigned)Handle);
        return D3DERR_INVALIDCALL;
    }
    g_dev.fvf = Handle;
    return S_OK;
}

HRESULT WINAPI D3DDevice_SetIndices(D3DIndexBuffer *pIndexData, UINT BaseVertexIndex)
{
    g_dev.indices = (GdlBuffer *)pIndexData;
    g_dev.base_vertex = BaseVertexIndex;
    return S_OK;
}

HRESULT WINAPI D3DDevice_SetTexture(DWORD Stage, D3DBaseTexture *pTexture)
{
    if (Stage >= GDL_MAX_STAGES)
        return D3DERR_INVALIDCALL;
    if (pTexture && GDL_RES_TYPE(pTexture) != D3DCOMMON_TYPE_TEXTURE)
        pTexture = NULL; /* surfaces as textures: not used by the game */
    g_dev.texture[Stage] = (GdlTexture *)pTexture;
    return S_OK;
}

HRESULT WINAPI D3DDevice_SetPalette(DWORD Stage, D3DPalette *pPalette)
{
    if (Stage >= GDL_MAX_STAGES)
        return D3DERR_INVALIDCALL;
    g_dev.palette[Stage] = (GdlPalette *)pPalette;
    return S_OK;
}

/* ---- Draws ---- */

static float dword_float(DWORD v)
{
    float f;
    memcpy(&f, &v, sizeof(f));
    return f;
}

static void transform4(const float v[4], const D3DMATRIX *m, float out[4])
{
    int j;
    for (j = 0; j < 4; j++)
        out[j] = v[0] * m->m[0][j] + v[1] * m->m[1][j] + v[2] * m->m[2][j] + v[3] * m->m[3][j];
}

static float rhw_zscale(void)
{
    static float scale = -1.0f;

    if (scale < 0.0f) {
        const char *e = getenv("GDL_D3D_RHW_ZSCALE");
        DWORD f = g_dev.pp.AutoDepthStencilFormat;
        /* Xbox screen-space z spans the depth buffer's integer range (to be
         * confirmed against xemu): 2^24-1 for D24S8 (0x2A), 2^16-1 for D16. */
        scale = e ? (float)atof(e) : (f == 0x2A || f == 0x2B) ? 16777215.0f : (f == 0x2C || f == 0x2D) ? 65535.0f : 1.0f;
        if (scale <= 0.0f)
            scale = 1.0f;
    }
    return scale;
}

/* Widescreen: does this draw fill a 2D screen edge to edge in a solid
 * colour? The game letterboxes the wizard's speech and its menus with two
 * such bars (an 8x8 texture over x -1..1 under an orthographic
 * projection). Squeezed to the middle 4:3 like other 2D, they would leave
 * the wider 3D scene showing at their ends, so a solid quad that spans the
 * whole 4:3 width is stretched over the whole wide width instead. A
 * pictured full-screen backdrop has a real texture and stays 4:3. */
static int fills_width(const uint8_t *verts, const GdlFvfLayout *lay, int first, int count, const uint32_t *idx,
                       int nidx)
{
    const struct D3DDevice *d = &g_dev;
    const D3DMATRIX *p = &d->transform[D3DTS_PROJECTION];
    const GdlTexture *t = d->texture[0];
    D3DMATRIX wv, wvp;
    float lo = 2.0f, hi = -2.0f;
    int i, n = idx ? nidx : count;

    if (lay->rhw || lay->pos_comps < 3 || n <= 0 || n > 8)
        return 0;
    if (p->m[0][3] != 0.0f || p->m[1][3] != 0.0f || p->m[2][3] != 0.0f || p->m[3][3] != 1.0f)
        return 0; /* a perspective projection: the 3D scene */
    if (t && (t->width > 16 || t->height > 16))
        return 0;
    gdl_mat_mul(&d->transform[D3DTS_WORLD], &d->transform[D3DTS_VIEW], &wv);
    gdl_mat_mul(&wv, p, &wvp);
    for (i = 0; i < n; i++) {
        const float *v = (const float *)(verts + (size_t)lay->stride * (idx ? idx[i] : (uint32_t)(first + i)) +
                                         lay->pos_off);
        float x = v[0] * wvp.m[0][0] + v[1] * wvp.m[1][0] + v[2] * wvp.m[2][0] + wvp.m[3][0];
        if (x < lo)
            lo = x;
        if (x > hi)
            hi = x;
    }
    return lo <= -0.999f && hi >= 0.999f;
}

static void build_uniforms(GdlUniforms *u, int full_width)
{
    struct D3DDevice *d = &g_dev;
    const DWORD *rs = D3D__RenderState;
    D3DMATRIX wv, wvp;
    int i, n = 0;
    float vw, vh, dz;

    memset(u, 0, sizeof(*u));
    gdl_mat_mul(&d->transform[D3DTS_WORLD], &d->transform[D3DTS_VIEW], &wv);
    gdl_mat_mul(&wv, &d->transform[D3DTS_PROJECTION], &wvp);
    /* GDL_ASPECT widescreen: the viewport is stretched over a wider back
     * buffer, so clip x shrinks by as much; the scene widens (Hor+). */
    {
        float k = gdl_glb_x_squeeze();
        if (k != 1.0f && !full_width)
            for (i = 0; i < 4; i++)
                wvp.m[i][0] *= k;
    }
    memcpy(u->mvp, wvp.m, sizeof(u->mvp));
    memcpy(u->mv, wv.m, sizeof(u->mv));
    vw = d->viewport.Width ? (float)d->viewport.Width : 1.0f;
    vh = d->viewport.Height ? (float)d->viewport.Height : 1.0f;
    u->rhw[0] = (float)d->viewport.X;
    u->rhw[1] = (float)d->viewport.Y;
    u->rhw[2] = 2.0f / vw;
    u->rhw[3] = 2.0f / vh;
    dz = d->viewport.MaxZ - d->viewport.MinZ;
    u->rhwz[0] = 1.0f / rhw_zscale();
    u->rhwz[1] = d->viewport.MinZ;
    u->rhwz[2] = dz != 0.0f ? 1.0f / dz : 1.0f;
    u->fog[0] = dword_float(rs[D3DRS_FOGSTART]);
    u->fog[1] = dword_float(rs[D3DRS_FOGEND]);
    u->fog[2] = dword_float(rs[D3DRS_FOGDENSITY]);
    gdl_color_to_vec4(rs[D3DRS_FOGCOLOR], u->fogcolor);
    gdl_color_to_vec4(rs[D3DRS_TEXTUREFACTOR], u->tfactor);
    u->alpharef = (float)(rs[D3DRS_ALPHAREF] & 0xFF);
    memcpy(u->mat_d, &d->material.Diffuse, 16);
    memcpy(u->mat_a, &d->material.Ambient, 16);
    memcpy(u->mat_s, &d->material.Specular, 16);
    memcpy(u->mat_e, &d->material.Emissive, 16);
    u->power = d->material.Power;
    gdl_color_to_vec4(rs[D3DRS_AMBIENT], u->ambient);
    /* Lights in view space, in the order the shader key lists them. */
    for (i = 0; i < GDL_MAX_LIGHTS; i++) {
        const D3DLIGHT8 *l = &d->light[i];
        float p[4], dir[4], len;
        if (!d->light_enabled[i])
            continue;
        p[0] = l->Position.x, p[1] = l->Position.y, p[2] = l->Position.z, p[3] = 1.0f;
        transform4(p, &d->transform[D3DTS_VIEW], u->lpos[n]);
        u->lpos[n][3] = l->Range > 0.0f ? l->Range : 1e30f;
        dir[0] = l->Direction.x, dir[1] = l->Direction.y, dir[2] = l->Direction.z, dir[3] = 0.0f;
        transform4(dir, &d->transform[D3DTS_VIEW], u->ldir[n]);
        len = sqrtf(u->ldir[n][0] * u->ldir[n][0] + u->ldir[n][1] * u->ldir[n][1] + u->ldir[n][2] * u->ldir[n][2]);
        if (len > 0.0f)
            u->ldir[n][0] /= len, u->ldir[n][1] /= len, u->ldir[n][2] /= len;
        u->ldir[n][3] = l->Falloff;
        memcpy(u->ldif[n], &l->Diffuse, 16);
        memcpy(u->lspc[n], &l->Specular, 16);
        memcpy(u->lamb[n], &l->Ambient, 16);
        u->latt[n][0] = l->Attenuation0, u->latt[n][1] = l->Attenuation1, u->latt[n][2] = l->Attenuation2;
        u->lspot[n][0] = cosf(l->Theta * 0.5f);
        u->lspot[n][1] = cosf(l->Phi * 0.5f);
        n++;
    }
}

static uint32_t *scratch_idx(int n)
{
    static uint32_t *buf;
    static int cap;

    if (n > cap) {
        int ncap = cap ? cap : 4096;
        uint32_t *nb;
        while (ncap < n)
            ncap *= 2;
        nb = (uint32_t *)realloc(buf, (size_t)ncap * sizeof(uint32_t));
        if (!nb)
            return NULL;
        buf = nb;
        cap = ncap;
    }
    return buf;
}

/* The inputs of the last draw's shader key and uniforms, and those. */
static struct {
    int valid, fw;
    float sq;
    DWORD fvf;
    GdlFvfLayout lay;
    DWORD rs[D3DRS_MAX];
    DWORD ts[4][D3DTSS_MAX];
    unsigned gen; /* the device's: viewport, transforms, lights, material */
    GdlTexture *tex[GDL_MAX_STAGES];
    GdlPalette *pal[GDL_MAX_STAGES];
    GdlShaderKey key;
    GdlUniforms u;
} last;

/* Whose the draws are now (gdl_platform.h). */
static GdlOwner owner_now;
static int owned;

#define JOINTS_MOST 320 /* and what the view left behind, 64 at most */
#define UNDRAWN_MOST 512
static GdlJoint joints_now[JOINTS_MOST + UNDRAWN_MOST]; /* between two draws */
static int njoints_now, nundrawn_now;
static int drew; /* since the owner was told */
static unsigned through_frame; /* whose see-through things are being drawn */

unsigned gdl_draw_owners(void)
{
    return gdl_config.interpolate ? (unsigned)g_dev.swaps + 1u : 0u;
}

/* A particle was told of and never drawn: off the screen, most often. */
static void undrawn(void)
{
    GdlJoint *j = &joints_now[njoints_now];

    if (!owned || drew || owner_now.model != GDL_PARTICLE || gdl_frame_replaying || gdl_frame_unshown ||
        nundrawn_now == UNDRAWN_MOST || njoints_now == JOINTS_MOST + UNDRAWN_MOST)
        return;
    memset(j, 0, sizeof(*j));
    j->id = owner_now.id;
    j->left = GDL_PARTICLE;
    njoints_now++;
    nundrawn_now++;
}

void gdl_draw_flat(unsigned long long id)
{
    undrawn();
    drew = 0;
    owned = id != 0;
    memset(&owner_now, 0, sizeof(owner_now));
    owner_now.id = id;
    owner_now.model = GDL_FLAT;
}

void gdl_draw_particle(unsigned long long id, unsigned long long parent, const float cam[3][4])
{
    gdl_draw_flat(id);
    owner_now.parent = parent;
    owner_now.model = GDL_PARTICLE;
    memcpy(owner_now.cam, cam, sizeof(owner_now.cam));
}

void gdl_draw_joint(unsigned long long id, unsigned long long parent, const float on_parent[3][4])
{
    GdlJoint *j = &joints_now[njoints_now];

    if (njoints_now - nundrawn_now == JOINTS_MOST)
        return; /* what it carries is drawn as the newer frame has it */
    j->id = id;
    j->parent = parent;
    memcpy(j->on_parent, on_parent, sizeof(j->on_parent));
    j->left = j->before = 0;
    njoints_now++;
}

void gdl_draw_through(void)
{
    through_frame = (unsigned)g_dev.swaps + 1u;
}

void gdl_draw_left(unsigned long long id, unsigned long long model, const float world[3][4])
{
    int n = njoints_now;

    gdl_draw_joint(id, 0, world);
    if (njoints_now > n)
        joints_now[n].left = model;
}

void gdl_draw_owner(unsigned long long id, unsigned long long parent, unsigned long long model,
                    const float world[3][4], const float cam[3][4])
{
    owned = id != 0;
    if (!owned)
        return;
    owner_now.id = id;
    owner_now.parent = parent;
    owner_now.model = model;
    memcpy(owner_now.world, world, sizeof(owner_now.world));
    memcpy(owner_now.cam, cam, sizeof(owner_now.cam));
    owner_now.through = through_frame == (unsigned)g_dev.swaps + 1u;
}

/* One draw: `verts` is vertex 0 for the indices (or for first..first+count). */
static void draw_common_body(DWORD prim, const uint8_t *verts, uint32_t vbytes, DWORD fvf, int first, int count,
                             const uint32_t *idx, int nidx);

/* GDL_DRAW_STATS (gl_d3d.c): the time in the layer's draws. */
void gdl_draw_stats_d3d(uint64_t ticks);
int gdl_draw_stats_on(void);

static void draw_common(DWORD prim, const uint8_t *verts, uint32_t vbytes, DWORD fvf, int first, int count,
                        const uint32_t *idx, int nidx)
{
    if (gdl_draw_stats_on()) {
        uint64_t t0 = SDL_GetPerformanceCounter();
        draw_common_body(prim, verts, vbytes, fvf, first, count, idx, nidx);
        gdl_draw_stats_d3d(SDL_GetPerformanceCounter() - t0);
        return;
    }
    draw_common_body(prim, verts, vbytes, fvf, first, count, idx, nidx);
}

static void draw_common_body(DWORD prim, const uint8_t *verts, uint32_t vbytes, DWORD fvf, int first, int count,
                             const uint32_t *idx, int nidx)
{
    struct D3DDevice *d = &g_dev;
    GdlFvfLayout lay;
    GdlKeyInput in;
    GdlDraw dr;
    unsigned mode;
    int expand, s, fw, same;
    float sq;

    drew = 1;
    if (gdl_frame_replaying || gdl_frame_unshown)
        return; /* a replayed frame draws nothing (D3DDevice_Clear) */
    if (!verts || count <= 0 || gdl_prim_gl_mode(prim, &mode, &expand) != 0)
        return;
    sq = gdl_glb_x_squeeze();
    if (!last.valid || last.fvf != fvf) {
        gdl_fvf_layout(fvf, &lay);
        last.valid = 0;
    } else {
        lay = last.lay;
    }
    if (!lay.pos_comps)
        return;
    fw = sq != 1.0f && fills_width(verts, &lay, first, count, idx, nidx);
    /* Most draws come in the state of the draw before; then its shader key
     * and uniforms stand, and the GL side can skip its own comparison. */
    /* CULLMODE is GL state only (the game flips it between CW and CCW from
     * draw to draw), so it doesn't stop the key and uniforms being reused;
     * it does make the draw differ from the last for the GL side. */
    same = last.valid && last.fw == fw && last.sq == sq &&
           memcmp(last.rs, D3D__RenderState, D3DRS_CULLMODE * sizeof(DWORD)) == 0 &&
           memcmp(last.rs + D3DRS_CULLMODE + 1, D3D__RenderState + D3DRS_CULLMODE + 1,
                  (D3DRS_MAX - D3DRS_CULLMODE - 1) * sizeof(DWORD)) == 0 &&
           memcmp(last.ts, D3D__TextureState, sizeof(last.ts)) == 0 &&
           last.gen == d->gen &&
           memcmp(last.tex, d->texture, sizeof(last.tex)) == 0 &&
           memcmp(last.pal, d->palette, sizeof(last.pal)) == 0;
    if (!same) {
        memset(&in, 0, sizeof(in));
        in.fvf = fvf;
        in.rs = D3D__RenderState;
        in.ts = (const DWORD(*)[D3DTSS_MAX])D3D__TextureState;
        for (s = 0; s < GDL_MAX_LIGHTS; s++) {
            in.light_enabled[s] = d->light_enabled[s];
            in.light_type[s] = d->light[s].Type;
        }
        for (s = 0; s < GDL_MAX_STAGES; s++)
            in.has_texture[s] = d->texture[s] != NULL;
        gdl_build_shader_key(&in, &last.key);
        build_uniforms(&last.u, fw);
        last.lay = lay;
        last.fvf = fvf;
        last.fw = fw;
        last.sq = sq;
        memcpy(last.rs, D3D__RenderState, sizeof(last.rs));
        memcpy(last.ts, D3D__TextureState, sizeof(last.ts));
        last.gen = d->gen;
        memcpy(last.tex, d->texture, sizeof(last.tex));
        memcpy(last.pal, d->palette, sizeof(last.pal));
        last.valid = 1;
    }

    memset(&dr, 0, sizeof(dr));
    dr.owner = owned ? &owner_now : NULL;
    dr.joints = joints_now;
    dr.njoints = njoints_now;
    njoints_now = nundrawn_now = 0;
    dr.key = &last.key;
    dr.layout = &lay;
    dr.u = &last.u;
    dr.same_as_last = same && last.rs[D3DRS_CULLMODE] == D3D__RenderState[D3DRS_CULLMODE];
    dr.same_but_cull = same;
    last.rs[D3DRS_CULLMODE] = D3D__RenderState[D3DRS_CULLMODE];
    dr.vertices = verts;
    dr.vertex_bytes = vbytes;
    dr.gl_mode = mode;
    if (expand) {
        int n = gdl_prim_expanded_count(prim, idx ? nidx : count);
        uint32_t *out = scratch_idx(n > 0 ? n : 1);
        if (!out || n <= 0) {
            last.valid = 0; /* the next draw sends its state again (GDL_RENDER_THREAD) */
            return;
        }
        if (!idx) {
            /* Expand 0..count-1 relative to `first`. */
            dr.vertices = verts + (size_t)first * (size_t)lay.stride;
            dr.vertex_bytes = (uint32_t)count * (uint32_t)lay.stride;
        }
        dr.nindices = gdl_prim_expand(prim, idx ? nidx : count, idx, out);
        dr.indices = out;
    } else if (idx) {
        dr.indices = idx;
        dr.nindices = nidx;
    } else {
        dr.first = first;
        dr.count = count;
    }
    d->draws++;
    if (!gdl_rt_posting()) {
        GdlStateView sv;
        gdl_state_now(&sv);
        gdl_interp_record_draw(&dr, same, &sv);
    }
    gdl_glb_draw(&dr);
}

static DWORD current_fvf(void)
{
    if (g_dev.fvf)
        return g_dev.fvf;
    return g_dev.stream ? g_dev.stream->fvf : 0;
}

void WINAPI D3DDevice_DrawVertices(DWORD PrimitiveType, UINT StartVertex, UINT VertexCount)
{
    GdlBuffer *vb = g_dev.stream;
    DWORD fvf = current_fvf();
    int stride = g_dev.stream_stride ? (int)g_dev.stream_stride : gdl_fvf_stride(fvf);
    uint32_t need = (StartVertex + VertexCount) * (uint32_t)stride;

    if (!vb || need > vb->length)
        return;
    if (stride != gdl_fvf_stride(fvf))
        return; /* stream stride must match the FVF for fixed-function draws */
    draw_common(PrimitiveType, vb->mem, vb->length, fvf, (int)StartVertex, (int)VertexCount, NULL, 0);
}

/* Converts 16-bit indices plus a base, and finds the vertex range used. */
static const uint32_t *widen_indices(const WORD *in, int n, UINT base, uint32_t *minv, uint32_t *maxv)
{
    uint32_t *out = scratch_idx(n * 2 + 6); /* room for the expansion after it */
    uint32_t lo = 0xFFFFFFFFu, hi = 0;
    int i;

    if (!out)
        return NULL;
    for (i = 0; i < n; i++) {
        uint32_t v = (uint32_t)in[i] + base;
        out[n + i] = v;
        if (v < lo)
            lo = v;
        if (v > hi)
            hi = v;
    }
    for (i = 0; i < n; i++)
        out[i] = out[n + i] - lo;
    *minv = lo;
    *maxv = hi;
    return out;
}

static void draw_indexed(DWORD prim, UINT count, const WORD *indices, const uint8_t *verts, uint32_t vlen,
                         int stride, UINT base, DWORD fvf)
{
    uint32_t lo, hi, *copy;
    const uint32_t *idx;

    if (!indices || !count || stride != gdl_fvf_stride(fvf))
        return;
    idx = widen_indices(indices, (int)count, base, &lo, &hi);
    if (!idx || (uint64_t)(hi + 1) * (uint64_t)stride > vlen)
        return;
    /* The expansion writes into the same scratch buffer, so copy first. */
    copy = (uint32_t *)malloc(count * sizeof(uint32_t));
    if (!copy)
        return;
    memcpy(copy, idx, count * sizeof(uint32_t));
    draw_common(prim, verts + (size_t)lo * (size_t)stride, (hi - lo + 1) * (uint32_t)stride, fvf, 0,
                (int)(hi - lo + 1), copy, (int)count);
    free(copy);
}

void WINAPI D3DDevice_DrawIndexedVertices(DWORD PrimitiveType, UINT VertexCount, const WORD *pIndexData)
{
    GdlBuffer *vb = g_dev.stream;
    DWORD fvf = current_fvf();

    if (!vb)
        return;
    draw_indexed(PrimitiveType, VertexCount, pIndexData, vb->mem, vb->length,
                 g_dev.stream_stride ? (int)g_dev.stream_stride : gdl_fvf_stride(fvf), g_dev.base_vertex, fvf);
}

void WINAPI D3DDevice_DrawVerticesUP(DWORD PrimitiveType, UINT VertexCount, const void *pVertexStreamZeroData,
                                     UINT VertexStreamZeroStride)
{
    DWORD fvf = g_dev.fvf;

    if (!pVertexStreamZeroData || (int)VertexStreamZeroStride != gdl_fvf_stride(fvf))
        return;
    draw_common(PrimitiveType, (const uint8_t *)pVertexStreamZeroData, VertexCount * VertexStreamZeroStride, fvf,
                0, (int)VertexCount, NULL, 0);
}

void WINAPI D3DDevice_DrawIndexedVerticesUP(DWORD PrimitiveType, UINT VertexCount, const void *pIndexData,
                                            const void *pVertexStreamZeroData, UINT VertexStreamZeroStride)
{
    /* The vertex data has no length; the indices bound it. */
    draw_indexed(PrimitiveType, VertexCount, (const WORD *)pIndexData, (const uint8_t *)pVertexStreamZeroData,
                 0xFFFFFFFFu, (int)VertexStreamZeroStride, 0, g_dev.fvf);
}

/* ---- Overlay and movies (docs/gfx.md, docs/movies.md) ---- */

void WINAPI D3DDevice_EnableOverlay(BOOL Enable)
{
    g_dev.overlay_enabled = Enable != 0;
    if (!Enable)
        gdl_glb_overlay(NULL, NULL, NULL);
}

void WINAPI D3DDevice_UpdateOverlay(D3DSurface *pSurface, const RECT *SrcRect, const RECT *DstRect,
                                    BOOL EnableColorKey, D3DCOLOR ColorKey)
{
    /* The movie player (src/platform/movie/play.c) shows each picture
     * through the overlay: the surface's texels from now until the next
     * call or EnableOverlay(FALSE), in place of the back buffer. No colour
     * key: the game never asks for one. */
    const GdlSurface *s = (const GdlSurface *)pSurface;

    (void)EnableColorKey;
    (void)ColorKey;
    if (!g_dev.overlay_enabled)
        return;
    gdl_glb_overlay(s && s->tex ? s->tex : NULL, SrcRect, DstRect);
}

HRESULT WINAPI WmvCreateDecoder(const char *szFileName, void *pDevice, DWORD dwFlags, void *pAllocator,
                                void **ppDecoder)
{
    /* The XDK's own WMV decoder, which only the Xbox's x86 player on the
     * boot path calls: there is none, so that player skips every movie.
     * The 64-bit builds play them with the port's own player instead
     * (src/platform/movie). */
    (void)szFileName;
    (void)pDevice;
    (void)dwFlags;
    (void)pAllocator;
    if (ppDecoder)
        *ppDecoder = NULL;
    return E_FAIL;
}

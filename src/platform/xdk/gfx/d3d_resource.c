/* Resources: reference counts, textures, surfaces, palettes and vertex and
 * index buffers. Their memory is host memory the game writes through Lock;
 * textures upload to GL when next used (gl_d3d.c). */
#include "d3d_internal.h"
#include "gdl_rt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int gdl_d3d_live_resources;

void gdl_resource_init(D3DResource *r, DWORD type)
{
    r->Common = type | 1; /* one reference */
    r->Data = 0;
    r->Lock = 0;
    gdl_d3d_live_resources++;
}

ULONG WINAPI D3DResource_AddRef(D3DResource *pThis)
{
    DWORD n;

    if (!pThis)
        return 0;
    n = (pThis->Common & D3DCOMMON_REFCOUNT_MASK) + 1;
    pThis->Common = (pThis->Common & ~D3DCOMMON_REFCOUNT_MASK) | (n & D3DCOMMON_REFCOUNT_MASK);
    return n;
}

ULONG WINAPI D3DResource_Release(D3DResource *pThis)
{
    DWORD n;

    if (!pThis)
        return 0;
    n = pThis->Common & D3DCOMMON_REFCOUNT_MASK;
    if (n == 0)
        return 0;
    if (n > 1) {
        pThis->Common = (pThis->Common & ~D3DCOMMON_REFCOUNT_MASK) | (n - 1);
        return n - 1;
    }
    pThis->Common &= ~D3DCOMMON_REFCOUNT_MASK;
    gdl_resource_destroy(pThis);
    return 0;
}

static void unbind_everywhere(const void *r)
{
    struct D3DDevice *d = gdl_d3d_device();
    int s;

    for (s = 0; s < GDL_MAX_STAGES; s++) {
        if ((const void *)d->texture[s] == r)
            d->texture[s] = NULL;
        if ((const void *)d->palette[s] == r)
            d->palette[s] = NULL;
    }
    if ((const void *)d->stream == r)
        d->stream = NULL;
    if ((const void *)d->indices == r)
        d->indices = NULL;
    gdl_interp_forget(r);
}

/* GDL_DRAW_STATS (gl_d3d.c): texture and palette writes, and resources
 * freed, which a render thread would have to wait for. */
uint64_t gdl_ds_locks[3];

void gdl_resource_destroy(D3DResource *r)
{
    DWORD type = GDL_RES_TYPE(r);

    gdl_ds_locks[2]++;
    gdl_glb_flush(); /* a batched draw may still use it */
    gdl_rt_sync();   /* and so may a queued one (GDL_RENDER_THREAD) */
    unbind_everywhere(r);
    gdl_d3d_live_resources--;
    if (type == D3DCOMMON_TYPE_SURFACE) {
        GdlSurface *s = (GdlSurface *)r;
        if (s->tex) {
            s->tex->surfaces[s->level] = NULL;
            D3DResource_Release(&s->tex->h.r); /* observed: a surface releases its parent */
        }
        gdl_xdk_free(s);
    } else if (type == D3DCOMMON_TYPE_TEXTURE) {
        gdl_texture_destroy((GdlTexture *)r);
    } else if (type == D3DCOMMON_TYPE_VERTEXBUFFER || type == D3DCOMMON_TYPE_INDEXBUFFER) {
        GdlBuffer *b = (GdlBuffer *)r;
        gdl_xdk_free(b->mem);
        gdl_xdk_free(b);
    } else {
        gdl_xdk_free(r);
    }
}

/* ---- Textures ---- */

static uint32_t log2u(uint32_t v)
{
    uint32_t n = 0;
    while ((1u << n) < v && n < 15)
        n++;
    return n;
}

int gdl_texture_level_pitch(uint32_t fmt, int w, int h, uint32_t size)
{
    int bpp = 0, sw = 0, comp = 0, pal = 0, rows;

    gdl_texfmt_info(fmt, &bpp, &sw, &comp, &pal);
    rows = comp ? (h + 3) / 4 : h;
    if (rows < 1)
        rows = 1;
    (void)w;
    return (int)(size / (uint32_t)rows);
}

GdlTexture *gdl_texture_create(UINT w, UINT h, UINT levels, DWORD usage, uint32_t fmt)
{
    GdlTexture *t;
    uint32_t total = 0;
    int l, maxl = 1;
    int bpp = 0, sw = 0, comp = 0, pal = 0;

    (void)usage;
    if (!w || !h || !gdl_texfmt_info(fmt, &bpp, &sw, &comp, &pal))
        return NULL;
    while (maxl < GDL_MAX_LEVELS && ((w >> maxl) || (h >> maxl)))
        maxl++;
    if (levels == 0 || (int)levels > maxl)
        levels = (UINT)maxl;
    t = (GdlTexture *)gdl_xdk_calloc(1, sizeof(*t));
    if (!t)
        return NULL;
    t->fmt = fmt;
    t->width = (int)w;
    t->height = (int)h;
    t->levels = (int)levels;
    t->bpp = bpp;
    t->swizzled = sw;
    t->compressed = comp;
    t->paletted = pal;
    for (l = 0; l < t->levels; l++) {
        int lw = (int)(w >> l), lh = (int)(h >> l);
        if (lw < 1)
            lw = 1;
        if (lh < 1)
            lh = 1;
        t->level_w[l] = lw;
        t->level_h[l] = lh;
        t->level_off[l] = total;
        t->level_size[l] = gdl_texfmt_level_size(fmt, lw, lh);
        t->level_pitch[l] = gdl_texture_level_pitch(fmt, lw, lh, t->level_size[l]);
        total += (t->level_size[l] + 127u) & ~127u; /* levels start 128-byte aligned */
    }
    t->mem = (uint8_t *)gdl_xdk_calloc_data(1, total ? total : 1);
    if (!t->mem) {
        gdl_xdk_free(t);
        return NULL;
    }
    gdl_resource_init(&t->h.r, D3DCOMMON_TYPE_TEXTURE);
    /* Packed header fields as the XDK describes them: dimension 2, the
     * format code, the level count and log2 sizes; linear formats also
     * fill Size with width-1, height-1 and pitch/64-1. */
    t->h.Format = (2u << 4) | ((fmt & 0xFF) << 8) | (((DWORD)t->levels & 0xF) << 16);
    if (sw || comp)
        t->h.Format |= (log2u(w) << 20) | (log2u(h) << 24);
    else
        t->h.Size = ((w - 1) & 0xFFF) | (((h - 1) & 0xFFF) << 12) |
                    ((((DWORD)t->level_pitch[0] / 64u) - 1) & 0xFF) << 24;
    t->dirty = 1;
    return t;
}

void gdl_texture_destroy(GdlTexture *t)
{
    gdl_glb_texture_free(t);
    gdl_xdk_free(t->mem);
    gdl_xdk_free(t);
}

HRESULT WINAPI D3DDevice_CreateTexture(UINT Width, UINT Height, UINT Levels, DWORD Usage, D3DFORMAT Format,
                                       DWORD Pool, D3DTexture **ppTexture)
{
    GdlTexture *t;

    (void)Pool;
    if (!ppTexture)
        return D3DERR_INVALIDCALL;
    t = gdl_texture_create(Width, Height, Levels, Usage, (uint32_t)Format);
    *ppTexture = t ? &t->h : NULL;
    if (!t) {
        fprintf(stderr, "gdl: CreateTexture %ux%u format 0x%x failed\n", (unsigned)Width, (unsigned)Height,
                (unsigned)Format);
        return E_OUTOFMEMORY;
    }
    return S_OK;
}

HRESULT WINAPI D3DXCreateTexture(D3DDevice *pDevice, UINT Width, UINT Height, UINT MipLevels, DWORD Usage,
                                 D3DFORMAT Format, DWORD Pool, D3DTexture **ppTexture)
{
    (void)pDevice;
    return D3DDevice_CreateTexture(Width, Height, MipLevels, Usage, Format, Pool, ppTexture);
}

DWORD WINAPI D3DBaseTexture_GetLevelCount(D3DBaseTexture *pThis)
{
    /* The retail call site passes 0 and wants a non-zero result: the linker
     * folded this with Direct3DCreate8 (both are `return 1`), docs/gfx.md. */
    if (!pThis)
        return 1;
    return ((const GdlTexture *)pThis)->levels;
}

HRESULT WINAPI D3DTexture_LockRect(D3DTexture *pThis, UINT Level, D3DLOCKED_RECT *pLockedRect, const RECT *pRect,
                                   DWORD Flags)
{
    GdlTexture *t = (GdlTexture *)pThis;
    uint8_t *p;

    gdl_glb_flush(); /* batched draws use the texture as it is now */

    if (!t || !pLockedRect || (int)Level >= t->levels)
        return D3DERR_INVALIDCALL;
    p = t->mem + t->level_off[Level];
    if (pRect && !t->swizzled && !t->compressed)
        p += pRect->top * t->level_pitch[Level] + pRect->left * (t->bpp / 8);
    pLockedRect->Pitch = t->level_pitch[Level];
    pLockedRect->pBits = p;
    if (!(Flags & D3DLOCK_READONLY)) {
        t->dirty = 1;
        t->writes++;
        gdl_ds_locks[0]++;
    }
    return S_OK;
}

HRESULT WINAPI D3DTexture_GetSurfaceLevel(D3DTexture *pThis, UINT Level, D3DSurface **ppSurfaceLevel)
{
    GdlTexture *t = (GdlTexture *)pThis;
    GdlSurface *s;

    if (!t || !ppSurfaceLevel || (int)Level >= t->levels)
        return D3DERR_INVALIDCALL;
    s = t->surfaces[Level];
    if (s) {
        D3DResource_AddRef(&s->h.c.r);
    } else {
        s = (GdlSurface *)gdl_xdk_calloc(1, sizeof(*s));
        if (!s)
            return E_OUTOFMEMORY;
        gdl_resource_init(&s->h.c.r, D3DCOMMON_TYPE_SURFACE);
        s->h.c.Format = t->h.Format;
        s->h.c.Size = t->h.Size;
        s->h.Parent = &t->h;
        s->tex = t;
        s->level = (int)Level;
        s->width = t->level_w[Level];
        s->height = t->level_h[Level];
        s->fmt = t->fmt;
        t->surfaces[Level] = s;
        D3DResource_AddRef(&t->h.r);
    }
    *ppSurfaceLevel = &s->h;
    return S_OK;
}

/* ---- Palettes ---- */

HRESULT WINAPI D3DDevice_CreatePalette(DWORD Size, D3DPalette **ppPalette)
{
    GdlPalette *p;

    if (!ppPalette || Size > D3DPALETTE_32)
        return D3DERR_INVALIDCALL;
    p = (GdlPalette *)gdl_xdk_calloc(1, sizeof(*p));
    if (!p)
        return E_OUTOFMEMORY;
    gdl_resource_init(&p->h, D3DCOMMON_TYPE_PALETTE);
    p->count = 256 >> Size;
    *ppPalette = &p->h;
    return S_OK;
}

HRESULT WINAPI D3DPalette_Lock(D3DPalette *pThis, D3DCOLOR **ppColors, DWORD Flags)
{
    GdlPalette *p = (GdlPalette *)pThis;

    gdl_glb_flush(); /* batched draws use the palette as it is now */

    if (!p || !ppColors)
        return D3DERR_INVALIDCALL;
    *ppColors = p->colors;
    if (!(Flags & D3DLOCK_READONLY)) {
        p->version++;
        gdl_ds_locks[1]++;
    }
    return S_OK;
}

/* ---- Vertex and index buffers ---- */

static HRESULT create_buffer(UINT len, DWORD type, DWORD fvf, GdlBuffer **out)
{
    GdlBuffer *b = (GdlBuffer *)gdl_xdk_calloc(1, sizeof(*b));

    if (!b)
        return E_OUTOFMEMORY;
    b->mem = (uint8_t *)gdl_xdk_calloc_data(1, len ? len : 1);
    if (!b->mem) {
        gdl_xdk_free(b);
        return E_OUTOFMEMORY;
    }
    b->length = len;
    b->fvf = fvf;
    gdl_resource_init(&b->h, type);
    *out = b;
    return S_OK;
}

HRESULT WINAPI D3DDevice_CreateVertexBuffer(UINT Length, DWORD Usage, DWORD FVF, DWORD Pool,
                                            D3DVertexBuffer **ppVertexBuffer)
{
    GdlBuffer *b;
    HRESULT hr;

    (void)Usage;
    (void)Pool;
    if (!ppVertexBuffer)
        return D3DERR_INVALIDCALL;
    hr = create_buffer(Length, D3DCOMMON_TYPE_VERTEXBUFFER, FVF, &b);
    *ppVertexBuffer = SUCCEEDED(hr) ? &b->h : NULL;
    return hr;
}

HRESULT WINAPI D3DDevice_CreateIndexBuffer(UINT Length, DWORD Usage, D3DFORMAT Format, DWORD Pool,
                                           D3DIndexBuffer **ppIndexBuffer)
{
    GdlBuffer *b;
    HRESULT hr;

    (void)Usage;
    (void)Format; /* Xbox index buffers are 16-bit */
    (void)Pool;
    if (!ppIndexBuffer)
        return D3DERR_INVALIDCALL;
    hr = create_buffer(Length, D3DCOMMON_TYPE_INDEXBUFFER, 0, &b);
    *ppIndexBuffer = SUCCEEDED(hr) ? &b->h : NULL;
    return hr;
}

static HRESULT lock_buffer(D3DResource *r, UINT off, BYTE **pp)
{
    GdlBuffer *b = (GdlBuffer *)r;

    if (!b || !pp || off > b->length)
        return D3DERR_INVALIDCALL;
    *pp = b->mem + off;
    return S_OK;
}

HRESULT WINAPI D3DVertexBuffer_Lock(D3DVertexBuffer *pThis, UINT OffsetToLock, UINT SizeToLock, BYTE **ppbData,
                                    DWORD Flags)
{
    (void)SizeToLock;
    (void)Flags; /* vertices are read at draw time, so no lock state is kept */
    return lock_buffer(pThis, OffsetToLock, ppbData);
}

HRESULT WINAPI D3DIndexBuffer_Lock(D3DIndexBuffer *pThis, UINT OffsetToLock, UINT SizeToLock, BYTE **ppbData,
                                   DWORD Flags)
{
    (void)SizeToLock;
    (void)Flags;
    return lock_buffer(pThis, OffsetToLock, ppbData);
}

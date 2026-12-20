/* Frame interpolation (GDL_INTERPOLATE, docs/pc-settings.md "Frame pacing").
 *
 * The game runs at its own 29.4 fps and must keep doing so: its logic,
 * physics and animation all count 34 ms frames. To show about twice as
 * many pictures, every draw of a game frame is also recorded here: the
 * shader key, uniforms, render and texture state, textures, viewport and
 * a copy of the vertices and indices, plus the clears. At the frame's end
 * (gdl_d3d_present) the last two recorded frames make an in-between one:
 * each draw of the new frame is paired with the same draw of the frame
 * before, and drawn again with its vertices half way between the two. That
 * picture is shown at once and the game's own frame is held back, to be
 * shown half a frame later (gdl_d3d_present_held, from the game's wait for
 * its next frame). So the screen shows N-1, then N-1/2, then N, 17 ms
 * apart, one half frame later than without it.
 *
 * The game transforms every vertex itself (the world and view transforms
 * stay identity; only the projection changes), so the vertices carry all
 * the motion: positions and normals are what is blended. Colours, texture
 * coordinates and state come from the newer frame.
 *
 * Pairing: a draw's signature is its shader key, render and texture
 * state, textures, palettes, vertex layout, primitive type and counts.
 * The two frames' draws are aligned in order by signature, as a diff
 * would (pair_frames), so a draw that came or went shifts nothing after
 * it; where several draws share a signature, each then takes the nearest
 * of them (pair_nearest). A pair blends as a whole when its vertices have the same texture
 * coordinates, vertex for vertex. The game strips its characters afresh
 * every frame, so their draws don't pair like that; their vertices are
 * found one by one instead, by texture coordinates within the same mesh
 * (vlookup). Nothing blends that moved a fifth of the screen or more, so
 * new draws and camera cuts show the newer frame; nor, where the game draws
 * the same model more than once (a crowd of grunts), what would be drawn
 * across to the copy beside it (blend_by_vertex, pair_check_whole). If most of a frame
 * doesn't pair (a cut, a new screen), no in-between frame is made and the
 * frame is shown as without the setting.
 *
 * Everything here is CPU work; the drawing goes through gdl_glb_draw and
 * gdl_glb_clear into a separate framebuffer (gl_d3d.c). */
#include "d3d_internal.h"
#include "gdl_platform.h"
#include "gdl_rt.h"
#ifdef __SWITCH__
#include <switch.h>
#endif

#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { CMD_DRAW, CMD_CLEAR };

typedef struct IDraw {
    uint32_t key, u, rs, ts, vp;   /* pool indices */
    GdlTexture *tex[GDL_MAX_STAGES];
    GdlPalette *pal[GDL_MAX_STAGES];
    DWORD cull;
    GdlFvfLayout layout;
    unsigned gl_mode;
    uint32_t voff, vbytes; /* in the vertex arena */
    uint32_t ioff;         /* in the index arena */
    int nidx, count;       /* indices, or vertices drawn without */
    uint64_t sig;
    uint64_t mesh;         /* sig without the counts: vlookup */
    uint64_t loose;        /* the geometry only: layout, counts, first texture (pair_rest) */
    float c[3];            /* centre of the positions */
    int nverts;            /* vertices in the copy */
    int next;              /* the frame's next draw with the same signature */
} IDraw;

typedef struct IClear {
    uint32_t vp;
    DWORD count, flags, stencil;
    D3DCOLOR color;
    float z;
    uint32_t roff; /* rects, in the rect arena */
} IClear;

typedef struct ICmd {
    uint8_t type;
    uint32_t i;
} ICmd;

#define POOL(T, name)                                                                                  \
    struct {                                                                                           \
        T *a;                                                                                          \
        size_t n, cap;                                                                                 \
    } name

typedef struct Frame {
    POOL(ICmd, cmd);
    POOL(IDraw, draw);
    POOL(IClear, clear);
    POOL(GdlShaderKey, key);
    POOL(GdlUniforms, u);
    POOL(DWORD, rs);  /* D3DRS_MAX each */
    POOL(DWORD, ts);  /* GDL_MAX_STAGES * D3DTSS_MAX each */
    POOL(D3DVIEWPORT8, vp);
    POOL(uint8_t, v);
    POOL(uint32_t, idx);
    POOL(D3DRECT, rect);
    int bad;                             /* a pool didn't grow */
} Frame;

static Frame frames[2];
static int cur;         /* frames[cur] is being recorded */
static int have_prev;   /* frames[cur ^ 1] holds the frame before */
static int recording = -1;
static uint64_t gl_at[3]; /* gdl_glb_counts at the second pass's start */
static struct {
    uint64_t frames, made, draws, blended, by_vertex;
    uint64_t t_record, t_pair, t_draw; /* performance counter ticks */
    uint64_t t_settle;                 /* the frame end's wait for the record's finish, and its rest */
    uint64_t t_vtable, t_blend, t_gl;  /* parts of t_draw */
    uint64_t gl_submits, t_submit;     /* the second pass's GL submits, and their time (in t_gl) */
    uint64_t verts, verts_by_vertex;   /* vertices blended: whole draws, one by one */
} stats;

static void record_settle(void);
static void record_forget_frame(void);
static int record_helper_on(void);
static void record_kick(Frame *f);

static int grow(void **a, size_t *cap, size_t need, size_t size)
{
    size_t n = *cap ? *cap : 64;
    void *nb;

    if (need <= *cap)
        return 1;
    while (n < need)
        n *= 2;
    nb = realloc(*a, n * size);
    if (!nb)
        return 0;
    *a = nb;
    *cap = n;
    return 1;
}

#define PUSH(f, pool, count) \
    (grow((void **)&(f)->pool.a, &(f)->pool.cap, (f)->pool.n + (count), sizeof(*(f)->pool.a)) ? 1 : ((f)->bad = 1, 0))

static uint64_t hash_bytes(const void *p, size_t n, uint64_t h)
{
    const uint8_t *b = (const uint8_t *)p;
    size_t i = 0;

    for (; i + 8 <= n; i += 8) {
        uint64_t w;
        memcpy(&w, b + i, 8);
        h = (h ^ w) * 0x100000001B3ull;
        h ^= h >> 29;
    }
    for (; i < n; i++)
        h = (h ^ b[i]) * 0x100000001B3ull;
    return h;
}

static void frame_reset(Frame *f)
{
    f->cmd.n = f->draw.n = f->clear.n = f->key.n = f->u.n = f->rs.n = f->ts.n = f->vp.n = 0;
    f->v.n = f->idx.n = f->rect.n = 0;
    f->bad = 0;
}

int gdl_interp_on(void)
{
    if (recording < 0)
        recording = gdl_config.interpolate;
    return recording && gdl_glb_available();
}

void gdl_interp_reset(void)
{
    record_settle();
    frame_reset(&frames[0]);
    frame_reset(&frames[1]);
    record_forget_frame();
    have_prev = 0;
}

/* The viewport pool's index for this viewport. */
static uint32_t vp_index(Frame *f, const D3DVIEWPORT8 *vp)
{
    if (f->vp.n && memcmp(&f->vp.a[f->vp.n - 1], vp, sizeof(*vp)) == 0)
        return (uint32_t)(f->vp.n - 1);
    if (!PUSH(f, vp, 1))
        return 0;
    f->vp.a[f->vp.n] = *vp;
    return (uint32_t)f->vp.n++;
}

static int push_cmd(Frame *f, int type, size_t i)
{
    if (!PUSH(f, cmd, 1))
        return 0;
    f->cmd.a[f->cmd.n].type = (uint8_t)type;
    f->cmd.a[f->cmd.n].i = (uint32_t)i;
    f->cmd.n++;
    return 1;
}

void gdl_interp_record_clear(const D3DVIEWPORT8 *vp, DWORD count, const D3DRECT *rects, DWORD flags,
                             D3DCOLOR color, float z, DWORD stencil)
{
    Frame *f = &frames[cur];
    IClear *c;
    DWORD n = rects ? count : 0;

    if (!gdl_interp_on() || f->bad || !PUSH(f, clear, 1) || (n && !PUSH(f, rect, n)))
        return;
    c = &f->clear.a[f->clear.n];
    c->vp = vp_index(f, vp);
    c->count = n;
    c->flags = flags;
    c->color = color;
    c->z = z;
    c->stencil = stencil;
    c->roff = (uint32_t)f->rect.n;
    if (n)
        memcpy(f->rect.a + f->rect.n, rects, n * sizeof(*rects));
    f->rect.n += n;
    if (push_cmd(f, CMD_CLEAR, f->clear.n))
        f->clear.n++;
}

/* A draw as gdl_glb_draw gets it, in the device's state now. `same` is
 * draw_common's: the key, uniforms, state (but CULLMODE), textures and
 * palettes are those of the draw before. */
/* A texture's or palette's contents as a number, kept until it is written
 * again: draws pair by what they show, not by which object holds it. */
static uint64_t tex_ident(GdlTexture *t)
{
    if (!t)
        return 0;
    if (t->ident_at != t->writes + 1u) {
        t->ident = hash_bytes(t->mem + t->level_off[0], t->level_size[0],
                              hash_bytes(&t->fmt, sizeof t->fmt, 0xCBF29CE484222325ull ^ (uint64_t)t->width << 20 ^
                                                                     (uint64_t)t->height));
        t->ident_at = t->writes + 1u;
    }
    return t->ident;
}

static uint64_t pal_ident(GdlPalette *p)
{
    if (!p)
        return 0;
    if (p->ident_at != p->version + 1u) {
        p->ident = hash_bytes(p->colors, sizeof p->colors, 0xCBF29CE484222325ull);
        p->ident_at = p->version + 1u;
    }
    return p->ident;
}

void gdl_interp_record_draw(const GdlDraw *d, int same, const GdlStateView *sv)
{
    Frame *f = &frames[cur];
    size_t stride = (size_t)d->layout->stride;
    const uint8_t *src = d->vertices;
    size_t vbytes;
    IDraw *r;
    int i, nv;

    uint64_t t0;

    if (!gdl_interp_on() || f->bad || !stride)
        return;
    t0 = SDL_GetPerformanceCounter();
    if (d->indices) {
        vbytes = d->vertex_bytes;
    } else {
        src += stride * (size_t)d->first;
        vbytes = stride * (size_t)d->count;
    }
    nv = (int)(vbytes / stride);
    vbytes = (size_t)nv * stride;
    /* The helper reads the draws, vertices and pooled state: none of them
     * may move under it. They grow only in the first frames. */
    if (f->draw.n + 1 > f->draw.cap || f->v.n + vbytes > f->v.cap ||
        ((!same || !f->key.n) && (f->key.n + 1 > f->key.cap || f->rs.n + D3DRS_MAX > f->rs.cap ||
                                  f->ts.n + GDL_MAX_STAGES * D3DTSS_MAX > f->ts.cap)))
        record_settle();
    if (!PUSH(f, draw, 1) || !PUSH(f, v, vbytes) || (d->indices && !PUSH(f, idx, (size_t)d->nindices)))
        return;
    /* Pooled state: a new entry only when it changed. */
    if (!same || !f->key.n) {
        if (!PUSH(f, key, 1) || !PUSH(f, u, 1) || !PUSH(f, rs, D3DRS_MAX) ||
            !PUSH(f, ts, GDL_MAX_STAGES * D3DTSS_MAX))
            return;
        f->key.a[f->key.n++] = *d->key;
        f->u.a[f->u.n++] = *d->u;
        memcpy(f->rs.a + f->rs.n, sv->rs, D3DRS_MAX * sizeof(DWORD));
        f->rs.a[f->rs.n + D3DRS_CULLMODE] = 0;
        memcpy(f->ts.a + f->ts.n, sv->ts, GDL_MAX_STAGES * D3DTSS_MAX * sizeof(DWORD));
        f->rs.n += D3DRS_MAX;
        f->ts.n += GDL_MAX_STAGES * D3DTSS_MAX;
    }
    r = &f->draw.a[f->draw.n];
    r->key = (uint32_t)(f->key.n - 1);
    r->u = (uint32_t)(f->u.n - 1);
    r->rs = (uint32_t)(f->rs.n - D3DRS_MAX);
    r->ts = (uint32_t)(f->ts.n - GDL_MAX_STAGES * D3DTSS_MAX);
    r->vp = vp_index(f, sv->vp);
    for (i = 0; i < GDL_MAX_STAGES; i++) {
        r->tex[i] = sv->tex[i];
        r->pal[i] = sv->pal[i];
    }
    r->cull = sv->rs[D3DRS_CULLMODE];
    r->layout = *d->layout;
    r->gl_mode = d->gl_mode;
    r->voff = (uint32_t)f->v.n;
    r->vbytes = (uint32_t)vbytes;
    memcpy(f->v.a + f->v.n, src, vbytes);
    f->v.n += vbytes;
    r->ioff = (uint32_t)f->idx.n;
    r->nidx = d->indices ? d->nindices : 0;
    if (r->nidx) {
        memcpy(f->idx.a + f->idx.n, d->indices, (size_t)r->nidx * sizeof(uint32_t));
        f->idx.n += (size_t)r->nidx;
    }
    r->count = d->indices ? 0 : nv;
    r->nverts = nv;
    r->next = -1;
    if (push_cmd(f, CMD_DRAW, f->draw.n))
        f->draw.n++;
    stats.t_record += SDL_GetPerformanceCounter() - t0;
    record_kick(f);
}

/* The rest of a recorded draw: its centre and signatures, from what
 * record_draw copied. On the helper thread when there is one (it keeps up
 * with the recording, a batch at a time), else at once. */
static struct {
    const Frame *f;
    uint32_t key, rs, ts; /* the pool entries hashed last, +1 (0: none yet) */
    uint64_t h[3];        /* their hashes: key, rs, ts */
} fin;

static void record_finish(Frame *f, size_t k)
{
    IDraw *r = &f->draw.a[k];
    size_t stride = (size_t)r->layout.stride;
    uint64_t h;
    int i, nv = r->nverts;

    if (fin.f != f || k == 0) {
        fin.f = f;
        fin.key = fin.rs = fin.ts = 0;
    }
    if (fin.key != r->key + 1) {
        fin.h[0] = hash_bytes(&f->key.a[r->key], sizeof(GdlShaderKey), 0xCBF29CE484222325ull);
        fin.key = r->key + 1;
    }
    if (fin.rs != r->rs + 1) {
        fin.h[1] = hash_bytes(f->rs.a + r->rs, D3DRS_MAX * sizeof(DWORD), 0xCBF29CE484222325ull);
        fin.rs = r->rs + 1;
    }
    if (fin.ts != r->ts + 1) {
        fin.h[2] = hash_bytes(f->ts.a + r->ts, GDL_MAX_STAGES * D3DTSS_MAX * sizeof(DWORD), 0xCBF29CE484222325ull);
        fin.ts = r->ts + 1;
    }
    /* The centre of the positions (x, y, z; pixels for XYZRHW). */
    r->c[0] = r->c[1] = r->c[2] = 0.0f;
    for (i = 0; i < nv; i++) {
        const float *p = (const float *)(f->v.a + r->voff + (size_t)i * stride + r->layout.pos_off);
        r->c[0] += p[0], r->c[1] += p[1], r->c[2] += p[2];
    }
    if (nv) {
        r->c[0] /= (float)nv, r->c[1] /= (float)nv, r->c[2] /= (float)nv;
    }
    h = hash_bytes(fin.h, 24, 0xCBF29CE484222325ull); /* key, rs and ts hashes */
    h = hash_bytes(&r->layout, sizeof(r->layout), h);
    h = hash_bytes(&r->gl_mode, sizeof(r->gl_mode), h);
    /* Textures and palettes by what they hold, not by object: the game
     * streams its textures through pages (pb_texture), so the same piece
     * of the world can come with another texture object holding the same
     * picture from one frame to the next, and half of a busy frame failed
     * to pair, as if the camera had cut (skipped in-between pictures:
     * judder in scripted scenes and big fights). */
    for (i = 0; i < GDL_MAX_STAGES; i++) {
        uint64_t id[2] = {tex_ident(r->tex[i]), pal_ident(r->pal[i])};
        h = hash_bytes(id, sizeof id, h);
    }
    r->mesh = h;
    h = hash_bytes(&r->nidx, sizeof(r->nidx), h);
    h = hash_bytes(&r->nverts, sizeof(r->nverts), h);
    r->sig = h;
    {
        uint64_t g[4] = {tex_ident(r->tex[0]), pal_ident(r->pal[0]), (uint64_t)r->nidx << 32 | (uint32_t)r->nverts,
                         r->gl_mode};
        r->loose = hash_bytes(&r->layout, sizeof(r->layout), hash_bytes(g, sizeof g, 0xCBF29CE484222325ull));
    }
}

/* A texture or palette is going away: recorded draws that use it can't be
 * drawn again. */
void gdl_interp_forget(const void *res)
{
    int k, s;
    size_t i;

    record_settle();
    for (k = 0; k < 2; k++)
        for (i = 0; i < frames[k].draw.n; i++)
            for (s = 0; s < GDL_MAX_STAGES; s++) {
                IDraw *r = &frames[k].draw.a[i];
                if ((const void *)r->tex[s] == res)
                    r->tex[s] = NULL, r->sig = 0;
                if ((const void *)r->pal[s] == res)
                    r->pal[s] = NULL, r->sig = 0;
            }
}

/* ---- Pairing ----
 *
 * The game draws in much the same order every frame, so the two frames'
 * draw lists are aligned in order, as a diff would: equal signatures pair
 * and both lists move on. Where they differ, whichever side finds the
 * other's signature again sooner skips the draws in between (draws that
 * went, or came); when neither does within RESYNC draws, both are taken as
 * replaced. Each frame's draws are chained by signature, so finding the
 * next one with a signature is a walk along its chain. */

#define RESYNC 256

typedef struct Bucket {
    uint64_t sig;
    int head[2], tail[2], cursor[2]; /* [0] the older frame, [1] the newer */
} Bucket;

static Bucket *buckets;
static size_t nbuckets;
static int *pair_of; /* per newer draw: the older draw, or -1 */
static size_t pair_cap;

static Bucket *bucket_find(uint64_t sig)
{
    size_t m = nbuckets - 1, i = (size_t)(sig ^ (sig >> 29)) & m;

    while (buckets[i].sig && buckets[i].sig != sig)
        i = (i + 1) & m;
    if (!buckets[i].sig) {
        buckets[i].sig = sig;
        buckets[i].head[0] = buckets[i].tail[0] = buckets[i].cursor[0] = -1;
        buckets[i].head[1] = buckets[i].tail[1] = buckets[i].cursor[1] = -1;
    }
    return &buckets[i];
}

static void chain(Frame *f, int k)
{
    size_t i;

    for (i = 0; i < f->draw.n; i++) {
        IDraw *r = &f->draw.a[i];
        Bucket *b;
        r->next = -1;
        if (!r->sig)
            continue;
        b = bucket_find(r->sig);
        if (b->tail[k] >= 0)
            f->draw.a[b->tail[k]].next = (int)i;
        else
            b->head[k] = b->cursor[k] = (int)i;
        b->tail[k] = (int)i;
    }
}

/* The first draw at or after `from` in frame k (f) with signature sig, or
 * -1. `from` never goes back between calls for the same frame. */
static int next_with(Frame *f, int k, uint64_t sig, int from)
{
    Bucket *b;
    int c;

    if (!sig)
        return -1;
    b = bucket_find(sig);
    c = b->cursor[k];
    while (c >= 0 && c < from)
        c = f->draw.a[c].next;
    b->cursor[k] = c;
    return c;
}

/* Pairs the newer frame's draws with the older's; returns how many. */
static size_t pair_frames(Frame *older, Frame *newer)
{
    size_t paired = 0, need = 1;
    int i = 0, j = 0, ni = (int)newer->draw.n, nj = (int)older->draw.n;

    while (need < (older->draw.n + newer->draw.n) * 2 + 2)
        need *= 2;
    if (need > nbuckets) {
        Bucket *nb = (Bucket *)realloc(buckets, need * sizeof(*nb));
        if (!nb)
            return 0;
        buckets = nb;
        nbuckets = need;
    }
    memset(buckets, 0, nbuckets * sizeof(*buckets));
    if (!grow((void **)&pair_of, &pair_cap, newer->draw.n + 1, sizeof(int)))
        return 0;
    chain(older, 0);
    chain(newer, 1);
    for (i = 0; i < ni; i++)
        pair_of[i] = -1;
    i = 0;
    while (i < ni && j < nj) {
        uint64_t a = newer->draw.a[i].sig, b = older->draw.a[j].sig;
        int jo, in, dj, di;
        if (a && a == b) {
            pair_of[i++] = j++;
            paired++;
            continue;
        }
        jo = next_with(older, 0, a, j);
        in = next_with(newer, 1, b, i);
        dj = jo >= 0 ? jo - j : RESYNC + 1;
        di = in >= 0 ? in - i : RESYNC + 1;
        if (dj > RESYNC && di > RESYNC)
            i++, j++;
        else if (dj <= di)
            j = jo;
        else
            i = in;
    }
    return paired;
}

static float dist2(const float *a, const float *b);

/* Pairing in order trusts the order: where the game draws several pieces
 * with one signature (the tiles of a mesh, built from the same parts with
 * the same texture coordinates) and one of them comes or goes, the pieces
 * after it pair with their neighbours, and blending moves each piece half
 * way onto the next (the K5 slime boss's skirt cut through its bowl). So
 * each pair takes, of the older draws with its signature, the one nearest
 * to it: the same piece, unless it moved further than to the next one. */
#define NEAREST_SCAN 64 /* older draws with one signature looked at */

/* How far older draw r is from newer draw b: with as many vertices, the
 * mean of the squared distances of up to PAIR_SAMPLE of them, one for one;
 * else between their centres. The rings of the Forsaken Province's vortex
 * sky around the camera all have about the same centre, and paired by it
 * one ring took the next one's place (LU #6, the green band at the gate). */
#define PAIR_SAMPLE 8

static float pair_dist(const Frame *older, const IDraw *r, const Frame *newer, const IDraw *b)
{
    int k, n, step;
    float d = 0.0f;

    if (r->nverts != b->nverts || b->nverts <= 0 || r->layout.stride != b->layout.stride)
        return dist2(r->c, b->c);
    n = b->nverts < PAIR_SAMPLE ? b->nverts : PAIR_SAMPLE;
    step = b->nverts / n;
    for (k = 0; k < n; k++) {
        size_t v = (size_t)(k * step);
        d += dist2((const float *)(older->v.a + r->voff + v * (size_t)r->layout.stride + r->layout.pos_off),
                   (const float *)(newer->v.a + b->voff + v * (size_t)b->layout.stride + b->layout.pos_off));
    }
    return d / (float)n;
}

static void pair_nearest(const Frame *older, const Frame *newer)
{
    size_t i;

    for (i = 0; i < newer->draw.n; i++) {
        const IDraw *b = &newer->draw.a[i];
        const Bucket *k;
        int a = pair_of[i], c, n = 0, best;
        float bd;
        if (a < 0)
            continue;
        k = bucket_find(b->sig);
        if (k->head[0] == a && older->draw.a[a].next < 0)
            continue; /* the only one */
        best = a;
        bd = pair_dist(older, &older->draw.a[a], newer, b);
        for (c = k->head[0]; c >= 0 && n < NEAREST_SCAN; c = older->draw.a[c].next, n++) {
            const IDraw *r = &older->draw.a[c];
            float d;
            if (c == a || r->nverts != b->nverts)
                continue;
            d = pair_dist(older, r, newer, b);
            if (d < bd)
                best = c, bd = d;
        }
        pair_of[i] = best;
    }
}

/* The draws in-order pairing left over. The game sorts some of its draws
 * (by distance, by texture page), so the same pieces can come in another
 * order from one frame to the next; and a piece of ground under a moving
 * light gets a second texture stage in one frame and not the next, which
 * changes its signature. Either way half of a busy frame failed to pair, as
 * if the camera had cut, and the in-between picture was skipped (judder
 * every other frame in scripted scenes and big fights). Each draw left
 * takes, of the older draws left with the same geometry (layout, counts,
 * first texture: `loose`), the nearest; the vertices must still match
 * (same_uv, close_enough), and it draws in the newer frame's state. */
static int *rest;
static size_t rest_cap;
static const Frame *rest_older;

static int cmp_loose(const void *a, const void *b)
{
    uint64_t x = rest_older->draw.a[*(const int *)a].loose, y = rest_older->draw.a[*(const int *)b].loose;
    return x < y ? -1 : x > y;
}

static size_t pair_rest(const Frame *older, const Frame *newer)
{
    size_t i, n = 0, added = 0;
    unsigned char *taken;

    if (!grow((void **)&rest, &rest_cap, older->draw.n * 2 + 2, sizeof(int)))
        return 0;
    taken = (unsigned char *)(rest + older->draw.n + 1);
    memset(taken, 0, older->draw.n + 1);
    for (i = 0; i < newer->draw.n; i++)
        if (pair_of[i] >= 0)
            taken[pair_of[i]] = 1;
    for (i = 0; i < older->draw.n; i++)
        if (!taken[i])
            rest[n++] = (int)i;
    if (!n)
        return 0;
    rest_older = older;
    qsort(rest, n, sizeof(int), cmp_loose);
    for (i = 0; i < newer->draw.n; i++) {
        const IDraw *b = &newer->draw.a[i];
        size_t lo = 0, hi = n, k;
        int best = -1, scanned = 0;
        float bd = 0.0f;
        if (pair_of[i] >= 0)
            continue;
        while (lo < hi) { /* the first older draw with b's loose signature */
            size_t m = (lo + hi) / 2;
            if (older->draw.a[rest[m]].loose < b->loose)
                lo = m + 1;
            else
                hi = m;
        }
        for (k = lo; k < n && older->draw.a[rest[k]].loose == b->loose && scanned < NEAREST_SCAN; k++) {
            float d;
            if (taken[rest[k]])
                continue;
            scanned++;
            d = pair_dist(older, &older->draw.a[rest[k]], newer, b);
            if (best < 0 || d < bd)
                best = rest[k], bd = d;
        }
        if (best >= 0) {
            pair_of[i] = best;
            taken[best] = 1;
            added++;
        }
    }
    return added;
}

static float dist2(const float *a, const float *b)
{
    float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return x * x + y * y + z * z;
}

/* Clip x and y over w of p under the draw's projection; 0 behind the eye. */
static int project(const GdlUniforms *u, const float *p, float *x, float *y)
{
    const float *m = u->mvp;
    float cx = p[0] * m[0] + p[1] * m[4] + p[2] * m[8] + m[12];
    float cy = p[0] * m[1] + p[1] * m[5] + p[2] * m[9] + m[13];
    float cw = p[0] * m[3] + p[1] * m[7] + p[2] * m[11] + m[15];

    if (cw <= 1e-6f)
        return 0;
    *x = cx / cw;
    *y = cy / cw;
    return 1;
}

/* Whether a pair moved little enough to blend: under a fifth of the screen
 * (clip units span 2), or 64 pixels for pretransformed vertices. */
static int close_enough(const Frame *newer, const IDraw *a, const IDraw *b)
{
    const GdlUniforms *u = &newer->u.a[b->u];
    float ax, ay, bx, by;

    if (b->layout.rhw)
        return dist2(a->c, b->c) < 64.0f * 64.0f;
    if (!project(u, a->c, &ax, &ay) || !project(u, b->c, &bx, &by))
        return 1;
    return (ax - bx) * (ax - bx) + (ay - by) * (ay - by) < 0.4f * 0.4f;
}

/* ---- Matching single vertices ----
 *
 * The game builds its characters' triangle strips afresh every frame from
 * the triangles that face the camera, so the same body comes as different
 * strips from one frame to the next: whole draws don't pair. Their
 * vertices do. A skinned model's vertex keeps its texture coordinates, so
 * within one mesh (the same key, state, textures and layout: `mesh`) a
 * vertex of the newer frame is the older vertex with the same texture
 * coordinates; where a mesh uses them more than once (a mirrored half), the
 * nearest. Draws that pair as wholes with the same texture coordinates
 * blend as they are (blend); the rest look each vertex up here. */

typedef struct VEnt {
    uint64_t k;
    int next;
    uint32_t draw, vert;
} VEnt;

#define VCHAIN 32 /* candidates a lookup looks at */

static VEnt *vents;
static size_t nvents, vents_cap;
static int *vhead;
static size_t vhead_n;
static int vtable_ok; /* the table holds the older frame */

static uint64_t vkey(uint64_t mesh, const uint8_t *uv)
{
    uint64_t k = hash_bytes(uv, 8, mesh);
    return k ? k : 1;
}

static void vtable_build(const Frame *older)
{
    size_t i, need = 1, n = 0;
    int v;

    vtable_ok = 0;
    for (i = 0; i < older->draw.n; i++)
        if (older->draw.a[i].layout.ntex && !older->draw.a[i].layout.rhw && older->draw.a[i].sig)
            n += (size_t)older->draw.a[i].nverts;
    while (need < n * 2 + 2)
        need *= 2;
    if (!grow((void **)&vents, &vents_cap, n + 1, sizeof(VEnt)) ||
        (need > vhead_n && !grow((void **)&vhead, &vhead_n, need, sizeof(int))))
        return;
    vhead_n = need;
    memset(vhead, 0xFF, need * sizeof(int));
    nvents = 0;
    for (i = 0; i < older->draw.n; i++) {
        const IDraw *r = &older->draw.a[i];
        if (!r->layout.ntex || r->layout.rhw || !r->sig)
            continue;
        for (v = 0; v < r->nverts; v++) {
            const uint8_t *p = older->v.a + r->voff + (size_t)v * (size_t)r->layout.stride;
            VEnt *e = &vents[nvents];
            size_t h;
            e->k = vkey(r->mesh, p + r->layout.tex_off[0]);
            e->draw = (uint32_t)i;
            e->vert = (uint32_t)v;
            h = (size_t)(e->k ^ (e->k >> 31)) & (need - 1);
            e->next = vhead[h];
            vhead[h] = (int)nvents++;
        }
    }
    vtable_ok = 1;
}

/* The older vertex for newer vertex p of a draw in `mesh`, or NULL. */
static const uint8_t *vlookup(const Frame *older, uint64_t mesh, const GdlFvfLayout *l, const uint8_t *p)
{
    uint64_t k = vkey(mesh, p + l->tex_off[0]);
    const float *pos = (const float *)(p + l->pos_off);
    const uint8_t *best = NULL;
    float bd = 0.0f;
    int e, n = 0;

    for (e = vhead[(size_t)(k ^ (k >> 31)) & (vhead_n - 1)]; e >= 0 && n < VCHAIN; e = vents[e].next) {
        const IDraw *r;
        const uint8_t *q;
        float d;
        if (vents[e].k != k)
            continue;
        n++;
        r = &older->draw.a[vents[e].draw];
        q = older->v.a + r->voff + (size_t)vents[e].vert * (size_t)r->layout.stride;
        if (r->mesh != mesh || memcmp(q + l->tex_off[0], p + l->tex_off[0], 8) != 0)
            continue;
        d = dist2((const float *)(q + l->pos_off), pos);
        if (!best || d < bd)
            best = q, bd = d;
    }
    return best;
}

/* ---- Drawing the in-between frame ---- */

static uint8_t *blend_buf;
static size_t blend_cap;

/* Vertex v (the newer frame's, in blend_buf) moved a fraction t of the way
 * from q (the older frame's): position and normal. */
static void lerp_vertex(uint8_t *v, const uint8_t *q, const GdlFvfLayout *l, float t)
{
    float *p = (float *)(v + l->pos_off);
    const float *o = (const float *)(q + l->pos_off);
    int j;

    for (j = 0; j < (l->rhw ? 4 : 3); j++)
        p[j] = o[j] + (p[j] - o[j]) * t;
    if (l->normal_off >= 0) {
        p = (float *)(v + l->normal_off);
        o = (const float *)(q + l->normal_off);
        for (j = 0; j < 3; j++)
            p[j] = o[j] + (p[j] - o[j]) * t;
    }
}

/* Whether the older draw a has the newer draw b's texture coordinates,
 * vertex for vertex: the same vertices of the same model. */
static int same_uv(const Frame *older, const IDraw *a, const Frame *newer, const IDraw *b)
{
    size_t stride = (size_t)b->layout.stride;
    int i;

    if (!b->layout.ntex)
        return 1;
    for (i = 0; i < b->nverts; i++)
        if (memcmp(older->v.a + a->voff + (size_t)i * stride + b->layout.tex_off[0],
                   newer->v.a + b->voff + (size_t)i * stride + b->layout.tex_off[0], 8) != 0)
            return 0;
    return 1;
}

/* Under a fifth of the screen apart (clip units span 2). */
static int vclose(const GdlUniforms *u, const float *a, const float *b)
{
    float ax, ay, bx, by;

    if (!project(u, a, &ax, &ay) || !project(u, b, &bx, &by))
        return 1;
    return (ax - bx) * (ax - bx) + (ay - by) * (ay - by) < 0.4f * 0.4f;
}

/* Vertex by vertex, a vertex the older frame's strips didn't have (its
 * triangle faced away then) found the vertex with its texture coordinates
 * on the model beside it: the grunt next to it, the next plank of a broken
 * barrel. Blended, it was drawn stretched half way across to it for one
 * picture (LU #6, an AYN Thor's video). So a vertex takes its match only
 * when that moves it under a twentieth of the screen (VMATCH, clip units
 * span 2), and one whose match would move it far off the way its draw
 * moves (the median over the draw's vertices, the unmatched ones still:
 * more than half again that, and VSTRAY at least) moves with the draw
 * instead. GDL_INTERP_VGUARD=0: the fifth of the screen and no check, to
 * compare. */
#define VMATCH 0.1f
#define VSTRAY (8.0f / 240.0f) /* 8 of the game's 480 lines */

static int vguard(void)
{
    static int on = -1;

    if (on < 0)
        on = !getenv("GDL_INTERP_VGUARD") || atoi(getenv("GDL_INTERP_VGUARD")) != 0;
    return on;
}

/* The median of n floats (n > 0), reordering them. */
static float median(float *x, int n)
{
    int lo = 0, hi = n - 1, k = n / 2;

    while (lo < hi) {
        float p = x[(lo + hi) / 2];
        int i = lo, j = hi;
        while (i <= j) {
            while (x[i] < p)
                i++;
            while (x[j] > p)
                j--;
            if (i <= j) {
                float s = x[i];
                x[i++] = x[j];
                x[j--] = s;
            }
        }
        if (k <= j)
            hi = j;
        else if (k >= i)
            lo = i;
        else
            break;
    }
    return x[k];
}

/* blend's by-vertex part: out holds b's own vertices; returns how many
 * moved. Only the thread that blends calls it (the helper's, or the render
 * thread's), so its buffers are its own. */
static int blend_by_vertex(const Frame *older, const Frame *newer, const IDraw *b, float t, uint8_t *out)
{
    static const uint8_t **match;
    static float *d, *tmp;
    static size_t match_cap, d_cap, tmp_cap;
    const GdlFvfLayout *l = &b->layout;
    const GdlUniforms *u = &newer->u.a[b->u];
    size_t stride = (size_t)l->stride;
    int i, c, n = 0, nv = b->nverts;
    float med[5], lim;

    if (!vguard()) {
        for (i = 0; i < nv; i++) {
            uint8_t *v = out + (size_t)i * stride;
            const uint8_t *q = vlookup(older, b->mesh, l, v);
            if (q && vclose(u, (const float *)(q + l->pos_off), (const float *)(v + l->pos_off))) {
                lerp_vertex(v, q, l, t);
                n++;
            }
        }
        return n;
    }
    if (nv <= 0 || !grow((void **)&match, &match_cap, (size_t)nv, sizeof(*match)) ||
        !grow((void **)&d, &d_cap, (size_t)nv * 5, sizeof(float)) ||
        !grow((void **)&tmp, &tmp_cap, (size_t)nv, sizeof(float)))
        return 0;
    /* Each vertex's move from its match: x, y, z, and on the screen x, y. */
    for (i = 0; i < nv; i++) {
        const uint8_t *v = out + (size_t)i * stride;
        const uint8_t *q = vlookup(older, b->mesh, l, v);
        const float *p = (const float *)(v + l->pos_off), *o;
        float *e = d + 5 * i, ax, ay, bx, by;
        match[i] = NULL;
        e[0] = e[1] = e[2] = e[3] = e[4] = 0.0f;
        if (!q)
            continue;
        o = (const float *)(q + l->pos_off);
        if (!project(u, o, &ax, &ay) || !project(u, p, &bx, &by))
            continue;
        if ((ax - bx) * (ax - bx) + (ay - by) * (ay - by) >= VMATCH * VMATCH)
            continue;
        match[i] = q;
        e[0] = o[0] - p[0], e[1] = o[1] - p[1], e[2] = o[2] - p[2];
        e[3] = ax - bx, e[4] = ay - by;
        n++;
    }
    if (!n)
        return 0;
    for (c = 0; c < 5; c++) {
        for (i = 0; i < nv; i++)
            tmp[i] = d[5 * i + c];
        med[c] = median(tmp, nv);
    }
    lim = (med[3] * med[3] + med[4] * med[4]) * 0.25f;
    if (lim < VSTRAY * VSTRAY)
        lim = VSTRAY * VSTRAY;
    for (i = 0; i < nv; i++) {
        uint8_t *v = out + (size_t)i * stride;
        const float *e = d + 5 * i;
        if (!match[i])
            continue;
        if ((e[3] - med[3]) * (e[3] - med[3]) + (e[4] - med[4]) * (e[4] - med[4]) > lim) {
            float *p = (float *)(v + l->pos_off);
            p[0] += (1.0f - t) * med[0];
            p[1] += (1.0f - t) * med[1];
            p[2] += (1.0f - t) * med[2];
        } else {
            lerp_vertex(v, match[i], l, t);
        }
    }
    return n;
}

/* Scrolled pairs. The Forsaken Province's vortex sky is two tunnels of
 * 22-vertex ring sheets, half a unit apart, the rings of each welded edge
 * to edge; one tunnel scrolls its texture every frame. A pair blends as a
 * whole only with the same texture coordinates, so that tunnel was drawn
 * where the newer frame has it while the other was blended half way: the
 * two swapped places in the depth test and the one behind showed through,
 * a green band on the left for a picture as the camera swung round at the
 * gate (LU #6, an AYN Thor's video). A pair in order with other texture
 * coordinates is the same piece scrolled when it has its shape (each edge
 * the same length, within 2%, as the camera only moves it) and each vertex
 * moves under a fifth of the screen and turns under SWING as seen from the
 * eye; it blends its positions, its texture coordinates the newer
 * frame's. Only where every piece welded to it (a vertex at the same place
 * in the newer frame, to a 64th of a unit) blends too (scroll_check): a
 * welded piece blended beside one that isn't tore a stone ball open, or
 * cracked the sky along a seam. GDL_INTERP_VGUARD=0 turns it off. */
#define SWING 0.7071f /* the cosine of 45 degrees */

static unsigned char *scroll_ok; /* per newer draw: scroll_check */
static size_t scroll_cap;

/* Whether a vertex turned more than SWING as seen from the eye (the origin:
 * the game transforms its vertices itself). */
static int swung(const float *a, const float *b)
{
    float ab = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    float aa = a[0] * a[0] + a[1] * a[1] + a[2] * a[2], bb = b[0] * b[0] + b[1] * b[1] + b[2] * b[2];

    return ab < 0.0f || ab * ab < SWING * SWING * aa * bb;
}

static int scrolled_pair(const Frame *older, const IDraw *a, const Frame *newer, const IDraw *b)
{
    const GdlFvfLayout *l = &b->layout;
    const GdlUniforms *u = &newer->u.a[b->u];
    size_t stride = (size_t)l->stride;
    int i;

    if (a->nverts != b->nverts || b->nverts <= 0 || l->rhw || a->layout.stride != l->stride)
        return 0;
    for (i = 0; i < b->nverts; i++) {
        const float *o = (const float *)(older->v.a + a->voff + (size_t)i * stride + l->pos_off);
        const float *p = (const float *)(newer->v.a + b->voff + (size_t)i * stride + l->pos_off);
        float ax, ay, bx, by;
        if (swung(o, p))
            return 0;
        if (i > 0) {
            const float *o0 = (const float *)(older->v.a + a->voff + (size_t)(i - 1) * stride + l->pos_off);
            const float *p0 = (const float *)(newer->v.a + b->voff + (size_t)(i - 1) * stride + l->pos_off);
            float eo = sqrtf(dist2(o0, o)), ep = sqrtf(dist2(p0, p));
            if (fabsf(eo - ep) > 0.02f * (eo > ep ? eo : ep) + 1e-3f)
                return 0;
        }
        if (project(u, o, &ax, &ay) && project(u, p, &bx, &by) &&
            (ax - bx) * (ax - bx) + (ay - by) * (ay - by) >= 0.4f * 0.4f)
            return 0;
    }
    return 1;
}

/* The vertices to draw for the newer draw b: blended with its pair a (an
 * older draw, or -1) when they are the same vertices, else vertex by
 * vertex through vlookup (blend_by_vertex), else b's own. *how: 0, 1
 * (whole) or 2 (by vertex). */
static const uint8_t *vertices_between(const Frame *older, int a, const Frame *newer, const IDraw *b, float t,
                                       int *how, uint8_t *out)
{
    const GdlFvfLayout *l = &b->layout;
    size_t stride = (size_t)l->stride;
    const uint8_t *own = newer->v.a + b->voff;
    int i;

    *how = 0;
    if (!out || a == -2) /* pair_check_flat */
        return own;
    if (a >= 0 && close_enough(newer, &older->draw.a[a], b) && same_uv(older, &older->draw.a[a], newer, b)) {
        memcpy(out, own, b->vbytes);
        for (i = 0; i < b->nverts; i++)
            lerp_vertex(out + (size_t)i * stride, older->v.a + older->draw.a[a].voff + (size_t)i * stride, l, t);
        *how = 1;
        return out;
    }
    if (a >= 0 && scroll_ok && scroll_ok[b - newer->draw.a]) {
        memcpy(out, own, b->vbytes);
        for (i = 0; i < b->nverts; i++)
            lerp_vertex(out + (size_t)i * stride, older->v.a + older->draw.a[a].voff + (size_t)i * stride, l, t);
        *how = 1;
        return out;
    }
    if (!l->ntex || l->rhw || !vtable_ok)
        return own;
    memcpy(out, own, b->vbytes);
    if (!blend_by_vertex(older, newer, b, t, out))
        return own;
    *how = 2;
    return out;
}

/* ---- A helper on a core of its own (GDL_INTERP_HELPER) ----
 * With the render thread, the in-between picture's CPU work moves off it
 * as far as it can: the vertex table is built while the render thread
 * pairs, and the blended vertices of each draw are made ahead of the
 * render thread drawing them, into a buffer of their own. The work and its
 * results are the same as without it; only where it runs differs. */
static struct {
    int state; /* 0 not tried, 1 running, -1 off */
    SDL_Thread *th;
    SDL_sem *go, *done;
    SDL_atomic_t progress; /* draws whose vertices are ready */
    int job;               /* 1 vertex table, 2 blending */
    float t;
    const Frame *older, *newer;
    uint8_t *out;
    size_t out_cap;
    size_t *ooff;
    size_t ooff_cap;
    const uint8_t **optr;
    size_t optr_cap;
    int *ohow;
    size_t ohow_cap;
    /* The record's finish (job 3): draws [rdone, rto) of rf. */
    Frame *rf;
    size_t rdone, rto;
    int rbusy;          /* a job 3 posted and not yet waited for */
    uint64_t t_finish;  /* its time (ticks), the helper's own */
} H;

static int helper_main(void *arg)
{
    (void)arg;
#ifdef __SWITCH__
    {
        int core = gdl_interp_helper_core();
        if (core >= 0)
            svcSetThreadCoreMask(CUR_THREAD_HANDLE, core, 1u << core);
    }
#endif
    for (;;) {
        size_t i;
        SDL_SemWait(H.go);
        if (H.job == 0)
            break;
        if (H.job == 1) {
            vtable_build(H.older);
        } else if (H.job == 3) {
            uint64_t t0 = SDL_GetPerformanceCounter();
            for (i = H.rdone; i < H.rto; i++)
                record_finish(H.rf, i);
            H.t_finish += SDL_GetPerformanceCounter() - t0;
        } else {
            for (i = 0; i < H.newer->draw.n; i++) {
                const IDraw *b = &H.newer->draw.a[i];
                H.optr[i] = vertices_between(H.older, pair_of[i], H.newer, b, H.t, &H.ohow[i], H.out + H.ooff[i]);
                SDL_MemoryBarrierRelease(); /* the vertices before the count */
                SDL_AtomicSet(&H.progress, (int)(i + 1));
            }
        }
        SDL_SemPost(H.done);
    }
    return 0;
}

static int helper_on(void)
{
    if (H.state == 0) {
        const char *e = getenv("GDL_INTERP_HELPER");
        H.state = -1;
        /* Only where it has a core to itself: beside the render thread. */
        if (gdl_rt_here() && !(e && e[0] == '0')) {
            H.go = SDL_CreateSemaphore(0);
            H.done = SDL_CreateSemaphore(0);
            if (H.go && H.done)
                H.th = SDL_CreateThread(helper_main, "gdl interp", NULL);
            if (H.th) {
                H.state = 1;
                printf("gdl: interpolate: a helper thread blends the vertices\n");
            }
        }
    }
    return H.state > 0;
}

static void helper_run(int job)
{
    H.job = job;
    SDL_SemPost(H.go);
}

/* At the end, once the render thread that used it is joined (rt.c's
 * gdl_rt_stop): job 0 ends the helper, which is joined. */
void gdl_interp_stop(void)
{
    if (H.state <= 0)
        return;
    helper_run(0);
    SDL_WaitThread(H.th, NULL);
    H.th = NULL;
    H.state = -1;
}

static void helper_wait(void)
{
    SDL_SemWait(H.done);
}

/* GDL_INTERP_HELPER=1 also finishes the records (2: the blending only). */
static int record_helper_on(void)
{
    static int want = -1;
    if (want < 0) {
        const char *e = getenv("GDL_INTERP_HELPER");
        want = !(e && e[0] == '2');
    }
    return want && helper_on();
}

/* The helper's batch done, if one was posted. */
static void record_wait(void)
{
    if (H.rbusy) {
        helper_wait();
        H.rbusy = 0;
        H.rdone = H.rto;
    }
}

/* Every draw of frames[cur] recorded so far finished, and the helper idle:
 * the pools may move, and the pairing may read the frame. */
static void record_settle(void)
{
    Frame *f = &frames[cur];
    record_wait();
    if (H.rf != f) {
        H.rf = f;
        H.rdone = 0;
    }
    while (H.rdone < f->draw.n)
        record_finish(f, H.rdone++);
}

/* A frame starts again from nothing (the helper is idle: settled). */
static void record_forget_frame(void)
{
    H.rf = NULL;
    H.rdone = H.rto = 0;
}

#define RECORD_BATCH 64

/* After a draw is recorded: a batch to the helper when it's free, or at
 * once without one. */
static void record_kick(Frame *f)
{
    if (!record_helper_on()) {
        if (H.rf != f) {
            H.rf = f;
            H.rdone = 0;
        }
        while (H.rdone < f->draw.n)
            record_finish(f, H.rdone++);
        return;
    }
    if (H.rf != f) {
        record_wait();
        H.rf = f;
        H.rdone = 0;
    }
    if (H.rbusy) {
        if (SDL_SemTryWait(H.done) != 0)
            return; /* still on the last batch */
        H.rbusy = 0;
        H.rdone = H.rto;
    }
    if (f->draw.n - H.rdone >= RECORD_BATCH) {
        H.rto = f->draw.n;
        H.rbusy = 1;
        helper_run(3);
    }
}

/* The helper's vertices for newer draw i, once it has made them. */
static const uint8_t *helper_take(size_t i, int *how)
{
    int spins = 0;
    while ((size_t)SDL_AtomicGet(&H.progress) <= i) {
        if (++spins > 64)
            SDL_Delay(0);
    }
    SDL_MemoryBarrierAcquire();
    *how = H.ohow[i];
    return H.optr[i];
}

/* GDL_INTERP_DEBUG: 1 prints each frame's counts and a report at exit; 3 also
 * leaves out the draws that weren't blended. GDL_INTERP_T=t draws the
 * in-between frame t of the way (0: the older frame's positions, 1: the
 * newer's), to check the pairing. */
static int debug = -1;

/* Flat draws that moved: the menus' text comes a glyph a draw, all with
 * the font's texture, state and counts, under a flat projection. When the
 * highlight moves to another line, the glyphs of one line found the same
 * letters of the other (the same texture coordinates, as a pair or vertex
 * by vertex) and the in-between picture showed them half way between the
 * two lines, others missing (LU #6). A glyph moves with its word: a flat
 * draw (pretransformed, or a projection without perspective) that would
 * move FLAT_JUMP pixels or more keeps its blend only when the nearest flat
 * draw with its texture and key before or after it (the next letter)
 * would move about the same way (within a quarter, as a title growing
 * moves its letters apart), or when it has no such neighbour (a piece on
 * its own: a cursor). The others are drawn as the newer frame has them
 * (pair_of -2). Smaller moves blend as they are: half of a few pixels
 * shows nothing wrong. */
#define RUN_SCAN 8    /* draws looked at on each side for a neighbour */
#define FLAT_JUMP 4.0f /* pixels of the game's 480 lines */

static int flat(const Frame *f, const IDraw *b)
{
    const float *m = f->u.a[b->u].mvp;

    return b->layout.rhw || (m[3] == 0.0f && m[7] == 0.0f && m[11] == 0.0f);
}

/* How far draw i of newer would move in the in-between picture (from the
 * older frame's place to its own; pixels when pretransformed, else clip
 * units): 0 when it wouldn't blend. */
static int motion(const Frame *older, const Frame *newer, size_t i, float *dx, float *dy)
{
    const IDraw *b = &newer->draw.a[i];
    const GdlFvfLayout *l = &b->layout;
    const GdlUniforms *u = &newer->u.a[b->u];
    float sx = 0.0f, sy = 0.0f, ax, ay, bx, by;
    int v, n = 0;

    if (pair_of[i] >= 0) {
        const IDraw *a = &older->draw.a[pair_of[i]];
        if (close_enough(newer, a, b) && same_uv(older, a, newer, b)) {
            if (l->rhw) {
                *dx = b->c[0] - a->c[0], *dy = b->c[1] - a->c[1];
                return 1;
            }
            if (!project(u, a->c, &ax, &ay) || !project(u, b->c, &bx, &by))
                return 0;
            *dx = bx - ax, *dy = by - ay;
            return 1;
        }
    }
    if (!l->ntex || l->rhw || !vtable_ok)
        return 0;
    for (v = 0; v < b->nverts; v++) {
        const uint8_t *p = newer->v.a + b->voff + (size_t)v * l->stride;
        const uint8_t *q = vlookup(older, b->mesh, l, p);
        const float *pp = (const float *)(p + l->pos_off), *qp;
        if (!q)
            continue;
        qp = (const float *)(q + l->pos_off);
        if (!vclose(u, qp, pp) || !project(u, qp, &ax, &ay) || !project(u, pp, &bx, &by))
            continue;
        sx += bx - ax, sy += by - ay, n++;
    }
    if (!n)
        return 0;
    *dx = sx / (float)n, *dy = sy / (float)n;
    return 1;
}

static void pair_check_flat(const Frame *older, const Frame *newer)
{
    static int *drop, on = -1;
    static size_t drop_cap;
    size_t i, n = 0;

    if (on < 0) /* GDL_INTERP_FLAT=0: off, to compare */
        on = !getenv("GDL_INTERP_FLAT") || atoi(getenv("GDL_INTERP_FLAT")) != 0;
    if (!on || !grow((void **)&drop, &drop_cap, newer->draw.n + 1, sizeof(int)))
        return;
    for (i = 0; i < newer->draw.n; i++) {
        const IDraw *b = &newer->draw.a[i];
        /* A pixel: 1 when pretransformed, else 2/480 clip units. */
        float px = b->layout.rhw ? 1.0f : 2.0f / 480.0f, dx, dy;
        int side, found = 0, agree = 0;
        float d2;
        if (!flat(newer, b) || !motion(older, newer, i, &dx, &dy) ||
            (d2 = dx * dx + dy * dy) < FLAT_JUMP * FLAT_JUMP * px * px)
            continue;
        for (side = -1; side <= 1 && !agree; side += 2) {
            size_t k = i;
            int step;
            for (step = 1; step <= RUN_SCAN; step++) {
                const IDraw *r;
                float ex, ey;
                if ((side < 0 && k == 0) || (side > 0 && k + 1 >= newer->draw.n))
                    break;
                k += (size_t)side;
                r = &newer->draw.a[k];
                if (r->tex[0] != b->tex[0] || r->key != b->key || r->layout.rhw != b->layout.rhw || !flat(newer, r))
                    continue;
                found = 1;
                if (motion(older, newer, k, &ex, &ey) &&
                    (ex - dx) * (ex - dx) + (ey - dy) * (ey - dy) < SDL_max(px * px, d2 / 16.0f))
                    agree = 1;
                break;
            }
        }
        if (found && !agree)
            drop[n++] = (int)i;
        if (debug >= 4)
            fprintf(stderr, "gdl: interp flat %u: moves %.1f,%.1f px: %s\n", (unsigned)i, dx / px, dy / px,
                    !found ? "alone" : agree ? "with its neighbour" : "drawn as the newer frame has it");
    }
    while (n)
        pair_of[drop[--n]] = -2;
}

/* Whether the older frame drew more than one piece with signature sig. */
static int several(const Frame *older, uint64_t sig)
{
    const Bucket *k = bucket_find(sig);

    return k->head[0] >= 0 && older->draw.a[k->head[0]].next >= 0;
}

/* Whole pairs that moved: where the game draws the same piece more than
 * once (a grunt's shoulder plate on each grunt), a piece whose own older
 * draw had another signature (the grunt in its hit flash) or wasn't drawn
 * (its strip faced away) paired with the same piece of the grunt beside
 * it, the same texture coordinates vertex for vertex, and was drawn half
 * way across to it (LU #6). A piece that would move VMATCH or more is
 * drawn as the newer frame has it when
 *  - the older frame drew its piece more than once and it moves VMATCH or
 *    more off the way the scene moves (the median of the whole pairs': a
 *    camera pan moves them all alike), or
 *  - like pair_check_flat, the nearest draw with its texture and key
 *    before or after it (the same model's next piece) would move another
 *    way (by more than a quarter of its move, and VSTRAY).
 * With blend_by_vertex's checks, GDL_INTERP_VGUARD=0 turns it off. */
static void pair_check_whole(const Frame *older, const Frame *newer)
{
    static int *drop;
    static float *mx, *my;
    static size_t drop_cap, mx_cap, my_cap;
    size_t i, n = 0, m = 0;
    float sx = 0.0f, sy = 0.0f;

    if (!vguard() || !grow((void **)&drop, &drop_cap, newer->draw.n + 1, sizeof(int)) ||
        !grow((void **)&mx, &mx_cap, newer->draw.n + 1, sizeof(float)) ||
        !grow((void **)&my, &my_cap, newer->draw.n + 1, sizeof(float)))
        return;
    /* The scene's move: the median of the whole pairs' (a camera pan). */
    for (i = 0; i < newer->draw.n; i++) {
        const IDraw *b = &newer->draw.a[i], *a;
        float dx, dy;
        if (pair_of[i] < 0 || flat(newer, b))
            continue;
        a = &older->draw.a[pair_of[i]];
        if (close_enough(newer, a, b) && same_uv(older, a, newer, b) && motion(older, newer, i, &dx, &dy))
            mx[m] = dx, my[m++] = dy;
    }
    if (m) {
        sx = median(mx, (int)m);
        sy = median(my, (int)m);
    }
    for (i = 0; i < newer->draw.n; i++) {
        const IDraw *b = &newer->draw.a[i], *a;
        int side, found = 0, agree = 0;
        float dx, dy, d2;
        if (pair_of[i] < 0 || flat(newer, b))
            continue;
        a = &older->draw.a[pair_of[i]];
        if (!close_enough(newer, a, b) || !same_uv(older, a, newer, b) || !motion(older, newer, i, &dx, &dy) ||
            (d2 = dx * dx + dy * dy) < VMATCH * VMATCH)
            continue;
        if ((dx - sx) * (dx - sx) + (dy - sy) * (dy - sy) >= VMATCH * VMATCH && several(older, b->sig)) {
            drop[n++] = (int)i;
            if (debug >= 4)
                fprintf(stderr, "gdl: interp whole %u: moves %.3f,%.3f, the scene %.3f,%.3f: drawn as the newer "
                        "frame has it\n", (unsigned)i, dx, dy, sx, sy);
            continue;
        }
        for (side = -1; side <= 1 && !agree; side += 2) {
            size_t k = i;
            int step;
            for (step = 1; step <= RUN_SCAN; step++) {
                const IDraw *r;
                float ex, ey;
                if ((side < 0 && k == 0) || (side > 0 && k + 1 >= newer->draw.n))
                    break;
                k += (size_t)side;
                r = &newer->draw.a[k];
                if (r->tex[0] != b->tex[0] || r->key != b->key || flat(newer, r))
                    continue;
                found = 1;
                if (motion(older, newer, k, &ex, &ey) &&
                    (ex - dx) * (ex - dx) + (ey - dy) * (ey - dy) < SDL_max(VSTRAY * VSTRAY, d2 / 16.0f))
                    agree = 1;
                break;
            }
        }
        if (found && !agree)
            drop[n++] = (int)i;
        if (debug >= 4)
            fprintf(stderr, "gdl: interp whole %u: moves %.3f,%.3f: %s\n", (unsigned)i, dx, dy,
                    !found ? "alone" : agree ? "with its neighbour" : "drawn as the newer frame has it");
    }
    while (n)
        pair_of[drop[--n]] = -2;
}
/* scroll_ok: which newer draws blend as scrolled pairs (scrolled_pair):
 * each one whose welded pieces (union-find over the vertices at the same
 * place, to a 64th of a unit) all blend, as a whole pair or a scrolled
 * one. Draws that blend otherwise are left as they are. */
static int *weld_set;
static size_t weld_set_cap;
static struct WeldEnt {
    uint64_t k;
    int draw;
} *weld;
static size_t weld_cap;

static int weld_find(int x)
{
    while (weld_set[x] != x)
        x = weld_set[x] = weld_set[weld_set[x]];
    return x;
}

static int weld_cmp(const void *a, const void *b)
{
    uint64_t x = ((const struct WeldEnt *)a)->k, y = ((const struct WeldEnt *)b)->k;
    return x < y ? -1 : x > y;
}

/* 0: the draw doesn't blend as a whole; 1: a whole pair; 2: a scrolled pair. */
static int whole_kind(const Frame *older, const Frame *newer, size_t i)
{
    const IDraw *b = &newer->draw.a[i], *a;

    if (pair_of[i] < 0 || b->layout.rhw || flat(newer, b))
        return 0;
    a = &older->draw.a[pair_of[i]];
    if (close_enough(newer, a, b) && same_uv(older, a, newer, b))
        return 1;
    return scrolled_pair(older, a, newer, b) ? 2 : 0;
}

static void scroll_check(const Frame *older, const Frame *newer)
{
    static unsigned char *kind, *bad;
    static size_t kind_cap, bad_cap;
    size_t i, j, n = newer->draw.n, nw = 0, total = 0;
    int any = 0;

    if (scroll_ok)
        memset(scroll_ok, 0, scroll_cap);
    if (!vguard() || !grow((void **)&scroll_ok, &scroll_cap, n + 1, 1) ||
        !grow((void **)&weld_set, &weld_set_cap, n + 1, sizeof(int)) || !grow((void **)&kind, &kind_cap, n + 1, 1) ||
        !grow((void **)&bad, &bad_cap, n + 1, 1))
        return;
    memset(scroll_ok, 0, n + 1);
    for (i = 0; i < n; i++) {
        const IDraw *b = &newer->draw.a[i];
        weld_set[i] = (int)i;
        kind[i] = (unsigned char)whole_kind(older, newer, i);
        any |= kind[i] == 2;
        if (!b->layout.rhw && !flat(newer, b))
            total += (size_t)b->nverts;
    }
    if (!any || !grow((void **)&weld, &weld_cap, total + 1, sizeof(*weld)))
        return;
    for (i = 0; i < n; i++) {
        const IDraw *b = &newer->draw.a[i];
        int v;
        if (b->layout.rhw || flat(newer, b))
            continue;
        for (v = 0; v < b->nverts; v++) {
            const float *f = (const float *)(newer->v.a + b->voff + (size_t)v * (size_t)b->layout.stride +
                                             b->layout.pos_off);
            int32_t q[3];
            q[0] = (int32_t)floorf(f[0] * 64.0f + 0.5f);
            q[1] = (int32_t)floorf(f[1] * 64.0f + 0.5f);
            q[2] = (int32_t)floorf(f[2] * 64.0f + 0.5f);
            weld[nw].k = hash_bytes(q, sizeof q, 0x9e3779b97f4a7c15ull);
            weld[nw++].draw = (int)i;
        }
    }
    qsort(weld, nw, sizeof(*weld), weld_cmp);
    for (j = 1; j < nw; j++)
        if (weld[j].k == weld[j - 1].k && weld[j].draw != weld[j - 1].draw) {
            int x = weld_find(weld[j].draw), y = weld_find(weld[j - 1].draw);
            if (x != y)
                weld_set[x] = y;
        }
    memset(bad, 0, n + 1);
    for (i = 0; i < n; i++)
        if (!kind[i])
            bad[weld_find((int)i)] = 1;
    for (i = 0; i < n; i++)
        scroll_ok[i] = kind[i] == 2 && !bad[weld_find((int)i)];
}

static unsigned dbg_unblended;

/* Draws the in-between frame into the current target (gl_d3d.c sets it):
 * the newer frame's commands, each paired draw blended a fraction t of the
 * way from the older frame. Returns 0, having drawn nothing, when the two
 * frames don't pair well enough to make one. */
static int render_between(float t, const D3DVIEWPORT8 *now_vp)
{
    Frame *older = &frames[cur ^ 1], *newer = &frames[cur];
    /* The state each draw is made in, kept here: the device's own (the
     * game's, on another thread with GDL_RENDER_THREAD) is left alone. */
    static DWORD st_rs[D3DRS_MAX], st_ts[GDL_MAX_STAGES][D3DTSS_MAX];
    GdlTexture *st_tex[GDL_MAX_STAGES];
    GdlPalette *st_pal[GDL_MAX_STAGES];
    D3DVIEWPORT8 st_vp;
    GdlStateView sv;
    uint32_t vp = (uint32_t)-1;
    const IDraw *prev = NULL; /* the draw before, if nothing came between */
    uint32_t applied_rs = (uint32_t)-1, applied_ts = (uint32_t)-1; /* pool entries in D3D__* now */
    size_t i, paired;
    int s, helper;

    if (!newer->draw.n || older->bad || newer->bad)
        return 0;
    gdl_glb_counts(&gl_at[0], &gl_at[1], &gl_at[2]);
    helper = helper_on();
    if (helper) {
        H.older = older;
        H.newer = newer;
        helper_run(1); /* the vertex table, while this thread pairs */
    }
    {
        uint64_t t0 = SDL_GetPerformanceCounter();
        paired = pair_frames(older, newer);
        pair_nearest(older, newer);
        paired += pair_rest(older, newer);
        stats.t_pair += SDL_GetPerformanceCounter() - t0;
    }
    if (debug < 0) {
        debug = getenv("GDL_INTERP_DEBUG") ? atoi(getenv("GDL_INTERP_DEBUG")) : 0;
        if (debug)
            atexit(gdl_interp_report);
    }
    dbg_unblended = 0;
    {
        uint64_t t0 = SDL_GetPerformanceCounter();
        if (helper)
            helper_wait();
        /* A cut or a new screen: most of it new. */
        if (paired * 2 < newer->draw.n) {
            if (debug)
                fprintf(stderr, "gdl: interp cut: %u draws, %u paired, older %u\n", (unsigned)newer->draw.n,
                        (unsigned)paired, (unsigned)older->draw.n);
            return 0;
        }
        if (!helper)
            vtable_build(older);
        pair_check_flat(older, newer);
        pair_check_whole(older, newer);
        scroll_check(older, newer);
        stats.t_vtable += SDL_GetPerformanceCounter() - t0;
    }
    if (helper) {
        /* Each draw's blended vertices get a place of their own. */
        size_t n = newer->draw.n, total = 0;
        if (!grow((void **)&H.ooff, &H.ooff_cap, n, sizeof(size_t)) ||
            !grow((void **)&H.optr, &H.optr_cap, n, sizeof(*H.optr)) ||
            !grow((void **)&H.ohow, &H.ohow_cap, n, sizeof(int))) {
            helper = 0;
        } else {
            for (i = 0; i < n; i++) {
                H.ooff[i] = total;
                total += ((size_t)newer->draw.a[i].vbytes + 15u) & ~(size_t)15u;
            }
            if (!grow((void **)&H.out, &H.out_cap, total + 16, 1)) {
                helper = 0;
            } else {
                H.t = t;
                SDL_AtomicSet(&H.progress, 0);
                helper_run(2);
            }
        }
    }
    sv.rs = st_rs;
    sv.ts = &st_ts[0][0];
    sv.tex = st_tex;
    sv.pal = st_pal;
    sv.vp = &st_vp;
    memset(st_tex, 0, sizeof(st_tex));
    memset(st_pal, 0, sizeof(st_pal));
    for (i = 0; i < newer->cmd.n; i++) {
        const ICmd *c = &newer->cmd.a[i];
        uint32_t want = c->type == CMD_DRAW ? newer->draw.a[c->i].vp : newer->clear.a[c->i].vp;
        if (want != vp) {
            vp = want;
            st_vp = newer->vp.a[vp];
            gdl_glb_viewport(&st_vp);
        }
        if (c->type == CMD_CLEAR) {
            const IClear *k = &newer->clear.a[c->i];
            gdl_glb_clear_in(&st_vp, k->count, k->count ? newer->rect.a + k->roff : NULL, k->flags, k->color,
                             k->z, k->stencil);
        } else {
            const IDraw *b = &newer->draw.a[c->i];
            const GdlShaderKey *key = &newer->key.a[b->key];
            int a = pair_of[c->i], how;
            int same = prev && prev->key == b->key && prev->u == b->u && prev->rs == b->rs && prev->ts == b->ts &&
                       memcmp(prev->tex, b->tex, sizeof(b->tex)) == 0 && memcmp(prev->pal, b->pal, sizeof(b->pal)) == 0;
            GdlDraw d;
            for (s = 0; s < GDL_MAX_STAGES; s++)
                if (key->stage[s].has_tex && !b->tex[s])
                    break;
            if (s < GDL_MAX_STAGES)
                continue; /* its texture is gone */
            /* The pooled render and texture state (1.1 KB) only when the
             * draw's entry differs from the one in place: most draws share
             * it with the draw before. */
            if (b->rs != applied_rs) {
                memcpy(st_rs, newer->rs.a + b->rs, sizeof(st_rs));
                applied_rs = b->rs;
            }
            st_rs[D3DRS_CULLMODE] = b->cull;
            if (b->ts != applied_ts) {
                memcpy(st_ts, newer->ts.a + b->ts, sizeof(st_ts));
                applied_ts = b->ts;
            }
            memcpy(st_tex, b->tex, sizeof(st_tex));
            memcpy(st_pal, b->pal, sizeof(st_pal));
            memset(&d, 0, sizeof(d));
            d.key = key;
            d.same_but_cull = same;
            d.same_as_last = same && prev->cull == b->cull;
            prev = b;
            d.layout = &b->layout;
            d.u = &newer->u.a[b->u];
            d.vertices = newer->v.a + b->voff;
            {
                uint64_t t0 = SDL_GetPerformanceCounter();
                if (helper) {
                    d.vertices = helper_take(c->i, &how);
                } else {
                    d.vertices = grow((void **)&blend_buf, &blend_cap, b->vbytes, 1)
                                     ? vertices_between(older, a, newer, b, t, &how, blend_buf)
                                     : vertices_between(older, a, newer, b, t, &how, NULL);
                }
                stats.t_blend += SDL_GetPerformanceCounter() - t0;
            }
            if (how == 1)
                stats.verts += (uint64_t)b->nverts;
            if (how == 2)
                stats.verts_by_vertex += (uint64_t)b->nverts;
            if (how)
                stats.blended++;
            if (how == 2)
                stats.by_vertex++;
            if (!how && debug) {
                dbg_unblended++;
                if (debug >= 3)
                    continue;
            }
            d.vertex_bytes = b->vbytes;
            d.gl_mode = b->gl_mode;
            if (b->nidx) {
                d.indices = newer->idx.a + b->ioff;
                d.nindices = b->nidx;
            } else {
                d.first = 0;
                d.count = b->count;
            }
            /* gdl_glb_draw copies the vertices (into its batch, or the
             * stream), so blend_buf can take the next draw's. */
            {
                uint64_t t0 = SDL_GetPerformanceCounter();
                gdl_glb_draw_in(&d, &sv);
                stats.t_gl += SDL_GetPerformanceCounter() - t0;
            }
            stats.draws++;
        }
    }
    {
        uint64_t t0 = SDL_GetPerformanceCounter();
        gdl_glb_flush();
        stats.t_gl += SDL_GetPerformanceCounter() - t0;
    }
    if (helper)
        helper_wait(); /* it has made them all; the frames may change now */
    if (debug)
        fprintf(stderr, "gdl: interp: %u draws, %u paired, %u not blended\n", (unsigned)newer->draw.n,
                (unsigned)paired, dbg_unblended);
    gdl_glb_viewport(now_vp);
    {
        uint64_t g, l, k;
        gdl_glb_counts(&g, &l, &k);
        stats.gl_submits += l - gl_at[1];
        stats.t_submit += k - gl_at[2];
    }
    return 1;
}

/* ---- GDL_INTERP_TEXCHECK=1: textures uploaded again after a draw used them ----
 *
 * The in-between picture is drawn at the frame's end with each texture as
 * GL then holds it. A texture the frame uploaded again after a draw had
 * sampled it (new bits from a lock, or a paletted one with another
 * palette) is drawn there as it was last uploaded, not as that draw showed
 * it: a wrong picture every other one. Counted on the drawing thread
 * (bind_stage and upload_texture in gl_d3d.c, the render thread's with
 * GDL_RENDER_THREAD), not in the in-between pass's own draws; each frame
 * with any prints a line at its end, and a total at exit. Without the
 * render thread the in-between pass uploads a paletted texture again for
 * each draw's palette (bind_stage), so there only "bits" is wrong. */
int gdl_interp_tc = -1;
static uint32_t tc_frame = 1;
static int in_between; /* render_between is drawing */
static struct {
    unsigned bits, pal, same; /* this frame's */
    char what[4][48];         /* its first few */
    uint64_t t_bits, t_pal, t_same, frames, bad_frames;
    uint64_t binds, uploads, between_uploads; /* all seen, so a 0 above means something */
} tc;

static int tc_on(void)
{
    if (gdl_interp_tc < 0) {
        const char *e = getenv("GDL_INTERP_TEXCHECK");
        gdl_interp_tc = e && e[0] == '1';
    }
    return gdl_interp_tc;
}

void gdl_interp_tc_bound(GdlTexture *t)
{
    if (tc_on() && !in_between) {
        t->tc_frame = tc_frame;
        tc.binds++;
    }
}

void gdl_interp_tc_upload(GdlTexture *t, const GdlPalette *pal)
{
    uint64_t bits, ph;
    int kind;

    if (!tc_on())
        return;
    if (in_between) {
        /* Without the render thread: a paletted texture drawn again with
         * another palette, or bits the game wrote after the frame's last
         * draw of it (then shown in the in-between picture too early). */
        tc.between_uploads++;
        return;
    }
    tc.uploads++;
    bits = hash_bytes(t->mem + t->level_off[0], t->level_size[0], 0xCBF29CE484222325ull);
    ph = pal ? hash_bytes(pal->colors, (size_t)pal->count * sizeof(uint32_t), 0xCBF29CE484222325ull) : 0;
    if (t->tc_frame == tc_frame) {
        unsigned n = tc.bits + tc.pal + tc.same;
        kind = bits != t->tc_bits ? 0 : ph != t->tc_pal ? 1 : 2;
        if (kind == 0)
            tc.bits++;
        else if (kind == 1)
            tc.pal++;
        else
            tc.same++;
        if (n < 4)
            snprintf(tc.what[n], sizeof tc.what[n], "%dx%d fmt 0x%x %s", t->width, t->height, (unsigned)t->fmt,
                     kind == 0 ? "bits" : kind == 1 ? "palette" : "same");
    }
    t->tc_bits = bits;
    t->tc_pal = ph;
}

static void tc_report(void)
{
    fprintf(stderr, "gdl: interp texcheck: %llu frames, %llu with a texture uploaded again after a draw used it: "
                    "%llu new bits, %llu another palette, %llu the same again (of %llu uploads, %llu binds; %llu "
                    "uploads in the in-between pictures)\n",
            (unsigned long long)tc.frames, (unsigned long long)tc.bad_frames, (unsigned long long)tc.t_bits,
            (unsigned long long)tc.t_pal, (unsigned long long)tc.t_same, (unsigned long long)tc.uploads,
            (unsigned long long)tc.binds, (unsigned long long)tc.between_uploads);
}

static void tc_frame_end(void)
{
    unsigned i, n;

    if (!tc_on())
        return;
    if (!tc.frames++)
        atexit(tc_report);
    n = tc.bits + tc.pal + tc.same;
    if (n) {
        tc.bad_frames++;
        fprintf(stderr, "gdl: interp texcheck: frame %llu: %u new bits, %u another palette, %u the same again (",
                (unsigned long long)gdl_clock_frame(), tc.bits, tc.pal, tc.same);
        for (i = 0; i < n && i < 4; i++)
            fprintf(stderr, "%s%s", i ? "; " : "", tc.what[i]);
        fprintf(stderr, "%s)\n", n > 4 ? "; ..." : "");
    }
    tc.t_bits += tc.bits, tc.t_pal += tc.pal, tc.t_same += tc.same;
    tc.bits = tc.pal = tc.same = 0;
    tc_frame++;
}

/* At a frame's end, before it is presented: draws the in-between frame
 * into the interpolation target if one can be made (1), and starts
 * recording the next frame. `ok` is 0 when the in-between frame mustn't be
 * made (the last held frame was never shown, or the frame came late). */
int gdl_interp_frame_end(int ok, const D3DVIEWPORT8 *now_vp)
{
    int made = 0;
    uint64_t t0 = SDL_GetPerformanceCounter();

    if (!gdl_interp_on())
        return 0;
    {
        uint64_t t1 = SDL_GetPerformanceCounter();
        record_settle();
        stats.t_settle += SDL_GetPerformanceCounter() - t1;
    }
    stats.frames++;
    tc_frame_end();
    if (ok && have_prev && gdl_glb_set_target(1) == 0) {
        in_between = 1;
        made = render_between(getenv("GDL_INTERP_T") ? (float)atof(getenv("GDL_INTERP_T")) : 0.5f, now_vp);
        in_between = 0;
        gdl_glb_set_target(0);
    }
    stats.made += made;
    stats.t_draw += SDL_GetPerformanceCounter() - t0;
    have_prev = !frames[cur].bad;
    cur ^= 1;
    frame_reset(&frames[cur]);
    record_forget_frame();
    return made;
}

void gdl_interp_report(void)
{
    if (!stats.frames)
        return;
    double ms = 1000.0 / (double)SDL_GetPerformanceFrequency() / (double)stats.frames;

    fprintf(stderr, "gdl: interpolate: %llu of %llu frames had one in between; %llu draws, %.1f%% blended "
                    "(%.1f%% by vertex)\n",
            (unsigned long long)stats.made, (unsigned long long)stats.frames, (unsigned long long)stats.draws,
            stats.draws ? 100.0 * (double)stats.blended / (double)stats.draws : 0.0,
            stats.draws ? 100.0 * (double)stats.by_vertex / (double)stats.draws : 0.0);
    fprintf(stderr, "gdl: interpolate: per frame %.2f ms recording, %.2f ms pairing, %.2f ms in between (all)\n",
            (double)stats.t_record * ms, (double)stats.t_pair * ms, (double)stats.t_draw * ms);
}

/* GDL_FRAME_STATS=2 (src/game/entry.c): every 600 frames, where the
 * in-between frame's time went, per game frame, then the counts start
 * again. */
void gdl_interp_report_period(void)
{
    extern uint64_t gdl_swap_ticks[4]; /* platform.c */
    uint64_t gdl_tick_spin_take(void); /* timer.c */
    double ms;

    printf("gdl: frame wait: %.2f ms a frame spinning on the tick count (the rest of the frame is work)\n",
           (double)gdl_tick_spin_take() / 1000.0 / 600.0);

    if (gdl_swap_ticks[2]) {
        double f = 1000.0 / (double)SDL_GetPerformanceFrequency();
        printf("gdl: swaps: frame end %.2f ms each (%llu), held frame %.2f ms each (%llu)\n",
               (double)gdl_swap_ticks[0] * f / (double)gdl_swap_ticks[2], (unsigned long long)gdl_swap_ticks[2],
               gdl_swap_ticks[3] ? (double)gdl_swap_ticks[1] * f / (double)gdl_swap_ticks[3] : 0.0,
               (unsigned long long)gdl_swap_ticks[3]);
        memset(gdl_swap_ticks, 0, sizeof(gdl_swap_ticks));
    }
    if (!stats.frames)
        return;
    ms = 1000.0 / (double)SDL_GetPerformanceFrequency() / (double)stats.frames;
    printf("gdl: interpolate: per frame %.2f ms recording (+%.2f finishing it at the frame end, %.2f on the "
           "helper), %.2f pairing, %.2f vertex table, %.2f blending, "
           "%.2f GL draws, %.2f in all at the frame end; %.0f draws, %.0f%% blended (%.0f%% by vertex), "
           "%.0f + %.0f vertices; %.0f GL submits taking %.2f ms\n",
           (double)stats.t_record * ms, (double)stats.t_settle * ms, (double)H.t_finish * ms,
           (double)stats.t_pair * ms, (double)stats.t_vtable * ms,
           (double)stats.t_blend * ms, (double)stats.t_gl * ms, (double)stats.t_draw * ms,
           (double)stats.draws / (double)stats.frames,
           stats.draws ? 100.0 * (double)stats.blended / (double)stats.draws : 0.0,
           stats.draws ? 100.0 * (double)stats.by_vertex / (double)stats.draws : 0.0,
           (double)stats.verts / (double)stats.frames, (double)stats.verts_by_vertex / (double)stats.frames,
           (double)stats.gl_submits / (double)stats.frames, (double)stats.t_submit * ms);
    memset(&stats, 0, sizeof(stats));
    H.t_finish = 0;
}

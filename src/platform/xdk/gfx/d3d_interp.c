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
    uint32_t own;          /* whose it is: an index in the owner pool + 1, or 0 */
    int known;             /* its place is known by that: it needs no pair (know) */
} IDraw;

typedef struct IOwner {
    GdlOwner o;
    uint32_t u; /* its first draw's uniforms */
    int moved; /* since it came into view (places); -1: it just did */
} IOwner;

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
    POOL(IOwner, own);
    POOL(GdlJoint, joint);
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
    uint64_t left;                     /* draws of what the view left behind */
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
    f->v.n = f->idx.n = f->rect.n = f->own.n = f->joint.n = 0;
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

/* GDL_INTERP_OWNER=0: as if nobody told whose the draws are, to compare. */
static int owners_on(void)
{
    static int on = -1;

    if (on < 0)
        on = !getenv("GDL_INTERP_OWNER") || atoi(getenv("GDL_INTERP_OWNER")) != 0;
    return on;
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
    if (f->draw.n + 1 > f->draw.cap || f->v.n + vbytes > f->v.cap || f->own.n + 1 > f->own.cap ||
        f->joint.n + (size_t)d->njoints > f->joint.cap ||
        ((!same || !f->key.n) && (f->key.n + 1 > f->key.cap || f->rs.n + D3DRS_MAX > f->rs.cap ||
                                  f->ts.n + GDL_MAX_STAGES * D3DTSS_MAX > f->ts.cap)))
        record_settle();
    if (!PUSH(f, draw, 1) || !PUSH(f, own, 1) || !PUSH(f, joint, (size_t)d->njoints) || !PUSH(f, v, vbytes) || (d->indices && !PUSH(f, idx, (size_t)d->nindices)))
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
    r->own = 0;
    if (d->njoints && owners_on()) {
        memcpy(f->joint.a + f->joint.n, d->joints, (size_t)d->njoints * sizeof(GdlJoint));
        for (i = 0; i < d->njoints; i++)
            f->joint.a[f->joint.n + (size_t)i].before = f->draw.n;
        f->joint.n += (size_t)d->njoints;
    }
    if (d->owner && owners_on()) {
        if (!f->own.n || memcmp(&f->own.a[f->own.n - 1].o, d->owner, sizeof(GdlOwner)) != 0) {
            f->own.a[f->own.n].o = *d->owner;
            f->own.a[f->own.n].moved = -1;
            f->own.a[f->own.n++].u = r->u;
        }
        r->own = (uint32_t)f->own.n;
    }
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

static uint64_t mesh_of(const Frame *f, const IDraw *r, const uint64_t state[3]);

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
    h = r->mesh = mesh_of(f, r, fin.h);
    h = hash_bytes(&r->nidx, sizeof(r->nidx), h);
    h = hash_bytes(&r->nverts, sizeof(r->nverts), h);
    r->sig = h;
    {
        uint64_t g[4] = {tex_ident(r->tex[0]), pal_ident(r->pal[0]), (uint64_t)r->nidx << 32 | (uint32_t)r->nverts,
                         r->gl_mode ^ (r->own && !GDL_LOOSE(f->own.a[r->own - 1].o.model) ? f->own.a[r->own - 1].o.id : 0)};
        r->loose = hash_bytes(&r->layout, sizeof(r->layout), hash_bytes(g, sizeof g, 0xCBF29CE484222325ull));
    }
}

/* A draw's look as a number, its counts aside: state has the hashes of its
 * key, rs and ts. */
static uint64_t mesh_of(const Frame *f, const IDraw *r, const uint64_t state[3])
{
    uint64_t h = hash_bytes(state, 24, 0xCBF29CE484222325ull);
    int i;

    if (r->own && !GDL_LOOSE(f->own.a[r->own - 1].o.model)) /* an object's piece pairs with its own only */
        h = hash_bytes(&f->own.a[r->own - 1].o.id, sizeof(uint64_t), h);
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
    return h;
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
        if (!r->sig || r->known)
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
        if (newer->draw.a[i].known || older->draw.a[j].known) {
            i += newer->draw.a[i].known, j += older->draw.a[j].known;
            continue;
        }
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
        if (!taken[i] && !older->draw.a[i].known)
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
        if (pair_of[i] >= 0 || b->known)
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
        if (older->draw.a[i].layout.ntex && !older->draw.a[i].layout.rhw && older->draw.a[i].sig && !older->draw.a[i].known)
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
        if (!r->layout.ntex || r->layout.rhw || !r->sig || r->known)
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

/* The older vertex for newer vertex p of a draw in `mesh`, the nearest to
 * pos, or NULL. */
static const uint8_t *vlookup_at(const Frame *older, uint64_t mesh, const GdlFvfLayout *l, const uint8_t *p,
                                 const float *pos)
{
    uint64_t k = vkey(mesh, p + l->tex_off[0]);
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

static const uint8_t *vlookup(const Frame *older, uint64_t mesh, const GdlFvfLayout *l, const uint8_t *p)
{
    return vlookup_at(older, mesh, l, p, (const float *)(p + l->pos_off));
}

/* ---- Objects ----
 *
 * The game tells whose most draws are (gdl_draw_owner): a character's
 * every piece, its shadow, each part of the level is an object, a rigid
 * shape placed by one matrix. So where such a vertex was in the older frame
 * needs no looking for: it is the same point of the same object, in the
 * place the object had then. The in-between picture draws the newer
 * frame's vertices moved by one matrix an object: back to its own shape,
 * then to the place half way between its two, seen from half way between
 * the camera's two. Pieces that look alike can't be taken for each other,
 * and what stands still moves with the camera and nothing else.
 *
 * Half way is worked out joint by joint, as the game's tree has them: an
 * object is half way on the joint that carries it, that one on its own, and
 * so on, each turned half its turn. A body whose parts swing far in one
 * frame (an enemy hit) keeps its joints together and its size; blended
 * corner by corner it came apart. What left its place on its joint by more
 * than JUMP of its distance from the camera didn't move there, it was put
 * there: it and all it carries are where the newer frame has them.
 *
 * Some change their shape: the small enemies are picture books, another
 * model each frame, their pages the same corners in the same order with the
 * same texture. Corner k of the one page goes half way to corner k of the
 * other on the object, and the object half way as ever: all of it, or, when
 * the pages don't match or the pose turned so far that it would be squashed
 * (BOOK), the newer page in the half way place. Never some pieces of the
 * one and some of the other.
 *
 * Letters, pictures on the screen and particles (GDL_LOOSE) are told by a
 * number too, and go half way corner by corner from the one with the same
 * number. A particle's slot is used again at once, so its number tells its
 * birth: one born since the older frame has none there, and never goes from
 * the one that died in its slot. */
typedef struct Place {
    float m[3][4];   /* the newer frame's positions to the in-between ones */
    float old[3][4]; /* 2: the older frame's */
    int ok;          /* 1: one shape; 2: two pages of a book; 3: a flat piece or a particle, with one before;
                      * 4: a particle born since; 0: can't be told */
    int shift;       /* 2 and 3: from its draws' numbers to the older one's */
    int kept;        /* it is in the older frame too */
} Place;

typedef struct OSlot {
    uint64_t id;
    int older; /* its first entry in the older frame, or -1 */
    int newer; /* a joint: its entry in the newer */
} OSlot;

/* A joint's places in the world: then, now, and half way. */
typedef struct Joint {
    double was[3][4], is[3][4], mid[3][4];
    int state; /* 0: not worked out, 1: it is, 2: it wasn't there before */
} Joint;

static Place *place;
static size_t place_cap;
static OSlot *oslots;
static size_t noslots;
static Joint *joints;
static size_t joints_cap;
static int places_ok, flats_ok;
static int places_cut; /* the view went too far: the world is the newer frame's, all of it */
static float cam_step[3][4]; /* what stands still, from the newer picture to the in-between one */

static OSlot *oslot(uint64_t id, uint64_t kind)
{
    uint64_t k = (id ^ kind) * 0x9E3779B97F4A7C15ull;
    size_t m = noslots - 1, i = (size_t)(k >> 20) & m;

    if (!k)
        k = 1;
    while (oslots[i].id && oslots[i].id != k)
        i = (i + 1) & m;
    if (!oslots[i].id) {
        oslots[i].id = k;
        oslots[i].older = oslots[i].newer = -1;
    }
    return &oslots[i];
}

#define JOINTS 0x5555555555555555ull /* a joint's slot, not the object's of that number */
#define JUMP 0.25
#define BOOK 0.8f

static const double still[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};

static void aff_mul(double r[3][4], const double a[3][4], const double b[3][4])
{
    int i, j;

    for (i = 0; i < 3; i++)
        for (j = 0; j < 4; j++)
            r[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j] + (j == 3 ? a[i][3] : 0.0);
}

static int aff_inv(double r[3][4], const double a[3][4])
{
    double c[3][3], d, len = 1.0;
    int i, j;

    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            int i1 = (i + 1) % 3, i2 = (i + 2) % 3, j1 = (j + 1) % 3, j2 = (j + 2) % 3;
            c[j][i] = a[i1][j1] * a[i2][j2] - a[i1][j2] * a[i2][j1];
        }
        len *= sqrt(a[0][i] * a[0][i] + a[1][i] * a[1][i] + a[2][i] * a[2][i]);
    }
    d = a[0][0] * c[0][0] + a[0][1] * c[1][0] + a[0][2] * c[2][0];
    if (!(fabs(d) > len * 1e-4) || len < 1e-12) /* flat, or shrunk to nothing */
        return 0;
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++)
            r[i][j] = c[i][j] / d;
        r[i][3] = -(r[i][0] * a[0][3] + r[i][1] * a[1][3] + r[i][2] * a[2][3]);
    }
    return 1;
}

static void aff_load(double r[3][4], const float a[3][4])
{
    int i, j;

    for (i = 0; i < 3; i++)
        for (j = 0; j < 4; j++)
            r[i][j] = a[i][j];
}

static void aff_lerp(double r[3][4], const double a[3][4], const double b[3][4], double t)
{
    int i, j;

    for (i = 0; i < 3; i++)
        for (j = 0; j < 4; j++)
            r[i][j] = a[i][j] + (b[i][j] - a[i][j]) * t;
}

/* The quaternion (w, x, y, z) of a's turn, its axes' lengths in s; 0 when
 * it isn't only a turn and a scale. */
static int aff_turn(const double a[3][4], double q[4], double s[3])
{
    double m[3][3], tr, k;
    int i, j;

    for (j = 0; j < 3; j++) {
        s[j] = sqrt(a[0][j] * a[0][j] + a[1][j] * a[1][j] + a[2][j] * a[2][j]);
        if (s[j] < 1e-9)
            return 0;
        for (i = 0; i < 3; i++)
            m[i][j] = a[i][j] / s[j];
    }
    if (fabs(m[0][0] * m[0][1] + m[1][0] * m[1][1] + m[2][0] * m[2][1]) > 0.01 ||
        fabs(m[0][0] * m[0][2] + m[1][0] * m[1][2] + m[2][0] * m[2][2]) > 0.01 ||
        fabs(m[0][1] * m[0][2] + m[1][1] * m[1][2] + m[2][1] * m[2][2]) > 0.01)
        return 0;
    if (m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
            m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]) < 0.0) { /* a mirrored one: x the other way */
        s[0] = -s[0];
        for (i = 0; i < 3; i++)
            m[i][0] = -m[i][0];
    }
    tr = m[0][0] + m[1][1] + m[2][2];
    if (tr > 0.0) {
        k = 2.0 * sqrt(tr + 1.0);
        q[0] = 0.25 * k;
        q[1] = (m[2][1] - m[1][2]) / k, q[2] = (m[0][2] - m[2][0]) / k, q[3] = (m[1][0] - m[0][1]) / k;
    } else {
        int x = m[0][0] > m[1][1] ? 0 : 1, y, z;
        if (m[2][2] > m[x][x])
            x = 2;
        y = (x + 1) % 3, z = (x + 2) % 3;
        k = 2.0 * sqrt(1.0 + m[x][x] - m[y][y] - m[z][z]);
        q[0] = (m[z][y] - m[y][z]) / k;
        q[1 + x] = 0.25 * k;
        q[1 + y] = (m[y][x] + m[x][y]) / k;
        q[1 + z] = (m[z][x] + m[x][z]) / k;
    }
    return 1;
}

/* Turned further than 120 degrees in one frame it was turned over, not
 * round (the menus' pointer when the cursor moves): there is no telling
 * which way, and half of it is a pose nobody drew. It is turned as the newer
 * frame has it, on its way there and half way in size (a portal's ring
 * spins and grows). The cosine of half that. */
#define FLIP 0.5

/* An object's place a fraction t of the way from a to b. */
static void between_places(double r[3][4], const double a[3][4], const double b[3][4], double t)
{
    double qa[4], qb[4], sa[3], sb[3], q[4], d, n = 0.0;
    int i, j;

    aff_lerp(r, a, b, t);
    if (!memcmp(a, b, 12 * sizeof(double)))
        return;
    if (!aff_turn(a, qa, sa) || !aff_turn(b, qb, sb) || (sa[0] < 0.0) != (sb[0] < 0.0))
        return;
    d = qa[0] * qb[0] + qa[1] * qb[1] + qa[2] * qb[2] + qa[3] * qb[3];
    if (fabs(d) < FLIP) {
        for (i = 0; i < 3; i++)
            for (j = 0; j < 3; j++)
                r[i][j] = b[i][j] * (1.0 + (sa[j] / sb[j] - 1.0) * (1.0 - t)); /* its size is half way */
        return;
    }
    for (i = 0; i < 4; i++) {
        q[i] = qa[i] * (1.0 - t) + (d < 0.0 ? -qb[i] : qb[i]) * t; /* half way, exactly half the turn */
        n += q[i] * q[i];
    }
    n = sqrt(n);
    for (i = 0; i < 4; i++)
        q[i] /= n;
    {
        double w = q[0], x = q[1], y = q[2], z = q[3];
        double m[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)},
                          {2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)},
                          {2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)}};
        for (i = 0; i < 3; i++)
            for (j = 0; j < 3; j++)
                r[i][j] = m[i][j] * (sa[j] + (sb[j] - sa[j]) * t);
    }
}

static void place_point(const float m[3][4], const float *p, float *r)
{
    float x = p[0], y = p[1], z = p[2];

    r[0] = m[0][0] * x + m[0][1] * y + m[0][2] * z + m[0][3];
    r[1] = m[1][0] * x + m[1][1] * y + m[1][2] * z + m[1][3];
    r[2] = m[2][0] * x + m[2][1] * y + m[2][2] * z + m[2][3];
}

static void mat_store(float r[3][4], const double a[3][4])
{
    int i, j;

    for (i = 0; i < 3; i++)
        for (j = 0; j < 4; j++)
            r[i][j] = (float)a[i][j];
}

/* What stood still since it came into view and is this far off in the next
 * frame was put there (J5's platforms as the level starts). Not what only
 * stood still for a frame: C5's swords are posed every other one. */
#define LEAP 16.0f

/* Whether what is at `is` (in the world) was put there from `was`. */
static int jumped(const double cam[3][4], const double was[3][4], const double is[3][4])
{
    double d = 0.0, z = 0.0;
    int i;

    for (i = 0; i < 3; i++) {
        double m = is[i][3] - was[i][3];
        double c = cam[i][0] * is[0][3] + cam[i][1] * is[1][3] + cam[i][2] * is[2][3] + cam[i][3];
        d += m * m, z += c * c;
    }
    return d > JUMP * JUMP * z;
}

/* Where something on a joint (or none) is half way: was and is, its places
 * in the world in the two frames. A joint that wasn't there before carries
 * it as if it had always been where it is. */
static void half_way(double mid[3][4], const Joint *on, const double cam[3][4], const double was[3][4],
                     const double is[3][4], float t)
{
    double iw[3][4], ii[3][4], a[3][4], b[3][4], m[3][4], w[3][4];

    if (!on || !aff_inv(ii, on->is)) {
        if (jumped(cam, was, is))
            memcpy(mid, is, sizeof(m));
        else
            between_places(mid, was, is, t);
        return;
    }
    aff_mul(b, ii, is);
    if (on->state == 2 || !aff_inv(iw, on->was)) {
        aff_mul(mid, on->mid, b);
        return;
    }
    aff_mul(a, iw, was);
    aff_mul(w, on->is, a); /* its older place on the joint, the joint where it is now */
    if (jumped(cam, w, is))
        memcpy(m, b, sizeof(m));
    else
        between_places(m, a, b, t);
    aff_mul(mid, on->mid, m);
}

/* The newer frame's joint `id`, worked out (its parent's first), or NULL. */
static const Joint *joint(const Frame *older, const Frame *newer, uint64_t id, const double cam[3][4], float t,
                          int depth)
{
    const OSlot *s;
    const GdlJoint *n, *o;
    const Joint *on;
    Joint *j;
    double l[3][4];
    int ni, oi;

    if (!id || depth > 40)
        return NULL;
    s = oslot(id, JOINTS);
    ni = s->newer, oi = s->older;
    if (ni < 0)
        return NULL;
    j = &joints[ni];
    if (j->state)
        return j;
    n = &newer->joint.a[ni];
    on = joint(older, newer, n->parent, cam, t, depth + 1);
    aff_load(l, n->on_parent);
    aff_mul(j->is, on ? on->is : still, l);
    o = oi >= 0 ? &older->joint.a[oi] : NULL;
    if (!o || o->parent != n->parent || (on && on->state == 2)) {
        memcpy(j->was, j->is, sizeof(j->was));
        aff_mul(j->mid, on ? on->mid : still, l);
        j->state = 2;
        return j;
    }
    aff_load(l, o->on_parent);
    aff_mul(j->was, on ? on->was : still, l);
    half_way(j->mid, on, cam, j->was, j->is, t);
    j->state = 1;
    return j;
}

/* The draws of owner entry `own` of f: the first, and how many (its draws
 * follow each other). */
static int *own_first[2], *own_count[2];
static size_t own_first_cap[2], own_count_cap[2];

static int own_draws(int k, const Frame *f)
{
    size_t i;

    if (!grow((void **)&own_first[k], &own_first_cap[k], f->own.n + 1, sizeof(int)) ||
        !grow((void **)&own_count[k], &own_count_cap[k], f->own.n + 1, sizeof(int)))
        return 0;
    memset(own_count[k], 0, (f->own.n + 1) * sizeof(int));
    for (i = 0; i < f->draw.n; i++)
        if (f->draw.a[i].own && !own_count[k][f->draw.a[i].own - 1]++)
            own_first[k][f->draw.a[i].own - 1] = (int)i;
    return 1;
}

/* Whether older's entry x and newer's y are two pages of a book that blend:
 * the same draws, corner for corner, their texture at the same places (or
 * all of a draw's scrolled alike), and half way not squashed. mo and mn
 * take each page's positions to the in-between place. Light (it writes no
 * depth) is drawn with pictures that change page too, a portal's beams with
 * the ring at their feet, and a picture has no half way: it doesn't blend. */
static int pages(const Frame *older, int x, const Frame *newer, int y, const float mo[3][4], const float mn[3][4],
                 float t)
{
    int k, v, c, e;
    float all[2] = {0.0f, 0.0f}, half[2] = {0.0f, 0.0f}; /* edges along the strips, and across them */

    if (own_count[0][x] != own_count[1][y])
        return 0;
    for (k = 0; k < own_count[1][y]; k++) {
        const IDraw *a = &older->draw.a[own_first[0][x] + k], *b = &newer->draw.a[own_first[1][y] + k];
        const GdlFvfLayout *l = &b->layout;
        size_t stride = (size_t)l->stride;
        const float *u0 = NULL, *w0 = NULL;
        float pa[2][3], pb[2][3]; /* the corners one and two before */
        if (a->nverts != b->nverts || a->nidx != b->nidx || a->gl_mode != b->gl_mode || l->rhw ||
            memcmp(&a->layout, l, sizeof(*l)) != 0 ||
            !newer->rs.a[b->rs + D3DRS_ZWRITEENABLE])
            return 0;
        for (v = 0; v < b->nverts; v++) {
            const uint8_t *va = older->v.a + a->voff + (size_t)v * stride, *vb = newer->v.a + b->voff + (size_t)v * stride;
            float qa[3], qb[3];
            if (l->ntex) {
                const float *u = (const float *)(va + l->tex_off[0]), *w = (const float *)(vb + l->tex_off[0]);
                if (!v)
                    u0 = u, w0 = w;
                else if (fabsf((w[0] - w0[0]) - (u[0] - u0[0])) > 1e-3f || fabsf((w[1] - w0[1]) - (u[1] - u0[1])) > 1e-3f)
                    return 0;
            }
            place_point(mo, (const float *)(va + l->pos_off), qa);
            place_point(mn, (const float *)(vb + l->pos_off), qb);
            for (e = 0; e < 2 && e < v; e++) { /* an edge: its length on each page and half way */
                float ea = 0.0f, eb = 0.0f, em = 0.0f;
                for (c = 0; c < 3; c++) {
                    float da = qa[c] - pa[e][c], db = qb[c] - pb[e][c], dm = da + (db - da) * t;
                    ea += da * da, eb += db * db, em += dm * dm;
                }
                all[e] += sqrtf(ea < eb ? ea : eb);
                half[e] += sqrtf(em);
            }
            memcpy(pa[1], pa[0], sizeof(qa));
            memcpy(pb[1], pb[0], sizeof(qb));
            memcpy(pa[0], qa, sizeof(qa));
            memcpy(pb[0], qb, sizeof(qb));
        }
    }
    return half[0] >= BOOK * all[0] && half[1] >= BOOK * all[1];
}

/* ---- What the view left behind ----
 *
 * The game draws nothing that is outside the view. When the camera sweeps
 * fast, a wall the older frame had at the screen's edge is outside the newer
 * one's view, and half way, where it is still in it, nothing was drawn in its
 * place: a black gap for one picture (LU #6). So the older frame's own draws
 * of it are drawn again, put where the half-way camera sees them.
 *
 * Only what the game tells of (gdl_draw_left): an object that is there still
 * and only outside the view. What died, was picked up or hidden isn't told of
 * and stays gone. And only what stood still, solid and writing depth, so that
 * the order it is drawn in doesn't matter.
 *
 * And a particle. A fire is some twenty blots of light, and the game leaves
 * out each that is off the screen: of a fire the camera swept to the edge
 * only the tip was left half way. The game goes over all that live and tells
 * of each (gdl_draw_particle), also of one it then doesn't draw, by a number
 * that is its own from birth; what died, or whose fire was put out, isn't
 * told of. One the older frame drew is drawn again in its turn among the
 * others, when it is off the newer frame's screen: one left out for another
 * reason stays out. Where it went since isn't known (half a tick's way), so
 * it is where it was. And none where the view left more of the level behind
 * than is drawn again (D4's stairs took all of it, and two flames were there
 * without their torches). */
#define LEFT_MOST 64
#define BLOTS_MOST 256
#define GAME_BLOTS 0x800 /* DrawPsysSub draws no more in a frame */

static int left[LEFT_MOST], nleft; /* draws of the older frame */
static float left_at[3][4];        /* from where they were seen to half way */
static struct {
    int draw;        /* of the older frame */
    uint64_t before; /* which of the newer's it goes before */
    float at[3][4];
} blot[BLOTS_MOST]; /* in the newer frame's order */
static int nblots;
static uint32_t left_u;            /* the newer frame's uniforms for what stands in the world */

/* The sides of the screen p is past. */
static unsigned past(const float *m, const float *p)
{
    float x = m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12];
    float y = m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13];
    float w = m[3] * p[0] + m[7] * p[1] + m[11] * p[2] + m[15];

    return (w <= 0.0f) | (x <= -w) << 1 | (x >= w) << 2 | (y <= -w) << 3 | (y >= w) << 4;
}

/* Whether a draw in this state covers what is behind it. The game leaves
 * blending on for its solid shapes too (a wall's alpha is 1), so what is
 * see-through is told apart by when it is drawn (GdlOwner.through). */
static int covers(const DWORD *rs)
{
    return rs[D3DRS_ZENABLE] && rs[D3DRS_ZWRITEENABLE] &&
           (!rs[D3DRS_ALPHABLENDENABLE] ||
            (rs[D3DRS_SRCBLEND] == D3DBLEND_SRCALPHA && rs[D3DRS_DESTBLEND] == D3DBLEND_INVSRCALPHA));
}

/* Whether the older frame's draw a still looks as it did: a texture that
 * holds another picture by now would show that one. */
static int looks_same(const Frame *older, const IDraw *a)
{
    uint64_t state[3];

    state[0] = hash_bytes(&older->key.a[a->key], sizeof(GdlShaderKey), 0xCBF29CE484222325ull);
    state[1] = hash_bytes(older->rs.a + a->rs, D3DRS_MAX * sizeof(DWORD), 0xCBF29CE484222325ull);
    state[2] = hash_bytes(older->ts.a + a->ts, GDL_MAX_STAGES * D3DTSS_MAX * sizeof(DWORD), 0xCBF29CE484222325ull);
    return a->sig && mesh_of(older, a, state) == a->mesh;
}

/* Whether the older frame's draw a can be drawn once more, as it was, and
 * is on the screen half way. */
static int left_fits(const Frame *older, const IDraw *a, const Frame *newer, const float *was_mvp)
{
    const DWORD *rs = older->rs.a + a->rs;
    unsigned out = 31;
    int i;

    if (a->layout.rhw || !a->sig) /* or its texture is gone */
        return 0;
    if (!covers(rs))
        return 0;
    if (memcmp(older->u.a[a->u].mvp, was_mvp, sizeof(older->u.a[0].mvp)) != 0)
        return 0; /* not seen as the rest of the world is */
    for (i = 0; i < a->nverts && out; i++) {
        float p[3];
        place_point((const float(*)[4])left_at, (const float *)(older->v.a + a->voff + (size_t)i * (size_t)a->layout.stride +
                                                              a->layout.pos_off), p);
        out &= past(newer->u.a[left_u].mvp, p);
    }
    return !out && looks_same(older, a);
}

/* The sides of the screen that corners of the particle a are past, and in
 * *all those that every one is, when what to moves its middle by is known:
 * it always faces the camera. 0xFFFF: too near, too far or too small to be
 * drawn there at all. */
static unsigned blot_past(const Frame *f, const IDraw *a, const float *m, const float to[3][4], unsigned *all)
{
    float c[3], lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
    unsigned some = 0;
    int i, k;

    place_point(to, a->c, c);
    *all = 31;
    for (i = 0; i < a->nverts; i++) {
        const float *v = (const float *)(f->v.a + a->voff + (size_t)i * (size_t)a->layout.stride + a->layout.pos_off);
        float p[3], z, w, s[2];
        unsigned side;
        for (k = 0; k < 3; k++)
            p[k] = v[k] + c[k] - a->c[k];
        side = past(m, p);
        z = m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14];
        w = m[3] * p[0] + m[7] * p[1] + m[11] * p[2] + m[15];
        if ((side & 1) || z <= 0.0f || z >= w)
            return 0xFFFF;
        some |= side;
        *all &= side;
        s[0] = (m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12]) / w;
        s[1] = (m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13]) / w;
        for (k = 0; k < 2; k++)
            lo[k] = SDL_min(lo[k], s[k]), hi[k] = SDL_max(hi[k], s[k]);
    }
    /* A dot of the game's 640x480. */
    return hi[0] - lo[0] < 2.0f / 640.0f || hi[1] - lo[1] < 2.0f / 480.0f ? 0xFFFFu : some;
}

/* The older frame's object o, a particle that lives on but that the newer
 * one didn't draw: kept for the picture when that was for being off its
 * screen and it is on the in-between one's. step: from where things were
 * seen to where the newer frame sees them. */
static void leave_blot(const Frame *older, const Frame *newer, int o, const GdlJoint *j, const float step[3][4],
                       const float *was_mvp)
{
    const IDraw *a = &older->draw.a[own_first[0][o]];
    const float *m = older->u.a[a->u].mvp;
    unsigned all, side;
    float c[3];
    int k;

    if (nblots == BLOTS_MOST || own_count[0][o] != 1 || a->own != (uint32_t)o + 1 || a->layout.rhw ||
        !older->rs.a[a->rs + D3DRS_ZENABLE]) /* never through a wall */
        return;
    if (memcmp(was_mvp, newer->u.a[left_u].mvp, sizeof(newer->u.a[0].mvp)) != 0)
        return; /* the lens changed, and how it would be seen now isn't known */
    side = blot_past(older, a, m, step, &all);
    if (!side || side == 0xFFFF)
        return;
    side = blot_past(older, a, m, (const float(*)[4])left_at, &all);
    if (side == 0xFFFF || all || !looks_same(older, a))
        return;
    place_point((const float(*)[4])left_at, a->c, c);
    memset(blot[nblots].at, 0, sizeof(blot[0].at));
    for (k = 0; k < 3; k++)
        blot[nblots].at[k][k] = 1.0f, blot[nblots].at[k][3] = c[k] - a->c[k];
    blot[nblots].draw = own_first[0][o];
    blot[nblots++].before = j->before;
}

/* After places, whose slots these are: next has the older frame's next entry
 * of the same object; is: an object of the newer frame, was: of the older. */
static void leave(const Frame *older, const Frame *newer, const int *next, const IOwner *was, const IOwner *is, float t)
{
    static int on = -1;
    double cn[3][4], co[3][4], ch[3][4], inv[3][4], x[3][4];
    float step[3][4];
    size_t i, blots = 0;
    int o, k, told = 0;

    if (on < 0) /* GDL_INTERP_EDGE=0: off, to compare */
        on = !getenv("GDL_INTERP_EDGE") || atoi(getenv("GDL_INTERP_EDGE")) != 0;
    if (!on)
        return;
    aff_load(cn, is->o.cam);
    aff_load(co, was->o.cam);
    if (!aff_inv(inv, co))
        return;
    aff_lerp(ch, co, cn, t);
    aff_mul(x, ch, inv);
    mat_store(left_at, x);
    aff_mul(x, cn, inv);
    mat_store(step, x);
    left_u = is->u;
    for (i = 0; i < newer->own.n; i++)
        blots += newer->own.a[i].o.model == GDL_PARTICLE;
    for (i = 0; i < newer->joint.n; i++) {
        const GdlJoint *j = &newer->joint.a[i];
        const OSlot *s;
        if (!j->left)
            continue;
        s = oslot(j->id, 0);
        if (s->newer >= 0) /* drawn after all, in another view */
            continue;
        if (j->left == GDL_PARTICLE) {
            o = s->older;
            if (o >= 0 && next[o] < 0 && older->own.a[o].o.model == GDL_PARTICLE && blots <= GAME_BLOTS)
                leave_blot(older, newer, o, j, (const float(*)[4])step, older->u.a[was->u].mvp);
            continue;
        }
        told++;
        for (o = s->older; o >= 0; o = next[o]) {
            const IOwner *a = &older->own.a[o];
            if (a->moved > 0 || a->o.through || GDL_LOOSE(a->o.model) || a->o.model != j->left ||
                memcmp(a->o.world, j->on_parent, sizeof(a->o.world)) != 0)
                continue;
            for (k = 0; k < own_count[0][o] && nleft < LEFT_MOST; k++) {
                int d = own_first[0][o] + k;
                if (older->draw.a[d].own == (uint32_t)o + 1 &&
                    left_fits(older, &older->draw.a[d], newer, older->u.a[was->u].mvp))
                    left[nleft++] = d;
            }
        }
    }
    if (nleft == LEFT_MOST || told >= LEFT_MOST) /* the game tells of no more either */
        nblots = 0;
}

/* Every object's in-between place, t of the way. */
static void places(const Frame *older, Frame *newer, float t)
{
    size_t i, need = 64, far = 0, seen = 0;
    const GdlOwner *before = NULL;
    const IOwner *seen_before = NULL;
    int view = -1; /* an object of the newer frame */
    static int *link; /* the older frame's next entry for the same object */
    static size_t link_cap;

    places_ok = flats_ok = places_cut = nleft = nblots = 0;
    if (!newer->own.n)
        return;
    while (need < (older->own.n + newer->own.n + older->joint.n + newer->joint.n) * 2 + 4)
        need *= 2;
    if (need > noslots) {
        OSlot *n = (OSlot *)realloc(oslots, need * sizeof(*n));
        if (!n)
            return;
        oslots = n;
        noslots = need;
    }
    memset(oslots, 0, noslots * sizeof(*oslots));
    if (!grow((void **)&place, &place_cap, newer->own.n, sizeof(Place)) ||
        !grow((void **)&joints, &joints_cap, newer->joint.n + 1, sizeof(Joint)) ||
        !grow((void **)&link, &link_cap, older->own.n + 1, sizeof(int)) || !own_draws(0, older) ||
        !own_draws(1, newer))
        return;
    for (i = older->own.n; i-- > 0;) { /* backwards: each chain in the frame's order */
        OSlot *s = oslot(older->own.a[i].o.id, 0);
        link[i] = s->older;
        s->older = (int)i;
    }
    for (i = 0; i < older->joint.n; i++)
        if (!older->joint.a[i].left)
            oslot(older->joint.a[i].id, JOINTS)->older = (int)i;
    for (i = 0; i < newer->joint.n; i++) {
        if (!newer->joint.a[i].left)
            oslot(newer->joint.a[i].id, JOINTS)->newer = (int)i;
        joints[i].state = 0;
    }
    for (i = 0; i < older->own.n && !before; i++) /* the camera is every object's */
        if (!GDL_LOOSE(older->own.a[i].o.model))
            seen_before = &older->own.a[i], before = &seen_before->o;
    for (i = 0; i < newer->own.n; i++) {
        const GdlOwner *b = &newer->own.a[i].o, *a;
        OSlot *s = oslot(b->id, 0);
        const Joint *on;
        double cn[3][4], co[3][4], ch[3][4], wn[3][4], wo[3][4], wh[3][4], k[3][4], inv[3][4], m[3][4], x[3][4];
        int was = s->older, leapt = 0;
        s->newer = (int)i;
        if (was >= 0 && link[was] >= 0)
            s->older = link[was]; /* drawn more than once: in turn */
        a = was >= 0 ? &older->own.a[was].o : NULL;
        place[i].kept = a != NULL;
        if (GDL_LOOSE(b->model)) {
            place[i].ok = a && own_count[0][was] == own_count[1][i] ? 3 : 0;
            place[i].shift = a ? own_first[0][was] - own_first[1][i] : 0;
            if (b->model == GDL_FLAT || place[i].ok)
                continue;
            /* A particle born since: with what gave it off, half way too. */
            aff_load(cn, b->cam);
            aff_load(co, before ? before->cam : b->cam);
            aff_lerp(ch, co, cn, t);
            if (!aff_inv(inv, cn))
                continue;
            on = joint(older, newer, b->parent, cn, t, 0);
            if (on && aff_inv(m, on->is)) {
                aff_mul(x, on->mid, m);
                aff_mul(k, ch, x);
            } else {
                memcpy(k, ch, sizeof(k));
            }
            aff_mul(x, k, inv);
            mat_store(place[i].m, x);
            place[i].ok = 4;
            continue;
        }
        view = (int)i;
        aff_load(cn, b->cam);
        aff_load(wn, b->world);
        aff_mul(k, cn, wn);
        place[i].ok = aff_inv(inv, k);
        if (!place[i].ok)
            continue;
        aff_load(co, a ? a->cam : before ? before->cam : b->cam);
        aff_lerp(ch, co, cn, t);
        on = joint(older, newer, b->parent, cn, t, 0);
        if (a) {
            float dx = b->world[0][3] - a->world[0][3], dy = b->world[1][3] - a->world[1][3];
            float dz = b->world[2][3] - a->world[2][3], d2 = dx * dx + dy * dy + dz * dz;
            leapt = older->own.a[was].moved == 0 && d2 > LEAP * LEAP;
            newer->own.a[i].moved = older->own.a[was].moved > 0 || d2 > 0.0f;
        }
        if (leapt) {
            memcpy(wh, wn, sizeof(wh));
        } else if (a && a->parent == b->parent) {
            aff_load(wo, a->world);
            half_way(wh, on, cn, wo, wn, t);
        } else if (on && aff_inv(m, on->is)) { /* new: with what carries it */
            aff_mul(x, m, wn);
            aff_mul(wh, on->mid, x);
        } else {
            memcpy(wh, wn, sizeof(wh));
        }
        aff_mul(m, ch, wh);
        aff_mul(x, m, inv);
        mat_store(place[i].m, x);
        if (a && a->model != b->model) {
            aff_load(wo, a->world);
            aff_mul(k, co, wo);
            if (!aff_inv(inv, k))
                continue;
            aff_mul(x, m, inv);
            mat_store(place[i].old, x);
            if (pages(older, was, newer, (int)i, (const float(*)[4])place[i].old, (const float(*)[4])place[i].m, t)) {
                place[i].ok = 2;
                place[i].shift = own_first[0][was] - own_first[1][i];
            }
        }
    }
    flats_ok = 1;
    if (view < 0)
        return;
    { /* What nobody owns (a flame, sparks) and nothing in the older frame
         matches: only the camera's half step is known, so it takes that. */
        double cn[3][4], co[3][4], ch[3][4], inv[3][4], x[3][4];
        aff_load(cn, newer->own.a[view].o.cam);
        aff_load(co, before ? before->cam : newer->own.a[view].o.cam);
        aff_lerp(ch, co, cn, t);
        if (aff_inv(inv, cn))
            aff_mul(x, ch, inv);
        else
            memcpy(x, still, sizeof(x));
        mat_store(cam_step, x);
    }
    /* A cut: most of it would come from further than the camera pans. The
     * matching by likeness mustn't have it either: it finds a partner for
     * some pieces and none for the ground next to them. */
    for (i = 0; i < newer->draw.n; i++) {
        const IDraw *b = &newer->draw.a[i];
        float p[3], ax, ay, bx, by;
        if (!b->own || !place[b->own - 1].ok || place[b->own - 1].ok >= 3)
            continue;
        place_point((const float(*)[4])place[b->own - 1].m, b->c, p);
        if (!project(&newer->u.a[b->u], p, &ax, &ay) || !project(&newer->u.a[b->u], b->c, &bx, &by))
            continue;
        seen++;
        far += (bx - ax) * (bx - ax) + (by - ay) * (by - ay) >= 0.2f * 0.2f; /* half the way: 0.4 in all */
    }
    if (far * 2 > seen) {
        places_cut = 1;
        return;
    }
    places_ok = 1;
    if (before)
        leave(older, newer, link, seen_before, &newer->own.a[view], t);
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

/* same_uv of newer draw i and its pair, kept: the checks below each ask it,
 * and reading both frames' vertices again every time is slow on a Switch in
 * the Tower (7,000 draws). Kept with the pair it was asked of, as the checks
 * change pairs; pair_uv_reset forgets the last picture's. */
static int *uv_pair; /* the pair it was asked of, -1 none */
static unsigned char *uv_same;
static size_t uv_pair_cap, uv_same_cap;

static int pair_uv_reset(size_t n)
{
    if (!grow((void **)&uv_pair, &uv_pair_cap, n + 1, sizeof(int)) || !grow((void **)&uv_same, &uv_same_cap, n + 1, 1))
        return 0;
    memset(uv_pair, 0xFF, (n + 1) * sizeof(int));
    return 1;
}

static int pair_uv(const Frame *older, const Frame *newer, size_t i)
{
    if (uv_pair[i] != pair_of[i]) {
        uv_same[i] = (unsigned char)same_uv(older, &older->draw.a[pair_of[i]], newer, &newer->draw.a[i]);
        uv_pair[i] = pair_of[i];
    }
    return uv_same[i];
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
static int flat(const Frame *f, const IDraw *b);

static void with_camera(const IDraw *b, uint8_t *v)
{
    float *p = (float *)(v + b->layout.pos_off);

    place_point((const float(*)[4])cam_step, p, p);
}

static int blend_by_vertex(const Frame *older, const Frame *newer, const IDraw *b, float t, uint8_t *out)
{
    int world = places_ok && !b->own && !flat(newer, b);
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
    if (!n) {
        for (i = 0; world && i < nv; i++)
            with_camera(b, out + (size_t)i * stride);
        return world;
    }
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
        if (!match[i]) {
            if (world)
                with_camera(b, v);
            continue;
        }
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

/* The scene's own move, for scene_check: from the older frame's place x to the
 * newer's, r x + t. */
typedef struct Rigid {
    float r[3][3], t[3];
} Rigid;

static void rigid_apply(const Rigid *m, const float *p, float *o)
{
    int i;

    for (i = 0; i < 3; i++)
        o[i] = m->r[i][0] * p[0] + m->r[i][1] * p[1] + m->r[i][2] * p[2] + m->t[i];
}

/* Whether m carries a to b: within a 200th of b's distance from the eye
 * (the origin), about a pixel of the game's 480 lines. */
static int rigid_fits(const Rigid *m, const float *a, const float *b)
{
    float o[3];

    rigid_apply(m, a, o);
    return dist2(o, b) < 2.5e-5f * (b[0] * b[0] + b[1] * b[1] + b[2] * b[2]) + 1e-6f;
}

/* Where the scene's move had p in the older frame. */
static void rigid_undo(const Rigid *m, const float *p, float *o)
{
    float x = p[0] - m->t[0], y = p[1] - m->t[1], z = p[2] - m->t[2];
    int i;

    for (i = 0; i < 3; i++)
        o[i] = m->r[0][i] * x + m->r[1][i] * y + m->r[2][i] * z;
}

/* Per newer draw: a still piece of the scene, which only the camera's own
 * move carried from its older place, every vertex of it (scene_check): 1
 * from its pair's vertices, 2 from those scene_vertex finds. */
static unsigned char *scene_ok;
static size_t scene_cap;
static Rigid scene_move;

/* Room for this picture's draws in pair_of, scene_ok and scroll_ok, and none
 * marked yet: before the pairing and the checks, which all ask with_scene.
 * pair_check_flat comes before scene_check, and read the last picture's
 * marks, past their end when this one had more draws (a crash on a Switch). */
static int marks_reset(size_t n)
{
    if (!grow((void **)&pair_of, &pair_cap, n + 1, sizeof(int)) ||
        !grow((void **)&scene_ok, &scene_cap, n + 1, 1) || !grow((void **)&scroll_ok, &scroll_cap, n + 1, 1))
        return 0;
    memset(scene_ok, 0, n + 1);
    memset(scroll_ok, 0, n + 1);
    return 1;
}

static int with_scene(const Frame *newer, const IDraw *b)
{
    return scene_ok[b - newer->draw.a];
}

/* The older vertex the scene's move brought to vertex p of draw b, or NULL. */
static const uint8_t *scene_vertex(const Frame *older, const IDraw *b, const uint8_t *p)
{
    const GdlFvfLayout *l = &b->layout;
    const uint8_t *q;
    float o[3];

    rigid_undo(&scene_move, (const float *)(p + l->pos_off), o);
    q = vlookup_at(older, b->mesh, l, p, o);
    return q && rigid_fits(&scene_move, (const float *)(q + l->pos_off), (const float *)(p + l->pos_off)) ? q : NULL;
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

/* Which corner of the older picture on the screen shows what corner i of
 * the newer one does, or -1: it shows something else now. The game lists
 * the corners of one picture in two orders (DrawBlit's two ways): by their
 * numbers alone the panel's frame was folded to a line, and gone, on each
 * new screen (LU #6). */
static int corner_of(const Frame *older, const IDraw *q, const Frame *newer, const IDraw *b, int i)
{
    const GdlFvfLayout *l = &b->layout;
    size_t stride = (size_t)l->stride;
    const uint8_t *uv = newer->v.a + b->voff + l->tex_off[0], *was = older->v.a + q->voff + l->tex_off[0];
    int k;

    if (!l->ntex || memcmp(was + (size_t)i * stride, uv + (size_t)i * stride, 8) == 0)
        return i;
    for (k = 0; k < q->nverts; k++)
        if (memcmp(was + (size_t)k * stride, uv + (size_t)i * stride, 8) == 0)
            return k;
    return -1;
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
    if (!out)
        return own;
    if (flats_ok && b->own && GDL_LOOSE(newer->own.a[b->own - 1].o.model)) {
        const Place *p = &place[b->own - 1];
        if (newer->own.a[b->own - 1].o.model == GDL_PARTICLE && !places_ok)
            return own;
        if (p->ok == 4) { /* it still faces the camera: only its middle moves */
            float c[3];
            place_point((const float(*)[4])p->m, b->c, c);
            memcpy(out, own, b->vbytes);
            for (i = 0; i < b->nverts; i++) {
                float *v = (float *)(out + (size_t)i * stride + l->pos_off);
                v[0] += c[0] - b->c[0], v[1] += c[1] - b->c[1], v[2] += c[2] - b->c[2];
            }
            *how = 1;
            return out;
        }
        const IDraw *q = p->ok ? &older->draw.a[(b - newer->draw.a) + p->shift] : NULL;
        if (!q || q->nverts != b->nverts || memcmp(&q->layout, l, sizeof(*l)) != 0)
            return own;
        int on_screen = newer->own.a[b->own - 1].o.model == GDL_FLAT;
        if (on_screen && q->tex[0] != b->tex[0])
            return own;
        memcpy(out, own, b->vbytes);
        for (i = 0; i < b->nverts; i++) {
            int k = on_screen ? corner_of(older, q, newer, b, i) : i;
            if (k < 0)
                return own;
            lerp_vertex(out + (size_t)i * stride, older->v.a + q->voff + (size_t)k * stride, l, t);
        }
        *how = 1;
        return out;
    }
    if (places_ok && b->own && place[b->own - 1].ok && !l->rhw) {
        const Place *p = &place[b->own - 1];
        const uint8_t *old = p->ok == 2 ? older->v.a + older->draw.a[(b - newer->draw.a) + p->shift].voff : NULL;
        memcpy(out, own, b->vbytes);
        for (i = 0; i < b->nverts; i++) {
            float *v = (float *)(out + (size_t)i * stride + l->pos_off), q[3];
            place_point((const float(*)[4])p->m, v, v);
            if (old) {
                place_point((const float(*)[4])p->old, (const float *)(old + (size_t)i * stride + l->pos_off), q);
                v[0] = q[0] + (v[0] - q[0]) * t, v[1] = q[1] + (v[1] - q[1]) * t, v[2] = q[2] + (v[2] - q[2]) * t;
            }
        }
        *how = 1;
        return out;
    }
    if (places_cut && !l->rhw && !flat(newer, b))
        return own;
    if (with_scene(newer, b)) {
        memcpy(out, own, b->vbytes);
        for (i = 0; i < b->nverts; i++) {
            uint8_t *v = out + (size_t)i * stride;
            const uint8_t *q = scene_ok[b - newer->draw.a] == 1
                                   ? older->v.a + older->draw.a[a].voff + (size_t)i * stride
                                   : scene_vertex(older, b, v);
            if (q)
                lerp_vertex(v, q, l, t);
        }
        *how = 1;
        return out;
    }
    if (a == -2) /* pair_check_flat */
        return own;
    if (a >= 0 && close_enough(newer, &older->draw.a[a], b) && same_uv(older, &older->draw.a[a], newer, b)) {
        memcpy(out, own, b->vbytes);
        for (i = 0; i < b->nverts; i++)
            lerp_vertex(out + (size_t)i * stride, older->v.a + older->draw.a[a].voff + (size_t)i * stride, l, t);
        *how = 1;
        return out;
    }
    if (a >= 0 && scroll_ok[b - newer->draw.a]) {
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

    if (with_scene(newer, b)) {
        float o[3];
        rigid_undo(&scene_move, b->c, o);
        if (!project(u, o, &ax, &ay) || !project(u, b->c, &bx, &by))
            return 0;
        *dx = bx - ax, *dy = by - ay;
        return 1;
    }
    if (pair_of[i] >= 0) {
        const IDraw *a = &older->draw.a[pair_of[i]];
        if (close_enough(newer, a, b) && pair_uv(older, newer, i)) {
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
        if (b->known || !flat(newer, b) || !motion(older, newer, i, &dx, &dy) ||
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
                if (r->tex[0] != b->tex[0] || r->key != b->key || r->layout.rhw != b->layout.rhw || r->known || !flat(newer, r))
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

/* An orthonormal frame on three points, as rows; 0 when they are too near
 * a line, or each other, to turn anything by. */
static int point_frame(const float *a, const float *b, const float *c, float f[3][3])
{
    float n;
    int i;

    for (i = 0; i < 3; i++)
        f[0][i] = b[i] - a[i], f[1][i] = c[i] - a[i];
    n = sqrtf(f[0][0] * f[0][0] + f[0][1] * f[0][1] + f[0][2] * f[0][2]);
    if (n < 1.0f)
        return 0;
    for (i = 0; i < 3; i++)
        f[0][i] /= n;
    n = f[1][0] * f[0][0] + f[1][1] * f[0][1] + f[1][2] * f[0][2];
    for (i = 0; i < 3; i++)
        f[1][i] -= n * f[0][i];
    n = sqrtf(f[1][0] * f[1][0] + f[1][1] * f[1][1] + f[1][2] * f[1][2]);
    if (n < 1.0f)
        return 0;
    for (i = 0; i < 3; i++)
        f[1][i] /= n;
    f[2][0] = f[0][1] * f[1][2] - f[0][2] * f[1][1];
    f[2][1] = f[0][2] * f[1][0] - f[0][0] * f[1][2];
    f[2][2] = f[0][0] * f[1][1] - f[0][1] * f[1][0];
    return 1;
}

/* The game transforms its vertices itself, so a camera move carries every
 * still piece of the level by one turn and shift. On the screen that is no
 * one move: as the camera zooms in, the pieces at the edges move out, each
 * its own way, and pair_check_whole took them for wrong pairs. They were
 * drawn where the newer frame has them, beside neighbours blended half
 * way: black gaps in A1's floor and walls every other picture (LU #6, an
 * AYN Odin 2). The turn and shift that carries the most whole pairs'
 * centres is the camera's (three pairs give one; SCENE_TRIES threes, the
 * same ones every time), if it carries SCENE_MIN of them and a quarter. A
 * draw is with the scene when the move carries every vertex of it from one
 * the older frame had, its pair's or the same texture coordinates' there,
 * and it then blends with those, so pieces that meet still meet.
 * A camera that jumps (most of the scene further than close_enough) is a
 * cut, and nothing blends by it. Looked for only when a pair moves far
 * enough for the checks to drop it. GDL_INTERP_SCENE=0 turns it off, to
 * see the difference. */
#define SCENE_TRIES 64
#define SCENE_MIN 12

typedef struct Centres { /* a whole pair's, older and newer */
    float a[3], b[3];
} Centres;

static void scene_check(const Frame *older, const Frame *newer)
{
    static int *pick, *order;
    static Centres *cen;
    static size_t pick_cap, order_cap, cen_cap;
    size_t i, n = newer->draw.n;
    int m = 0, far_ = 0, best = 0, k, j, v;
    static int on = -1;
    uint32_t seed = 1;
    Rigid s, top;

    if (on < 0)
        on = !getenv("GDL_INTERP_SCENE") || atoi(getenv("GDL_INTERP_SCENE")) != 0;

    if (!on || !vguard() || !grow((void **)&pick, &pick_cap, n + 1, sizeof(int)))
        return;
    for (i = 0; i < n; i++) {
        const IDraw *b = &newer->draw.a[i], *a;
        const GdlUniforms *u = &newer->u.a[b->u];
        float ax, ay, bx, by;
        if (pair_of[i] < 0 || b->nverts <= 0 || flat(newer, b))
            continue;
        a = &older->draw.a[pair_of[i]];
        if (!pair_uv(older, newer, i))
            continue;
        pick[m++] = (int)i;
        if (!project(u, a->c, &ax, &ay) || !project(u, b->c, &bx, &by) ||
            (ax - bx) * (ax - bx) + (ay - by) * (ay - by) >= VMATCH * VMATCH)
            far_ = 1;
    }
    if (!far_ || m < SCENE_MIN || !grow((void **)&order, &order_cap, (size_t)m, sizeof(int)) ||
        !grow((void **)&cen, &cen_cap, (size_t)m, sizeof(*cen)))
        return;
    for (j = 0; j < m; j++) {
        const float *a = older->draw.a[pair_of[pick[j]]].c, *b = newer->draw.a[pick[j]].c;
        memcpy(cen[j].a, a, sizeof cen[j].a);
        memcpy(cen[j].b, b, sizeof cen[j].b);
        order[j] = j;
    }
    for (k = 0; k < SCENE_TRIES; k++) {
        const float *a[3], *b[3];
        float fa[3][3], fb[3][3];
        int x, y, z, miss = 0;
        for (j = 0; j < 3; j++) {
            const Centres *d;
            seed = seed * 1664525u + 1013904223u;
            d = &cen[(seed >> 8) % (uint32_t)m];
            a[j] = d->a;
            b[j] = d->b;
        }
        if (!point_frame(a[0], a[1], a[2], fa) || !point_frame(b[0], b[1], b[2], fb))
            continue;
        for (x = 0; x < 3; x++)
            for (y = 0; y < 3; y++)
                for (s.r[x][y] = 0.0f, z = 0; z < 3; z++)
                    s.r[x][y] += fb[z][x] * fa[z][y];
        for (x = 0; x < 3; x++)
            s.t[x] = b[0][x] - (s.r[x][0] * a[0][0] + s.r[x][1] * a[0][1] + s.r[x][2] * a[0][2]);
        if (!rigid_fits(&s, a[1], b[1]) || !rigid_fits(&s, a[2], b[2]))
            continue;
        /* Counted only as far as it can still carry more than the best: the
         * pieces the last tries missed come first, and most tries find the
         * same move again and miss the same ones. */
        for (j = 0; j < m && miss < m - best; j++) {
            int d = order[j];
            if (!rigid_fits(&s, cen[d].a, cen[d].b))
                order[j] = order[miss], order[miss++] = d;
        }
        if (m - miss > best)
            best = m - miss, top = s;
    }
    if (debug >= 4)
        fprintf(stderr, "gdl: interp scene: %d of %d whole pairs move with the camera\n", best, m);
    if (best < SCENE_MIN || best * 4 < m)
        return;
    for (j = 0, k = 0; j < m; j++) {
        const IDraw *a = &older->draw.a[pair_of[pick[j]]], *b = &newer->draw.a[pick[j]];
        if (rigid_fits(&top, a->c, b->c))
            k += close_enough(newer, a, b);
    }
    if (k * 2 < best)
        return;
    scene_move = top;
    for (i = 0; i < n; i++) {
        const IDraw *b = &newer->draw.a[i], *a = pair_of[i] >= 0 ? &older->draw.a[pair_of[i]] : NULL;
        const GdlFvfLayout *l = &b->layout;
        size_t stride = (size_t)l->stride;
        if (b->known || b->nverts <= 0 || flat(newer, b))
            continue;
        /* Its pair's vertices, whatever its texture does (it may scroll). */
        if (a && a->nverts == b->nverts && a->layout.stride == l->stride && a->layout.pos_off == l->pos_off) {
            for (v = 0; v < b->nverts; v++)
                if (!rigid_fits(&top, (const float *)(older->v.a + a->voff + (size_t)v * stride + l->pos_off),
                                (const float *)(newer->v.a + b->voff + (size_t)v * stride + l->pos_off)))
                    break;
            scene_ok[i] = v == b->nverts;
        }
        if (scene_ok[i] || !l->ntex || !vtable_ok)
            continue;
        /* Paired with another piece like it, or with none: its vertices
         * where the scene's move had them. */
        for (v = 0; v < b->nverts; v++)
            if (!scene_vertex(older, b, newer->v.a + b->voff + (size_t)v * stride))
                break;
        scene_ok[i] = v == b->nverts ? 2 : 0;
    }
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
 * A piece the camera's own move carries there (scene_check) stays as it
 * is: a zoom moves the pieces at the edges off the median, each its own
 * way. With blend_by_vertex's checks, GDL_INTERP_VGUARD=0 turns it off. */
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
        if (close_enough(newer, a, b) && pair_uv(older, newer, i) && motion(older, newer, i, &dx, &dy))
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
        if (with_scene(newer, b) || !close_enough(newer, a, b) || !pair_uv(older, newer, i) || !motion(older, newer, i, &dx, &dy) ||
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
                if (r->tex[0] != b->tex[0] || r->key != b->key || r->known || flat(newer, r))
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

/* Whole pairs that turned too far. Half way between two places each vertex
 * is on the straight line between them, which is close to the arc for a
 * small turn; but a piece turned half round passes through its own middle.
 * The light over the Tower's portals is a cylinder that spins, and where
 * its animation starts again it turns about 145 degrees in a frame: the
 * picture between had it squeezed to a third of its width (LU #6). A piece
 * whose edges across the strip (a vertex to the next but one: along a
 * cylinder's rim, where the edges up its side don't change) would shrink
 * under TURN of their length in both frames, a turn past 90 degrees, is
 * drawn as the newer frame has it. GDL_INTERP_TURN=0 turns it off. */
#define TURN 0.7071f

/* How long the edges across the strip are half way between older draw a and
 * newer draw b, next to the shorter of the two frames'; 1 as soon as none
 * can come under `least` (no square roots: most pieces hardly turn). */
static float turn_shrink(const Frame *older, const IDraw *a, const Frame *newer, const IDraw *b, float least)
{
    size_t stride = (size_t)b->layout.stride;
    const uint8_t *pa = older->v.a + a->voff + b->layout.pos_off, *pb = newer->v.a + b->voff + b->layout.pos_off;
    float la = 0.0f, lb = 0.0f, lm = 0.0f, least2 = least * least;
    int pass, v, c;

    for (pass = 0; pass < 2; pass++) {
        for (v = 2; v < b->nverts; v++) {
            const float *a0 = (const float *)(pa + (size_t)(v - 2) * stride), *a1 = (const float *)(pa + (size_t)v * stride);
            const float *b0 = (const float *)(pb + (size_t)(v - 2) * stride), *b1 = (const float *)(pb + (size_t)v * stride);
            float ea = 0.0f, eb = 0.0f, em = 0.0f;
            for (c = 0; c < 3; c++) {
                float x = a1[c] - a0[c], y = b1[c] - b0[c], m = 0.5f * (x + y);
                ea += x * x, eb += y * y, em += m * m;
            }
            if (!pass) {
                if (em < least2 * ea)
                    break;
            } else {
                la += sqrtf(ea), lb += sqrtf(eb), lm += sqrtf(em);
            }
        }
        if (!pass && v >= b->nverts)
            return 1.0f;
    }
    la = SDL_min(la, lb);
    return la > 0.0f ? lm / la : 1.0f;
}

/* Pieces that spin where they are: the Tower's portal swirl (four slices,
 * drawn one after the other) and the light over it (one cylinder). Nothing
 * hides their shrinking, as a swung sword's own travel does, and their
 * animations skip ahead: the swirl turns 18 degrees in most frames, 36 or
 * 54 in some, the light 46. At 54 the swirl shrank by a ninth, and one of
 * its slices, moved past VMATCH, was drawn as the newer frame has it with
 * the other three blended: a gap in the disc (LU #6). So a run of draws
 * alike that turns about its own middle is drawn whole as the newer frame
 * has it when half way it would shrink under SPIN (a turn past 40 degrees,
 * a sixteenth), or when any one of the run isn't blended. */
#define SPIN 0.94f
#define SPIN_EACH 5   /* vertices in each draw, and in the run: fewer is */
#define SPIN_VERTS 12 /* a scrap of a character's strips */
#define SPIN_STILL 0.997f /* a turn under 9 degrees: not spinning */

/* Whether the run of draws i..end-1, paired as in `was`, turns about its
 * own middle; its worst shrink in *shrink. */
static int spins(const Frame *older, const Frame *newer, const int *was, size_t i, size_t end, float *shrink)
{
    float ca[3] = {0, 0, 0}, cb[3] = {0, 0, 0}, r2 = 0.0f, lo = 2.0f, hi = 0.0f;
    size_t k;
    int n = 0, v, c;

    for (k = i; k < end; k++) {
        const IDraw *b = &newer->draw.a[k], *a;
        float m;
        if (was[k] < 0)
            continue;
        a = &older->draw.a[was[k]];
        if (a->nverts != b->nverts || !same_uv(older, a, newer, b))
            continue;
        m = turn_shrink(older, a, newer, b, 2.0f);
        lo = SDL_min(lo, m), hi = SDL_max(hi, m);
        for (v = 0; v < b->nverts; v++) {
            const float *p = (const float *)(older->v.a + a->voff + (size_t)v * b->layout.stride + b->layout.pos_off);
            const float *q = (const float *)(newer->v.a + b->voff + (size_t)v * b->layout.stride + b->layout.pos_off);
            for (c = 0; c < 3; c++)
                ca[c] += p[c], cb[c] += q[c];
        }
        n += b->nverts;
    }
    if (n < SPIN_VERTS || lo >= SPIN_STILL || hi - lo > 0.05f)
        return 0;
    for (c = 0; c < 3; c++)
        ca[c] /= (float)n, cb[c] /= (float)n;
    for (k = i; k < end; k++)
        for (v = 0; v < newer->draw.a[k].nverts; v++)
            r2 += dist2((const float *)(newer->v.a + newer->draw.a[k].voff +
                                        (size_t)v * newer->draw.a[k].layout.stride + newer->draw.a[k].layout.pos_off), cb);
    *shrink = lo;
    /* Its middle moved under half its size (the light rises as it turns; a
     * sword swung 40 degrees about its hilt moves by more than its size). */
    return dist2(ca, cb) < r2 / (float)n * 0.25f;
}

/* The slices of a disc. The Tower's portal swirl is four slices drawn one
 * after the other, alike but for their texture coordinates. When it turned
 * further than usual in a frame, a slice was nearer to the older place of
 * the next one round and pair_nearest gave it that: no longer blended as a
 * whole with the others, it left a dark wedge for a picture (LU #6). So the
 * draws of such a run take the older ones with their own texture
 * coordinates, but only all together: each has exactly one, no two the
 * same one, and so paired the run turns about its own middle. (A scrolled
 * texture gives a piece its neighbour's coordinates: the Tower's sky, where
 * one piece taking the next one's place left a black seam.)
 * GDL_INTERP_SLICES=0 turns it off, to compare. */
#define SLICES 8 /* the most in a disc */

static void pair_slices(const Frame *older, const Frame *newer)
{
    static int on = -1;
    static int *was;
    static size_t was_cap;
    size_t i, k, end;

    if (on < 0)
        on = !getenv("GDL_INTERP_SLICES") || atoi(getenv("GDL_INTERP_SLICES")) != 0;
    if (!on || !grow((void **)&was, &was_cap, newer->draw.n + 1, sizeof(int)))
        return;
    for (i = 0; i < newer->draw.n; i = end) {
        const IDraw *b = &newer->draw.a[i];
        int right = 1, c, n, j;
        float shrink;
        for (end = i + 1; end < newer->draw.n && b->sig && newer->draw.a[end].sig == b->sig && newer->draw.a[end].known == b->known; end++)
            ;
        if (end - i < 2 || end - i > SLICES || b->known || b->nverts < SPIN_EACH || !b->layout.ntex || flat(newer, b))
            continue;
        for (k = i; k < end && right; k++)
            right = pair_of[k] >= 0 && older->draw.a[pair_of[k]].nverts == newer->draw.a[k].nverts &&
                    same_uv(older, &older->draw.a[pair_of[k]], newer, &newer->draw.a[k]);
        if (right)
            continue; /* as they are */
        for (k = i; k < end; k++) {
            was[k] = -1;
            for (c = bucket_find(b->sig)->head[0], n = 0; c >= 0 && n < NEAREST_SCAN; c = older->draw.a[c].next, n++) {
                if (older->draw.a[c].nverts != newer->draw.a[k].nverts ||
                    !same_uv(older, &older->draw.a[c], newer, &newer->draw.a[k]))
                    continue;
                if (was[k] >= 0)
                    break; /* two */
                was[k] = c;
            }
            if (was[k] < 0 || (c >= 0 && n < NEAREST_SCAN))
                break;
            for (j = (int)i; j < (int)k && was[j] != was[k]; j++)
                ;
            if (j < (int)k)
                break;
        }
        if (k < end || !spins(older, newer, was, i, end, &shrink))
            continue;
        for (k = i; k < end; k++)
            pair_of[k] = was[k];
    }
}

static void pair_check_turn(const Frame *older, const Frame *newer, const int *was)
{
    static int on = -1;
    size_t i, k, end;

    if (on < 0)
        on = !getenv("GDL_INTERP_TURN") || atoi(getenv("GDL_INTERP_TURN")) != 0;
    if (!on)
        return;
    for (i = 0; i < newer->draw.n; i = end) {
        const IDraw *b = &newer->draw.a[i];
        int blended = 0, left = 0, scene = 0, verts = 0;
        float worst = 1.0f, shrink;
        /* The run: draws alike, one after the other. */
        for (end = i + 1; end < newer->draw.n && b->sig && newer->draw.a[end].sig == b->sig && newer->draw.a[end].known == b->known; end++)
            ;
        if (b->known || b->nverts < 3 || flat(newer, b))
            continue;
        for (k = i; k < end; k++) {
            const IDraw *d = &newer->draw.a[k], *a;
            float m;
            if (with_scene(newer, d)) { /* the camera's move, no spin; needs its pair */
                scene++;
                continue;
            }
            verts += d->nverts;
            if (pair_of[k] < 0 || !close_enough(newer, a = &older->draw.a[pair_of[k]], d) || !pair_uv(older, newer, k)) {
                left++;
                continue;
            }
            m = turn_shrink(older, a, newer, d, SPIN);
            if (m < TURN) {
                if (debug >= 4)
                    fprintf(stderr, "gdl: interp turn %u: %d vertices, %.2f of its size between: drawn as the newer "
                            "frame has it\n", (unsigned)k, d->nverts, m);
                pair_of[k] = -2;
                left++;
                continue;
            }
            worst = SDL_min(worst, m);
            blended++;
        }
        if (!blended || scene || b->nverts < SPIN_EACH || verts < SPIN_VERTS || (worst >= SPIN && !left) || !spins(older, newer, was, i, end, &shrink))
            continue;
        if (debug >= 4)
            fprintf(stderr, "gdl: interp spin %u: %u draws, %d vertices, %.2f of its size between, %d not blended: "
                    "drawn as the newer frame has it\n", (unsigned)i, (unsigned)(end - i), verts, shrink, left);
        for (k = i; k < end; k++)
            pair_of[k] = -2;
    }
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

    if (b->known || with_scene(newer, b))
        return 1;
    if (pair_of[i] < 0 || b->layout.rhw || flat(newer, b))
        return 0;
    a = &older->draw.a[pair_of[i]];
    if (close_enough(newer, a, b) && pair_uv(older, newer, i))
        return 1;
    return scrolled_pair(older, a, newer, b) ? 2 : 0;
}

static void scroll_check(const Frame *older, const Frame *newer)
{
    static unsigned char *kind, *bad;
    static size_t kind_cap, bad_cap;
    size_t i, j, n = newer->draw.n, nw = 0, total = 0;
    int any = 0;

    if (!vguard() || !grow((void **)&weld_set, &weld_set_cap, n + 1, sizeof(int)) ||
        !grow((void **)&kind, &kind_cap, n + 1, 1) || !grow((void **)&bad, &bad_cap, n + 1, 1))
        return;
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

static int *pair_was; /* pair_of before the checks that leave pairs out */
static size_t pair_was_cap;
static unsigned dbg_unblended;

/* The draws whose place in between is known by whose they are (after
 * places): vertices_between asks no pair for them, so the pairing, the
 * vertex table and the checks leave them out. In the Tower that is nearly
 * all of 7,000 draws, and pairing them by likeness took a Switch 30 ms.
 * Returns how many of the newer frame's are of something the older one had. */
static size_t know(Frame *older, Frame *newer)
{
    int world = places_ok || places_cut;
    size_t i, n = 0;

    for (i = 0; i < older->draw.n; i++) {
        IDraw *a = &older->draw.a[i];
        a->known = flats_ok && a->own && (GDL_LOOSE(older->own.a[a->own - 1].o.model) || (world && !a->layout.rhw));
    }
    for (i = 0; i < newer->draw.n; i++) {
        IDraw *b = &newer->draw.a[i];
        const Place *p = b->own ? &place[b->own - 1] : NULL;
        b->known = flats_ok && p && (GDL_LOOSE(newer->own.a[b->own - 1].o.model) ||
                                     (!b->layout.rhw && (places_ok ? p->ok : places_cut && !flat(newer, b))));
        n += b->known && p->kept;
    }
    return n;
}

/* Draws the older frame's draw a once more, put there by at and seen with
 * mvp, if it belongs in the viewport vp. */
static void draw_again(const Frame *older, const IDraw *a, const float at[3][4], const float *mvp,
                       const D3DVIEWPORT8 *vp)
{
    static uint8_t *buf;
    static size_t cap;
    GdlTexture *tex[GDL_MAX_STAGES];
    GdlPalette *pal[GDL_MAX_STAGES];
    DWORD rs[D3DRS_MAX];
    GdlUniforms u = older->u.a[a->u];
    GdlStateView sv;
    GdlDraw d;
    int i;

    if (memcmp(&older->vp.a[a->vp], vp, sizeof(*vp)) != 0 || !grow((void **)&buf, &cap, a->vbytes, 1))
        return;
    memcpy(buf, older->v.a + a->voff, a->vbytes);
    for (i = 0; i < a->nverts; i++) {
        float *p = (float *)(buf + (size_t)i * (size_t)a->layout.stride + a->layout.pos_off);
        place_point(at, p, p);
    }
    memcpy(u.mvp, mvp, sizeof(u.mvp));
    memcpy(rs, older->rs.a + a->rs, sizeof(rs));
    rs[D3DRS_CULLMODE] = a->cull;
    memcpy(tex, a->tex, sizeof(tex));
    memcpy(pal, a->pal, sizeof(pal));
    sv.rs = rs;
    sv.ts = older->ts.a + a->ts;
    sv.tex = tex;
    sv.pal = pal;
    sv.vp = vp;
    memset(&d, 0, sizeof(d));
    d.key = &older->key.a[a->key];
    d.layout = &a->layout;
    d.u = &u;
    d.vertices = buf;
    d.vertex_bytes = a->vbytes;
    d.gl_mode = a->gl_mode;
    if (a->nidx) {
        d.indices = older->idx.a + a->ioff;
        d.nindices = a->nidx;
    } else {
        d.count = a->count;
    }
    gdl_glb_draw_in(&d, &sv);
    stats.draws++;
    stats.left++;
}

/* Draws what the view left behind that belongs in the viewport vp. */
static void draw_left(const Frame *older, const Frame *newer, const D3DVIEWPORT8 *vp)
{
    int k;

    for (k = 0; k < nleft; k++)
        draw_again(older, &older->draw.a[left[k]], (const float(*)[4])left_at, newer->u.a[left_u].mvp, vp);
}

/* Whether b is a solid piece of the world. */
static int solid(const Frame *f, const IDraw *b)
{
    const GdlOwner *o = b->own ? &f->own.a[b->own - 1].o : NULL;

    return o && !GDL_LOOSE(o->model) && !o->through && !b->layout.rhw && covers(f->rs.a + b->rs);
}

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
    uint64_t left_before;
    int s, helper, left_now = 0; /* 1: the world's solid pieces are being drawn */
    int next_blot = 0;

    if (!newer->draw.n || older->bad || newer->bad)
        return 0;
    gdl_glb_counts(&gl_at[0], &gl_at[1], &gl_at[2]);
    if (!marks_reset(newer->draw.n) || !pair_uv_reset(newer->draw.n))
        return 0;
    {
        uint64_t t0 = SDL_GetPerformanceCounter();
        places(older, newer, t);
        paired = know(older, newer);
        stats.t_pair += SDL_GetPerformanceCounter() - t0;
    }
    helper = helper_on();
    if (helper) {
        H.older = older;
        H.newer = newer;
        helper_run(1); /* the vertex table, while this thread pairs */
    }
    {
        uint64_t t0 = SDL_GetPerformanceCounter();
        paired += pair_frames(older, newer);
        pair_nearest(older, newer);
        paired += pair_rest(older, newer);
        pair_slices(older, newer);
        stats.t_pair += SDL_GetPerformanceCounter() - t0;
    }
    if (debug < 0) {
        debug = getenv("GDL_INTERP_DEBUG") ? atoi(getenv("GDL_INTERP_DEBUG")) : 0;
        if (debug)
            atexit(gdl_interp_report);
    }
    dbg_unblended = 0;
    left_before = stats.left;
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
        scene_check(older, newer);
        if (!grow((void **)&pair_was, &pair_was_cap, newer->draw.n + 1, sizeof(int)))
            return 0;
        memcpy(pair_was, pair_of, newer->draw.n * sizeof(int));
        pair_check_whole(older, newer);
        pair_check_turn(older, newer, pair_was);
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
        if (nleft) { /* with the solid pieces, before anything see-through */
            int now = c->type == CMD_DRAW && want == vp && solid(newer, &newer->draw.a[c->i]);
            if (left_now && !now) {
                draw_left(older, newer, &st_vp);
                nleft = 0;
                prev = NULL;
            }
            left_now = c->type == CMD_DRAW && solid(newer, &newer->draw.a[c->i]);
        }
        if (want != vp) {
            vp = want;
            st_vp = newer->vp.a[vp];
            gdl_glb_viewport(&st_vp);
        }
        for (; c->type == CMD_DRAW && next_blot < nblots && blot[next_blot].before <= c->i; next_blot++) {
            const IDraw *b = &older->draw.a[blot[next_blot].draw];
            draw_again(older, b, (const float(*)[4])blot[next_blot].at, older->u.a[b->u].mvp, &st_vp);
            prev = NULL;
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
        fprintf(stderr, "gdl: interp: %u draws, %u paired, %u not blended, %u of what the view left behind\n",
                (unsigned)newer->draw.n, (unsigned)paired, dbg_unblended, (unsigned)(stats.left - left_before));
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

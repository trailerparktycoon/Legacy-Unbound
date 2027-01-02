/* interp: the 60 fps setting's in-between pictures (d3d_interp.c), no GL.
 *
 * Two small frames of draws are recorded as the device records them, and
 * what the picture between them draws is read where GL would get it. What
 * is checked is what a player sees: what moved is half way, and nothing is
 * stretched, smeared or missing. Everything runs twice, the second time
 * with the helper thread that blends beside the render thread: the same
 * pictures (docs/frame-pacing.md, docs/render-thread.md). */
#include "d3d_internal.h"
#include "gdl_platform.h"
#include "gdl_rt.h"

#include <SDL.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "../d3d_interp.c"

static int failures;
static const char *doing;

#define SEEN(cond)                                                                                     \
    do {                                                                                               \
        if (!(cond)) {                                                                                 \
            fprintf(stderr, "%s:%d: %s: not so: %s\n", __FILE__, __LINE__, doing, #cond);              \
            failures++;                                                                                \
        }                                                                                              \
    } while (0)

/* ---- What is drawn ---- */

typedef struct Vert {
    float pos[4]; /* the fourth only when pretransformed */
    float normal[3];
    uint32_t colour;
    float uv[2];
} Vert;

/* How a piece gets to the screen: the world's perspective, a menu's flat
 * projection of 640x480, or in pixels already. */
enum { WORLD, MENU, PIXELS };

typedef struct Piece {
    GdlTexture *tex;
    int kind;
    float x, y, z;    /* its corner; in the world 1 is a tenth of half the screen at z 10 */
    float size;       /* from one of its vertices to the next */
    int first, n;     /* which of its model's vertices it is drawn with */
    float turn;       /* its normals' x */
    float scroll;     /* how far its texture is scrolled */
    uint32_t colour;
    GdlTexture *glow; /* a second stage's texture, under a light */
    float arc, at;    /* a slice of a disc about x, y: how wide and from where, in degrees */
} Piece;

#define MAX_VERTS 16
#define MAX_SHOWN 32

typedef struct Shown {
    GdlTexture *tex, *glow;
    int kind, n;
    Vert v[MAX_VERTS];
    DWORD cull, ref;
    int nindices;
    uint32_t last_index;
    DWORD vp_x;
} Shown;

static Shown shown[MAX_SHOWN];
static int nshown, ndrawn; /* kept, and all */
static char ops[128]; /* the GL side's calls: Target (t: back), viewport, clear, draw, flush */
static int nops;
static DWORD cleared;

GdlConfig gdl_config;
uint64_t gdl_swap_ticks[4];
static int no_target, on_render_thread;

static void op(char c)
{
    if (nops < (int)sizeof(ops) - 1)
        ops[nops++] = c;
}

int gdl_glb_available(void)
{
    return 1;
}

int gdl_glb_set_target(int interp)
{
    op(interp ? 'T' : 't');
    return no_target ? -1 : 0;
}

void gdl_glb_counts(uint64_t *game, uint64_t *gl, uint64_t *ticks)
{
    *game = *gl = *ticks = 0;
}

void gdl_glb_viewport(const D3DVIEWPORT8 *vp)
{
    (void)vp;
    op('v');
}

void gdl_glb_clear_in(const D3DVIEWPORT8 *vp, DWORD count, const D3DRECT *rects, DWORD flags, D3DCOLOR color,
                      float z, DWORD stencil)
{
    (void)vp;
    (void)z;
    (void)stencil;
    SEEN(flags == D3DCLEAR_TARGET);
    SEEN((count == 0) == (rects == NULL));
    cleared = color;
    op('c');
}

void gdl_glb_draw_in(const GdlDraw *d, const GdlStateView *sv)
{
    Shown *s = &shown[nshown < MAX_SHOWN ? nshown++ : MAX_SHOWN - 1];
    const float *m = d->u->mvp;

    ndrawn++;
    memset(s, 0, sizeof(*s));
    s->tex = sv->tex[0];
    s->glow = sv->tex[1];
    s->kind = d->layout->rhw ? PIXELS : m[11] == 0.0f ? MENU : WORLD;
    s->n = (int)(d->vertex_bytes / sizeof(Vert));
    memcpy(s->v, d->vertices, (size_t)(s->n < MAX_VERTS ? s->n : MAX_VERTS) * sizeof(Vert));
    s->cull = sv->rs[D3DRS_CULLMODE];
    s->ref = sv->rs[D3DRS_ALPHAREF];
    s->nindices = d->nindices;
    s->last_index = d->nindices ? d->indices[d->nindices - 1] : 0;
    s->vp_x = sv->vp->X;
    op('d');
}

void gdl_glb_flush(void)
{
    op('f');
}

int gdl_rt_here(void)
{
    return on_render_thread;
}

uint64_t gdl_clock_frame(void)
{
    return 0;
}

uint64_t gdl_tick_spin_take(void)
{
    return 0;
}

/* ---- The game's two frames ---- */

enum { STONE, GRASS, SKY, GRUNT, FONT, GLOW, SPARE, NTEX };
static GdlTexture tex[NTEX];
static uint8_t bits[NTEX][64];
static DWORD cull, alpha_ref, zwrite = 1, adds; /* the state the next draws are made in */
static int no_z;           /* ... without a depth test */
static float lens = 1.0f;  /* ... with the world this much as wide */
static int see_through; /* the next owned draws are among the see-through things */
static D3DVIEWPORT8 view;
static int other_order; /* a picture's corners listed down its sides, not across */

static void fresh(const char *what)
{
    doing = what;
    gdl_interp_reset();
    memset(tex, 0, sizeof(tex));
    for (int i = 0; i < NTEX; i++) {
        memset(bits[i], i + 1, sizeof(bits[i]));
        tex[i].width = tex[i].height = 8;
        tex[i].fmt = 6;
        tex[i].levels = 1;
        tex[i].mem = bits[i];
        tex[i].level_size[0] = sizeof(bits[i]);
    }
    memset(&view, 0, sizeof(view));
    view.Width = 640;
    view.Height = 480;
    cull = alpha_ref = 0;
    no_target = 0;
}

/* Two vertices a row, the rows unevenly apart: a strip that starts at
 * another row has another shape. */
static Vert vertex(const Piece *p, int i)
{
    int k = p->first + i, row = k >> 1;
    Vert v;

    memset(&v, 0, sizeof(v));
    v.pos[0] = p->x + p->size * (float)(k & 1);
    v.pos[1] = p->y + p->size * ((float)row + 0.1f * (float)(row * 3 % 5));
    if (p->arc > 0.0f) { /* round the rim, every other vertex the middle */
        float d = (p->at + p->arc * (float)k / (float)(p->n - 1)) * 0.01745329f;
        v.pos[0] = p->x + (k & 1 ? 0.0f : p->size * cosf(d));
        v.pos[1] = p->y + (k & 1 ? 0.0f : p->size * sinf(d));
    }
    v.pos[2] = p->z;
    v.pos[3] = p->kind == PIXELS ? 1.0f : 0.0f;
    v.normal[0] = p->turn;
    v.normal[2] = 1.0f;
    v.colour = p->colour;
    v.uv[0] = 0.5f * (float)(k & 1) + p->scroll;
    v.uv[1] = 0.125f * (float)row;
    return v;
}

/* A place: x' = turned by deg about z, then moved. */
typedef struct Spot {
    float m[3][4];
} Spot;

static Spot spot(float deg, float x, float y, float z)
{
    float c = cosf(deg * 0.01745329f), n = sinf(deg * 0.01745329f);
    Spot s = {{{c, -n, 0.0f, x}, {n, c, 0.0f, y}, {0.0f, 0.0f, 1.0f, z}}};
    return s;
}

static Spot on(Spot a, Spot b)
{
    Spot r;

    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 4; j++)
            r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j] +
                        (j == 3 ? a.m[i][3] : 0.0f);
    return r;
}

/* Whose the next draw is, and where (gdl_draw_owner); and the joints told. */
static const GdlOwner *whose;
static GdlJoint told[BLOTS_MOST + 64];
static int ntold;
static int brought; /* draws of the older frame's in the last picture (left_behind) */
static Spot camera;

static void put(Vert *v, const Spot *s)
{
    float x = v->pos[0], y = v->pos[1], z = v->pos[2];

    for (int i = 0; i < 3; i++)
        v->pos[i] = s->m[i][0] * x + s->m[i][1] * y + s->m[i][2] * z + s->m[i][3];
}

/* A draw as the device hands it over. */
static void draw(Piece p)
{
    static const uint32_t strip[] = {0, 1, 2, 3, 3};
    GdlShaderKey key;
    GdlFvfLayout l;
    GdlUniforms u;
    GdlStateView sv;
    GdlDraw d;
    DWORD rs[D3DRS_MAX], ts[GDL_MAX_STAGES * D3DTSS_MAX];
    GdlTexture *t[GDL_MAX_STAGES];
    GdlPalette *pal[GDL_MAX_STAGES];
    Vert v[MAX_VERTS];
    /* In the state of the draw before, as draw_common finds it. */
    static Piece last;
    static DWORD last_ref;
    static DWORD last_z, last_adds;
    static int last_no_z;
    static float last_lens;
    int same = frames[cur].draw.n && last.tex == p.tex && last.glow == p.glow && last.kind == p.kind &&
               last_ref == alpha_ref && last_z == zwrite && last_adds == adds && last_no_z == no_z && last_lens == lens;

    last = p;
    last_ref = alpha_ref;
    last_z = zwrite, last_adds = adds;
    last_no_z = no_z, last_lens = lens;
    memset(&key, 0, sizeof(key));
    memset(&l, 0, sizeof(l));
    memset(&u, 0, sizeof(u));
    memset(&d, 0, sizeof(d));
    memset(rs, 0, sizeof(rs));
    memset(ts, 0, sizeof(ts));
    memset(t, 0, sizeof(t));
    memset(pal, 0, sizeof(pal));
    for (int i = 0; i < p.n; i++)
        v[i] = vertex(&p, i);
    if (other_order) {
        Vert x = v[1];
        v[1] = v[2], v[2] = x;
    }
    if (whose && !GDL_LOOSE(whose->model)) {
        Spot w, seen;
        memcpy(w.m, whose->world, sizeof(w.m));
        seen = on(camera, w);
        for (int i = 0; i < p.n; i++)
            put(&v[i], &seen);
    }
    d.owner = whose;
    d.joints = told;
    d.njoints = ntold;
    ntold = 0;
    t[0] = p.tex;
    t[1] = p.glow;
    key.stage[0].has_tex = 1;
    key.stage[1].has_tex = p.glow != NULL;
    rs[D3DRS_CULLMODE] = cull;
    rs[D3DRS_ALPHAREF] = alpha_ref;
    rs[D3DRS_ZWRITEENABLE] = zwrite;
    rs[D3DRS_ZENABLE] = !no_z;
    rs[D3DRS_ALPHABLENDENABLE] = 1; /* as the game leaves it, for solid things too */
    rs[D3DRS_SRCBLEND] = D3DBLEND_SRCALPHA;
    rs[D3DRS_DESTBLEND] = adds ? D3DBLEND_ONE : D3DBLEND_INVSRCALPHA;
    l.stride = (int)sizeof(Vert);
    l.pos_off = (int)offsetof(Vert, pos);
    l.pos_comps = p.kind == PIXELS ? 4 : 3;
    l.rhw = p.kind == PIXELS;
    l.normal_off = p.kind == WORLD ? (int)offsetof(Vert, normal) : -1;
    l.psize_off = l.specular_off = -1;
    l.diffuse_off = (int)offsetof(Vert, colour);
    l.ntex = 1;
    l.tex_off[0] = (int)offsetof(Vert, uv);
    l.tex_comps[0] = 2;
    if (p.kind == WORLD) {
        u.mvp[0] = u.mvp[5] = u.mvp[10] = u.mvp[11] = 1.0f; /* x and y over z */
        u.mvp[14] = -1.0f;
        u.mvp[0] *= lens;
    } else {
        u.mvp[0] = 2.0f / 640.0f;
        u.mvp[5] = -2.0f / 480.0f;
        u.mvp[12] = -1.0f;
        u.mvp[13] = u.mvp[15] = 1.0f;
    }
    d.key = &key;
    d.layout = &l;
    d.u = &u;
    d.vertices = (const uint8_t *)v;
    d.vertex_bytes = (uint32_t)((size_t)p.n * sizeof(Vert));
    d.gl_mode = 5; /* a strip */
    if (p.n == 4) {
        d.indices = strip;
        d.nindices = 5;
    } else {
        d.count = p.n;
    }
    sv.rs = rs;
    sv.ts = ts;
    sv.tex = t;
    sv.pal = pal;
    sv.vp = &view;
    gdl_interp_record_draw(&d, same, &sv);
}

static void frame(const Piece *p, int n)
{
    for (int i = 0; i < n; i++)
        draw(p[i]);
}

static int may_bring;

/* The frame's end; whether a picture was made between it and the last. */
static int end(void)
{
    int made;

    nshown = ndrawn = nops = 0;
    memset(ops, 0, sizeof(ops));
    /* The marks of a picture before never count for this one (a crash on a
     * Switch): here they all say "with the scene". */
    if (scene_ok)
        memset(scene_ok, 1, scene_cap);
    if (scroll_ok)
        memset(scroll_ok, 1, scroll_cap);
    made = gdl_interp_frame_end(1, &view);
    /* A picture in between leaves out none of the newer frame's draws, but
     * those whose texture is gone. */
    if (made) {
        int gone = 0;
        for (size_t i = 0; i < frames[cur ^ 1].draw.n; i++)
            gone += !frames[cur ^ 1].draw.a[i].tex[0];
        brought = ndrawn + gone - (int)frames[cur ^ 1].draw.n;
        SEEN(brought == 0 || may_bring);
    }
    return made;
}

/* The picture between two frames of n pieces. */
static int between(const char *what, const Piece *a, const Piece *b, int n)
{
    fresh(what);
    frame(a, n);
    SEEN(end() == 0); /* nothing before the first */
    frame(b, n);
    return end();
}

/* Half way from a to b, looking as b does. */
static Piece half(Piece a, Piece b)
{
    Piece m = b;

    m.x = (a.x + b.x) / 2.0f;
    m.y = (a.y + b.y) / 2.0f;
    m.z = (a.z + b.z) / 2.0f;
    m.turn = (a.turn + b.turn) / 2.0f;
    return m;
}

static int vertex_is(const Vert *v, Vert want)
{
    for (int j = 0; j < 3; j++)
        if (fabsf(v->pos[j] - want.pos[j]) > 1e-3f || fabsf(v->normal[j] - want.normal[j]) > 1e-5f)
            return 0;
    return v->colour == want.colour && memcmp(v->uv, want.uv, sizeof(v->uv)) == 0;
}

/* Whether the picture's draw k is p, all of it. */
static int shows(int k, Piece p)
{
    const Shown *s = &shown[k];

    if (k >= nshown || s->tex != p.tex || s->glow != p.glow || s->kind != p.kind || s->n != p.n)
        return 0;
    for (int i = 0; i < p.n; i++)
        if (!vertex_is(&s->v[i], vertex(&p, i)))
            return 0;
    return 1;
}

static Piece piece(int t, float x, float y)
{
    Piece p = {&tex[t], WORLD, x, y, 10.0f, 1.0f, 0, 4, 0.0f, 0.0f, 0xFFFFFFFFu, NULL, 0.0f, 0.0f};
    return p;
}

static Piece letter(int kind, int which, float x, float y)
{
    Piece p = {&tex[FONT], kind, x, y, 0.0f, 8.0f, 0, 4, 0.0f, 0.0625f * (float)which, 0xFFFFFFFFu, NULL, 0.0f, 0.0f};
    return p;
}

static Piece moved(Piece p, float dx, float dy)
{
    p.x += dx;
    p.y += dy;
    return p;
}

/* ---- What a player sees ---- */

/* Something that moved is shown half way, its look the newer frame's; what
 * stood still stays exactly where it was. */
static void moving(void)
{
    Piece a[2], b[2];
    Vert v;

    a[0] = piece(GRUNT, -2.0f, 0.0f);
    a[1] = piece(STONE, 1.3f, 0.7f);
    b[0] = moved(a[0], 0.8f, 0.4f);
    b[0].z = 9.5f;
    b[0].turn = 0.5f;
    b[0].colour = 0xFF802040u;
    b[1] = a[1];
    SEEN(between("something moving", a, b, 2) == 1);
    SEEN(nshown == 2);
    SEEN(shows(0, half(a[0], b[0])));
    for (int i = 0; i < 4; i++) {
        v = vertex(&b[1], i);
        SEEN(memcmp(&shown[1].v[i], &v, sizeof(v)) == 0);
    }
    SEEN(shown[0].nindices == 5 && shown[0].last_index == 3);
    /* Into the target of its own, and the device's viewport put back. */
    SEEN(strcmp(ops, "Tvddfvt") == 0);
}

/* A hero sent through a teleporter, a chest that just appeared, one that is
 * gone: each as the newer frame has it, not smeared across the screen. */
static void teleported(void)
{
    Piece a[4], b[4];

    a[0] = piece(STONE, -3.0f, -3.0f);
    a[1] = piece(GRUNT, -3.0f, 0.0f);
    a[2] = piece(GRASS, 2.0f, 2.0f);
    a[3] = piece(SPARE, 0.0f, 0.0f);
    b[0] = moved(a[0], 0.2f, 0.0f);
    b[1] = moved(a[1], 5.0f, 0.0f); /* a quarter of the screen */
    b[2] = moved(a[2], 0.2f, 0.0f);
    b[3] = piece(GLOW, 1.0f, -2.0f);
    SEEN(between("teleported, new and gone", a, b, 4) == 1);
    SEEN(nshown == 4);
    SEEN(shows(0, half(a[0], b[0])));
    SEEN(shows(1, b[1]));
    SEEN(shows(2, half(a[2], b[2])));
    SEEN(shows(3, b[3]));
}

/* A camera cut or a new screen: no picture in between, nor half of one. */
static void cut(void)
{
    Piece a[3], b[3];

    a[0] = b[0] = piece(STONE, 0.0f, 0.0f);
    a[1] = piece(GRUNT, 1.0f, 0.0f);
    a[2] = piece(GRASS, 2.0f, 0.0f);
    b[1] = piece(SKY, 1.0f, 0.0f);
    b[2] = piece(GLOW, 2.0f, 0.0f);
    SEEN(between("a cut", a, b, 3) == 0);
    SEEN(nshown == 0);
    /* Play goes on from the new screen. */
    a[0] = moved(b[0], 0.5f, 0.0f);
    a[1] = moved(b[1], 0.5f, 0.0f);
    a[2] = moved(b[2], 0.5f, 0.0f);
    frame(a, 3);
    SEEN(end() == 1);
    for (int i = 0; i < 3; i++)
        SEEN(shows(i, half(b[i], a[i])));
}

/* The game sorts its draws by distance and texture: a piece is found by
 * what it is, not by its place in the list. */
static void another_order(void)
{
    static const int from[] = {STONE, GRASS, SKY, GRUNT, GLOW};
    Piece a[5], b[5], c[5];

    for (int i = 0; i < 5; i++) {
        a[i] = piece(from[i], (float)i * 1.5f - 3.0f, 0.0f);
        b[i] = moved(a[i], 0.1f * (float)(i + 1), 0.0f);
    }
    for (int i = 0; i < 5; i++)
        c[i] = b[4 - i];
    SEEN(between("drawn in another order", a, c, 5) == 1);
    for (int i = 0; i < 5; i++)
        SEEN(shows(i, half(a[4 - i], c[i])));
}

/* A floor of the same tile many times over: when the first one leaves the
 * screen, the rest don't slide over to their neighbours' places (the slime
 * boss's skirt, cut through its bowl). */
static void tiles(void)
{
    Piece a[5], b[4];
    int i;

    for (i = 0; i < 5; i++)
        a[i] = piece(STONE, 2.0f * (float)i - 5.0f, 0.0f);
    for (i = 0; i < 4; i++)
        b[i] = moved(a[i + 1], 0.2f, 0.0f);
    fresh("tiles, the first one gone");
    frame(a, 5);
    end();
    frame(b, 4);
    SEEN(end() == 1);
    for (i = 0; i < 4; i++)
        SEEN(shows(i, half(a[i + 1], b[i])));

    /* Rings around the camera, one inside the other, all with one centre: a
     * ring took the next one's place, a green band in the sky (LU #6). */
    a[0] = piece(SKY, -0.5f, -0.65f);
    a[1] = piece(SKY, -1.5f, -1.95f);
    a[1].size = 3.0f;
    b[0] = moved(a[1], 0.2f, 0.0f);
    fresh("rings with one centre");
    frame(a, 2);
    end();
    frame(b, 1);
    SEEN(end() == 1);
    SEEN(shows(0, half(a[1], b[0])));
}

/* The camera pans past a row of the same pillar: they all move alike, so
 * all are half way. */
static void pan(void)
{
    Piece a[4], b[4];

    for (int i = 0; i < 4; i++) {
        a[i] = piece(STONE, 5.0f * (float)i - 8.0f, 0.0f);
        b[i] = moved(a[i], 2.0f, 0.0f);
    }
    SEEN(between("a camera pan", a, b, 4) == 1);
    for (int i = 0; i < 4; i++)
        SEEN(shows(i, half(a[i], b[i])));
}

/* A crowd of the same grunt, two pieces each. The one that was in its hit
 * flash the frame before finds only the others' pieces there: both of its
 * own were drawn half way across to the grunt beside it (LU #6). */
static void crowd(void)
{
    Piece a[6], b[6];

    fresh("a grunt in its hit flash");
    for (int i = 0; i < 6; i++) {
        a[i] = piece(GRUNT, 3.0f * (float)(i / 2) - 3.0f, i % 2 ? 1.0f : -1.0f);
        a[i].n = i % 2 ? 6 : 4;
        b[i] = moved(a[i], 0.1f, 0.0f);
    }
    a[0].tex = a[1].tex = &tex[GLOW]; /* the flash */
    frame(a, 6);
    end();
    frame(b, 6);
    SEEN(end() == 1);
    for (int i = 0; i < 6; i++)
        SEEN(shows(i, i < 2 ? b[i] : half(a[i], b[i])));

    /* One of a kind, but the model's next piece stays: the same. */
    a[0] = piece(GRUNT, 0.0f, 0.0f);
    a[1] = piece(GRUNT, 0.0f, 3.0f);
    a[1].n = 6;
    b[0] = moved(a[0], 2.0f, 0.0f);
    b[1] = a[1];
    SEEN(between("a piece that leaves its model", a, b, 2) == 1);
    SEEN(shows(0, b[0]));
    SEEN(shows(1, b[1]));
    /* Both together: a big step, half way. */
    b[1] = moved(a[1], 2.0f, 0.0f);
    SEEN(between("a model in two pieces", a, b, 2) == 1);
    SEEN(shows(0, half(a[0], b[0])));
    SEEN(shows(1, half(a[1], b[1])));
}

/* The game strips its characters afresh every frame: another start, other
 * vertices. Each vertex finds its own older self. */
static void stripped_afresh(void)
{
    Piece a[2], b[2], p, was;
    Vert v;

    a[0] = piece(GRUNT, 0.0f, 0.0f);
    a[0].size = 0.5f;
    a[0].n = 10;
    a[0].turn = 0.5f;
    b[0] = moved(a[0], 0.4f, 0.2f);
    b[0].turn = 0.0f;
    b[0].first = 2;
    SEEN(between("a character stripped afresh", a, b, 1) == 1);
    SEEN(nshown == 1 && shown[0].n == 10);
    p = half(a[0], b[0]);
    for (int i = 0; i < 8; i++)
        SEEN(vertex_is(&shown[0].v[i], vertex(&p, i)));
    /* The two the older strip didn't have, where the newer frame has them. */
    for (int i = 8; i < 10; i++)
        SEEN(vertex_is(&shown[0].v[i], vertex(&b[0], i)));

    /* The grunt beside it does have those two: a vertex that would be drawn
     * stretched across to it goes with its own body instead. */
    a[1] = moved(a[0], 0.8f, 0.0f);
    a[1].first = 8;
    a[1].n = 6;
    b[0] = a[0];
    b[0].x += 0.1f;
    b[0].first = 2;
    b[1] = a[1];
    SEEN(between("two grunts side by side", a, b, 2) == 1);
    was = a[0];
    was.first = 2;
    p = half(was, b[0]);
    p.turn = b[0].turn;
    for (int i = 0; i < 10; i++) {
        v = vertex(&p, i);
        SEEN(vertex_is(&shown[0].v[i], v));
    }
    SEEN(shows(1, b[1]));
}

/* The menu's text, a letter a draw. */
static void text(void)
{
    Piece a[3], b[3];

    for (int kind = MENU; kind <= PIXELS; kind++) {
        /* Still: not a pixel of it moves. */
        for (int i = 0; i < 3; i++)
            a[i] = b[i] = letter(kind, i, 100.0f + 10.0f * (float)i, 100.0f);
        SEEN(between("text standing still", a, b, 3) == 1);
        for (int i = 0; i < 3; i++) {
            Vert v[4];
            for (int j = 0; j < 4; j++)
                v[j] = vertex(&b[i], j);
            SEEN(shown[i].n == 4 && memcmp(shown[i].v, v, sizeof(v)) == 0);
        }

        /* A title sliding in: the letters go together, half way. */
        for (int i = 0; i < 3; i++)
            b[i] = moved(a[i], 0.0f, 30.0f);
        SEEN(between("a title sliding", a, b, 3) == 1);
        for (int i = 0; i < 3; i++)
            SEEN(shows(i, half(a[i], b[i])));

        /* The highlight on another line, whose letters find the same ones
         * of the line it left: drawn half way between the two lines. */
        a[0] = letter(kind, 0, 100.0f, 100.0f);
        a[1] = letter(kind, kind == PIXELS ? 0 : 1, 110.0f, 100.0f);
        b[0] = letter(kind, kind == PIXELS ? 0 : 1, 100.0f, 130.0f);
        b[1] = letter(kind, 0, 110.0f, kind == PIXELS ? 160.0f : 130.0f);
        SEEN(between("the highlight on another line", a, b, 2) == 1);
        SEEN(shows(0, b[0]));
        SEEN(shows(1, b[1]));

        /* A cursor on its own slides. */
        a[0].tex = b[0].tex = &tex[STONE];
        b[0] = moved(a[0], 0.0f, 30.0f);
        a[1] = b[1] = letter(kind, 1, 110.0f, 100.0f);
        SEEN(between("a cursor", a, b, 2) == 1);
        SEEN(shows(0, half(a[0], b[0])));
        SEEN(shows(1, b[1]));
    }
}

/* A sheet whose texture scrolls (water, the vortex sky): the sheet is half
 * way, its texture as the newer frame has it, with no trip back through the
 * whole texture where the scroll starts over. */
static void scrolling(void)
{
    Piece a[2], b[2];

    a[0] = piece(SKY, 0.0f, 0.0f);
    a[0].scroll = 0.9f;
    a[1] = piece(STONE, 1.0f, 0.0f); /* welded to its edge */
    b[0] = moved(a[0], 0.4f, 0.0f);
    b[0].scroll = 0.0f;
    b[1] = moved(a[1], 0.4f, 0.0f);
    SEEN(between("a scrolling sheet", a, b, 2) == 1);
    SEEN(shows(0, half(a[0], b[0])));
    SEEN(shows(1, half(a[1], b[1])));

    /* Welded to a piece that can't be half way, it isn't either: a crack
     * along the seam. */
    a[1].tex = &tex[GRASS];
    SEEN(between("a scrolling sheet's seam", a, b, 2) == 1);
    SEEN(shows(0, b[0]));
    SEEN(shows(1, b[1]));

    /* Another shape with other texture coordinates is another piece. */
    a[1] = b[1] = piece(STONE, -3.0f, 0.0f);
    b[0].size = 1.5f;
    SEEN(between("another sheet in its place", a, b, 2) == 1);
    SEEN(shows(0, b[0]));
}

/* The same picture in another texture object (the game streams them) is the
 * same piece; the same object with another picture isn't. */
static void streamed(void)
{
    Piece a[2], b[2];

    a[0] = piece(STONE, 0.0f, 0.0f);
    a[1] = b[1] = piece(GRASS, 3.0f, 0.0f);
    b[0] = moved(a[0], 0.6f, 0.0f);
    b[0].tex = &tex[SPARE];
    fresh("a texture streamed to another object");
    memcpy(bits[SPARE], bits[STONE], sizeof(bits[STONE]));
    frame(a, 2);
    end();
    frame(b, 2);
    SEEN(end() == 1);
    SEEN(shows(0, half(a[0], b[0])));

    b[0].tex = &tex[STONE];
    fresh("a texture object with another picture");
    frame(a, 2);
    end();
    memset(bits[STONE], 0x77, sizeof(bits[STONE]));
    tex[STONE].writes++;
    frame(b, 2);
    SEEN(end() == 1);
    SEEN(shows(0, b[0]));

    /* Under a moving light a piece of ground gets a second stage from one
     * frame to the next: the same piece, drawn as the newer frame draws it. */
    b[0].glow = &tex[GLOW];
    a[1] = piece(GRASS, 3.0f, 0.0f);
    b[1] = moved(a[1], 0.2f, 0.0f);
    b[1].glow = &tex[GLOW];
    SEEN(between("ground under a moving light", a, b, 2) == 1);
    SEEN(shows(0, half(a[0], b[0])));
    SEEN(shows(1, half(a[1], b[1])));
}

/* A texture freed before the picture is drawn: its pieces are left out, not
 * drawn from memory that's gone. */
static void freed(void)
{
    Piece a[3], b[3];

    a[0] = piece(STONE, 0.0f, 0.0f);
    a[1] = piece(GRUNT, 2.0f, 0.0f);
    a[2] = piece(GRASS, 4.0f, 0.0f);
    for (int i = 0; i < 3; i++)
        b[i] = moved(a[i], 0.2f, 0.0f);
    fresh("a texture freed");
    frame(a, 3);
    end();
    frame(b, 3);
    gdl_interp_forget(&tex[GRUNT]);
    SEEN(end() == 1);
    SEEN(nshown == 2);
    SEEN(shows(0, half(a[0], b[0])));
    SEEN(shows(1, half(a[2], b[2])));
}

/* Clears, viewports and state come in the frame's own order. */
static void as_the_frame(void)
{
    static const D3DRECT box = {10, 10, 20, 20};
    Piece p = piece(STONE, 0.0f, 0.0f);

    fresh("the frame's own order");
    for (int i = 0; i < 2; i++) {
        view.X = 0;
        gdl_interp_record_clear(&view, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u + (D3DCOLOR)i, 1.0f, 0);
        cull = 0x900;
        alpha_ref = 1;
        draw(p);
        alpha_ref = 0;
        cull = 0;
        view.X = 320; /* the second player's half */
        gdl_interp_record_clear(&view, 1, &box, D3DCLEAR_TARGET, 0xFF000010u + (D3DCOLOR)i, 1.0f, 0);
        draw(p);
        SEEN(end() == i);
    }
    SEEN(strcmp(ops, "Tvcdvcdfvt") == 0);
    SEEN(cleared == 0xFF000011u);
    SEEN(nshown == 2);
    SEEN(shown[0].vp_x == 0 && shown[1].vp_x == 320);
    SEEN(shown[0].cull == 0x900 && shown[1].cull == 0);
    SEEN(shown[0].ref == 1 && shown[1].ref == 0);
}

/* No picture when the last held one was never shown, with the setting off,
 * or without a place to draw it; the frame after has one again, from the
 * right two frames. */
static void none_made(void)
{
    Piece p[4];

    for (int i = 0; i < 4; i++)
        p[i] = piece(STONE, 0.3f * (float)(i * i), 0.0f);
    fresh("a frame that came late");
    draw(p[0]);
    end();
    draw(p[1]);
    nshown = 0;
    SEEN(gdl_interp_frame_end(0, &view) == 0);
    SEEN(nshown == 0);
    draw(p[2]);
    SEEN(end() == 1);
    SEEN(shows(0, half(p[1], p[2])));

    no_target = 1;
    draw(p[3]);
    SEEN(end() == 0);
    SEEN(nshown == 0);
    no_target = 0;
    draw(p[2]);
    SEEN(end() == 1);
    SEEN(shows(0, half(p[3], p[2])));

    recording = 0;
    draw(p[0]);
    SEEN(frames[cur].draw.n == 0);
    SEEN(end() == 0);
    recording = 1;
}

/* More draws than the recorder starts with room for, and than a batch of
 * the helper's. */
static void busy_frame(void)
{
    int wrong = 0;

    fresh("a busy frame");
    for (int f = 0; f < 3; f++) {
        for (int i = 0; i < 400; i++)
            draw(piece(i % 2 ? STONE : GRASS, (float)(i % 20) - 10.0f + 0.1f * (float)f, (float)(i / 20) - 10.0f));
        nshown = 0;
        SEEN(end() == (f > 0));
        for (int i = 0; f && i < MAX_SHOWN - 1; i++)
            wrong += !shows(i, piece(i % 2 ? STONE : GRASS, (float)(i % 20) - 10.0f + 0.1f * (float)f - 0.05f,
                                     (float)(i / 20) - 10.0f));
    }
    SEEN(wrong == 0);
}

/* A piece that turns half round in a frame: as the newer frame has it, not
 * squeezed through its own middle (the light over the Tower's portals, LU
 * #6). One that turns a little is half way as ever. */
static void turned(void)
{
    Piece a[2], b[2];

    a[0] = b[0] = piece(STONE, 0.0f, 0.0f);
    a[0].size = 0.3f;
    b[0].size = -0.3f; /* the other way round about its middle */
    b[0].x = 0.3f;
    b[0].y = 0.39f;
    a[1] = piece(GRASS, 2.0f, 2.0f);
    b[1] = moved(a[1], 0.2f, 0.0f);
    SEEN(between("turned half round", a, b, 2) == 1);
    SEEN(shows(0, b[0]));
    SEEN(shows(1, half(a[1], b[1])));
}

/* A disc of n slices alike but for their texture coordinates, from `at`. */
static void disc(Piece *p, int n, float at)
{
    for (int i = 0; i < n; i++) {
        p[i] = piece(STONE, 0.0f, 0.0f);
        p[i].n = 5;
        p[i].arc = 360.0f / (float)n;
        p[i].at = at + p[i].arc * (float)i;
        p[i].scroll = 0.125f * (float)i;
    }
}

/* Whether the picture's draw k has b's look and is half way from a. */
static int shows_between(int k, Piece a, Piece b)
{
    const Shown *s = &shown[k];

    if (k >= nshown || s->tex != b.tex || s->n != b.n)
        return 0;
    for (int i = 0; i < b.n; i++) {
        Vert want = vertex(&b, i), from = vertex(&a, i);
        for (int j = 0; j < 3; j++)
            want.pos[j] = 0.5f * (want.pos[j] + from.pos[j]);
        if (!vertex_is(&s->v[i], want))
            return 0;
    }
    return 1;
}

/* The slices of a disc that turned so far that each is nearer to the next
 * one's older place: each still goes with itself (the Tower's portal swirl,
 * LU #6). */
static void slices(void)
{
    Piece a[6], b[6];

    disc(a, 6, 0.0f);
    disc(b, 6, 36.0f);
    SEEN(between("slices of a disc", a, b, 6) == 1);
    for (int i = 0; i < 6; i++)
        SEEN(shows_between(i, a[i], b[i]));
}

/* Turned further, it would shrink half way: all of it is the newer frame's,
 * never some slices of one and some of the other. */
static void spun(void)
{
    Piece a[4], b[4];

    disc(a, 4, 0.0f);
    disc(b, 4, 54.0f);
    SEEN(between("a disc that jumped", a, b, 4) == 1);
    for (int i = 0; i < 4; i++)
        SEEN(shows(i, b[i]));
}

/* A texture scrolled by a piece's width gives each piece the coordinates
 * the next one had: they stay where they are (the Tower's sky, LU #6). */
static void scrolled_on(void)
{
    Piece a[4], b[4];

    for (int i = 0; i < 4; i++) {
        a[i] = piece(STONE, (float)i - 2.0f, 0.0f);
        a[i].n = 6;
        a[i].scroll = 0.25f * (float)i;
        b[i] = a[i];
        b[i].scroll += 0.25f;
    }
    SEEN(between("scrolled by a piece", a, b, 4) == 1);
    for (int i = 0; i < 4; i++)
        SEEN(shows(i, b[i]));
}

/* A piece of the object id, on the joint parent, at w in the world. */
static void draw_owned(Piece p, uint64_t id, uint64_t parent, uint64_t model, Spot w)
{
    GdlOwner o;

    memset(&o, 0, sizeof(o));
    o.id = id;
    o.parent = parent;
    o.model = model;
    memcpy(o.world, w.m, sizeof(o.world));
    memcpy(o.cam, camera.m, sizeof(o.cam));
    o.through = (uint64_t)see_through;
    whose = &o;
    draw(p);
    whose = NULL;
}

static void tell(uint64_t id, uint64_t parent, Spot w)
{
    told[ntold].id = id;
    told[ntold].parent = parent;
    told[ntold].left = 0;
    memcpy(told[ntold].on_parent, w.m, sizeof(w.m));
    ntold++;
}

/* Whether the picture's draw k is p at w, seen by the camera at c. */
static int shows_at(int k, Piece p, Spot w, Spot c)
{
    Spot seen = on(c, w);

    if (k >= nshown || shown[k].tex != p.tex || shown[k].n != p.n)
        return 0;
    for (int i = 0; i < p.n; i++) {
        Vert v = vertex(&p, i);
        put(&v, &seen);
        for (int j = 0; j < 3; j++)
            if (fabsf(shown[k].v[i].pos[j] - v.pos[j]) > 2e-3f)
                return 0;
    }
    return 1;
}

static Piece limb(int t)
{
    Piece p = piece(t, 0.0f, 0.0f);

    p.z = 0.0f;
    p.size = 0.5f;
    return p;
}

/* Two enemies alike that change places: each crosses to its own new place.
 * By their looks alone they stood still, or took each other's corners (LU
 * #6). */
static void lookalikes(void)
{
    Spot l = spot(0.0f, -0.2f, 0.0f, 10.0f), r = spot(0.0f, 0.2f, 0.0f, 10.0f), m = spot(0.0f, 0.0f, 0.0f, 10.0f);

    fresh("two alike change places");
    camera = spot(0.0f, 0.0f, 0.0f, 0.0f);
    draw_owned(limb(GRUNT), 1, 0, 7, l);
    draw_owned(limb(GRUNT), 2, 0, 7, r);
    end();
    draw_owned(limb(GRUNT), 1, 0, 7, r);
    draw_owned(limb(GRUNT), 2, 0, 7, l);
    SEEN(end() == 1);
    SEEN(shows_at(0, limb(GRUNT), m, camera));
    SEEN(shows_at(1, limb(GRUNT), m, camera));
}

/* An arm that swings on a body that turns: each half its own turn on what
 * carries it, so it stays on its shoulder and as long as it is. */
static void joints_hold(void)
{
    Spot arm = spot(0.0f, 1.0f, 0.0f, 0.0f), body0 = spot(0.0f, 0.0f, 0.0f, 10.0f), body1 = spot(80.0f, 0.0f, 0.0f, 10.0f);
    Spot hand0 = spot(0.0f, 1.0f, 0.0f, 0.0f), hand1 = spot(100.0f, 1.0f, 0.0f, 0.0f), big, mid;

    fresh("an arm on a joint");
    camera = spot(0.0f, 0.0f, 0.0f, 0.0f);
    tell(11, 0, body0);
    tell(12, 11, hand0);
    draw_owned(limb(GRUNT), 1, 12, 7, on(on(body0, hand0), arm));
    end();
    tell(11, 0, body1);
    tell(12, 11, hand1);
    draw_owned(limb(GRUNT), 1, 12, 7, on(on(body1, hand1), arm));
    SEEN(end() == 1);
    SEEN(shows_at(0, limb(GRUNT), on(on(spot(40.0f, 0.0f, 0.0f, 10.0f), spot(50.0f, 1.0f, 0.0f, 0.0f)), arm), camera));

    fresh("turned over");
    draw_owned(limb(GRUNT), 1, 0, 7, body0);
    end();
    draw_owned(limb(GRUNT), 1, 0, 7, spot(180.0f, 1.0f, 0.0f, 10.0f));
    SEEN(end() == 1);
    SEEN(shows_at(0, limb(GRUNT), spot(180.0f, 0.5f, 0.0f, 10.0f), camera));

    /* A portal's ring spins and grows: its turn can't be halved, its size can. */
    fresh("turned over and grown");
    big = spot(180.0f, 0.0f, 0.0f, 10.0f), mid = big;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            big.m[i][j] *= 3.0f, mid.m[i][j] *= 2.0f;
    draw_owned(limb(GRUNT), 1, 0, 7, body0);
    end();
    draw_owned(limb(GRUNT), 1, 0, 7, big);
    SEEN(end() == 1);
    SEEN(shows_at(0, limb(GRUNT), mid, camera));

    /* An enemy gone and another made in its place: not the same one. */
    fresh("another one in its place");
    draw_owned(limb(GRUNT), 1, 0, 7, body0);
    draw_owned(limb(STONE), 5, 0, 8, body0);
    end();
    draw_owned(limb(GRUNT), 2, 0, 7, spot(0.0f, 0.5f, 0.0f, 10.0f));
    draw_owned(limb(STONE), 5, 0, 8, body0);
    SEEN(end() == 1);
    SEEN(shows_at(0, limb(GRUNT), spot(0.0f, 0.5f, 0.0f, 10.0f), camera));

    fresh("put somewhere else");
    draw_owned(limb(GRUNT), 1, 0, 7, spot(0.0f, -4.0f, 0.0f, 10.0f));
    draw_owned(limb(STONE), 2, 0, 8, body0);
    draw_owned(limb(STONE), 3, 0, 8, body0);
    end();
    draw_owned(limb(GRUNT), 1, 0, 7, spot(0.0f, 4.0f, 0.0f, 10.0f));
    draw_owned(limb(STONE), 2, 0, 8, body0);
    draw_owned(limb(STONE), 3, 0, 8, body0);
    SEEN(end() == 1);
    SEEN(shows_at(0, limb(GRUNT), spot(0.0f, 4.0f, 0.0f, 10.0f), camera));
}

/* An enemy whose poses are two models: half way corner for corner, or, when
 * the pose turned so far that it would shrink, all the newer one's. */
static void two_poses(void)
{
    Spot w = spot(0.0f, 0.0f, 0.0f, 10.0f);
    Piece a = limb(GRUNT), b = moved(a, 0.2f, 0.1f), c = limb(GRUNT);

    fresh("a body's next pose");
    camera = spot(0.0f, 0.0f, 0.0f, 0.0f);
    draw_owned(a, 1, 0, 7, w);
    end();
    draw_owned(b, 1, 0, 8, w);
    SEEN(end() == 1);
    SEEN(shows_at(0, half(a, b), w, camera));

    fresh("a light's next page"); /* its ring is a picture, and can't be halved with it */
    zwrite = 0;
    draw_owned(a, 1, 0, 7, w);
    end();
    draw_owned(b, 1, 0, 8, w);
    SEEN(end() == 1);
    SEEN(shows_at(0, b, w, camera));
    zwrite = 1;

    c.size = -c.size;
    fresh("a pose turned over");
    draw_owned(a, 1, 0, 7, w);
    end();
    draw_owned(c, 1, 0, 8, w);
    SEEN(end() == 1);
    SEEN(shows_at(0, c, w, camera));
}

/* What nobody owns and nothing before matches, a flame's new spark, moves
 * with the camera's half step, as the ground under it; the menus don't. */
static void loose(void)
{
    Spot w = spot(0.0f, 0.0f, 0.0f, 10.0f), before = spot(0.0f, 0.0f, 0.0f, 0.0f), after = spot(0.0f, 1.0f, 0.0f, 0.0f);
    Spot mid = spot(0.0f, 0.5f, 0.0f, 0.0f);
    Piece spark = piece(GLOW, 2.0f, 1.0f), word = piece(FONT, 100.0f, 100.0f), want;

    fresh("a new spark as the camera pans");
    word.kind = MENU;
    camera = before;
    for (uint64_t k = 1; k <= 4; k++) /* enough of the scene stays for it not to be a cut */
        draw_owned(limb(STONE), k, 0, 7, w);
    end();
    camera = after;
    for (uint64_t k = 1; k <= 4; k++)
        draw_owned(limb(STONE), k, 0, 7, w);
    draw(spark);
    draw(word);
    SEEN(end() == 1);
    SEEN(shows_at(0, limb(STONE), w, mid));
    want = spark;
    want.x -= 0.5f;
    SEEN(shows(4, want));
    SEEN(shows(5, word));
}

/* The view goes too far to be halved (the player is put elsewhere in the
 * level): all of the world is the newer frame's. Ground that happened to
 * match by its looks went half way next to ground that didn't, and left a
 * hole; what is on the screen still blends (LU #6). */
static void view_jumps(void)
{
    Spot w = spot(0.0f, 0.0f, 0.0f, 10.0f);
    Piece ground = piece(GLOW, 0.0f, 0.0f), word = piece(FONT, 100.0f, 100.0f);

    fresh("the view jumps");
    word.kind = MENU;
    for (int f = 0; f < 2; f++) {
        camera = spot(0.0f, f ? 9.0f : 0.0f, 0.0f, 0.0f);
        for (uint64_t k = 1; k <= 3; k++)
            draw_owned(limb(STONE), k, 0, 7, w);
        for (int k = 0; k < 6; k++)
            draw(moved(ground, 0.0f, (float)k + 0.3f * (float)f));
        draw(moved(word, 4.0f * (float)f, 0.0f));
        if (!f)
            end();
    }
    SEEN(end() == 1);
    SEEN(shows_at(0, limb(STONE), w, camera));
    for (int k = 0; k < 6; k++)
        SEEN(shows(3 + k, moved(ground, 0.0f, (float)k + 0.3f)));
    SEEN(shows(9, moved(word, 2.0f, 0.0f)));
}

/* The game says that object id is there still, but outside the view. */
static void tell_left(uint64_t id, uint64_t model, Spot w)
{
    memset(&told[ntold], 0, sizeof(told[ntold]));
    told[ntold].id = id;
    told[ntold].left = model;
    memcpy(told[ntold].on_parent, w.m, sizeof(w.m));
    ntold++;
}

/* The view turns away from a wall so fast that the newer frame leaves it out,
 * though half way it is still at the screen's edge: it is drawn there, from
 * the older frame, after the solid pieces and before a glow (A1, the Tower;
 * LU #6). And each reason not to. */
enum { LEFT, GONE, MOVED, MOVING, RESHAPED, OUT, FREED, REPAINTED, THROUGH, ADDS, FLAT_DEPTH, STAYED, OTHER_VIEW, JUMPED, SCREEN, WHYS };

static void left_behind(void)
{
    Spot w = spot(0.0f, 0.0f, 0.0f, 10.0f);

    may_bring = 1;
    for (int why = LEFT; why < WHYS; why++) {
        Piece p = limb(STONE), wall = limb(SPARE);
        Spot at = on(w, spot(0.0f, why == OUT ? -9.9f : why == JUMPED ? -3.0f : -9.3f, 0.0f, 0.0f)), then = at;
        float step = why == JUMPED ? -12.0f : -1.8f;
        int made;
        fresh("a wall is left behind");
        for (int f = 0; f < 3; f++) {
            camera = spot(0.0f, f == 2 ? step : 0.0f, 0.0f, 0.0f);
            if (f < 2 || why == STAYED) {
                Spot s = at;
                if (why == MOVING && f == 0)
                    s.m[1][3] += 0.5f;
                see_through = why == THROUGH;
                adds = why == ADDS;
                zwrite = why != FLAT_DEPTH;
                view.X = why == OTHER_VIEW ? 320 : 0;
                draw_owned(wall, 9, 0, 7, s);
                see_through = 0, adds = view.X = 0;
                zwrite = 1;
            }
            if (f == 2 && why == MOVED)
                then.m[1][3] += 0.5f;
            if (f == 2 && why != GONE)
                tell_left(9, why == RESHAPED ? 8 : 7, then);
            for (uint64_t k = 1; k <= 6; k++)
                draw_owned(p, k + (why == SCREEN && f == 2 ? 100 : 0), 0, 7, on(w, spot(0.0f, 0.5f * (float)k, 0.0f, 0.0f)));
            see_through = 1;
            draw_owned(limb(GLOW), 20 + (why == SCREEN && f == 2 ? 100 : 0), 0, 7, w);
            see_through = 0;
            if (f < 2)
                end();
        }
        if (why == FREED)
            gdl_interp_forget(&tex[SPARE]);
        if (why == REPAINTED) {
            memset(bits[SPARE], 99, sizeof(bits[SPARE]));
            tex[SPARE].writes++;
        }
        made = end();
        SEEN(made == (why != SCREEN));
        if (!made)
            continue;
        if (brought != (why == LEFT))
            fprintf(stderr, "left behind, case %d: %d brought back\n", why, brought);
        SEEN(brought == (why == LEFT));
        if (why == LEFT) {
            Spot mid = spot(0.0f, -0.9f, 0.0f, 0.0f);
            for (int k = 0; k < 6; k++)
                SEEN(shows_at(k, p, on(w, spot(0.0f, 0.5f * (float)(k + 1), 0.0f, 0.0f)), mid));
            SEEN(shows_at(6, wall, at, mid));
            SEEN(shows_at(7, limb(GLOW), w, mid));
        }
    }
    may_bring = 0;
}

/* A great many at once: no more than LEFT_MOST are drawn. */
static void left_many(void)
{
    Spot w = spot(0.0f, 0.0f, 0.0f, 10.0f), at = on(w, spot(0.0f, -9.3f, 0.0f, 0.0f));

    may_bring = 1;
    fresh("many are left behind");
    for (int f = 0; f < 2; f++) {
        camera = spot(0.0f, f ? -1.8f : 0.0f, 0.0f, 0.0f);
        for (uint64_t k = 0; k < LEFT_MOST + 6; k++) {
            if (!f)
                draw_owned(limb(SPARE), 100 + k, 0, 7, at);
            else
                tell_left(100 + k, 7, at);
        }
        for (uint64_t k = 1; k <= 6; k++)
            draw_owned(limb(STONE), k, 0, 7, w);
        see_through = 1;
        draw_owned(limb(GLOW), 20, 0, 7, w);
        see_through = 0;
        if (!f)
            end();
    }
    SEEN(end() == 1);
    SEEN(brought == LEFT_MOST);
    may_bring = 0;
}

/* Another screen, all its objects new: no picture in between, although each
 * object's place is known (the first picture of the Tower, LU #6). */
static void new_screen(void)
{
    Spot w = spot(0.0f, 0.0f, 0.0f, 10.0f);

    fresh("a new screen");
    camera = spot(0.0f, 0.0f, 0.0f, 0.0f);
    for (uint64_t k = 1; k <= 6; k++)
        draw_owned(limb(STONE), k, 0, 7, w);
    end();
    for (uint64_t k = 11; k <= 16; k++)
        draw_owned(limb(GRUNT), k, 0, 8, w);
    draw_owned(limb(STONE), 1, 0, 7, w);
    SEEN(end() == 0);
}

/* A platform put elsewhere is drawn there, one that sets off or goes on
 * goes half way, and one posed every other frame too (J5, C5; LU #6). */
static void leaps(void)
{
    static const float at[4][4] = {{0.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 1.0f},
                                   {30.0f, 1.0f, 2.0f, 30.0f}};

    fresh("a platform is put elsewhere");
    camera = spot(0.0f, 0.0f, 0.0f, 0.0f);
    for (int f = 0; f < 4; f++) {
        for (uint64_t k = 0; k < 4; k++)
            draw_owned(limb(GRUNT), k + 1, 0, 7, spot(0.0f, at[f][k], 0.0f, 1000.0f));
        end();
    }
    for (int k = 0; k < 4; k++) {
        Spot w = spot(0.0f, k == 0 ? 30.0f : (at[2][k] + at[3][k]) / 2.0f, 0.0f, 1000.0f);
        Vert v = vertex(&(Piece){limb(GRUNT).tex, WORLD, 0.0f, 0.0f, 0.0f, 0.5f, 0, 4, 0.0f, 0.0f, 0xFFFFFFFFu, NULL, 0.0f, 0.0f}, 0);
        put(&v, &w);
        SEEN(fabsf(shown[k].v[0].pos[0] - v.pos[0]) < 0.01f);
    }
}

/* A piece on the screen the game knows by an id (gdl_draw_flat). */
static void draw_flat(Piece p, uint64_t id)
{
    GdlOwner o;

    memset(&o, 0, sizeof(o));
    o.id = id;
    o.model = GDL_FLAT;
    whose = &o;
    draw(p);
    whose = NULL;
}

/* A menu's "Off" on three lines, the highlighted one drawn last: each stays
 * on its line when the highlight moves, and a title goes half way (LU #6). */
static void known_text(void)
{
    Piece l[3], lit = letter(MENU, 1, 100.0f, 110.0f), title = letter(MENU, 2, 50.0f, 50.0f);

    for (int i = 0; i < 3; i++)
        l[i] = letter(MENU, 0, 100.0f, 100.0f + 10.0f * (float)i);
    fresh("a menu's highlight moves");
    draw_flat(title, 9);
    draw_flat(l[0], 1);
    draw_flat(l[2], 3);
    draw_flat(lit, 20);
    end();
    title = moved(title, 0.0f, 8.0f);
    draw_flat(title, 9);
    draw_flat(l[1], 2);
    draw_flat(l[2], 3);
    lit = moved(lit, 0.0f, -10.0f);
    draw_flat(lit, 21);
    SEEN(end() == 1);
    SEEN(shows(0, moved(title, 0.0f, -4.0f)));
    SEEN(shows(1, l[1]));
    SEEN(shows(2, l[2]));
    SEEN(shows(3, lit));
}

/* The panel on a new screen, its corners in the game's other order, and a
 * record that shows another part of its sheet, or another one: each piece
 * of the newer frame is there, whole. The panel's frame was folded to
 * nothing (LU #6). */
static void other_corners(void)
{
    Piece p[4], q[4];

    for (int i = 0; i < 4; i++)
        p[i] = q[i] = letter(MENU, i, 100.0f * (float)i, 400.0f);
    q[1] = moved(p[1], 8.0f, 0.0f);
    q[2] = letter(MENU, 9, 200.0f, 408.0f);
    q[3].tex = &tex[SPARE];
    q[3].y += 8.0f;
    fresh("a panel's corners in the other order");
    for (uint64_t i = 0; i < 4; i++)
        draw_flat(p[i], i + 1);
    end();
    other_order = 1;
    for (uint64_t i = 0; i < 4; i++)
        draw_flat(q[i], i + 1);
    other_order = 0;
    SEEN(end() == 1);
    SEEN(nshown == 4);
    for (int k = 0; k < nshown; k++) {
        Piece want = k == 1 ? half(p[1], q[1]) : q[k];
        for (int i = 0; i < 4; i++)
            SEEN(vertex_is(&shown[k].v[i], vertex(&want, i == 1 ? 2 : i == 2 ? 1 : i)));
    }
}

/* A particle the game knows by an id, given off by joint `from`. */
static void draw_spark(Piece p, uint64_t id, uint64_t from)
{
    GdlOwner o;

    memset(&o, 0, sizeof(o));
    o.id = id;
    o.parent = from;
    o.model = GDL_PARTICLE;
    memcpy(o.cam, camera.m, sizeof(o.cam));
    whose = &o;
    draw(p);
    whose = NULL;
}

/* Two torches whose flames look alike, one of them carried along. Each
 * flame goes half way from itself; one born since, right beside one that
 * died, never goes from that, but with its torch (LU #6). */
static void known_sparks(void)
{
    Spot w = spot(0.0f, 0.0f, 0.0f, 10.0f);
    Piece a = piece(GLOW, 2.0f, 1.0f), dies = piece(GLOW, -2.0f, 1.0f), born = piece(GLOW, -1.9f, 1.0f);

    fresh("flames");
    camera = spot(0.0f, 0.0f, 0.0f, 0.0f);
    for (uint64_t k = 1; k <= 4; k++)
        draw_owned(limb(STONE), k, 0, 7, w);
    tell(11, 0, spot(0.0f, 2.0f, 0.0f, 10.0f));
    draw_spark(a, 101, 11);
    tell(12, 0, spot(0.0f, -2.0f, 0.0f, 10.0f));
    draw_spark(dies, 102, 12);
    end();
    camera = spot(0.0f, 0.0f, 1.0f, 0.0f); /* and the camera moves down */
    for (uint64_t k = 1; k <= 4; k++)
        draw_owned(limb(STONE), k, 0, 7, w);
    tell(12, 0, spot(0.0f, -1.0f, 0.0f, 10.0f)); /* in another order too */
    draw_spark(moved(born, 0.0f, 1.0f), 103, 12);
    tell(11, 0, spot(0.0f, 2.0f, 0.0f, 10.0f));
    draw_spark(moved(a, 0.0f, 1.4f), 101, 11);
    SEEN(end() == 1);
    SEEN(shows(4, moved(born, -0.5f, 0.5f)));
    SEEN(shows(5, moved(a, 0.0f, 0.7f)));

    fresh("sparks over a cut");
    camera = spot(0.0f, 0.0f, 0.0f, 0.0f);
    draw_spark(a, 101, 0);
    end();
    draw_spark(moved(a, 1.0f, 0.0f), 101, 0); /* nothing else known: the camera isn't either */
    end();
    SEEN(!nshown || shows(0, moved(a, 1.0f, 0.0f)));
}

/* The game told of particle id and didn't draw it. */
static void tell_undrawn(uint64_t id)
{
    tell_left(id, GDL_PARTICLE, spot(0.0f, 0.0f, 0.0f, 0.0f));
}

/* A fire of four blots at the screen's edge, which the view turns away from:
 * the newer frame has the first and the last, the two between are off its
 * screen. They are drawn where they were as the half-way camera sees them,
 * in their turn, still facing it. And each reason not to. */
enum { BLOTS, DIED, SLOT_AGAIN, IN_VIEW, LONG_OUT, BEHIND, NEAR, TINY, OUT_HALF_WAY, NO_DEPTH_TEST, LENS, OWN_LENS, NOT_A_BLOT,
       TWICE, MANY_DRAWN, WIPED, NEW_PICTURE, NEW_SCREEN, SWUNG, BLOT_WHYS };

static void blots_left(void)
{
    Spot w = spot(0.0f, 0.0f, 0.0f, 10.0f);

    may_bring = 1;
    for (int why = BLOTS; why < BLOT_WHYS; why++) {
        Piece b[4];
        float step = why == SWUNG ? -12.0f : -1.8f;
        float at = why == IN_VIEW ? -3.0f : why == OUT_HALF_WAY ? -10.5f : why == OWN_LENS ? -19.0f : why == SWUNG ? 1.0f : -9.0f;
        int brings = why == BLOTS || why == OWN_LENS, made;

        fresh("a fire is left behind");
        for (int k = 0; k < 4; k++) {
            b[k] = piece(k == 1 || k == 2 ? SPARE : GLOW, k == 1 || k == 2 ? at : 2.0f, (float)k - 1.0f);
            if (k != 1 && k != 2)
                continue;
            if (why == TINY)
                b[k].size = 0.001f;
            if (why == NEAR || why == BEHIND) /* big enough to reach into both pictures */
                b[k].z = why == NEAR ? 0.5f : -1.0f, b[k].x = -0.6f, b[k].y = -0.3f, b[k].size = 1.6f;
        }
        for (int f = 0; f < 3; f++) {
            camera = spot(0.0f, f == 2 ? step : 0.0f, 0.0f, 0.0f);
            lens = why == LENS && f == 2 ? 0.5f : 1.0f;
            for (uint64_t k = 1; k <= 6; k++)
                draw_owned(limb(STONE), k + (why == NEW_SCREEN && f == 2 ? 100 : 0), 0, 7, on(w, spot(0.0f, 0.5f * (float)k, 0.0f, 0.0f)));
            if (why == MANY_DRAWN)
                for (uint64_t k = 0; k < GAME_BLOTS; k++)
                    draw_spark(moved(b[0], f == 2 ? step : 0.0f, 0.0f), 1000 + k, 0);
            draw_spark(moved(b[0], f == 2 ? step : 0.0f, 0.0f), 200, 0);
            for (uint64_t k = 1; k <= 2; k++) {
                no_z = why == NO_DEPTH_TEST;
                lens = why == OWN_LENS ? 0.5f : 1.0f;
                if (f < 2 && !(f == 1 && why == LONG_OUT)) {
                    if (why == NOT_A_BLOT)
                        draw_flat(b[k], 200 + k);
                    else
                        draw_spark(b[k], 200 + k, 0);
                    if (why == TWICE)
                        draw_spark(b[k], 200 + k, 0);
                } else if (why != DIED) {
                    tell_undrawn(200 + k + (why == SLOT_AGAIN ? 50 : 0));
                }
                no_z = 0, lens = 1.0f;
            }
            draw_spark(moved(b[3], f == 2 ? step : 0.0f, 0.0f), 203, 0);
            if (f < 2)
                end();
        }
        if (why == WIPED)
            gdl_interp_forget(&tex[SPARE]);
        if (why == NEW_PICTURE) {
            memset(bits[SPARE], 99, sizeof(bits[SPARE]));
            tex[SPARE].writes++;
        }
        made = end();
        SEEN(made == (why != NEW_SCREEN));
        if (!made)
            continue;
        if (brought != (brings ? 2 : 0))
            fprintf(stderr, "a fire left behind, case %d: %d brought back\n", why, brought);
        SEEN(brought == (brings ? 2 : 0));
        if (why == BLOTS) { /* in their turn */
            SEEN(shows(6, moved(b[0], -0.9f, 0.0f)));
            SEEN(shows(7, moved(b[1], -0.9f, 0.0f)));
            SEEN(shows(8, moved(b[2], -0.9f, 0.0f)));
            SEEN(shows(9, moved(b[3], -0.9f, 0.0f)));
        }
    }
    may_bring = 0;
}

/* A great many at once: no more than BLOTS_MOST. */
static void blots_many(void)
{
    may_bring = 1;
    fresh("many blots are left behind");
    for (int f = 0; f < 2; f++) {
        camera = spot(0.0f, f ? -1.8f : 0.0f, 0.0f, 0.0f);
        for (uint64_t k = 0; k < BLOTS_MOST / 2 + 6; k++)
            (f ? tell_undrawn(300 + k) : draw_spark(piece(SPARE, -9.0f, 0.0f), 300 + k, 0));
        for (uint64_t k = 1; k <= 200; k++)
            draw_owned(limb(STONE), k, 0, 7, spot(0.0f, 0.0f, 0.0f, 10.0f));
        for (uint64_t k = BLOTS_MOST / 2 + 6; k < BLOTS_MOST + 12; k++)
            (f ? tell_undrawn(300 + k) : draw_spark(piece(SPARE, -9.0f, 0.0f), 300 + k, 0));
        draw_owned(limb(STONE), 201, 0, 7, spot(0.0f, 0.0f, 0.0f, 10.0f));
        SEEN(end() == f);
    }
    SEEN(brought == BLOTS_MOST);
    may_bring = 0;
}

/* None where the view left more of the level behind than comes back: a
 * flame would be there without its torch. Nor when what was told of is as
 * much as the game tells, whatever became of it. */
static void blots_level(void)
{
    Spot w = spot(0.0f, 0.0f, 0.0f, 10.0f), at = on(w, spot(0.0f, -9.3f, 0.0f, 0.0f));

    may_bring = 1;
    for (int c = 0; c < 4; c++) {
        uint64_t n = c == 0 ? LEFT_MOST - 1 : c == 1 ? LEFT_MOST : c == 2 ? LEFT_MOST + 6 : LEFT_MOST;
        int first = c == 1; /* the blots before the level's pieces, or after */
        fresh("blots and much of the level are left behind");
        for (int f = 0; f < 2; f++) {
            camera = spot(0.0f, f ? -1.8f : 0.0f, 0.0f, 0.0f);
            for (uint64_t k = 1; k <= 6; k++)
                draw_owned(limb(STONE), k, 0, 7, w);
            for (int turn = 0; turn < 2; turn++) {
                if ((turn == 0) == first)
                    for (uint64_t k = 0; k < 2; k++)
                        (f ? tell_undrawn(900 + k) : draw_spark(piece(SPARE, -9.0f, 0.0f), 900 + k, 0));
                else
                    for (uint64_t k = 0; k < n; k++)
                        (f ? tell_left(100 + k, c == 3 ? 8 : 7, at) : draw_owned(limb(SPARE), 100 + k, 0, 7, at));
            }
            see_through = 1;
            draw_owned(limb(GLOW), 20, 0, 7, w);
            see_through = 0;
            SEEN(end() == f);
        }
        if (brought != (c == 0 ? LEFT_MOST + 1 : c == 3 ? 0 : LEFT_MOST))
            fprintf(stderr, "blots and the level, case %d: %d brought back\n", c, brought);
        SEEN(brought == (c == 0 ? LEFT_MOST + 1 : c == 3 ? 0 : LEFT_MOST));
    }
    may_bring = 0;
}

/* Which draws went with the scene in the last picture says nothing of this
 * one's: the letters of a line the highlight moved to stay on it, and with
 * more draws than ever before nothing is read past the marks' end. */
static void last_scene(void)
{
    Piece a[2], b[2];

    a[0] = letter(PIXELS, 0, 100.0f, 100.0f);
    a[1] = letter(PIXELS, 0, 110.0f, 100.0f);
    b[0] = letter(PIXELS, 0, 100.0f, 130.0f);
    b[1] = letter(PIXELS, 0, 110.0f, 160.0f);
    fresh("the last picture's scene");
    frame(a, 2);
    SEEN(end() == 0);
    memset(&scene_move, 0, sizeof(scene_move));
    scene_move.r[0][0] = scene_move.r[1][1] = scene_move.r[2][2] = 1.0f;
    memset(scene_ok, 1, scene_cap);
    frame(b, 2);
    SEEN(end() == 1);
    SEEN(shows(0, b[0]));
    SEEN(shows(1, b[1]));

    fresh("more draws than the last picture's marks");
    for (int f = 0; f < 2; f++) {
        for (int i = 0; i < 1500; i++)
            draw(letter(MENU, i % 8, 10.0f * (float)(i % 60), 16.0f * (float)(i / 60 + f)));
        SEEN(end() == f);
    }
}

int main(void)
{
    gdl_config.interpolate = 1;
    for (on_render_thread = 0; on_render_thread < 2; on_render_thread++) {
        H.state = 0; /* the helper not tried yet */
        moving();
        teleported();
        cut();
        another_order();
        tiles();
        pan();
        crowd();
        stripped_afresh();
        text();
        scrolling();
        streamed();
        freed();
        as_the_frame();
        none_made();
        busy_frame();
        turned();
        slices();
        spun();
        scrolled_on();
        lookalikes();
        joints_hold();
        two_poses();
        loose();
        view_jumps();
        left_behind();
        left_many();
        new_screen();
        other_corners();
        leaps();
        known_text();
        known_sparks();
        blots_left();
        blots_many();
        blots_level();
        last_scene();
        SEEN((H.state > 0) == on_render_thread);
        gdl_interp_stop();
    }
    if (failures) {
        fprintf(stderr, "interp: %d check(s) failed\n", failures);
        return 1;
    }
    printf("interp: ok\n");
    return 0;
}

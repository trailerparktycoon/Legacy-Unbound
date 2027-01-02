/* The order see-through things are drawn in: the farthest first, and those at
 * one distance in the scene tree's order.
 *
 * mb_objects.c fills the list as it walks the tree and sorts it by distance.
 * Its qsort leaves things at one distance wherever its steps took them, and
 * those depend on all the rest of the list: a spark that comes or goes
 * elsewhere, or an enemy that moves, turned the order of two boards round
 * that stood still, and so how they looked. The tree's order is the level
 * data's and the game's own: the same on every platform and every player's
 * console, and two things keep theirs whatever else is in the list.
 *
 * One thing sets that order aside (sort_group): two pieces at one distance
 * that are flat as they are seen, one wholly behind the other. See-through
 * pieces write their depth, so the front one drawn first cuts its soft edges
 * out of the one behind: a slime splash cut into the next, and light showed
 * along the beams of a bridge. The one behind goes first. Pieces that cross
 * or bend have no such order and keep the tree's.
 *
 * Only the list to draw from changes, which nothing in the game reads. */
#include <math.h>
#include <string.h>

#include "gdl_gamemath.h"
#include "gdl_platform.h"
#include "mb/mb_objects.h"
#include "mb/mb_pbview.h"
#include "mb/mb_window.h"

void qsort(void *base, unsigned int num, unsigned int width, int (*cmp)(const void *, const void *));

#define MOST 0x400 /* sort_objects, the longer of the two lists */

typedef struct {
    float distsq;
    int at; /* in the list as the walk made it */
} Key;

extern window *lbl_00B891C4; /* the camera, mb_objects.c */

#define GROUP 32          /* most things at one distance that are looked at */
#define TRIANGLES 32      /* most of a model that is looked at */
#define SHEETS 4          /* most planes they lie in, each side its own */
#define CORNERS 16        /* most of a sheet's corners */
#define WORDS 1024        /* longest model that is looked at */
#define UNIT (1 / 128.0f) /* a model's own grid, sDrawGeom */
#define BENT (4 * UNIT)   /* farthest a flat piece's corner is off its plane */
#define APART (UNIT / 2)  /* least that a piece behind another is off its plane */
#define EDGE_ON 0.02f     /* sine of the view onto a plane, a degree or so */

extern unsigned int lbl_0012F964[3]; /* SetCullMode's table, pb_objects.c */
#define CULL_CCW 0x901               /* D3DCULL_CCW */

/* Triangles of a model in one plane that are seen from one side of it. */
typedef struct {
    int n;
    int tri[3]; /* the corners of the largest: clockwise, seen from that side */
    float at[CORNERS][3];
} Sheet;

/* A model as a few sheets, none when it isn't that simple. All is drawn from
 * one side only: the two rails of a bridge are two models, each the inside of
 * one rail and the outside of the other, and what is seen of either is flat.
 * A model's points never change, so they are read once; sum tells another
 * model loaded at its address. */
typedef struct {
    const ROMOBJECT *obj;
    unsigned sum;
    int n;
    Sheet sheet[SHEETS];
} Flat;

typedef struct {
    float at[3][3]; /* clockwise from where it is seen */
    float normal[3], size;
} Triangle;

/* A thing of the group where it stands now. */
typedef struct {
    int n; /* corners of the one sheet that faces the camera, 0: not flat */
    const float (*at)[3];
    float normal[3], off; /* its plane, the camera on the side above 0 */
    float lo[2], hi[2];   /* on the screen */
    float placed[SHEETS][CORNERS][3];
} Piece;

static float dot(const float *a, const float *b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static float cross_of(float *out, const float *o, const float *a, const float *b)
{
    float u[3], v[3];
    int k;

    for (k = 0; k < 3; k++)
        u[k] = a[k] - o[k], v[k] = b[k] - o[k];
    out[0] = u[1] * v[2] - u[2] * v[1];
    out[1] = u[2] * v[0] - u[0] * v[2];
    out[2] = u[0] * v[1] - u[1] * v[0];
    return (float)sqrt(dot(out, out));
}

typedef struct {
    unsigned short QWC, TexIdx, LMIdx;
    short LodK;
} SubObject; /* SUBOBJECT, pb_objects.c */

static const unsigned *next_geom(const ROMOBJECT *o, const unsigned *g, int s)
{
    return g + 4 * (s ? ((const SubObject *)o->SubObjPtr)[s - 1].QWC : o->SubObj0_QWC);
}

/* The triangles of one part as sDrawGeom and sFlushVertBuffer make them: its
 * strips, each cut where a corner says so, and which side each is seen from.
 * Returns how many there are by now, -1: too many. */
static int triangles(Triangle *t, int count, const unsigned *g)
{
    unsigned off = 2, size = (g[0] & 0xffff) * 4 + 4;

    while (off < size && g[off]) {
        unsigned n = g[off + 1], form, j, start = 0;
        int front = *(const float *)&g[off + 3] != 1.0f; /* the first corner's */
        const void *v = &g[off + 6];
        const unsigned short *nrm;

        off += 5;
        form = g[off] >> 24;
        off += form == 0x69 ? ((n * 48 + 0x4f) >> 5) + 1 : form == 0x6a ? ((n * 24 + 0x37) >> 5) + 1 : n * 3 + 4;
        nrm = (const unsigned short *)&g[off + 1];
        for (j = 2; j < n; j++) {
            Triangle *to = &t[count];
            int c, k, style, turned;

            if (nrm[j - 1] >> 15 && j - 1 - start > 1)
                start = j - 2;
            if (nrm[j] >> 15 && j - start > 1)
                continue; /* the strip ended before this corner */
            if (count == TRIANGLES)
                return -1;
            style = (start & 1 ? !front : front) + 1;
            turned = ((j - 2 - start) & 1) != (lbl_0012F964[style] != CULL_CCW);
            for (c = 0; c < 3; c++)
                for (k = 0; k < 3; k++) {
                    unsigned i = (j - 2 + (unsigned)(turned && c ? 3 - c : c)) * 3 + (unsigned)k;

                    to->at[c][k] = UNIT * (float)(form == 0x69   ? ((const short *)v)[i]
                                                  : form == 0x6a ? ((const signed char *)v)[i]
                                                                 : ((const int *)v)[i]);
                }
            to->size = cross_of(to->normal, to->at[0], to->at[1], to->at[2]);
            count += to->size > UNIT * UNIT; /* a strip's turn has none */
        }
        off += ((n * 16 + 0x1f) >> 5) + 1; /* normals */
        if ((g[off] & 0xfff) == 3)
            off += ((n * 16 + 0x1f) >> 5) + 1; /* colours */
        form = g[off] >> 24;
        off += form == 0x6d ? n * 2 + 1 : form == 0x66 ? ((n * 16 + 0x1f) >> 5) + 1 : n + 1;
        off++;
    }
    return count;
}

/* Whether t is in the plane of the triangle of and seen from the same side. */
static int in_plane(const Triangle *of, const Triangle *t)
{
    int c;

    if (dot(of->normal, t->normal) <= 0.0f)
        return 0;
    for (c = 0; c < 3; c++)
        if (fabs(dot(of->normal, t->at[c]) - dot(of->normal, of->at[0])) > BENT * of->size)
            return 0;
    return 1;
}

/* The triangles as sheets, each round the largest left. */
static void flatten(Flat *f, Triangle *t, int count)
{
    int i, c, k, big;

    while (count) {
        Sheet *s = &f->sheet[f->n];
        Triangle of;

        for (big = 0, i = 1; i < count; i++)
            if (t[i].size > t[big].size)
                big = i;
        if (f->n == SHEETS) {
            f->n = 0;
            return;
        }
        f->n++;
        of = t[big];
        t[big] = t[0], t[0] = of; /* its corners are the first three */
        s->n = 0;
        for (i = k = 0; i < count; i++) {
            if (!in_plane(&of, &t[i])) {
                t[k++] = t[i];
                continue;
            }
            for (c = 0; c < 3; c++) {
                int j;

                for (j = 0; j < s->n && memcmp(s->at[j], t[i].at[c], sizeof(s->at[0])) != 0; j++)
                    ;
                if (j == CORNERS) {
                    f->n = 0;
                    return;
                }
                if (i == 0)
                    s->tri[c] = j;
                if (j == s->n)
                    memcpy(s->at[s->n++], t[i].at[c], sizeof(s->at[0]));
            }
        }
        count = k;
    }
}

static const Flat *flat_model(const ROMOBJECT *o)
{
    static Flat kept[256];
    static Triangle t[TRIANGLES];
    Flat *f = &kept[((size_t)o / sizeof(*o)) % 256];
    const unsigned *g = o->DataPtr;
    unsigned sum = 2166136261u, words = 0, i;
    int s, count = 0;

    for (s = 0; s < o->SubObjCnt; g = next_geom(o, g, s), s++) {
        unsigned size = (g[0] & 0xffff) * 4 + 4;

        if ((words += size) > WORDS)
            return 0;
        for (i = 0; i < size; i++)
            sum = (sum ^ g[i]) * 16777619u;
    }
    if (f->obj == o && f->sum == sum)
        return f->n ? f : 0;
    f->obj = o;
    f->sum = sum;
    f->n = 0;
    for (s = 0, g = o->DataPtr; s < o->SubObjCnt; g = next_geom(o, g, s), s++)
        if ((count = triangles(t, count, g)) < 0)
            return 0;
    flatten(f, t, count);
    return f->n ? f : 0;
}

/* Widen a piece's place on the screen by a ball round a point. */
static void cover(Piece *p, const float *at, float r)
{
    float(*m)[4] = MBV_CWIN_P->world_screen;
    float c[4], far_[4];
    int k;

    for (k = 0; k < 4; k++) {
        c[k] = at[0] * m[0][k] + at[1] * m[1][k] + at[2] * m[2][k] + m[3][k];
        far_[k] = r * (float)sqrt(m[0][k] * m[0][k] + m[1][k] * m[1][k] + m[2][k] * m[2][k]);
    }
    for (k = 0; k < 2; k++) {
        float near_w = c[3] - far_[3], lo = c[k] - far_[k], hi = c[k] + far_[k];

        if (near_w < 0.01f) { /* beside the camera or behind it: anywhere */
            p->lo[k] = -1e30f, p->hi[k] = 1e30f;
            continue;
        }
        lo /= lo < 0.0f ? near_w : c[3] + far_[3];
        hi /= hi > 0.0f ? near_w : c[3] + far_[3];
        if (lo < p->lo[k])
            p->lo[k] = lo;
        if (hi > p->hi[k])
            p->hi[k] = hi;
    }
}

/* Which way round clockwise on the screen is in the world: with it, a
 * triangle's normal points at the camera or away. Screen rows go down. */
static float handed(void)
{
    float(*m)[4] = MBV_CWIN_P->world_screen;

    return m[0][0] * (m[1][1] * m[2][3] - m[1][3] * m[2][1]) - m[0][1] * (m[1][0] * m[2][3] - m[1][3] * m[2][0]) +
           m[0][3] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
}

static void place_piece(Piece *p, const ViewObject *v)
{
    const ROMOBJECT *o = v->node && v->node->type == 2 ? (const ROMOBJECT *)v->node->data.p : 0;
    const Flat *f = 0;
    const float *eye = lbl_00B891C4->worldcammat[3];
    float len, hand, most = 0.0f;
    int i, k, s, faces = 0, unsure = 0;

    p->n = 0;
    p->lo[0] = p->lo[1] = 1e30f;
    p->hi[0] = p->hi[1] = -1e30f;
    if (o && o->SubObjCnt > 0 && !((MBV_MODEL *)pbg->model_p)->info[v->node->index >> 16].unready)
        f = flat_model(o);
    if (!f) {
        for (i = 0; i < 3; i++)
            if ((len = (float)sqrt(dot(v->mat[i], v->mat[i]))) > most)
                most = len;
        if (o)
            cover(p, v->mat[3], o->BndRad * most);
        else
            p->lo[0] = p->lo[1] = -1e30f, p->hi[0] = p->hi[1] = 1e30f;
        return;
    }
    hand = handed();
    for (s = 0; s < f->n; s++) {
        const Sheet *h = &f->sheet[s];
        float(*at)[3] = p->placed[s];
        float normal[3], to[3], toward;
        int sure;

        for (i = 0; i < h->n; i++)
            for (k = 0; k < 3; k++)
                at[i][k] = h->at[i][0] * v->mat[0][k] + h->at[i][1] * v->mat[1][k] + h->at[i][2] * v->mat[2][k] + v->mat[3][k];
        len = cross_of(normal, at[h->tri[0]], at[h->tri[1]], at[h->tri[2]]);
        if (!(len > 0.0f))
            continue; /* scaled away to a line */
        for (k = 0; k < 3; k++) {
            normal[k] /= hand > 0.0f ? -len : len;
            to[k] = eye[k] - at[h->tri[0]][k];
        }
        toward = dot(normal, to);
        sure = fabs(toward) > EDGE_ON * (float)sqrt(dot(to, to));
        unsure += !sure;
        if (sure && toward < 0.0f)
            continue; /* its other side: not drawn */
        faces++;
        for (i = 0; i < h->n; i++)
            cover(p, at[i], 0.0f);
        p->at = (const float(*)[3])at;
        p->n = h->n;
        memcpy(p->normal, normal, sizeof(normal));
        p->off = dot(normal, at[h->tri[0]]);
    }
    if (faces != 1 || unsure)
        p->n = 0;
}

/* The side of a's plane that all of b is on: 1 the camera's, -1 the far one,
 * 0 neither. */
static int side(const Piece *a, const Piece *b)
{
    int i, near_ = 0, beyond = 0;

    for (i = 0; i < b->n; i++) {
        float d = dot(a->normal, b->at[i]) - a->off;

        near_ += d > APART;
        beyond += d < -APART;
    }
    return near_ == b->n ? 1 : beyond == b->n ? -1 : 0;
}

/* Is b, which the tree has after a, wholly behind it? Neither when the
 * camera looks along one of them, or stands between the two. */
static int is_behind(const Piece *a, const Piece *b)
{
    int of_a, of_b;

    if (!a->n || !b->n)
        return 0;
    of_a = side(a, b);
    of_b = side(b, a);
    return of_a <= 0 && of_b >= 0 && of_a != of_b;
}

/* Things at one distance, in the tree's order: a flat piece wholly behind
 * another that it meets on the screen goes before it. All other pairs that
 * meet keep their order; if that cannot be had for all, nothing changes. */
static void sort_group(Key *key, const ViewObject *list, int count)
{
    static Piece piece[GROUP];
    Key was[GROUP];
    unsigned first[GROUP] = {0}, done = 0; /* which must be drawn before each */
    int i, j, flats = 0, turned = 0;

    if (count < 2 || count > GROUP)
        return;
    for (i = 0; i < count; i++) {
        place_piece(&piece[i], &list[key[i].at]);
        flats += piece[i].n != 0;
    }
    if (flats < 2)
        return;
    for (i = 0; i < count; i++)
        for (j = i + 1; j < count; j++) {
            const Piece *a = &piece[i], *b = &piece[j];

            if (a->lo[0] >= b->hi[0] || b->lo[0] >= a->hi[0] || a->lo[1] >= b->hi[1] || b->lo[1] >= a->hi[1])
                continue;
            if (is_behind(a, b))
                first[i] |= 1u << j, turned = 1;
            else
                first[j] |= 1u << i;
        }
    if (!turned)
        return;
    memcpy(was, key, (size_t)count * sizeof(was[0]));
    for (i = 0; i < count; i++) {
        for (j = 0; j < count && (done >> j & 1 || first[j] & ~done); j++)
            ;
        if (j == count) { /* round in a circle */
            memcpy(key, was, (size_t)count * sizeof(was[0]));
            return;
        }
        done |= 1u << j;
        key[i] = was[j];
    }
}

static int farther(const void *va, const void *vb)
{
    const Key *a = va, *b = vb;
    float d = b->distsq - a->distsq; /* CmpDist's, mb_objects.c */

    if (d > 0.0f)
        return 1;
    if (d < 0.0f)
        return -1;
    return a->at - b->at;
}

void gdl_blend_order(ViewObject *list, int count)
{
    static Key key[MOST];
    static ViewObject was[MOST];
    int i, end;

    gdl_draw_through();
    if (count < 2 || count > MOST)
        return;
    for (i = 0; i < count; i++) {
        key[i].distsq = list[i].distsq;
        key[i].at = i;
    }
    qsort(key, (unsigned)count, sizeof(key[0]), farther);
    for (i = 0; i < count; i = end) {
        for (end = i + 1; end < count && key[end].distsq == key[i].distsq; end++)
            ;
        sort_group(&key[i], list, end - i);
    }
    for (i = 0; i < count && key[i].at == i; i++)
        ;
    if (i == count)
        return;
    memcpy(was, list, (size_t)count * sizeof(was[0]));
    for (; i < count; i++)
        list[i] = was[key[i].at];
}

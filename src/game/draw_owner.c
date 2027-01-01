/* Whose the draws are, for the in-between pictures (GDL_INTERPOLATE):
 * every piece of a character, its shadow and each part of a level is an
 * object of the scene tree, a node, rigid and placed by one matrix. With
 * the node known, a piece goes from its own place in the frame before to
 * its own place in this one; by its looks alone it could take the place of
 * the same piece of the enemy beside it (d3d_interp.c, "Objects").
 *
 * Called round a node's draws (src/game/patches.txt, pbDrawObject). Only
 * reads what the game keeps. */
#include <math.h>
#include <stddef.h>
#include <stdint.h>

#include "gdl_netstate.h"
#include "gdl_platform.h"
#include "mb/mb_font.h"
#include "mb/pb_modules.h"
#include "shared/mb_node.h"
#include "shared/world.h"

int gdl_wide_held(const struct mbnode *node); /* wide_hold.c */

extern float CameraMatrix[4][4]; /* rows; takes a column (pb_objregs_whole.cpp, sDrawGeom) */

/* The game keeps its free nodes on a list and hands the last one freed out
 * first, so an enemy that appears can get the node of one that just went.
 * Each node made gets the next serial here, by the number the node keeps for
 * good: the new one is another object. No serial is given twice.
 *
 * Not part of the game's state: never saved with it, hashed or sent. When
 * the game goes back a few frames (rollback.c) a node can be again what it
 * was, so what each new one replaced is noted, and undone back to where the
 * slot was saved (gdl_owner_keep, gdl_owner_back, from netstate.c). A state
 * that comes whole (a resync's, the host's) makes every object another. */
#define NODES 0x3000
#define NOTES 4096 /* a power of two; a level's setup overruns it, a fight's 16 slots don't */

static uint32_t made[NODES], serial, all_from; /* none made since all_from: all_from */
static struct {
    uint32_t node, was;
} notes[NOTES];
static uint32_t nnotes, noted_from; /* notes ever, and the first since the last whole state */
static struct {
    uint32_t at;
    int ok;
} kept[GDL_NET_RING];

void gdl_owner_new_node(const struct mbnode *node)
{
    uint32_t n = node->id % NODES;

    notes[nnotes % NOTES].node = n;
    notes[nnotes++ % NOTES].was = made[n];
    made[n] = ++serial;
}

void gdl_owner_forget(void)
{
    int i;

    all_from = ++serial;
    noted_from = nnotes;
    for (i = 0; i < GDL_NET_RING; i++)
        kept[i].ok = 0;
}

void gdl_owner_keep(int slot)
{
    kept[slot].at = nnotes;
    kept[slot].ok = 1;
}

void gdl_owner_back(int slot)
{
    if (!kept[slot].ok || nnotes - kept[slot].at > NOTES || (int32_t)(nnotes - kept[slot].at) < 0 ||
        (int32_t)(kept[slot].at - noted_from) < 0) {
        gdl_owner_forget();
        return;
    }
    while (nnotes != kept[slot].at) {
        nnotes--;
        made[notes[nnotes % NOTES].node] = notes[nnotes % NOTES].was;
    }
}

static uint64_t object_id(const struct mbnode *node)
{
    uint32_t n = made[node->id % NODES];

    return (uint64_t)(n > all_from ? n : all_from) << 16 | node->id | 1ull << 63;
}

/* The joints told this frame, by the node's number: pbTreeTraverse's count. */
static uint32_t told[NODES], walk;

void gdl_owner_walk(void)
{
    walk++;
}

/* Tells of node, as what it carries needs it, and of all that carries it.
 * Where it is on its parent is its own matrix (PushMatrix, pb_tree.c). A
 * node turned to face the camera is told as if it weren't, in every frame
 * alike: only what it carries is put half way by it, never itself. */
static uint64_t tell_joint(const struct mbnode *node, int depth)
{
    uint32_t *t;
    uint64_t parent;
    float on[3][4];
    int r, c;

    if (!node || depth > 32)
        return 0;
    t = &told[node->id % NODES];
    if (*t == walk)
        return object_id(node);
    *t = walk;
    parent = tell_joint(node->parent, depth + 1);
    for (r = 0; r < 3; r++)
        for (c = 0; c < 4; c++)
            on[r][c] = node->mat[c][r] * (c < 3 && (node->flags & 8) ? node->scale[c] : 1.0f);
    gdl_draw_joint(object_id(node), parent, (const float(*)[4])on);
    return object_id(node);
}

static uint32_t drawn_in[NODES]; /* the frame each node was last drawn in, by its number */

/* mtx: node's place in the world, as it is drawn (a row times it); model:
 * the shape drawn. NULL node: the draws after are nobody's. */
void gdl_owner_draw(float (*mtx)[4], const struct mbnode *node, const void *model)
{
    float world[3][4], cam[3][4];
    uint64_t parent;
    int r, c;

    if (!gdl_draw_owners())
        return;
    if (!node || !mtx) {
        gdl_draw_owner(0, 0, 0, NULL, NULL);
        return;
    }
    drawn_in[node->id % NODES] = gdl_draw_owners();
    parent = tell_joint(node->parent, 0);
    for (r = 0; r < 3; r++)
        for (c = 0; c < 4; c++) {
            world[r][c] = mtx[c][r];
            cam[r][c] = r == 2 ? -CameraMatrix[r][c] : CameraMatrix[r][c]; /* sDrawGeom turns z round */
        }
    gdl_draw_owner(object_id(node), parent, (uintptr_t)model, (const float(*)[4])world, (const float(*)[4])cam);
}

/* Whether node is a piece of the level itself: the node of one of its own
 * objects. Being under the level's root isn't enough, as enemies and heroes
 * ride on its moving pieces (MBNodeSetParent). */
static int of_level(const struct mbnode *node)
{
    static uint16_t piece[NODES]; /* which one it was the last time, or a guess */
    const struct mbnode *up = node;
    int i, depth;

    for (depth = 0; up && up != WorldRoot && depth < 32; depth++)
        up = up->parent;
    if (!up || up != WorldRoot || !WorldInfo.wobjs)
        return 0;
    i = piece[node->id % NODES];
    if (i < WorldInfo.nwobjs && WorldInfo.wobjs[i].nodeptr == node)
        return 1;
    for (i = 0; i < WorldInfo.nwobjs; i++)
        if (WorldInfo.wobjs[i].nodeptr == node) {
            piece[node->id % NODES] = (uint16_t)i;
            return 1;
        }
    return 0;
}

/* node, at mtx, wasn't drawn for being outside the view (pbRenderNode): told
 * when it is a piece of the level the frame before drew. An enemy, an item
 * or an effect never is, nor what is held back on a wide picture, which
 * pbRenderNode can't tell from what is outside the view (wide_hold.c). A view that turns fast leaves a wall behind that
 * half way is still at the screen's edge. No more than a few dozen a frame:
 * what a jump of the camera leaves behind isn't half way either. */
#define LEFT_MOST 64

void gdl_owner_left(float (*mtx)[4], const struct mbnode *node)
{
    static uint32_t frame, n;
    uint32_t f = gdl_draw_owners();
    float world[3][4];
    int r, c;

    if (!f || drawn_in[node->id % NODES] + 1u != f || f == 1)
        return;
    if (f != frame)
        frame = f, n = 0;
    if (n >= LEFT_MOST || gdl_wide_held(node) || !of_level(node))
        return;
    n++;
    for (r = 0; r < 3; r++)
        for (c = 0; c < 4; c++)
            world[r][c] = mtx[c][r];
    gdl_draw_left(object_id(node), (uintptr_t)node->data.p, (const float(*)[4])world);
}

static uint64_t mix(uint64_t h, uint64_t v)
{
    h = (h ^ v) * 0x9E3779B97F4A7C15ull;
    return h ^ h >> 29;
}

/* Before a particle of node's is drawn. The game keeps an emitter's
 * particles in a ring whose slots are used again at once, so the slot alone
 * would take a flame just born for the one that went out there. what: the
 * way it was sent and from where, drawn when it was born; born: the tick,
 * the clock now less its age. None of it changes while it lives. Only read:
 * nothing is kept with the particle, whose memory is the game's state. Told
 * wrong it is only one born since. */
void gdl_owner_particle(const struct mbnode *node, unsigned slot, unsigned what, unsigned born)
{
    float cam[3][4];
    uint64_t h;
    int r, c;

    if (!gdl_draw_owners())
        return;
    for (r = 0; r < 3; r++)
        for (c = 0; c < 4; c++)
            cam[r][c] = r == 2 ? -CameraMatrix[r][c] : CameraMatrix[r][c]; /* DrawPsysSub turns z round too */
    h = mix(mix(mix(object_id(node), slot), what), born);
    gdl_draw_particle(3ull << 62 | h >> 2, tell_joint(node, 0), (const float(*)[4])cam);
}

/* ---- Text and pictures on the screen ----
 *
 * They have no node, and one "Off" of a menu looks like the next: when the
 * cursor moved, letters were drawn half way between two lines. A piece is
 * known by what it says (a text's letters, all of them) or, a picture, by its
 * record and what that shows, and by where it was: the same one is near its
 * old place, or goes on as fast as it went, as a title that slides in does.
 * One that is further off is another, and is drawn where it is. The game
 * uses a record again when the screen changes: another picture, or the same
 * one much larger, isn't the one before (a loading picture was drawn half
 * its size in a corner). */
#define FLATS 1024
#define NEAR_BY 12.0f /* of the game's 640x480: less than a line of any menu */

typedef struct Flat {
    uint64_t key, id;
    float x, y, vx, vy; /* and how it came there from the nearest like it */
    float w, h;         /* a picture's size; 0: a text */
} Flat;

static Flat flats[2][FLATS];
static int nflats[2], this_flats;
static unsigned flats_frame;
static uint64_t last_id;

/* Of a size: grown or shrunk by an eighth at most, as one that zooms does. */
static int like_size(float a, float b)
{
    return fabsf(a - b) * 8.0f <= (a > b ? a : b);
}

static uint64_t flat_id(uint64_t key, float x, float y, float w, float h)
{
    unsigned frame = gdl_draw_owners();
    const Flat *was = NULL;
    Flat *f;
    float best = 0.0f;
    int i;

    if (frame != flats_frame) {
        this_flats ^= 1;
        nflats[this_flats] = 0;
        if (frame != flats_frame + 1)
            nflats[this_flats ^ 1] = 0;
        flats_frame = frame;
    }
    if (nflats[this_flats] == FLATS)
        return ++last_id;
    for (i = 0; i < nflats[this_flats ^ 1]; i++) {
        const Flat *o = &flats[this_flats ^ 1][i];
        float d = (o->x - x) * (o->x - x) + (o->y - y) * (o->y - y);
        if (o->key == key && like_size(o->w, w) && like_size(o->h, h) && (!was || d < best))
            was = o, best = d;
    }
    f = &flats[this_flats][nflats[this_flats]++];
    f->key = key;
    f->x = x;
    f->y = y;
    f->w = w;
    f->h = h;
    f->vx = was ? x - was->x : 0.0f;
    f->vy = was ? y - was->y : 0.0f;
    f->id = 0;
    if (was) {
        float ax = f->vx - was->vx, ay = f->vy - was->vy;
        if (best <= NEAR_BY * NEAR_BY || ax * ax + ay * ay <= best / 16.0f)
            f->id = was->id;
    }
    for (i = 0; f->id && i < nflats[this_flats] - 1; i++) /* taken: two on one place (a text and its shadow) */
        if (flats[this_flats][i].id == f->id)
            f->id = 0;
    if (!f->id)
        f->id = ++last_id;
    return f->id;
}

#define FLAT_IDS (1ull << 62) /* a node's have the bit above, a particle's both */

/* Before a letter of msg is drawn: letter, its place in the text. */
void gdl_owner_letter(const struct FontMessage *msg, int letter)
{
    static const struct FontMessage *now;
    static unsigned frame;
    static uint64_t text;
    unsigned f = gdl_draw_owners();
    const unsigned char *s;
    uint64_t h;

    if (!f)
        return;
    if (now != msg || frame != f) {
        h = mix(mix(msg->Flags, (uint64_t)msg->Font), (uint64_t)(int64_t)msg->AltTex);
        for (s = (const unsigned char *)msg->String; *s; s++)
            h = mix(h, *s);
        text = flat_id(h, (float)msg->X, (float)msg->Y, 0.0f, 0.0f);
        now = msg;
        frame = f;
    }
    gdl_draw_flat(FLAT_IDS | text << 12 | ((uint64_t)letter & 0xFFF));
}

/* Before a picture is drawn. one_frame: its record is this frame's only. */
void gdl_owner_blit(const struct blitinst *blit, int one_frame)
{
    const PBGLOBAL *g = pbg;
    uint64_t h;

    if (!gdl_draw_owners())
        return;
    h = one_frame ? (uint64_t)blit->flags : (uint64_t)(uintptr_t)blit;
    h = mix(mix(h, 1u), (uint64_t)(int64_t)blit->tex_idx);
    h = mix(mix(mix(mix(h, blit->s_left), blit->s_right), blit->t_top), blit->t_bot);
    gdl_draw_flat(FLAT_IDS | flat_id(h, (float)blit->x / g->blit_p->scale_x, (float)blit->y / g->blit_p->scale_y,
                                     (float)blit->width / g->blit_p->scale_x, (float)blit->height / g->blit_p->scale_y) << 12);
}

void gdl_owner_none(void)
{
    gdl_draw_flat(0);
}

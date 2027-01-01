/* Widescreen drawing beside the game's view tests (docs/pc-settings.md,
 * "What the game counts as on screen"). The game decides from its own
 * planes what wakes, spawns and runs; on a wide picture this file decides
 * only what is drawn, so the game plays the same at every aspect:
 *
 * - Models are culled against the wide picture's side planes, so nothing
 *   in the side strips pops in at the 4:3 edge, while the game's own tests
 *   stay 4:3 (src/game/game_wide.c), alone and in LAN sessions.
 * - An enemy outside the 4:3 view that the game keeps waiting there (its AI
 *   off, as enemy_ai_control leaves one out of range and off screen, or a
 *   barrel carrier that hasn't noticed anyone yet) is held back: on a 4:3
 *   screen it would be out of sight. It fades in once the game wakes it or
 *   it reaches the 4:3 view, and fades out if it goes back to waiting.
 *
 * Particle systems keep the game's planes (MBDrawPsysTest decides whether
 * one emits, and emitting draws on the game's rand). The alpha this file
 * gives a fading enemy's nodes is put back after the frame is drawn, and
 * so is the distance fade the draw (MBSetupObject) works out for a faded
 * node (flags 0x100400) that only the wide picture shows: the game reads
 * node alpha (MBTreeGetAlpha), and a 4:3 console never works out that
 * node's, so nothing the game reads changes (#14). At 4:3 none of it runs. */
#include <math.h>
#include <stdlib.h>

#include "gdl_wide.h"
#include "shared/enemy.h"
#include "shared/mb_node.h"

int MBWorldSphereVisible(float *center_w, float radius);
int gdl_sphere_clip_planes(const float *center_w, float radius, float sin_x, float cos_x);
void gdl_view_side_planes(float *sin_x, float *cos_x);
float gdl_game_wide_k(void);
float gdl_draw_wide_k(void);

extern int frame_main;

#define TRACKED 256     /* enemy slots followed */
#define MAX_NODES 2048  /* nodes held back or faded in one frame */
#define FADE_STEP 32    /* opacity per game frame: about 8 frames */
#define NODE_ALPHA 0x200 /* the node flag MBTreeSetAlpha sets */
#define AI_BARREL 0x12  /* move_logic18, the barrel carriers */
#define DIST_FADE 0x100400 /* the node flags MBSetupObject fades by distance */

static int drawing;              /* inside pbTreeTraverse with the wide planes */
static float draw_s, draw_c;     /* the picture's side planes */

static struct {
    struct mbnode *node;
    int opacity;                 /* 0..255 */
} track[TRACKED];
static int last_frame;

static struct mbnode *hidden[MAX_NODES];
static int nhidden;

static struct {
    struct mbnode *node;
    unsigned char alpha;
    unsigned int flags;
} saved[MAX_NODES];
static int nsaved;

/* The 4:3 planes from planes widened by k (gdl_wide_planes run back). */
static void unwiden(float *s, float *c, float k)
{
    double y = (double)*s * k, x = *c, r = sqrt(y * y + x * x);

    if (r > 0.0) {
        *s = (float)(y / r);
        *c = (float)(x / r);
    }
}

/* MBTreeSetAlpha's walk: the node, its children and, below the top, the
 * siblings that belong to the same subtree. */
static void walk(struct mbnode *node, int subtree, int opacity)
{
    if (!node)
        return;
    do {
        if (opacity == 0) {
            if (nhidden < MAX_NODES)
                hidden[nhidden++] = node;
        } else if (nsaved < MAX_NODES) {
            saved[nsaved].node = node;
            saved[nsaved].alpha = node->alpha;
            saved[nsaved].flags = node->flags;
            nsaved++;
            node->alpha = (unsigned char)((node->flags & NODE_ALPHA) ? node->alpha * opacity / 255 : opacity);
            node->flags |= NODE_ALPHA;
        }
        if (subtree && node->child && !(node->child->flags & 0x10))
            walk(node->child, 2, opacity);
        if (subtree != 2)
            return;
        do {
            node = node->next;
            if (!node)
                return;
        } while (node->flags & 0x10);
    } while (1);
}

static int cmp_ptr(const void *a, const void *b)
{
    const struct mbnode *x = *(struct mbnode *const *)a, *y = *(struct mbnode *const *)b;

    return x < y ? -1 : x > y;
}

/* Whether the game would keep this enemy out of sight on a 4:3 screen. */
static int held(const struct enemy *e, float s43, float c43)
{
    int idle = e->actual_dist > e->sight && !e->visactive;
    int waiting = e->algorithm == AI_BARREL && e->mode1 == 0;

    if (!idle && !waiting)
        return 0;
    return gdl_sphere_clip_planes(e->objgrp.attn_pos, e->rad + e->rad, s43, c43) != 0;
}

void gdl_wide_draw_begin(void)
{
    float kd = gdl_draw_wide_k(), kg, s43, c43;
    int i, n, steps;

    drawing = 0;
    nhidden = nsaved = 0;
    if (kd >= 1.0f)
        return;
    gdl_view_side_planes(&s43, &c43);
    kg = gdl_game_wide_k();
    if (kg < 1.0f)
        unwiden(&s43, &c43, kg);
    draw_s = s43;
    draw_c = c43;
    gdl_wide_planes(&draw_s, &draw_c, kd);
    drawing = 1;

    steps = frame_main - last_frame;
    last_frame = frame_main;
    if (steps < 0 || steps > 8)
        steps = 8;
    n = NumEnemies < TRACKED ? NumEnemies : TRACKED;
    for (i = 0; i < TRACKED; i++) {
        struct enemy *e = &enemies[i];
        int target;

        if (i >= n || !e->state || !e->objgrp.node) {
            track[i].node = NULL;
            continue;
        }
        target = held(e, s43, c43) ? 0 : 255;
        if (track[i].node != e->objgrp.node) {
            /* A new enemy in this slot: as the game shows it, or held. */
            track[i].node = e->objgrp.node;
            track[i].opacity = target;
        } else if (track[i].opacity < target) {
            track[i].opacity += FADE_STEP * steps;
            if (track[i].opacity > target)
                track[i].opacity = target;
        } else if (track[i].opacity > target) {
            track[i].opacity -= FADE_STEP * steps;
            if (track[i].opacity < target)
                track[i].opacity = target;
        }
        if (track[i].opacity < 255)
            walk(e->objgrp.node, 1, track[i].opacity);
    }
    if (nhidden > 1)
        qsort(hidden, nhidden, sizeof hidden[0], cmp_ptr);
}

void gdl_wide_draw_end(void)
{
    while (nsaved > 0) {
        nsaved--;
        saved[nsaved].node->alpha = saved[nsaved].alpha;
        saved[nsaved].node->flags = saved[nsaved].flags;
    }
    nhidden = 0;
    drawing = 0;
}

/* Whether node is held back in this frame: there, but not to be seen. */
int gdl_wide_held(const struct mbnode *node)
{
    return drawing && nhidden && bsearch(&node, hidden, nhidden, sizeof hidden[0], cmp_ptr) != NULL;
}

/* MBDrawObjectTest's view test. */
int gdl_wide_draw_visible(struct mbnode *node, float *center_w, float radius)
{
    if (!drawing)
        return MBWorldSphereVisible(center_w, radius);
    if (gdl_wide_held(node))
        return 0;
    if (gdl_sphere_clip_planes(center_w, radius, draw_s, draw_c) != 0)
        return 0;
    /* Drawn only because the picture is wide: MBSetupObject's distance
     * fade for it is the draw's alone, put back after the frame. */
    if ((node->flags & DIST_FADE) && nsaved < MAX_NODES && !MBWorldSphereVisible(center_w, radius)) {
        saved[nsaved].node = node;
        saved[nsaved].alpha = node->alpha;
        saved[nsaved].flags = node->flags;
        nsaved++;
    }
    return 1;
}

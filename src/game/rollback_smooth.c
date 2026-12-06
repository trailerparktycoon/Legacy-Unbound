/* Smoothing the pictures after a rollback (GDL_ROLLBACK_SMOOTH,
 * docs/rollback.md "Pictures after a go-back").
 *
 * A netplay frame runs ahead on predicted pads (rollback.c). When a real
 * pad differs, the game goes back and runs the frames again, undrawn, and
 * the next frame shown has every character where the real pads put it: a
 * remote player who started walking a few frames back jumps that far. So
 * at the go-back the characters' positions as the frame shown had them
 * are kept (the four players, then the enemies), and at the replays' end
 * each one's error, where it was shown less where it is, becomes an offset
 * it is drawn with (pbDrawObject, src/game/patches.txt): the character
 * shows where it was and slides into place, the offset keeping
 * GDL_ROLLBACK_SMOOTH percent of itself each frame shown (60: about a
 * fifth of a second). The in-between pictures (GDL_INTERPOLATE) blend the
 * frames as drawn, so they slide too.
 *
 * Only the draw reads it: the matrix a drawn object is moved by is a copy,
 * and nothing the game keeps changes, so its state and hashes are the same
 * with it on or off (ci.py's rollback jitter check runs with it on against
 * a run without rollback). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "shared/gamedefs.h"
#include "shared/enemy.h"
#include "shared/mb_node.h"
#include "shared/player.h"

#define SLOTS 260        /* the four players and the first 256 enemies */
#define MAX_JUMP 6.0f    /* world units: a larger correction is a respawn or a teleport, not slid */
#define MIN_OFF 0.004f   /* world units: an offset this small is done */
#define DEPTH 12         /* parents a drawn object's character is looked for among */

static int keep = -1;                   /* percent of an offset kept a frame; 0: off */
static float shown_pos[SLOTS][3];       /* at the go-back: where the frame shown had each */
static struct mbnode *shown_node[SLOTS];
static int shown_n = -1;                /* slots kept; -1: none */
static float off[SLOTS][3];             /* what each is drawn moved by */
static struct mbnode *off_node[SLOTS];  /* the model it is for */
static int active[SLOTS], nactive;      /* the slots with an offset */
static int log_on;
static struct {
    unsigned long long corrections, slid, dropped, drawn;
} st;

static void report(void)
{
    if (!st.corrections)
        return;
    printf("gdl: rollback smoothing: %llu go-backs, %llu characters slid into place, %llu jumps too large to "
           "slide, %llu objects drawn moved\n",
           st.corrections, st.slid, st.dropped, st.drawn);
    fflush(stdout);
}

static int on(void)
{
    if (keep < 0) {
        const char *e = getenv("GDL_ROLLBACK_SMOOTH");
        keep = e && *e ? atoi(e) : 60;
        if (keep < 0)
            keep = 0;
        if (keep > 95)
            keep = 95;
        log_on = getenv("GDL_ROLLBACK_SMOOTH_LOG") != NULL;
        if (keep)
            atexit(report);
    }
    return keep > 0;
}

static int slots(float (*pos)[3], struct mbnode **node)
{
    int n = 0, i;

    for (i = 0; i < 4; i++, n++) {
        memcpy(pos[n], players[i].objgrp.worldmat[3], sizeof(pos[n]));
        node[n] = players[i].objgrp.node;
    }
    for (i = 0; i < NumEnemies && n < SLOTS; i++, n++) {
        memcpy(pos[n], enemies[i].objgrp.worldmat[3], sizeof(pos[n]));
        node[n] = enemies[i].objgrp.node;
    }
    return n;
}

static void list_active(void)
{
    int i;

    nactive = 0;
    for (i = 0; i < SLOTS; i++)
        if (off_node[i])
            active[nactive++] = i;
}

/* rollback.c, at a go-back: the frame shown is the state now. A replay that
 * goes back again before it ends keeps the first. */
void gdl_smooth_shown(void)
{
    if (!on() || shown_n >= 0)
        return;
    shown_n = slots(shown_pos, shown_node);
}

/* rollback.c: nothing to slide from (the go-back failed, or the frame runs
 * again from its top with no replay). */
void gdl_smooth_cancel(void)
{
    shown_n = -1;
}

/* rollback.c, at the replays' end: the state is the frame shown, put right. */
void gdl_smooth_put_right(unsigned long long frame)
{
    static float now_pos[SLOTS][3];
    static struct mbnode *now_node[SLOTS];
    int n, i, k, slid = 0;
    float most = 0.0f;

    if (!on() || shown_n < 0)
        return;
    n = slots(now_pos, now_node);
    if (n > shown_n)
        n = shown_n;
    st.corrections++;
    for (i = 0; i < n; i++) {
        float e[3], d = 0.0f, o = 0.0f;
        if (!now_node[i] || now_node[i] != shown_node[i]) {
            off_node[i] = NULL; /* another character in the slot, or none */
            continue;
        }
        for (k = 0; k < 3; k++) {
            e[k] = shown_pos[i][k] - now_pos[i][k];
            d += e[k] * e[k];
        }
        if (d < MIN_OFF * MIN_OFF)
            continue;
        if (off_node[i] != now_node[i])
            memset(off[i], 0, sizeof(off[i]));
        for (k = 0; k < 3; k++) {
            off[i][k] += e[k];
            o += off[i][k] * off[i][k];
        }
        if (d > MAX_JUMP * MAX_JUMP || o > MAX_JUMP * MAX_JUMP) {
            off_node[i] = NULL;
            st.dropped++;
            continue;
        }
        off_node[i] = now_node[i];
        st.slid++;
        slid++;
        if (d > most)
            most = d;
    }
    shown_n = -1;
    list_active();
    if (log_on)
        printf("gdl: rollback smoothing: frame %llu: %d characters slide, the most %.2f units\n", frame, slid,
               sqrtf(most));
}

/* rollback.c, at each frame end: a frame shown (not a replay) wears the
 * offsets down. */
void gdl_smooth_frame_end(int replayed)
{
    int a, k, any = 0;

    if (replayed || !nactive)
        return;
    for (a = 0; a < nactive; a++) {
        int i = active[a];
        float o = 0.0f;
        for (k = 0; k < 3; k++) {
            off[i][k] *= (float)keep / 100.0f;
            o += off[i][k] * off[i][k];
        }
        if (o < MIN_OFF * MIN_OFF) {
            off_node[i] = NULL;
            any = 1;
        }
    }
    if (any)
        list_active();
}

typedef float GdlMat4[4];

/* pbDrawObject (src/game/patches.txt): the matrix to draw node with: mtx,
 * or a copy in tmp moved by the offset of the character it belongs to. */
GdlMat4 *gdl_rollback_draw_matrix(GdlMat4 *mtx, struct mbnode *node, GdlMat4 *tmp)
{
    int d, a;

    if (!nactive || !mtx)
        return mtx;
    for (d = 0; node && d < DEPTH; d++, node = node->parent)
        for (a = 0; a < nactive; a++) {
            int i = active[a];
            if (off_node[i] != node)
                continue;
            memcpy(tmp, mtx, sizeof(float[4][4]));
            tmp[3][0] += off[i][0];
            tmp[3][1] += off[i][1];
            tmp[3][2] += off[i][2];
            st.drawn++;
            return tmp;
        }
    return mtx;
}

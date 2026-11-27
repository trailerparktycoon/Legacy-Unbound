/* code\game\enemy.c, continued: 0x42790-0x42A40 (move_logic19). The active
 * stores go through an animinfo pointer: through e, cl hoists the recognized
 * test's cmp above the store. move_logic18 on is enemy.12b.c.
 * move_logic19 is a register-argument static (ii in ebx; statics.txt exports
 * it); the stand-ins before it and the do_ai stand-in after it only give cl
 * the original's conventions, and objfix drops them. */
#include "shared/gdl_static.h"
#include "shared/enemy.h"
#include "shared/item.h"
#include <math.h>
#include "shared/player.h"
#include "game/enemy.h"

#pragma auto_inline(off)

int do_ai(int ii);
int RandInt(int n);
void AudioGolemBorn(float *pos);
void AudioGolemSwing(float *pos);
void AudioEnemyWalk(struct enemy *e);

/* Stand-ins for the file's earlier register-argument statics, written only
 * so cl gives them the original's conventions; objfix drops these copies. */
extern unsigned int vb_elapsed;
float get_yaw(float *a, float *b);
void RequestEnemyAction(struct enemy *e, int action);

/* 64-bit builds (no objfix) declare the stand-ins instead, so the calls
 * reach the real functions (C, or the port's stubs). */
#ifndef _MSC_VER
void format_brain(int ii);
float get_face_ang(struct enemy *e, int mode);
void set_enemy_trans(struct enemy *e, float spd, float ang);
float turn_enemy_ang(struct enemy *e, float ang);
void do_enemy_move(int ii);
#else
static void format_brain(int ii)
{
    enemies[ii].prev_ai = enemies[ii].algorithm;
    enemies[ii].counter2 = RandInt(10);
}

static float get_face_ang(struct enemy *e, int mode)
{
    if (e->closest >= 0 && mode) {
        if (enemies[e->closest].visible > 2)
            return get_yaw(enemies[e->closest].trans, e->objgrp.worldmat[3]);
        return get_yaw(enemies[e->closest].dest, e->objgrp.worldmat[3]);
    }
    return e->ang;
}

static void set_enemy_trans(struct enemy *e, float spd, float ang)
{
    if (e->action == 1)
        return;
    RequestEnemyAction(e, spd < 1.25 ? 3 : 4);
    if (e->coll_pnum < 0)
        return;
    e->trans[0] += spd * ang;
    e->trans[2] += spd;
}

static float turn_enemy_ang(struct enemy *e, float ang)
{
    float spd;

    if (e->action >= 0x1c)
        return e->pyr[1];
    spd = e->rad;
    if (e->action % 7 == 4)
        spd *= 3.0;
    if (ang - e->pyr[1] > spd)
        return e->pyr[1] + spd;
    return ang;
}

static void do_enemy_move(int ii)
{
    int *p = &ii;

    enemies[*p].moved = 1;
}
#endif

GDL_STATIC void move_logic19(int ii)
{
    struct enemy *e = &enemies[ii];
    struct animinfo *ai = &e->atree.animinfo;

    if (!e->flag1) {
        if (e->closest >= 0 && e->actual_dist < e->sight && e->visactive) {
            e->flag1 = 1;
            AudioGolemBorn(e->objgrp.worldmat[3]);
        }
        if (!e->flag1) {
            ai->active = 0;
            return;
        }
    }
    ai->active = 1;
    if (!e->recognized || e->closest < 0) {
        e->algorithm = (ii & 1) + 5;
        do_ai(ii);
        return;
    }
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    e->ang = get_face_ang(e, 1);
    switch (e->mode1) {
    default:
        e->counter1 = 1;
        e->mode1++;
    case 1:
        RequestEnemyAction(e, 3);
        if (e->action == 3) {
            e->counter1 = RandInt(0x5a) + 0x1e;
            e->mode1++;
        }
        if (e->mode1 != 2)
            break;
    case 2:
        if (e->dead_end > 0)
            e->dead_end -= vb_elapsed;
        if (e->dead_end <= 0)
            set_enemy_trans(e, 1.0f, e->ang);
        e->counter1 -= vb_elapsed;
        if (e->counter1 <= 0 && e->daction == 3)
            e->daction = 0;
        if ((e->dead_end > 0 && e->area == 1) || !e->action)
            e->mode1 = 0;
    }
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
    if (e->action == 3) {
        if (e->dead_end > 0 && e->counter1 > 1)
            e->counter1 = 1;
        if ((e->prev_frame < 10.0 && e->atree.animinfo.frame >= 10.0) ||
            (e->prev_frame < 25.0 && e->atree.animinfo.frame >= 25.0))
            AudioEnemyWalk(e);
    }
    if (e->action == 0xc || e->action == 0xe || e->action == 0x10) {
        if (e->prev_frame < 2.0 && e->atree.animinfo.frame >= 2.0)
            AudioGolemSwing(e->objgrp.worldmat[3]);
    }
    e->prev_frame = e->atree.animinfo.frame;
}

/* Stand-in for the dispatcher after this range; objfix drops it. 64-bit
 * builds use the real do_ai (enemy.17.c). */
#ifdef _MSC_VER
int do_ai(int ii)
{
    struct enemy *e = &enemies[ii];

    e->trans[0] = 0;
    e->trans[1] = 0;
    e->trans[2] = 0;
    switch (e->algorithm) {
    case 19:
        move_logic19(ii);
        break;
    }
    return e->state ? 0 : -1;
}
#endif

#pragma auto_inline(on)

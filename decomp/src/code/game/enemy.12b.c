/* code\game\enemy.c, continued: 0x42A40-0x43210 (move_logic18 to move_logic15;
 * move_logic19 before it is the draft in enemy.12.c).
 * The move_logics are register-argument statics (statics.txt exports them);
 * the stand-ins before them and the do_ai stand-in after them only give cl
 * the original's conventions, and objfix drops them. format_brain's stand-in
 * calls out, as the real one does, so cl doesn't keep registers across it. */
#include "shared/gdl_static.h"
#include "shared/enemy.h"
#include "shared/item.h"
#include <math.h>
#include "shared/player.h"
#include "game/enemy.h"

#pragma auto_inline(off)

int do_ai(int ii);
float fqdist(float x, float y);
int RandInt(int n);
void AudioSuicideYell(float *pos);
void damage_enemy(struct enemy *e_ptr, float damage, int player, int type,
                  float *colpos, float *kbdir, int flag);

/* Stand-ins for the file's earlier register-argument statics, written only
 * so cl gives them the original's conventions; objfix drops these copies. */
extern unsigned int vb_elapsed;
extern float lbl_0011D418[];
/* SuicideBomber: the enemy slot move_logic18 clears when it blows up. */
extern int lbl_00BDB1C0;
/* NumLookouts (items.3.c names it by address too). */
extern int lbl_00BD13B0;
extern struct LOOKOUT Lookouts[];
float get_yaw(float *a, float *b);
void RequestEnemyAction(struct enemy *e, int action);

/* 64-bit builds (no objfix) declare the stand-ins instead, so the calls
 * reach the real functions (C, or the port's stubs). */
#ifndef _MSC_VER
void format_brain(int ii);
int FoundSuicideBomber(int ii);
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

static int FoundSuicideBomber(int ii)
{
    struct enemy *e = &enemies[ii];
    int sb = lbl_00BDB1C0;

    if (sb >= 0 && enemies[sb].state == 1 &&
        enemies[sb].actual_dist > e->sight && ii != sb &&
        !e->birth_style && e->dead_end <= 0) {
        float dx = enemies[sb].objgrp.worldmat[3][0] - e->objgrp.worldmat[3][0];
        float dz = enemies[sb].objgrp.worldmat[3][2] - e->objgrp.worldmat[3][2];

        if (dx * dx + dz * dz < 100.0f)
            return 1;
    }
    return 0;
}
#endif

#define PI 3.141592654
#define FIXANG(a) ((a) > PI ? (a) - 2 * PI : (a) <= -PI ? (a) + 2 * PI : (a))

#ifdef _MSC_VER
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

GDL_STATIC void move_logic18(int ii)
{
    struct enemy *e = &enemies[ii];
    float off = 0;
    int hit = e->dead_end > 0;
    float t;

    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    e->ang = e->closest >= 0
                 ? players[e->closest].mikey_dropped_flag > 2
                       ? get_yaw(players[e->closest].mikey_objgrp.worldmat[3],
                                 e->objgrp.worldmat[3])
                       : get_yaw(players[e->closest].objgrp.worldmat[3],
                                 e->objgrp.worldmat[3])
                 : e->ang;
    switch (e->mode1) {
    default:
        if (e->closest >= 0 && e->actual_dist <= e->sight) {
            e->mode1++;
            e->flag1 = 0x3c;
            e->flag2 = 0;
        }
        break;
    case 1:
        if (e->closest >= 0 && e->action != 4) {
            e->flag1 -= vb_elapsed;
            if (e->flag1 <= 0)
                RequestEnemyAction(e, 9);
        }
        if (e->action != 4)
            break;
        e->mode1++;
        AudioSuicideYell(e->objgrp.attn_pos);
    case 2:
        e->flag2 += vb_elapsed;
        if (!e->recognized || e->closest < 0) {
            e->algorithm = (ii & 1) + 5;
            do_ai(ii);
            return;
        }
        if (e->area == 2 && e->dead_end > 0)
            e->dead_end -= vb_elapsed;
        if (e->dead_end > 0) {
            if (e->counter1 < 16) {
                off = lbl_0011D418[e->counter1++];
                e->dead_end = 0;
            }
            t = off + e->ang;
            e->ang = t;
            e->ang = FIXANG(t);
        }
        if (e->dead_end <= 0 || fabs(e->ang - e->anghit) >= PI / 30) {
            e->dead_end = 0;
            set_enemy_trans(e, 1.5f, e->ang);
        }
    }
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
    if (e->moved)
        e->dead_end = 0;
    if (!(e->flag2 >= 240.0) && e->coll_pnum < 0) {
        if (!hit && e->dead_end > 0) {
            e->anghit = e->ang;
            e->counter1 = 0;
        }
        return;
    }
    lbl_00BDB1C0 = -1;
    damage_enemy(e, 999.0f, -2, 1, 0, 0, 0);
}

GDL_STATIC void move_logic16(int ii)
{
    struct enemy *e = &enemies[ii];
    float off = 0;
    int hit = e->dead_end > 0;
    float fa;
    float dy;

    if (FoundSuicideBomber(ii)) {
        e->algorithm = 0x18;
        do_ai(ii);
        return;
    }
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    fa = e->closest >= 0
             ? players[e->closest].mikey_dropped_flag > 2
                   ? get_yaw(players[e->closest].mikey_objgrp.worldmat[3],
                             e->objgrp.worldmat[3])
                   : get_yaw(players[e->closest].objgrp.worldmat[3],
                             e->objgrp.worldmat[3])
             : e->ang;
    e->ang = fa;
    if (e->closest >= 0) {
        dy = e->objgrp.worldmat[3][1] - players[e->closest].objgrp.worldmat[3][1];
        if (e->visactive && dy >= -10.0 && dy <= 10.0) {
            if (!e->flag1) {
                if (e->actual_dist <= e->sight * 0.6)
                    e->flag1 = 1;
            } else if (e->actual_dist > e->sight * 0.8) {
                e->flag1 = 0;
            } else if (e->dead_end > 0) {
                if (e->counter1 < 8) {
                    off = lbl_0011D418[e->counter1++];
                    e->dead_end = 0;
                } else {
                    e->flag1 = 0;
                }
            }
            if (e->flag2 > 0) {
                e->flag2 -= vb_elapsed;
            } else if (!e->flag1) {
                RequestEnemyAction(e, 0x18);
            } else {
                off = fa + off + PI;
                off = FIXANG(off);
                RequestEnemyAction(e, 0x16);
                if (e->action == 0x16 || e->action == 0x17)
                    set_enemy_trans(e, 0.8f, off);
                e->dead_end = 0;
            }
        }
    }
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
    if (e->moved)
        e->dead_end = 0;
    if (!hit && e->dead_end > 0) {
        e->anghit = e->ang;
        e->counter1 = 0;
    }
}

GDL_STATIC void move_logic15(int ii)
{
    struct enemy *e = &enemies[ii];
    float min;
    float d[3];
    float p[3];
    struct LOOKOUT *lp;
    float dist;
    int i, best;

    if (FoundSuicideBomber(ii)) {
        e->algorithm = 0x18;
        do_ai(ii);
        return;
    }
    if (e->closest >= 0 && e->close_dist <= e->sight * 0.8) {
        d[0] = players[e->closest].objgrp.worldmat[3][0] - e->objgrp.worldmat[3][0];
        d[2] = players[e->closest].objgrp.worldmat[3][2] - e->objgrp.worldmat[3][2];
        if (fqdist(d[0], d[2]) <= e->sight * 0.8) {
            e->algorithm = 0;
            do_ai(ii);
            e->mode1 = 0;
            return;
        }
    }
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    switch (e->mode1) {
    case 0:
        p[0] = e->objgrp.worldmat[3][0];
        p[1] = e->objgrp.worldmat[3][1];
        p[2] = e->objgrp.worldmat[3][2];
        best = -1;
        min = 100000.0f;
        for (i = 0; i < lbl_00BD13B0; i++) {
            if (Lookouts[i].next >= 0) {
                float dx = Lookouts[i].objgrp.worldmat[3][0] - p[0];
                float dy = Lookouts[i].objgrp.worldmat[3][1] - p[1];
                float dz = Lookouts[i].objgrp.worldmat[3][2] - p[2];

                dist = sqrt(dz * dz + dy * dy + dx * dx);
                if (dist < min) {
                    min = dist;
                    best = i;
                }
            }
        }
        e->flag1 = best;
        e->mode1 = 1;
    case 1:
        lp = &Lookouts[e->flag1];
        e->ang = get_yaw(lp->objgrp.worldmat[3], e->objgrp.worldmat[3]);
        d[0] = lp->objgrp.worldmat[3][0] - e->objgrp.worldmat[3][0];
        d[1] = lp->objgrp.worldmat[3][1] - e->objgrp.worldmat[3][1];
        d[2] = lp->objgrp.worldmat[3][2] - e->objgrp.worldmat[3][2];
        if (fabs(d[1]) < 4.0 && fqdist(d[0], d[2]) < 1.0)
            e->flag1 = lp->next;
    }
    set_enemy_trans(e, 1.0f, e->ang);
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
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
    case 15:
        move_logic15(ii);
        break;
    case 16:
        move_logic16(ii);
        break;
    case 18:
        move_logic18(ii);
        break;
    }
    return e->state ? 0 : -1;
}
#endif

#pragma auto_inline(on)

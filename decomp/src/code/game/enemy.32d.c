/* code\game\enemy.c, continued: 0x419C0-0x41CF0 (move_logic29). Non-matching
 * unit: the only difference left is that cl hoists the shared load of the yaw
 * temp above the flag1 == 1 test in the strafe angle, where the original
 * loads it in each arm (4 bytes, so later branches shift). move_logic29 is a
 * register-argument static (statics.txt exports it); the stand-ins before it
 * and the do_ai stand-in after it only give cl the original's conventions,
 * and objfix drops them. */
#include "shared/gdl_static.h"
#include "shared/enemy.h"
#include "shared/player.h"
#include "game/enemy.h"

#pragma auto_inline(off)

#define PI 3.141592654
#define FIXANG(a) ((a) > PI ? (a) - 2 * PI : (a) <= -PI ? (a) + 2 * PI : (a))

extern unsigned int vb_elapsed;
/* Strafe offsets, 8 of them (.rdata). */
extern float lbl_0011D418[];
/* SuicideBomber. */
extern int lbl_00BDB1C0;

int do_ai(int ii);
int RandInt(int n);
void RequestEnemyAction(struct enemy *e, int action);
void do_enemy_move(int ii);

/* 64-bit builds (no objfix) declare the stand-ins instead, so the calls
 * reach the real functions (C, or the port's stubs). */
#ifndef _MSC_VER
void format_brain(int ii);
int FoundSuicideBomber(int ii);
void set_enemy_trans(struct enemy *e, float spd, float ang);
float turn_enemy_ang(struct enemy *e, float ang);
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
#endif

GDL_STATIC void move_logic29(int i)
{
    struct enemy *e = &enemies[i];
    int flag;
    float offset;
    float diff;
    double a;

    offset = 0;
    flag = e->dead_end > 0;

    if (FoundSuicideBomber(i)) {
        e->algorithm = 0x18;
        do_ai(i);
        return;
    }
    if (e->closest >= 0 && e->actual_dist <= 6.0) {
        e->algorithm = 7;
        do_ai(i);
        return;
    }
    if (e->algorithm != e->prev_ai)
        format_brain(i);
    e->ang = e->closest >= 0
                 ? players[e->closest].mikey_dropped_flag > 2
                       ? get_yaw(players[e->closest].mikey_objgrp.worldmat[3],
                                 e->objgrp.worldmat[3])
                       : get_yaw(players[e->closest].objgrp.worldmat[3],
                                 e->objgrp.worldmat[3])
                 : e->ang;
    if (e->closest >= 0) {
        diff = e->objgrp.worldmat[3][1] -
               players[e->closest].objgrp.worldmat[3][1];
        if (e->visactive && diff >= -10.0 && diff <= 10.0) {
            if (e->flag1 == 0) {
                if (e->actual_dist <= 8.0)
                    e->flag1 = 1;
                if (e->actual_dist > 18.0)
                    e->flag1 = 2;
            } else {
                if (e->flag1 == 1) {
                    if (e->actual_dist > 10.0)
                        e->flag1 = 0;
                } else if (e->actual_dist <= 16.0) {
                    e->flag1 = 0;
                }
                if (e->flag1 && e->dead_end > 0) {
                    if (e->counter1 < 8) {
                        offset = lbl_0011D418[e->counter1++];
                        e->dead_end = 0;
                    } else {
                        e->flag1 = 0;
                    }
                }
            }
            if (e->flag2 > 0) {
                e->flag2 -= vb_elapsed;
            } else if (e->flag1 && e->area != 1) {
                if (e->flag1 == 1)
                    a = e->ang + offset + PI;
                else
                    a = e->ang + offset;
                set_enemy_trans(e, 0.8f, FIXANG(a));
                RequestEnemyAction(e, 3);
                e->dead_end = 0;
            } else if (e->org_lvl >= 3) {
                RequestEnemyAction(e, 0x10);
            } else {
                if (++e->counter2 & 1)
                    RequestEnemyAction(e, 0xc);
                else
                    RequestEnemyAction(e, 0xe);
            }
        }
    }
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(i);
    if (e->moved)
        e->dead_end = 0;
    if (!flag && e->dead_end > 0) {
        e->anghit = e->ang;
        e->counter1 = 0;
    }
}

/* Stand-in for the dispatcher after this range; objfix drops it. */
#ifdef _MSC_VER
int do_ai(int ii)
{
    if (enemies[ii].algorithm == 29)
        move_logic29(ii);
    return 0;
}
#endif

#pragma auto_inline(on)

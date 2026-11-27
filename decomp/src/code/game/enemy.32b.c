/* code\game\enemy.c, continued: 0x41830-0x419C0 (move_logic31). move_logic31
 * is a register-argument static (ii in edi; statics.txt exports it). The
 * stand-ins before it and the do_ai stand-in after it only give cl the
 * original's conventions (format_brain ii in eax, xlate31 and
 * turn_enemy_ang e in ecx), and objfix drops them. */
#include "shared/gdl_static.h"
#include "shared/enemy.h"
#include "shared/player.h"
#include <math.h>
#include "game/enemy.h"

#pragma auto_inline(off)

extern unsigned int vb_elapsed;
int RandInt(int n);
void RequestEnemyAction(struct enemy *e, int action);
int do_ai(int ii);

#ifndef _MSC_VER
void format_brain(int ii);
void xlate31(struct enemy *e, float spd);
float turn_enemy_ang(struct enemy *e, float ang);
void do_enemy_move(int ii);
#else
static void format_brain(int ii)
{
    enemies[ii].prev_ai = enemies[ii].algorithm;
    enemies[ii].counter2 = RandInt(10);
}

extern float FWRDVAL[45];

static void xlate31(struct enemy *e, float spd)
{
    float ang = e->ang;
    float dx, dz;

    if (ang != e->prev_dir) {
        e->xspd = sin(ang);
        e->zspd = cos(ang);
        e->prev_dir = ang;
    }
    dz = e->zspd * FWRDVAL[e->type] * spd;
    dx = e->xspd * FWRDVAL[e->type] * spd;
    e->trans[0] += dx;
    e->trans[2] += dz;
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

void do_enemy_move(int ii);
#endif

GDL_STATIC void move_logic31(int ii)
{
    struct enemy *e = &enemies[ii];
    float ang;
    int act;

    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    if (e->closest >= 0) {
        if (players[e->closest].mikey_dropped_flag > 2)
            ang = get_yaw(players[e->closest].mikey_objgrp.worldmat[3],
                          e->objgrp.worldmat[3]);
        else
            ang = get_yaw(players[e->closest].objgrp.worldmat[3],
                          e->objgrp.worldmat[3]);
    } else
        ang = e->ang;
    e->ang = ang;
    if (e->closest >= 0) {
        e->daction = 0;
        if (e->visactive) {
            act = e->action;
            if (act == 0xc || act == 0xd) {
                xlate31(e, 1.0f);
                e->flag2 = RandInt(30) + 30;
                if (e->actual_dist <= 7.5)
                    e->attack_index = e->closest;
            } else if (act == 0x10 || act == 0x11) {
                e->flag2 = RandInt(30) + 30;
            } else if (e->flag2 <= 0) {
                if (e->actual_dist <= 10.0)
                    RequestEnemyAction(e, 0xc);
                else
                    RequestEnemyAction(e, 0x10);
            } else if (act != 1) {
                e->flag2 -= vb_elapsed;
                xlate31(e, 0.5f);
            }
        }
    }
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
}

#ifdef _MSC_VER
int do_ai(int ii)
{
    struct enemy *e = &enemies[ii];

    e->trans[0] = 0;
    e->trans[1] = 0;
    e->trans[2] = 0;
    switch (e->algorithm) {
    case 31:
        move_logic31(ii);
        break;
    }
    return e->state ? 0 : -1;
}
#endif

#pragma auto_inline(on)

/* code\game\enemy.c, continued: 0x44DA0-0x450C0 (move_logic03, move_logic02).
 * The move_logics are register-argument statics (statics.txt exports them);
 * the stand-ins before them and the do_ai stand-in after them only give cl
 * the original's conventions, and objfix drops them. move_logic03 is not
 * matching yet (nonmatching.txt); move_logic02, which matches, is the unit
 * enemy.35b.c, which includes this file. */
#include "shared/gdl_static.h"
#include "shared/enemy.h"
#include "shared/item.h"
#include <math.h>
#include "shared/player.h"
#include "game/enemy.h"

#pragma auto_inline(off)

#define PI 3.141592654
#define FIXANG(a) ((a) > PI ? (a) - 2 * PI : (a) <= -PI ? (a) + 2 * PI : (a))

int do_ai(int ii);
int RandInt(int n);
float get_yaw(float *a, float *b);
void RequestEnemyAction(struct enemy *e, int action);
int FastWallCollide(float *startp, float *endp, float *collp, int nocol);
int EnemyCollideEnemy(int ii, float *a, float *b, float *colp, float d, float r, int *slide);
struct item *ItemCollide(float *a, float *b, float *colp, float r, int d);
int EnemyItemCollision(int a, struct item *b);

/* Stand-ins for the file's earlier register-argument statics, written only
 * so cl gives them the original's conventions; objfix drops these copies. */
extern unsigned int vb_elapsed;
extern float faceang;
extern float FWRDVAL[];
extern float lbl_0011D418[];
/* SuicideBomber. */
extern int lbl_00BDB1C0;

/* 64-bit builds (no objfix) declare the stand-ins instead, so the calls
 * reach the real functions (C, or the port's stubs). */
#ifndef _MSC_VER
void format_brain(int ii);
int FoundSuicideBomber(int ii);
int set_turn_dir(struct enemy *e);
float get_face_ang(struct enemy *e, int mode);
void find_closest_chest(int ii);
float turn_enemy_ang(struct enemy *e, float ang);
void do_enemy_move(int ii);
void set_enemy_trans(struct enemy *e, float spd, float ang);
int check_vacancy(int ii, float *pos);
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

static int set_turn_dir(struct enemy *e)
{
    struct player *p = &players[e->closest];
    float dx, dz;
    double a;
    float x1, z1;

    if (p->mikey_dropped_flag > 2) {
        dx = e->objgrp.worldmat[3][0] - p->mikey_objgrp.worldmat[3][0];
        dz = e->objgrp.worldmat[3][2] - p->mikey_objgrp.worldmat[3][2];
    } else {
        dx = e->objgrp.worldmat[3][0] - p->objgrp.worldmat[3][0];
        dz = e->objgrp.worldmat[3][2] - p->objgrp.worldmat[3][2];
    }
    a = e->pyr[1] + PI / 6;
    a = FIXANG(a);
    x1 = dx + sin(a);
    z1 = dz + cos(a);
    a = e->pyr[1] - PI / 6;
    a = FIXANG(a);
    dx += sin(a);
    dz += cos(a);
    return dz * dz + dx * dx <= z1 * z1 + x1 * x1 ? -1 : 1;
}

static float get_face_ang(struct enemy *e, int mode)
{
    if (e->closest >= 0 && mode) {
        if (players[e->closest].mikey_dropped_flag > 2)
            return get_yaw(players[e->closest].mikey_objgrp.worldmat[3],
                           e->objgrp.worldmat[3]);
        return get_yaw(players[e->closest].objgrp.worldmat[3],
                       e->objgrp.worldmat[3]);
    }
    return e->ang;
}

static void find_closest_chest(int i)
{
    enemies[i].guard_mode = 0;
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

static int check_vacancy(int ii, float *pos)
{
    struct enemy *e = &enemies[ii];
    float q[3];
    float r = e->rad + 0.1;
    float h = e->hht + 0.1;
    struct item *hit;
    int ret = -1;

    q[0] = e->objgrp.worldmat[3][0];
    q[1] = e->objgrp.worldmat[3][1];
    q[2] = e->objgrp.worldmat[3][2];
    if (EnemyCollideEnemy(ii, q, pos, 0, r, h, 0) < 0) {
        hit = ItemCollide(q, pos, 0, r, 0);
        if (!hit || !EnemyItemCollision(-1, hit)) {
            if (!FastWallCollide(q, pos, 0, 2))
                return ret;
        }
    }
    return 0;
}
#endif

GDL_STATIC void move_logic03(int ii)
{
    struct enemy *e = &enemies[ii];
    int moving;
    float off;
    float ang;
    float *pp;

    if (e->recognized && e->closest >= 0) {
        e->algorithm = 0;
        do_ai(ii);
        return;
    }
    if (e->counter2 < 0) {
        e->algorithm = (ii & 1) + 5;
        do_ai(ii);
        return;
    }
    moving = e->dead_end > 0;
    off = 0;
    if (e->dead_end > 0 && e->counter1 < 8) {
        off = lbl_0011D418[e->counter1++];
        e->dead_end = 0;
    }
    {
        float t;
        if (players[e->counter2].mikey_dropped_flag > 2)
            t = get_yaw(players[e->counter2].mikey_objgrp.worldmat[3], e->objgrp.worldmat[3]);
        else
            t = get_yaw(players[e->counter2].objgrp.worldmat[3], e->objgrp.worldmat[3]);
        t = t + off + PI;

        e->ang = t;
        ang = FIXANG(t);
    }
    e->ang = ang;
    set_enemy_trans(e, 1.0f, ang);
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    e->trans[0] *= 0.9;
    e->trans[1] *= 0.9;
    e->trans[2] *= 0.9;
    do_enemy_move(ii);
    if (e->moved)
        e->dead_end = 0;
    if (!moving && e->dead_end > 0) {
        e->anghit = e->ang;
        e->counter1 = 0;
    }
}

GDL_STATIC void move_logic02(int ii)
{
    struct enemy *e = &enemies[ii];

    if (FoundSuicideBomber(ii)) {
        e->algorithm = 0x18;
        do_ai(ii);
        return;
    }
    if (e->closest >= 0 && e->close_dist <= 8.0) {
        e->algorithm = 0;
        do_ai(ii);
        return;
    }
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    if (e->dead_end > 0) {
        e->dead_end -= vb_elapsed;
        if (e->dead_end <= 0) {
            e->ang += PI / 4;
            e->ang = FIXANG(e->ang);
            if (++e->count >= 4) {
                e->count = 0;
                e->algorithm = 4;
                e->old_ai = 4;
                e->play = 4;
            }
        }
    }
    if (e->coll_pnum >= 0)
        e->ang = get_yaw(players[e->coll_pnum].objgrp.worldmat[3], e->objgrp.worldmat[3]);
    set_enemy_trans(e, 1.0f, e->ang);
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
    case 2:
        move_logic02(ii);
        break;
    case 3:
        move_logic03(ii);
        break;
    }
    return e->state ? 0 : -1;
}
#endif

#pragma auto_inline(on)

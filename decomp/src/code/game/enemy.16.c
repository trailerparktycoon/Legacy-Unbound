/* code\game\enemy.c, continued: 0x44DA0-0x45629 (move_logic03 to move_logic27).
 * Whole source for enemy.16.c (move_logic01) and enemy.16b.c (move_logic30,
 * move_logic27). move_logic03, 02 and 00 are drafts that differ and stay asm;
 * they are here, with the other statics, only so cl gives them the register
 * conventions the original callers use. */
#include "shared/gdl_static.h"
#include "shared/enemy.h"
#include "shared/item.h"
#include "shared/gauntworld.h"
#include <math.h>
#include "shared/player.h"
#include "game/enemy.h"

#pragma auto_inline(off)

int do_ai(int ii);

/* Stand-ins for the file's earlier register-argument statics, written only
 * so cl gives them the original's conventions; objfix drops these copies. */
extern unsigned int vb_elapsed;
extern float faceang;
extern float FWRDVAL[];
extern float angoff00[];
extern float lbl_0011D418[];
float get_yaw(float *a, float *b);
int RandInt(int max);
void RequestEnemyAction(struct enemy *e, int action);

/* 64-bit builds (no objfix) declare the stand-ins instead, so the calls
 * reach the real functions (C, or the port's stubs). get_target_ang,
 * DeadEnd and check_vacancy are real copies and stay. */
#ifndef _MSC_VER
void format_brain(int ii);
int FoundSuicideBomber(int ii);
float get_face_ang(struct enemy *e, int mode);
#else
static void format_brain(int ii)
{
    enemies[ii].prev_ai = enemies[ii].algorithm;
}
#endif

extern int lbl_00BDB1C0;

#ifdef _MSC_VER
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

static float get_face_ang(struct enemy *e, int mode)
{
    if (e->closest >= 0 && mode) {
        if (enemies[e->closest].visible > 2)
            return get_yaw(enemies[e->closest].trans, e->objgrp.worldmat[3]);
        return get_yaw(enemies[e->closest].dest, e->objgrp.worldmat[3]);
    }
    return e->ang;
}
#endif

static float get_target_ang(struct enemy *e)
{
    if (e->closest >= 0 && e->operation_count >= e->operation_speed) {
        if (players[e->closest].mikey_dropped_flag > 2)
            e->ang = get_yaw(players[e->closest].mikey_objgrp.worldmat[3],
                             e->objgrp.worldmat[3]);
        else
            e->ang = get_yaw(players[e->closest].objgrp.worldmat[3],
                             e->objgrp.worldmat[3]);
    }
    return e->ang;
}

#ifndef _MSC_VER
float turn_enemy_ang(struct enemy *e, float ang);
void do_enemy_move(int ii);
void set_enemy_trans(struct enemy *e, float spd, float ang);
#else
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
#endif

static void DeadEnd(int ii, int val)
{
    struct enemy *e = &enemies[ii];

    if (e->dead_end <= 0) {
        e->dead_end = val;
        if (val >= 60 && (e->daction == 3 || e->daction == 4))
            e->daction = 0;
    }
}

int EnemyCollideEnemy(int ii, float *a, float *b, float *colp, float d, float r, int *slide);
struct item *ItemCollide(float *a, float *b, float *colp, float r, int d);
int EnemyItemCollision(int a, struct item *b);
int FastWallCollide(float *a, float *b, float *collp, int d);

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

struct vec3 {
    float x, y, z;
};

#define PI 3.141592654
#define FIXANG(a) ((a) > PI ? (a) - 2 * PI : (a) <= -PI ? (a) + 2 * PI : (a))

static void move_logic03(int ii)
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

        pp = players[e->counter2].mikey_objgrp.worldmat[3];
        if (players[e->counter2].mikey_dropped_flag <= 2)
            pp = players[e->counter2].objgrp.worldmat[3];
        t = get_yaw(pp, e->objgrp.worldmat[3]) + off + PI;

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

static void move_logic02(int ii)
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

GDL_STATIC void move_logic01(int ii)
{
    struct enemy *e = &enemies[ii];
    int hit = e->dead_end > 0;
    float ang;

    if (FoundSuicideBomber(ii)) {
        e->algorithm = 0x18;
        do_ai(ii);
        return;
    }
    if (!e->recognized || e->closest < 0) {
        e->algorithm = (ii & 1) + 5;
        do_ai(ii);
        return;
    }
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    ang = get_target_ang(e);
    e->ang = ang;
    if (e->area == 2 && e->dead_end > 0)
        e->dead_end -= vb_elapsed;
    if (e->dead_end <= 0 || fabs(ang - e->anghit) >= PI / 30) {
        e->dead_end = 0;
        set_enemy_trans(e, 1.0f, ang);
    }
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
    if (!hit && e->dead_end > 0)
        e->anghit = e->ang;
}

/* A draft (its PI test differs from enemy.45.c, the real one). Only the
 * 32-bit Xbox build compiles it, so the port links enemy.45.c's. */
#if defined(_MSC_VER) && defined(_M_IX86)
GDL_STATIC void move_logic00(int ii)
{
    struct enemy *e = &enemies[ii];
    float fwd = FWRDVAL[e->type];
    float a;
    float d;
    float p[3];
    int i;

    if (FoundSuicideBomber(ii)) {
        e->algorithm = 0x18;
        do_ai(ii);
        return;
    }
    if (!e->recognized || e->closest < 0) {
        e->algorithm = (ii & 1) + 5;
        do_ai(ii);
        return;
    }
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    if (e->dead_end > 0)
        e->dead_end -= vb_elapsed;
    if (e->dead_end <= 0) {
        faceang = get_face_ang(e, 1);
        a = faceang;
        for (i = 0; i < 9; i++) {
            if (e->route > 0)
                a = a + angoff00[i];
            else
                a = a - angoff00[i];
            a = FIXANG(a);
            p[2] = e->objgrp.worldmat[3][2];
            p[1] = e->objgrp.worldmat[3][1] + e->rad + 0.1;
            p[0] = e->objgrp.worldmat[3][0] + sin(a) * fwd;
            p[2] = cos(a) * fwd + p[2];
            d = a - e->ang;
            d = FIXANG(d);
            if (fabs(e->ang - e->angbak) > 2 * PI / 180 &&
                fabs(a - e->angbak) <= 2 * PI / 180)
                continue;
            if (!(fabs(d) >= PI) && check_vacancy(ii, p)) {
                if (i < 9) {
                    d = a;
                    e->collided = i;
                } else {
                    d = faceang;
                }
                goto done;
            }
        }
        d = faceang;
    done:
        e->angbak = e->ang;
        e->ang = d;
    }
    set_enemy_trans(e, 1.0f, e->ang);
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
}
#else
void move_logic00(int ii);
#endif

GDL_STATIC void move_logic30(int ii)
{
    struct enemy *e = &enemies[ii];

    if (FoundSuicideBomber(ii)) {
        e->algorithm = 0x18;
        do_ai(ii);
        return;
    }
    if (!e->recognized || e->closest < 0) {
        e->algorithm = (ii & 1) + 5;
        do_ai(ii);
        return;
    }
    if (e->actual_dist <= 6.0) {
        e->algorithm = 7;
        do_ai(ii);
        return;
    }
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    if (e->dead_end <= 0) {
        e->counter1 -= vb_elapsed;
        if (e->counter1 <= 0) {
            int f = (int)(level_data->ene_mrate * 90.0);

            DeadEnd(ii, RandInt(10) + 20);
            e->counter1 = RandInt(f >> 1) + e->dead_end + f;
        }
    }
    if (e->dead_end > 0 && e->visactive) {
        if (e->org_lvl >= 2)
            RequestEnemyAction(e, 0x10);
        else
            RequestEnemyAction(e, 0xc);
    }
    e->algorithm = 0;
    move_logic00(ii);
    e->algorithm = 0x1e;
}

GDL_STATIC void move_logic27(int ii)
{
    if (enemies[ii].closest < 0) {
        enemies[ii].trans[0] = 0;
        enemies[ii].trans[1] = 0;
        enemies[ii].trans[2] = 0;
        do_enemy_move(ii);
        return;
    }
    enemies[ii].sight = 999999.0f;
    enemies[ii].algorithm = 0;
    move_logic00(ii);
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
    case 0:
        move_logic00(ii);
        break;
    case 1:
        move_logic01(ii);
        break;
    case 2:
        move_logic02(ii);
        break;
    case 3:
        move_logic03(ii);
        break;
    case 27:
        move_logic27(ii);
        break;
    case 30:
        move_logic30(ii);
        break;
    }
    return e->state ? 0 : -1;
}
#endif

#pragma auto_inline(on)

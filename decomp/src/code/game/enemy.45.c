/* code\game\enemy.c, continued: 0x45210-0x45480 (move_logic00).
 * move_logic00 is a register-argument static (statics.txt exports it); the
 * stand-ins before it and the do_ai stand-in after it only give cl the
 * original's conventions, and objfix drops them. */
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
extern float angoff00[];
/* SuicideBomber. */
extern int lbl_00BDB1C0;

/* 64-bit builds (no objfix) declare the stand-ins instead, so the calls
 * reach the real functions (C, or the port's stubs). */
#ifndef _MSC_VER
void format_brain(int ii);
int FoundSuicideBomber(int ii);
float get_face_ang(struct enemy *e, int mode);
float turn_enemy_ang(struct enemy *e, float ang);
void do_enemy_move(int ii);
void set_enemy_trans(struct enemy *e, float spd, float ang);
int check_vacancy(int ii, float *pos);
#define VACANT(pos, ii) check_vacancy(ii, pos)
#else
/* The check_vacancy stand-in takes its arguments the other way round: cl
 * still puts ii in ecx and pos in esi, as the real one has them, but
 * evaluates ii first, as the original call does. */
#define VACANT(pos, ii) check_vacancy(pos, ii)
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

static int check_vacancy(float *pos, int ii)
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
            p[0] = e->objgrp.worldmat[3][0];
            p[1] = e->objgrp.worldmat[3][1];
            p[2] = e->objgrp.worldmat[3][2];
            p[1] = p[1] + e->rad + 0.1;
            p[0] += sin(a) * fwd;
            p[2] += cos(a) * fwd;
            d = a - e->ang;
            d = FIXANG(d);
            if (fabs(e->ang - e->angbak) > 2 * PI / 180 &&
                fabs(a - e->angbak) <= 2 * PI / 180)
                continue;
            if (!(fabs(d) >= 3.106686068955556) && VACANT(p, ii))
                break;
        }
        if (i >= 9) {
            d = faceang;
        } else {
            d = a;
            e->collided = i;
        }
        e->angbak = e->ang;
        e->ang = d;
    }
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
    case 0:
        move_logic00(ii);
        break;
    }
    return e->state ? 0 : -1;
}
#endif

#pragma auto_inline(on)

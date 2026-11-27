/* code\game\enemy.c, continued: 0x441D0-0x447F0 (move_logic08, move_logic07),
 * both matching. move_logic06 and 05 are enemy.34c.c, move_logic04 is
 * enemy.34b.c, all matching. In 06 and 05 the turn is written twice, so cl
 * hoists the e->ang load above the FastWallCollide test and merges the two
 * copies, and it turns through a float pointer, so cl keeps the dead_end
 * load after the e->ang store.
 * The move_logics are register-argument statics (statics.txt exports them);
 * the stand-ins before them and the do_ai stand-in after them only give cl
 * the original's conventions, and objfix drops them. */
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
extern float angoff07[];
extern float angoff08[];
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
#define VACANT(pos, ii) check_vacancy(ii, pos)
#else
/* The stand-in takes its arguments the other way round: cl still puts ii in
 * ecx and pos in esi, as the real one has them, but evaluates ii first, as
 * the original call does. */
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

GDL_STATIC void move_logic08(int ii)
{
    struct enemy *e = &enemies[ii];
    float spd = FWRDVAL[e->type];
    int halt = 0;
    float dest[3];
    float ang;
    int c;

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
    find_closest_chest(ii);
    if (e->guard_closest >= 0)
        faceang = get_yaw(Items[e->guard_closest].objgrp.worldmat[3],
                          e->objgrp.worldmat[3]);
    else
        faceang = get_face_ang(e, 1);
    if (e->dead_end > 0)
        e->dead_end -= vb_elapsed;
    if (e->dead_end <= 0) {
        if (e->coll_pnum >= 0) {
            ang = faceang = get_face_ang(e, 1);
        } else if (e->coll_ip && e->coll_ip->active != -1 &&
                   e->coll_ip->info->type == 2 && !e->coll_ip->minoff) {
            ang = faceang;
        } else if (e->area == 1) {
            c = e->collided;
            if (e->route == 0)
                e->route = set_turn_dir(e);
            if (e->route > 0)
                ang = faceang + angoff08[c];
            else
                ang = faceang - angoff08[c];
        } else if (!e->coll_ip && e->coll_enenum < 0) {
            ang = faceang;
        } else {
            ang = e->ang;
            c = e->collided;
            if (e->route > 0)
                ang += angoff08[c];
            else
                ang -= angoff08[c];
        }
        ang = FIXANG(ang);
        dest[0] = e->objgrp.worldmat[3][0];
        dest[1] = e->objgrp.worldmat[3][1];
        dest[2] = e->objgrp.worldmat[3][2];
        dest[1] = dest[1] + e->rad + 0.1;
        dest[0] = dest[0] + sin(ang) * spd;
        dest[2] = cos(ang) * spd + dest[2];
        if ((fabs(e->ang - e->angbak) > 2 * PI / 180 &&
             fabs(ang - e->angbak) <= 2 * PI / 180) ||
            !VACANT(dest, ii)) {
            e->stuck_count++;
            halt = 1;
        } else {
            e->stuck_count = 0;
        }
        if (e->stuck_count > 10)
            ang = e->ang = faceang;
        if (!halt) {
            e->angbak = e->ang;
            e->ang = ang;
        }
    } else {
        ang = e->ang;
    }
    set_enemy_trans(e, 1.0f, ang);
    if (!halt || ang == faceang)
        e->pyr[1] = turn_enemy_ang(e, ang);
    do_enemy_move(ii);
}

GDL_STATIC void move_logic07(int ii)
{
    struct enemy *e = &enemies[ii];
    float spd = FWRDVAL[e->type];
    int halt = 0;
    float dest[3];
    float ang;
    int c;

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
    faceang = get_face_ang(e, 1);
    if (e->dead_end > 0)
        e->dead_end -= vb_elapsed;
    if (e->dead_end <= 0) {
        if (e->coll_pnum >= 0) {
            ang = faceang;
        } else if (e->area == 1) {
            c = e->collided;
            if (e->route == 0)
                e->route = set_turn_dir(e);
            if (e->route > 0)
                ang = faceang + angoff07[c];
            else
                ang = faceang - angoff07[c];
        } else if (!e->coll_ip && e->coll_enenum < 0) {
            ang = faceang;
        } else {
            ang = e->ang;
            c = e->collided;
            if (e->route > 0)
                ang += angoff07[c];
            else
                ang -= angoff07[c];
        }
        ang = FIXANG(ang);
        dest[0] = e->objgrp.worldmat[3][0];
        dest[1] = e->objgrp.worldmat[3][1];
        dest[2] = e->objgrp.worldmat[3][2];
        dest[1] = dest[1] + e->rad + 0.1;
        dest[0] = dest[0] + sin(ang) * spd;
        dest[2] = cos(ang) * spd + dest[2];
        if ((fabs(e->ang - e->angbak) > 2 * PI / 180 &&
             fabs(ang - e->angbak) <= 2 * PI / 180) ||
            !VACANT(dest, ii)) {
            e->stuck_count++;
            halt = 1;
        } else {
            e->stuck_count = 0;
        }
        if (e->stuck_count > 10)
            ang = e->ang = faceang;
        if (!halt) {
            e->angbak = e->ang;
            e->ang = ang;
        }
    } else {
        ang = e->ang;
    }
    set_enemy_trans(e, 1.0f, ang);
    if (!halt || ang == faceang)
        e->pyr[1] = turn_enemy_ang(e, ang);
    do_enemy_move(ii);
    if (e->type == 3 && e->daction == 0)
        RequestEnemyAction(e, 3);
}

GDL_STATIC void move_logic06(int ii)
{
    float rad = enemies[ii].rad;
    float spd = FWRDVAL[enemies[ii].type];
    struct enemy *e = &enemies[ii];
    float pos[3];
    float dest[3];
    float vpos[3];
    float r;

    if (FoundSuicideBomber(ii)) {
        e->algorithm = 0x18;
        do_ai(ii);
        return;
    }
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    if (e->dead_end > 0) {
        e->dead_end -= vb_elapsed;
        if (e->dead_end <= 0) {
            e->ang += PI / 2;
            e->ang = FIXANG(e->ang);
            if (++e->count >= 4)
                e->count = 0;
        }
    }
    pos[0] = e->objgrp.worldmat[3][0];
    pos[1] = e->objgrp.worldmat[3][1];
    pos[2] = e->objgrp.worldmat[3][2];
    dest[1] = pos[1] = pos[1] + e->rad + 0.1;
    r = rad + 0.5;
    dest[0] = sin(e->ang) * r + pos[0];
    dest[2] = cos(e->ang) * r + pos[2];
    if (FastWallCollide(pos, dest, 0, 2)) {
        float *a = &e->ang;

        *a += PI / 2;
        *a = FIXANG(*a);
        if (e->dead_end <= 0)
            e->dead_end = 20;
    } else {
        vpos[1] = pos[1];
        vpos[0] = sin(e->ang) * spd + pos[0];
        vpos[2] = cos(e->ang) * spd + pos[2];
        if (!VACANT(vpos, ii)) {
            float *a = &e->ang;

            *a += PI / 2;
            *a = FIXANG(*a);
            if (e->dead_end <= 0)
                e->dead_end = 20;
        }
    }
    set_enemy_trans(e, 1.0f, e->ang);
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
}

GDL_STATIC void move_logic05(int ii)
{
    float rad = enemies[ii].rad;
    float spd = FWRDVAL[enemies[ii].type];
    struct enemy *e = &enemies[ii];
    float pos[3];
    float dest[3];
    float vpos[3];
    float r;

    if (FoundSuicideBomber(ii)) {
        e->algorithm = 0x18;
        do_ai(ii);
        return;
    }
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    if (e->dead_end > 0) {
        e->dead_end -= vb_elapsed;
        if (e->dead_end <= 0) {
            e->ang -= PI / 2;
            e->ang = FIXANG(e->ang);
            if (++e->count >= 4)
                e->count = 0;
        }
    }
    pos[0] = e->objgrp.worldmat[3][0];
    pos[1] = e->objgrp.worldmat[3][1];
    pos[2] = e->objgrp.worldmat[3][2];
    dest[1] = pos[1] = pos[1] + e->rad + 0.1;
    r = rad + 0.5;
    dest[0] = sin(e->ang) * r + pos[0];
    dest[2] = cos(e->ang) * r + pos[2];
    if (FastWallCollide(pos, dest, 0, 2)) {
        float *a = &e->ang;

        *a -= PI / 2;
        *a = FIXANG(*a);
        if (e->dead_end <= 0)
            e->dead_end = 20;
    } else {
        vpos[1] = pos[1];
        vpos[0] = sin(e->ang) * spd + pos[0];
        vpos[2] = cos(e->ang) * spd + pos[2];
        if (!VACANT(vpos, ii)) {
            float *a = &e->ang;

            *a -= PI / 2;
            *a = FIXANG(*a);
            if (e->dead_end <= 0)
                e->dead_end = 20;
        }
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
    case 7:
        move_logic07(ii);
        break;
    case 8:
        move_logic08(ii);
        break;
    case 5:
        move_logic05(ii);
        break;
    case 6:
        move_logic06(ii);
        break;
    }
    return e->state ? 0 : -1;
}
#endif

#pragma auto_inline(on)

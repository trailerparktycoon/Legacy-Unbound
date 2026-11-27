/* code\game\enemy.c, continued: 0x43940-0x441D0 (move_logic10).
 * move_logic10 is a static (statics.txt exports it); the stand-ins before it
 * and the do_ai stand-in after it only give cl the original's conventions,
 * and objfix drops them. */
#include "shared/gdl_static.h"
#include "shared/enemy.h"
#include "shared/item.h"
#include <math.h>
#include "shared/player.h"
#include "game/enemy.h"

#pragma auto_inline(off)

int do_ai(int ii);
int RandInt(int n);
float fqdist(float x, float y);
void GetMilestonePos(int ms, float *pos);
void RequestEnemyAction(struct enemy *e, int action);

/* Stand-ins for the file's earlier register-argument statics, written only
 * so cl gives them the original's conventions; objfix drops these copies. */
extern unsigned int vb_elapsed;
extern float faceang;
extern float FWRDVAL[];
extern float angoff10[];
extern int right_path[128];
extern int MaxRightPathIndex;
/* SuicideBomber (enemy.11.c names it by address too). */
extern int lbl_00BDB1C0;

#define PI 3.141592654
#define FIXANG(a) ((a) > PI ? (a) - 2 * PI : (a) <= -PI ? (a) + 2 * PI : (a))

/* 64-bit builds (no objfix) declare the stand-ins instead, so the calls
 * reach the real functions (C, or the port's stubs). */
#ifndef _MSC_VER
void format_brain(int ii);
void update_enemy_milestone(struct enemy *e);
int FoundSuicideBomber(int ii);
int set_turn_dir(struct enemy *e);
int set_turn_to_ms(struct enemy *e);
float get_face_ang(struct enemy *e, int mode);
float get_milestone_ang(struct enemy *e, int ms);
void set_enemy_trans(struct enemy *e, float spd, float ang);
float turn_enemy_ang(struct enemy *e, float ang);
int find_neighbor_milestone(int cur, int numtries);
void do_enemy_move(int ii);
int check_vacancy(int ii, float *pos);
int logic10_attacking(int ii);
#else
static void format_brain(int ii)
{
    enemies[ii].prev_ai = enemies[ii].algorithm;
    enemies[ii].counter2 = RandInt(10);
}

static void update_enemy_milestone(struct enemy *e)
{
    float pos[3];
    float mpos[3];

    if (e->plr_ms < 0)
        return;
    GetMilestonePos(e->plr_ms, mpos);
    pos[0] = e->objgrp.worldmat[3][0] - mpos[0];
    pos[1] = e->objgrp.worldmat[3][1] - mpos[1];
    pos[2] = e->objgrp.worldmat[3][2] - mpos[2];
    if (fabs(pos[1]) <= 2.5 && fqdist(pos[0], pos[2]) <= 1.4) {
        e->plr_ms = -1;
        e->operation_count = e->operation_speed;
        if (e->ms_idx > 0)
            e->max_msidx = --e->ms_idx;
        if (e->algorithm == 10) {
            e->collided = 0;
            e->route = 0;
            e->stuck_count = 0;
        }
    }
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

static int set_turn_to_ms(struct enemy *e)
{
    float d1;
    float p[3];
    float d[3];
    float pos[3];
    double a;

    GetMilestonePos(e->plr_ms, pos);
    d[0] = e->objgrp.worldmat[3][0] - pos[0];
    d[2] = e->objgrp.worldmat[3][2] - pos[2];
    a = e->pyr[1] + PI / 6;
    a = FIXANG(a);
    p[0] = sin(a);
    p[2] = cos(a);
    p[0] += d[0];
    p[2] += d[2];
    d1 = fqdist(p[0], p[2]);
    a = e->pyr[1] - PI / 6;
    a = FIXANG(a);
    p[0] = sin(a);
    p[2] = cos(a);
    p[0] += d[0];
    p[2] += d[2];
    return fqdist(p[0], p[2]) <= d1 ? -1 : 1;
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

static float get_milestone_ang(struct enemy *e, int ms)
{
    float mpos[3];

    GetMilestonePos(ms, mpos);
    return get_yaw(mpos, e->objgrp.worldmat[3]);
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

static int find_neighbor_milestone(int cur, int numtries)
{
    int r = right_path[cur] >> numtries;

    return r + RandInt(r);
}

static void do_enemy_move(int ii)
{
    int *p = &ii;

    enemies[*p].moved = 1;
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

static int logic10_attacking(int ii)
{
    struct enemy *e = &enemies[ii];
    float ang;

    if (e->coll_pnum >= 0) {
        if (e->algorithm != e->prev_ai)
            format_brain(ii);
        if (e->closest >= 0) {
            if (players[e->closest].mikey_dropped_flag > 2)
                ang = get_yaw(players[e->closest].mikey_objgrp.worldmat[3],
                              e->objgrp.worldmat[3]);
            else
                ang = get_yaw(players[e->closest].objgrp.worldmat[3],
                              e->objgrp.worldmat[3]);
        } else {
            ang = e->ang;
        }
        e->dead_end = 0;
        e->ang = ang;
        set_enemy_trans(e, 1.0f, ang);
        e->pyr[1] = turn_enemy_ang(e, e->ang);
        do_enemy_move(ii);
        return -1;
    }
    return 0;
}

#endif

GDL_STATIC void move_logic10(int i)
{
    struct enemy *e = &enemies[i];
    int halt = 0;
    float spd = FWRDVAL[e->type];
    float dest[3];
    float ang;
    int c;
    int ms;

    if (FoundSuicideBomber(i)) {
        e->algorithm = 0x18;
        do_ai(i);
        return;
    }
    if (!e->recognized || e->closest < 0) {
        e->algorithm = (i & 1) + 5;
        do_ai(i);
        return;
    }
    update_enemy_milestone(e);
    switch (e->mode1) {
    case 0:
        if (logic10_attacking(i))
            return;
        if (e->algorithm != e->prev_ai)
            format_brain(i);
        if (e->collided >= 5) {
            e->stuck_count = 0;
            e->plr_ms = players[e->closest].milestone[0];
            if (e->plr_ms >= 0) {
                e->mode1++;
                e->mode2 = 0;
                e->collided = 0;
            }
        } else {
            faceang = get_face_ang(e, 1);
        }
        if (e->dead_end > 0)
            e->dead_end -= vb_elapsed;
        if (e->dead_end <= 0) {
            if (e->area == 1) {
                c = e->collided;
                if (e->route == 0)
                    e->route = set_turn_dir(e);
                if (e->route > 0)
                    ang = faceang + angoff10[c];
                else
                    ang = faceang - angoff10[c];
            } else if (!e->coll_ip && e->coll_enenum < 0) {
                ang = faceang;
            } else {
                ang = e->ang;
                c = e->collided;
                if (e->route > 0)
                    ang += angoff10[c];
                else
                    ang -= angoff10[c];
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
                !check_vacancy(i, dest)) {
                e->stuck_count++;
                halt = 1;
            } else {
                e->stuck_count = 0;
            }
            goto tail;
        }
        goto keep;
    case 1:
        if (logic10_attacking(i))
            return;
        if (e->algorithm != e->prev_ai)
            format_brain(i);
        ms = e->plr_ms;
        if (ms >= 0) {
            if (e->stuck_count >= 5) {
                e->mode2++;
                e->plr_ms = find_neighbor_milestone(ms, e->mode2);
                if (e->plr_ms < 0)
                    e->plr_ms = ms;
                e->stuck_count = 0;
                e->collided = 0;
            }
            faceang = get_milestone_ang(e, e->plr_ms);
        } else if (--e->mode2 > 0 &&
                   (e->plr_ms = find_neighbor_milestone(ms, e->mode2)) >= 0) {
            e->stuck_count = 0;
            e->collided = 0;
            faceang = get_milestone_ang(e, e->plr_ms);
        } else {
            faceang = get_face_ang(e, 1);
            e->mode1 = 0;
            e->mode2 = 0;
            e->stuck_count = 0;
            e->collided = 0;
        }
        if (e->dead_end > 0)
            e->dead_end -= vb_elapsed;
        if (e->dead_end <= 0) {
            if (e->plr_ms >= 0) {
                ang = faceang;
                c = e->collided;
                if (e->route == 0)
                    e->route = set_turn_to_ms(e);
                if (e->route > 0)
                    ang += angoff10[c];
                else
                    ang -= angoff10[c];
            } else if (e->area == 1) {
                c = e->collided;
                if (e->route == 0)
                    e->route = set_turn_dir(e);
                if (e->route > 0)
                    ang = faceang + angoff10[c];
                else
                    ang = faceang - angoff10[c];
            } else if (!e->coll_ip && e->coll_enenum < 0) {
                ang = faceang;
            } else {
                ang = e->ang;
                c = e->collided;
                if (e->route > 0)
                    ang += angoff10[c];
                else
                    ang -= angoff10[c];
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
                !check_vacancy(i, dest)) {
                e->stuck_count++;
                halt = 1;
            } else {
                e->stuck_count = 0;
            }
tail:
            if (e->stuck_count > 10)
                ang = e->ang = faceang;
            if (!halt) {
                e->angbak = e->ang;
                e->ang = ang;
            }
            break;
        }
        goto keep;
    default:
        if (e->algorithm != e->prev_ai)
            format_brain(i);
        if (e->plr_ms >= 0) {
            if (e->stuck_count < 5) {
                faceang = get_milestone_ang(e, e->plr_ms);
            } else if (++e->ms_idx <= e->max_msidx &&
                       (ms = players[e->closest].milestone[e->ms_idx]) >= 0) {
                e->plr_ms = ms;
                e->stuck_count = 0;
            } else {
                e->ms_idx = 0;
                e->max_msidx = 4;
                e->plr_ms = -1;
                faceang = get_face_ang(e, 1);
            }
        } else if (e->stuck_count >= 5 &&
                   (e->plr_ms = players[e->closest].milestone[e->ms_idx]) >= 0) {
            faceang = get_milestone_ang(e, e->plr_ms);
        } else {
            faceang = get_face_ang(e, 1);
        }
        if (e->dead_end > 0)
            e->dead_end -= vb_elapsed;
        if (e->dead_end <= 0) {
            if (e->plr_ms >= 0) {
                ang = faceang;
                c = e->collided;
                if (e->route == 0)
                    e->route = set_turn_to_ms(e);
                if (e->route > 0)
                    ang += angoff10[c];
                else
                    ang -= angoff10[c];
            } else if (e->area == 1) {
                c = e->collided;
                if (e->route == 0)
                    e->route = set_turn_dir(e);
                if (e->route > 0)
                    ang = faceang + angoff10[c];
                else
                    ang = faceang - angoff10[c];
            } else if (!e->coll_ip && e->coll_enenum < 0) {
                ang = faceang;
            } else {
                ang = e->ang;
                c = e->collided;
                if (e->route > 0)
                    ang += angoff10[c];
                else
                    ang -= angoff10[c];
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
                !check_vacancy(i, dest)) {
                e->stuck_count++;
                halt = 1;
            } else {
                e->stuck_count = 0;
            }
            goto tail;
        }
keep:
        ang = e->ang;
        break;
    }
    set_enemy_trans(e, 1.0f, ang);
    if (!halt || ang == faceang)
        e->pyr[1] = turn_enemy_ang(e, ang);
    do_enemy_move(i);
}

/* Stand-in for the dispatcher after this range; objfix drops it. */
#ifdef _MSC_VER
int do_ai(int ii)
{
    if (enemies[ii].algorithm == 10)
        move_logic10(ii);
    return 0;
}
#endif

#pragma auto_inline(on)

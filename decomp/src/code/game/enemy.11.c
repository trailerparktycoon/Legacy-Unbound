/* code\game\enemy.c, continued: 0x41CF0-0x42790 (move_logic28 to move_logic20).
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

int do_ai(int ii);
int find_closest_milestone(float *pos);
int find_next_milestone(int current, float range);
float fqdist(float x, float y);

/* Stand-ins for the file's earlier register-argument statics, written only
 * so cl gives them the original's conventions; objfix drops these copies. */
extern unsigned int vb_elapsed;
extern float faceang;
extern float FWRDVAL[];
extern float angoff20[];
extern float lbl_0011D418[];
/* SuicideBomber: the enemy slot move_logic24 heads away from. */
extern int lbl_00BDB1C0;
float get_yaw(float *a, float *b);
void RequestEnemyAction(struct enemy *e, int action);
void GetMilestonePos(int ms, float *pos);

/* 64-bit builds (no objfix) declare the stand-ins instead, so the calls
 * reach the real functions (C, or the port's stubs). set_turn_dir,
 * get_milestone_ang and check_vacancy are real copies and stay. */
#ifndef _MSC_VER
void format_brain(int ii);
int FoundSuicideBomber(int ii);
#else
static void format_brain(int ii)
{
    enemies[ii].prev_ai = enemies[ii].algorithm;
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

#ifndef _MSC_VER
float get_face_ang(struct enemy *e, int mode);
#else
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

static float get_milestone_ang(struct enemy *e, int ms)
{
    float mpos[3];

    GetMilestonePos(ms, mpos);
    return get_yaw(mpos, e->objgrp.worldmat[3]);
}

#ifndef _MSC_VER
void set_enemy_trans(struct enemy *e, float spd, float ang);
float turn_enemy_ang(struct enemy *e, float ang);
void do_enemy_move(int ii);
#else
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

GDL_STATIC void move_logic28(int ii)
{
    struct enemy *e = &enemies[ii];
    float dy;

    if (e->closest >= 0 && e->actual_dist <= 6.0) {
        e->algorithm = 7;
        do_ai(ii);
        return;
    }
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    e->ang = e->closest >= 0
                 ? players[e->closest].mikey_dropped_flag > 2
                       ? get_yaw(players[e->closest].mikey_objgrp.worldmat[3],
                                 e->objgrp.worldmat[3])
                       : get_yaw(players[e->closest].objgrp.worldmat[3],
                                 e->objgrp.worldmat[3])
                 : e->ang;
    if (e->closest >= 0) {
        dy = e->objgrp.worldmat[3][1] - players[e->closest].objgrp.worldmat[3][1];
        if (e->visactive && e->sight >= e->actual_dist && dy >= -10.0 &&
            dy <= 10.0) {
            if (e->flag2 <= 0) {
                if (e->org_lvl >= 3)
                    RequestEnemyAction(e, 0x10);
                else if (++e->counter2 & 1)
                    RequestEnemyAction(e, 0xc);
                else
                    RequestEnemyAction(e, 0xe);
            } else {
                e->flag2 -= vb_elapsed;
            }
        }
    }
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
}

GDL_STATIC void move_logic24(int ii)
{
    struct enemy *e = &enemies[ii];
    int hit = e->dead_end > 0;
    float off;
    float ang;

    off = 0;
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    if (e->dead_end > 0 && e->counter1 < 8) {
        off = lbl_0011D418[e->counter1++];
        e->dead_end = 0;
    }
    {
        float t;

        t = get_yaw(enemies[lbl_00BDB1C0].objgrp.worldmat[3], e->objgrp.worldmat[3]) +
            off + PI;
        e->ang = t;
        ang = FIXANG(t);
    }
    e->ang = ang;
    set_enemy_trans(e, 2.0f, ang);
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
    if (e->moved)
        e->dead_end = 0;
    if (!hit && e->dead_end > 0) {
        e->anghit = e->ang;
        e->counter1 = 0;
    }
}

GDL_STATIC void move_logic23(int ii)
{
    struct enemy *e = &enemies[ii];
    float dy;

    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    e->ang = e->closest >= 0
                 ? players[e->closest].mikey_dropped_flag > 2
                       ? get_yaw(players[e->closest].mikey_objgrp.worldmat[3],
                                 e->objgrp.worldmat[3])
                       : get_yaw(players[e->closest].objgrp.worldmat[3],
                                 e->objgrp.worldmat[3])
                 : e->ang;
    if (e->closest >= 0) {
        dy = e->objgrp.worldmat[3][1] - players[e->closest].objgrp.worldmat[3][1];
        if (e->visactive && e->sight >= e->actual_dist && dy >= -10.0 &&
            dy <= 10.0) {
            if (e->flag2 <= 0)
                RequestEnemyAction(e, 0x18);
            else
                e->flag2 -= vb_elapsed;
        }
    }
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
}

GDL_STATIC void move_logic22(int ii)
{
    struct enemy *e = &enemies[ii];
    float d[3];
    int ms;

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
    switch (e->mode1) {
    case -1:
        e->ang = get_face_ang(e, 1);
        break;
    case 0:
        e->flag1 = find_closest_milestone(e->objgrp.worldmat[3]);
        e->ang = get_milestone_ang(e, e->flag1);
        e->mode1 = 1;
    default:
        d[0] = Milestones[e->flag1].objgrp.worldmat[3][0] - e->objgrp.worldmat[3][0];
        d[2] = Milestones[e->flag1].objgrp.worldmat[3][2] - e->objgrp.worldmat[3][2];
        if (fqdist(d[0], d[2]) <= 1.5) {
            ms = e->flag1;
            e->flag1 = find_next_milestone(ms, 0.17453292f);
            if (e->flag1 != ms) {
                e->mode1++;
                e->ang = get_milestone_ang(e, e->flag1);
                break;
            }
            e->mode1 = -1;
        }
        e->ang = get_milestone_ang(e, e->flag1);
    }
    if (e->mode1 >= 0)
        set_enemy_trans(e, 1.0f, e->ang);
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
}

GDL_STATIC void move_logic21(int ii)
{
    struct enemy *e = &enemies[ii];
    int hit = e->dead_end > 0;
    float off;
    float ang;

    off = 0;
    if (!e->recognized || e->closest < 0) {
        e->algorithm = (ii & 1) + 5;
        do_ai(ii);
        return;
    }
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    if (e->dead_end > 0 && e->counter1 < 8) {
        off = lbl_0011D418[e->counter1++];
        e->dead_end = 0;
    }
    {
        float t;

        if (e->closest >= 0) {
            if (players[e->closest].mikey_dropped_flag > 2)
                t = get_yaw(players[e->closest].mikey_objgrp.worldmat[3],
                            e->objgrp.worldmat[3]);
            else
                t = get_yaw(players[e->closest].objgrp.worldmat[3],
                            e->objgrp.worldmat[3]);
        } else {
            t = e->ang;
        }
        t = t + off + PI;
        e->ang = t;
        ang = FIXANG(t);
    }
    e->ang = ang;
    set_enemy_trans(e, 2.0f, ang);
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    do_enemy_move(ii);
    if (e->moved)
        e->dead_end = 0;
    if (!hit && e->dead_end > 0) {
        e->counter1 = 0;
        e->anghit = e->ang;
    }
}

GDL_STATIC void move_logic20(int ii)
{
    struct enemy *e = &enemies[ii];
    float fwd = FWRDVAL[e->type];
    int blocked = 0;
    int c;
    float fa;
    float a;
    float p[3];

    if (!e->recognized || e->closest < 0) {
        e->algorithm = (ii & 1) + 5;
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
    faceang = fa;
    if (e->dead_end > 0)
        e->dead_end -= vb_elapsed;
    if (e->dead_end <= 0) {
        if (e->coll_pnum >= 0) {
            a = fa + PI;
        } else if (e->area == 1) {
            c = e->collided;
            a = fa + PI;
            if (e->route == 0)
                e->route = set_turn_dir(e);
            if (e->route > 0)
                a += angoff20[c];
            else
                a -= angoff20[c];
        } else if (!e->coll_ip && e->coll_enenum < 0) {
            a = fa + PI;
        } else {
            a = e->ang;
            c = e->collided;
            if (e->route > 0)
                a += angoff20[c];
            else
                a -= angoff20[c];
        }
        a = FIXANG(a);
        p[0] = e->objgrp.worldmat[3][0];
        p[1] = e->objgrp.worldmat[3][1];
        p[2] = e->objgrp.worldmat[3][2];
        p[1] = p[1] + e->rad + 0.1;
        p[0] = p[0] + sin(a) * fwd;
        p[2] = cos(a) * fwd + p[2];
        if ((fabs(e->ang - e->angbak) > 2 * PI / 180 &&
             fabs(a - e->angbak) <= 2 * PI / 180) ||
            !check_vacancy(ii, p)) {
            e->stuck_count++;
            blocked = 1;
        } else {
            e->stuck_count = 0;
        }
        if (e->stuck_count > 10)
            a = e->ang = FIXANG(faceang + PI);
        if (!blocked) {
            e->angbak = e->ang;
            e->ang = a;
        }
    } else {
        a = e->ang;
    }
    set_enemy_trans(e, 2.0f, a);
    if (!blocked ||
        a == (faceang + PI > PI ? faceang + PI - 2 * PI
              : faceang + PI <= -PI ? faceang + 3 * PI : faceang + PI))
        e->pyr[1] = turn_enemy_ang(e, a);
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
    case 20:
        move_logic20(ii);
        break;
    case 21:
        move_logic21(ii);
        break;
    case 22:
        move_logic22(ii);
        break;
    case 23:
        move_logic23(ii);
        break;
    case 24:
        move_logic24(ii);
        break;
    case 28:
        move_logic28(ii);
        break;
    }
    return e->state ? 0 : -1;
}
#endif

#pragma auto_inline(on)

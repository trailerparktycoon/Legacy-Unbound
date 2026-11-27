/* code\game\enemy.c, enemy_knockback_control to get_face_ang (0x3EA40-0x3F1C0):
 * whole source for enemy.5.c (enemy_knockback_control to get_turn_dir), enemy.30.c
 * (set_turn_dir) and enemy.5b.c (set_turn_to_ms to get_face_ang). All
 * register-argument statics; statics.txt exports them. cc.py drops the do_ai
 * stand-in that gives cl callers. */
#include "shared/gdl_static.h"
#include "shared/enemy.h"
#include <math.h>
#include "shared/player.h"
#include "game/enemy.h"

#pragma auto_inline(off)

extern unsigned int vb_elapsed;
extern int lbl_00BDB1C0;
float get_yaw(float *a, float *b);
float fqdist(float x, float y);
void GetMilestonePos(int ms, float *pos);
int MBTreeGetAlpha(struct mbnode *node);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);

extern int lbl_00BED088;
extern int lbl_00BAE834;
void RequestEnemyAction(struct enemy *e, int action);
float NormalVector(float *v);
void SetSkinFX(struct skinfx *skinfx, int texidx, int nframes, float rate, int repeat);

#define PI 3.141592654
#define FIXANG(a) ((a) > PI ? (a) - 2 * PI : (a) <= -PI ? (a) + 2 * PI : (a))

GDL_STATIC void enemy_knockback_control(struct enemy *e)
{
    float f;
    float px, py, pz;

    if (e->type == lbl_00BED088)
        return;
    if (e->damage >= 1.0) {
        if ((e->damagetype & 0x10160) ||
            (e->damage > 10.0f && (e->damagetype & 0x200))) {
            RequestEnemyAction(e, 0x1d);
            if (e->type == 0x1d)
                e->flag1 = 1;
            if (e->type == 0x15)
                f = 0.0f;
            else if (e->hht <= 2.0 && e->type != 0x1f)
                f = 40.0f;
            else if (e->type == 0x1d)
                f = 2.0f;
            else
                f = 20.0f;
            e->pushed[0] += f * e->damagedir[0];
            e->pushed[1] += f * e->damagedir[1];
            e->pushed[2] += f * e->damagedir[2];
        } else if (e->damagetype & 0x10) {
            if (e->type == 0x1d || e->type == 0x15)
                goto flag;
            RequestEnemyAction(e, 0x1c);
            e->pushed[0] += e->damagedir[0] * 8.0f;
            e->pushed[1] += e->damagedir[1] * 8.0f;
            e->pushed[2] += e->damagedir[2] * 8.0f;
        } else {
            if (e->type != 0x1d) {
                RequestEnemyAction(e, 0x1c);
                goto clamp;
            }
        flag:
            e->flag1 = 1;
            goto clamp;
        }
        e->pushang = atan2(e->damagedir[0], e->damagedir[2]) + PI;
        e->pushang = FIXANG(e->pushang);
        e->damagedir[0] = 0;
        e->damagedir[1] = 0;
        e->damagedir[2] = 0;
    clamp:
        pz = e->pushed[2];
        py = e->pushed[1];
        px = e->pushed[0];
        if (px * px + py * py + pz * pz > 1600.0) {
            NormalVector(e->pushed);
            e->pushed[0] *= 40.0;
            e->pushed[1] *= 40.0;
            e->pushed[2] *= 40.0;
        }
        e->damage = 0;
        e->damagetype = 0;
        if (e->health <= 0.0f)
            RequestEnemyAction(e, 0x20);
        else
            SetSkinFX(&e->skinfx, lbl_00BAE834, 1, 1.0f, 1);
    }
    pz = e->pushed[2];
    px = e->pushed[0];
    e->pushmag2 = px * px + pz * pz;
}

GDL_STATIC void enemy_mod_alpha(struct enemy *e, int delta)
{
    int alpha = MBTreeGetAlpha(e->objgrp.node);

    if ((delta > 0 && alpha >= 255) || (delta < 0 && alpha == 0))
        return;
    alpha += vb_elapsed * delta;
    if (alpha < 0)
        alpha = 0;
    else if (alpha > 255)
        alpha = 255;
    if (alpha == 255) {
        MBTreeSetFlags(e->objgrp.node, 2, 0);
        MBTreeSetFlags(e->shadow, 2, 0);
    } else {
        MBTreeSetAlpha(e->objgrp.node, alpha, 1);
        MBTreeSetAlpha(e->shadow, alpha, 1);
        MBTreeClearFlags(e->objgrp.node, 2, 0);
        MBTreeClearFlags(e->shadow, 2, 0);
    }
}

GDL_STATIC int FoundSuicideBomber(int ii)
{
    struct enemy *e = &enemies[ii];
    int sb = lbl_00BDB1C0;

    float dx, dy, dz;

    if (sb < 0 || enemies[sb].state != 1 || enemies[sb].actual_dist > e->sight ||
        ii == sb || e->birth_style || e->dead_end > 0)
        return 0;
    dx = enemies[sb].objgrp.worldmat[3][0] - e->objgrp.worldmat[3][0];
    dy = enemies[sb].objgrp.worldmat[3][1] - e->objgrp.worldmat[3][1];
    dz = enemies[sb].objgrp.worldmat[3][2] - e->objgrp.worldmat[3][2];
    if (dx * dx + dy * dy + dz * dz < 100.0)
        return -1;
    return 0;
}

GDL_STATIC void DeadEnd(int ii, int val)
{
    struct enemy *e = &enemies[ii];

    if (e->dead_end <= 0) {
        e->dead_end = val;
        if (val >= 60 && (e->daction == 3 || e->daction == 4))
            e->daction = 0;
    }
}

GDL_STATIC int get_turn_dir(float *a, float *b)
{
    float ax = a[0];
    float az = a[2];
    float bx = b[0];
    float bz = b[2];

    float dx = fabs(ax - bx);
    float dz = fabs(az - bz);

    if (dx >= dz)
        return az < bz ? 1 : -1;
    return ax < bx ? -1 : 1;
}

GDL_STATIC int set_turn_dir(struct enemy *e)
{
    struct player *p = &players[e->closest];
    float z1, x1, x2, z2;
    float dx, dz;
    float a;

    if (p->mikey_dropped_flag > 2) {
        dx = e->objgrp.worldmat[3][0] - p->mikey_objgrp.worldmat[3][0];
        dz = e->objgrp.worldmat[3][2] - p->mikey_objgrp.worldmat[3][2];
    } else {
        dx = e->objgrp.worldmat[3][0] - p->objgrp.worldmat[3][0];
        dz = e->objgrp.worldmat[3][2] - p->objgrp.worldmat[3][2];
    }
    a = e->pyr[1] + PI / 6;
    a = FIXANG(a);
    x1 = sin(a) + dx;
    z1 = cos(a) + dz;
    a = e->pyr[1] - PI / 6;
    a = FIXANG(a);
    x2 = sin(a) + dx;
    z2 = cos(a) + dz;
    return z2 * z2 + x2 * x2 <= z1 * z1 + x1 * x1 ? -1 : 1;
}

GDL_STATIC int set_turn_to_ms(struct enemy *e)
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

GDL_STATIC float get_target_ang(struct enemy *e)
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

GDL_STATIC float get_face_ang(struct enemy *e, int mode)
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

extern float faceang;

/* Stand-in for the callers after this range; objfix drops it. 64-bit
 * builds use the real do_ai (enemy.17.c). */
#ifdef _MSC_VER
int do_ai(int ii)
{
    struct enemy *e = &enemies[ii];

    enemy_knockback_control(e);
    enemy_mod_alpha(e, ii);
    if (FoundSuicideBomber(ii))
        return 1;
    DeadEnd(ii, e->count);
    e->count = get_turn_dir(e->dest, e->birth_pos);
    e->count += set_turn_dir(e);
    e->count += set_turn_to_ms(e);
    e->ang = get_target_ang(e);
    faceang = get_face_ang(e, ii);
    return e->state ? 0 : -1;
}
#else
int do_ai(int ii);
#endif

#pragma auto_inline(on)

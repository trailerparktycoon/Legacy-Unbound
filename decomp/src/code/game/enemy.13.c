/* code\game\enemy.c, continued: 0x43730-0x43870 (move_logic14 to logic10_attacking). */
#include "shared/gdl_static.h"
#include "shared/enemy.h"
#include "shared/item.h"
#include <math.h>
#include "shared/player.h"
#include "game/enemy.h"

void UpdateObjColOffset(struct OBJGRP *obj, float *coll_offset);

#pragma auto_inline(off)

int do_ai(int ii);

/* Stand-ins for the file's earlier register-argument statics, written only
 * so cl gives them the original's conventions; objfix drops these copies. */
extern int lbl_00BDB1C0;
extern unsigned __int64 AuxLevels;
extern unsigned int vb_elapsed;
extern float faceang;
extern char lbl_0011D658[];
extern char lbl_0011D664[];
extern char lbl_0011D670[];
float get_yaw(float *a, float *b);

/* 64-bit builds (no objfix) declare the stand-ins instead, so the calls
 * reach the real functions (C, or the port's stubs). */
#ifndef _MSC_VER
void format_brain(int ii);
int FoundSuicideBomber(int ii);
float get_face_ang(struct enemy *e, int mode);
float turn_enemy_ang(struct enemy *e, float ang);
void do_enemy_move(int ii);
void set_enemy_trans(struct enemy *e, float spd, float ang);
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

static float get_face_ang(struct enemy *e, int mode)
{
    if (e->closest >= 0 && mode) {
        if (enemies[e->closest].visible > 2)
            return get_yaw(enemies[e->closest].trans, e->objgrp.worldmat[3]);
        return get_yaw(enemies[e->closest].dest, e->objgrp.worldmat[3]);
    }
    return e->ang;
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

void RequestEnemyAction(struct enemy *e, int action);

#ifdef _MSC_VER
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

#define PI 3.141592654
#define FIXANG(a) ((a) > PI ? (a) - 2 * PI : (a) <= -PI ? (a) + 2 * PI : (a))

GDL_STATIC void move_logic14(int ii)
{
    struct enemy *e = &enemies[ii];
    float d;
    float step;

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
    if (e->close_dist <= 8.0) {
        e->algorithm = 0;
        do_ai(ii);
        return;
    }
    if (e->algorithm != e->prev_ai)
        format_brain(ii);
    faceang = get_face_ang(e, 1);
    e->count -= vb_elapsed;
    if (e->count <= 0) {
        e->flag1 = -e->flag1;
        if (e->flag1 > 0)
            e->ang += PI / 2;
        else
            e->ang -= PI / 2;
        e->ang = FIXANG(e->ang);
        e->count += 45;
        e->mode1++;
    }
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    set_enemy_trans(e, 1.0f, e->ang);
    do_enemy_move(ii);
    d = faceang - e->ang;
    d = FIXANG(d);
    if (e->counter1 <= 0 &&
        (e->dead_end > 0 || (e->mode1 >= 4 && fabs(d) > PI / 2))) {
        step = e->flag2 * (PI / 12) + PI / 4;
        if (e->mode1 >= 4)
            e->flag1 = -e->flag1;
        e->dead_end = 0;
        e->ang = get_yaw(players[e->closest].objgrp.worldmat[3], e->objgrp.worldmat[3]);
        if (e->flag1 > 0)
            e->ang += step;
        else
            e->ang -= step;
        e->ang = FIXANG(e->ang);
        e->count = 0;
        e->mode1 = 0;
        e->flag2++;
        e->counter1 = 0x1e;
        return;
    }
    if (e->flag2 > 0)
        e->flag2--;
    e->counter1 -= vb_elapsed;
}

GDL_STATIC void move_logic13(int ii)
{
    struct enemy *e = &enemies[ii];
    struct item *gen = e->generator;
    struct enemy *t;
    float *tp;
    float *ep;
    float ang;
    float dx, dy, dz;
    int next;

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
    if (AuxLevels & 0x10) {
        if (ii == e->prev_enemy)
            AudioEndGame(lbl_0011D658, ii);
        if (ii == e->next_enemy)
            AudioEndGame(lbl_0011D664, ii);
        if (e->prev_enemy >= 0 && e->prev_enemy == e->next_enemy)
            AudioEndGame(lbl_0011D670, ii, e->prev_enemy);
    }
    if (gen && e->prev_enemy >= 0) {
        if (e->algorithm != e->prev_ai)
            format_brain(ii);
        t = &enemies[e->prev_enemy];
        ep = e->objgrp.worldmat[3];
        tp = t->objgrp.worldmat[3];
        ang = get_yaw(tp, ep);
        e->ang = ang;
        set_enemy_trans(e, 1.0f, ang);
        e->pyr[1] = turn_enemy_ang(e, e->ang);
        do_enemy_move(ii);
        dx = tp[0] - ep[0];
        dy = t->objgrp.worldmat[3][1] - e->objgrp.worldmat[3][1];
        dz = t->objgrp.worldmat[3][2] - e->objgrp.worldmat[3][2];
        if (sqrt(dx * dx + dy * dy + dz * dz) >= 15.0) {
            e->lost += vb_elapsed;
            if (e->lost >= 0xb4) {
                t = &enemies[e->prev_enemy];
            again:
                next = t->prev_enemy;
                t->algorithm = 7;
                t->old_ai = 7;
                t->next_enemy = -1;
                t->prev_enemy = -1;
                t = &enemies[next];
                if (next >= 0)
                    goto again;
                e->prev_enemy = -1;
            }
        }
        return;
    }
    e->algorithm = 7;
    do_ai(ii);
}

GDL_STATIC void move_logic12(int ii)
{
    struct enemy *e = &enemies[ii];
    struct item *gen = e->generator;
    float ang;

    if (FoundSuicideBomber(ii)) {
        e->algorithm = 0x18;
        do_ai(ii);
        return;
    }
    if (e->mode1 < 2 && gen) {
        if (e->algorithm != e->prev_ai)
            format_brain(ii);
        ang = get_face_ang(e, 1);
        e->ang = ang;
        e->pyr[1] = turn_enemy_ang(e, ang);
        do_enemy_move(ii);
        switch (e->mode1) {
        case 0:
            ((unsigned char *)gen->data.raw)[10] |= (unsigned char)e->flag1;
            e->objgrp.worldmat[3][0] = e->dest[0];
            e->objgrp.worldmat[3][1] = e->dest[1];
            e->objgrp.worldmat[3][2] = e->dest[2];
            UpdateObjColOffset(&e->objgrp, e->coll_offset);
            e->mode1 = 1;
            return;
        case 1:
            if (((unsigned char *)gen->data.raw)[10] != 7)
                return;
            e->dest[0] = 0;
            e->dest[1] = 0;
            e->dest[2] = 0;
        }
        e->mode1 = 2;
        return;
    }
    e->algorithm = 0;
    do_ai(ii);
}

GDL_STATIC int logic10_attacking(int ii)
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

static void move_logic10(int ii)
{
    int *p = &ii;

    if (!logic10_attacking(*p))
        enemies[*p].moved = 0;
}

/* Stand-in for the dispatcher after this range; objfix drops it. 64-bit
 * builds use the real do_ai (enemy.17.c). */
#ifdef _MSC_VER
int do_ai(int ii)
{
    int ai = enemies[ii].algorithm;

    if (ai == 10)
        move_logic10(ii);
    else if (ai == 12)
        move_logic12(ii);
    else if (ai == 13)
        move_logic13(ii);
    else if (ai == 14)
        move_logic14(ii);
    return 0;
}
#endif

#pragma auto_inline(on)

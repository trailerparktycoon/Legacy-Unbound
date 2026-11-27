/* code\game\enemy.c, continued: 0x405F0-0x40EC0 (do_enemy_move). Non-matching
 * unit (nonmatching.txt): it builds to 2160 of 2250 bytes with the same
 * frame (0x88), stack slots (the PDB's locals in its order, slide in its own
 * scope so it shares ehheight's slot), registers and calls. What is left is
 * block layout: the original keeps the player-hit path inline, then the
 * matrix and shadow code, then the enemy and item collision code, and gives
 * every blocked10/blocked20 arm its own copy; cl 9466 moves the player-hit
 * path to the end and merges the arms with equal arguments, wherever the
 * source puts them. The statics below are stand-ins written only so cl gives
 * them the original's register conventions (get_turn_dir a in ecx and b in
 * eax, blocked10 and blocked20 i in eax, short_wait in edi, long_wait in esi,
 * do_enemy_attack i in eax); objfix drops them. 64-bit builds declare them
 * instead. */
#include "shared/gdl_static.h"
#include "shared/enemy.h"
#include "shared/item.h"
#include <math.h>
#include <stdlib.h>
#include "shared/player.h"
#include "game/enemy.h"

#pragma auto_inline(off)

extern unsigned int vb_elapsed;
extern float SPF;
extern float faceang;
float fqdist(float x, float y);
void CreateYPRMatrix(float (*mat)[4], const float *pyr);
void CopyMat3(float (*src)[4], float (*dst)[4]);
void UpdateObjColOffset(struct OBJGRP *obj, float *coll_offset);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
int DeleteEffect(int idx, int force);
int do_enemy_collide(int i, float moveamt);
int EnemyCollidePlayer(int ii, int a, float *p1, float *p2, float rad, float hht);
int EnemyCollideEnemy(int ii, float *p1, float *p2, float *colp, float rad,
                      float hht, int *out);
int DoEnemyItemCollide(int num, float *startp, float *endp, int didmove);

#define PI 3.141592654
#define FIXANG(a) ((a) > PI ? (a) - 2 * PI : (a) <= -PI ? (a) + 2 * PI : (a))

#ifndef _MSC_VER
int get_turn_dir(float *a, float *b);
void blocked10(int i, int short_wait, int long_wait);
void blocked20(int i, int short_wait, int long_wait);
void do_enemy_attack(int ii);
#else
#pragma auto_inline(on)
static __forceinline void DeadEnd(int ii, int val)
{
    struct enemy *e = &enemies[ii];

    if (e->dead_end <= 0) {
        e->dead_end = val;
        if (val >= 60 && (e->daction == 3 || e->daction == 4))
            e->daction = 0;
    }
}

static int get_turn_dir(float *a, float *b)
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

static void blocked20(int i, int short_wait, int long_wait)
{
    struct enemy *e = &enemies[i];

    if (abs(e->route) <= 2) {
        e->collided++;
        DeadEnd(i, short_wait);
    } else {
        DeadEnd(i, long_wait);
        e->ang = faceang + PI;
        e->ang = FIXANG(e->ang);
        e->pyr[1] = e->ang;
        e->collided = 0;
        e->route = 0;
    }
    if (e->collided >= 7) {
        e->route = -e->route * 2;
        e->collided = 0;
    }
}

static void blocked10(int i, int short_wait, int long_wait)
{
    struct enemy *e = &enemies[i];

    if (abs(e->route) <= 2) {
        e->collided++;
        DeadEnd(i, short_wait);
    } else {
        DeadEnd(i, long_wait);
        e->ang = faceang;
        e->pyr[1] = faceang;
        e->collided = 0;
        e->route = 0;
    }
    if (e->collided >= 7) {
        e->route = -e->route * 2;
        e->collided = 0;
    }
}

#pragma auto_inline(off)
static void do_enemy_attack(int ii)
{
    struct enemy *e = &enemies[ii];

    if (e->type == 0x1e && e->stun_timer <= 0)
        e->attack_timer -= vb_elapsed;
}
#endif

void do_enemy_move(int i)
{
    struct enemy *e = &enemies[i];
    int ai = e->algorithm;
    int notrans = 0;
    float erad = e->rad;
    float ehheight = e->hht;
    float ppos[4];
    float oldpos[4];
    float moveamt;
    float mat1[4][4];
    float npos[4];
    int hit;
    int res;
    struct enemy *other;

    if (e->stun_timer > 0) {
        e->stun_timer -= vb_elapsed;
        e->trans[0] = 0;
        e->trans[1] = 0;
        e->trans[2] = 0;
    }
    if (e->action >= 0x1c) {
        e->trans[0] = 0;
        e->trans[1] = 0;
        e->trans[2] = 0;
    }
    e->trans[0] += SPF * e->pushed[0];
    e->trans[1] += SPF * e->pushed[1];
    e->trans[2] += SPF * e->pushed[2];
    moveamt = fqdist(e->trans[0], e->trans[2]);
    if (moveamt > 0.001)
        e->moved = 1;
    else
        e->moved = 0;
    hit = do_enemy_collide(i, moveamt);
    oldpos[0] = e->objgrp.worldmat[3][0];
    oldpos[1] = e->objgrp.worldmat[3][1];
    oldpos[2] = e->objgrp.worldmat[3][2];
    e->objgrp.worldmat[3][0] += e->trans[0];
    e->objgrp.worldmat[3][1] += e->trans[1];
    e->objgrp.worldmat[3][2] += e->trans[2];
    ppos[0] = e->objgrp.coll_pos[0];
    ppos[1] = e->objgrp.coll_pos[1];
    ppos[2] = e->objgrp.coll_pos[2];
    npos[0] = ppos[0] + e->trans[0];
    npos[1] = ppos[1] + e->trans[1];
    npos[2] = ppos[2] + e->trans[2];
    if (e->visactive)
        e->coll_pnum = EnemyCollidePlayer(i, 0, ppos, npos, erad + 0.5, ehheight);
    else
        e->coll_pnum = -1;
    if (e->coll_pnum < 0)
        goto nohit;
    {
        e->coll_enenum = -1;
        e->objgrp.worldmat[3][1] = oldpos[1];
        e->coll_ip = 0;
        e->moved = 0;
        e->trans[0] = 0;
        e->trans[1] = 0;
        e->trans[2] = 0;
        e->objgrp.worldmat[3][0] = oldpos[0];
        e->objgrp.worldmat[3][2] = oldpos[2];
        UpdateObjColOffset(&e->objgrp, e->coll_offset);
        e->route = get_turn_dir(e->objgrp.worldmat[3],
                                players[e->coll_pnum].objgrp.worldmat[3]);
        do_enemy_attack(i);
    }
finish:
    if (e->state) {
        if (e->pushmag2 > 0.1)
            e->pyr[1] = e->pushang;
        CreateYPRMatrix(mat1, e->pyr);
        CopyMat3(mat1, e->objgrp.worldmat);
        if (e->shadow) {
            e->shadow->mat[3][0] = e->objgrp.worldmat[3][0];
            e->shadow->mat[3][1] = e->objgrp.worldmat[3][1];
            e->shadow->mat[3][2] = e->objgrp.worldmat[3][2];
            if (e->action == 1)
                MBTreeSetFlags(e->shadow, 2, 0);
            else
                MBTreeClearFlags(e->shadow, 2, 0);
        }
    }
    goto done;
nohit:
    if (e->type == 0x1e && e->specialfx >= 0)
        e->specialfx = DeleteEffect(e->specialfx, 0);
    if (e->attack_timer > 0) {
        e->attack_timer -= vb_elapsed;
        if (e->attack_timer <= 0)
            e->attack_timer = 0;
    }
    {
        int slide;

        if (!hit)
            res = EnemyCollideEnemy(i, ppos, npos, npos, erad, ehheight, &slide);
        else
            res = EnemyCollideEnemy(i, ppos, npos, npos, erad, ehheight, 0);
    }
    e->coll_enenum = res;
    if (res >= 0) {
        other = 0;
        e->coll_ip = 0;
        if (res < 0x10000) {
            other = &enemies[res];
            other->coll_enenum = i;
        }
        if (other && e->pushmag2 > 1.0 && e->action >= 0x1c) {
            other->pushed[0] += e->pushed[0] * 0.5;
            other->pushed[1] += e->pushed[1] * 0.5;
            other->pushed[2] += e->pushed[2] * 0.5;
            other->trans[0] = e->trans[0] * 0.5;
            other->trans[1] = e->trans[1] * 0.5;
            other->trans[2] = e->trans[2] * 0.5;
        } else {
            notrans = 1;
            e->moved = 0;
            e->objgrp.worldmat[3][0] = oldpos[0];
            e->objgrp.worldmat[3][1] = oldpos[1];
            e->objgrp.worldmat[3][2] = oldpos[2];
            e->trans[0] = 0;
            e->trans[1] = 0;
            e->trans[2] = 0;
        }
        UpdateObjColOffset(&e->objgrp, e->coll_offset);
        if (other && ai == 0) {
            e->route = get_turn_dir(e->objgrp.worldmat[3],
                                    other->objgrp.worldmat[3]);
            DeadEnd(i, 60);
        } else if (other && (ai == 7 || ai == 8 || ai == 10 || ai == 0x14)) {
            if (e->route == 0 || abs(e->route) > 2) {
                e->route = get_turn_dir(e->objgrp.worldmat[3],
                                        other->objgrp.worldmat[3]);
                e->collided = 0;
            }
            if (ai == 7)
                blocked10(i, 15, 50);
            else if (ai == 8)
                blocked10(i, 10, 60);
            else if (ai == 10)
                blocked10(i, 15, 50);
            else if (ai == 0x14)
                blocked20(i, 10, 30);
        } else {
            DeadEnd(i, 20);
        }
        e->area = 2;
    }
    if (notrans)
        goto finish;
    {
    if (DoEnemyItemCollide(i, ppos, npos, e->moved)) {
        e->objgrp.worldmat[3][1] = oldpos[1];
        e->moved = 0;
        e->trans[0] = 0;
        e->trans[1] = 0;
        e->trans[2] = 0;
        e->objgrp.worldmat[3][0] = oldpos[0];
        e->objgrp.worldmat[3][2] = oldpos[2];
        UpdateObjColOffset(&e->objgrp, e->coll_offset);
        if (ai == 0) {
            if (e->coll_ip->objgrp.node)
                e->route = get_turn_dir(e->objgrp.worldmat[3],
                                        e->coll_ip->objgrp.worldmat[3]);
            DeadEnd(i, 60);
        } else if ((ai == 7 || ai == 8 || ai == 10 || ai == 0x14) &&
                   e->coll_ip->objgrp.node) {
            if (e->route == 0 || abs(e->route) > 2) {
                e->route = get_turn_dir(e->objgrp.worldmat[3],
                                        e->coll_ip->objgrp.worldmat[3]);
                e->collided = 0;
            }
            if (ai == 7)
                blocked10(i, 15, 15);
            else if (ai == 8)
                blocked10(i, 15, 15);
            else if (ai == 10)
                blocked10(i, 15, 15);
            else if (ai == 0x14)
                blocked20(i, 15, 15);
        } else if (e->dead_end <= 0) {
            e->dead_end = 20;
        }
        e->area = 3;
    } else {
        if (ai == 0) {
            if (e->dead_end <= 0) {
                e->route = 1;
                e->collided = 0;
            }
        } else if (ai == 2 || ai == 4) {
            if (--e->play <= 0)
                e->count = 0;
        }
    }
    }
    goto finish;
done:
    if (e->moved == 0 && (e->action == 3 || e->action == 4 || e->action == 0))
        e->stopped += vb_elapsed;
    else
        e->stopped = 0;
    if (e->stopped > 180)
        e->stopped = 0;
    if (e->stopped > 60 && (e->daction == 3 || e->daction == 4) && ai != 0x12 &&
        e->type != 0x1d)
        e->daction = 0;
}

#pragma auto_inline(off)

/* code\game\enemy.c, continued: 0x402D0-0x405F0 (do_enemy_collide), in
 * nonmatching.txt: the original loads e->algorithm and e->type through
 * i * 0x394 and only then forms e with a lea; cl forms e first (add), which
 * moves the rest by 4 bytes. Everything after the entry matches.
 *
 * blocked20 to EnemyCollideFloor stay asm; the statics below give cl their
 * register conventions (cc.py drops them). blocked20 and blocked10 build
 * byte for byte with DeadEnd as a __forceinline helper outside the
 * auto_inline(off) pragma. blocked08 and blocked07 are blocked10's ICF
 * twins (the ai 7 and 8 calls). blocked00 builds byte for byte in
 * enemy.8b.c; EnemyCollideFloor is a non-matching unit (enemy.8c.c). */
#include "shared/gdl_static.h"
#include "shared/enemy.h"
#include "game/enemy.h"
#include "game/worldcol.h"
#include <stdlib.h>

#define PI 3.141592654
#define FIXANG(a) ((a) > PI ? (a) - 2 * PI : (a) <= -PI ? (a) + 2 * PI : (a))

extern float SPF;
extern float faceang;
/* The enemy floor hit (a struct worldcol) and the enemy root node. */
extern struct worldcol enemy_floor_col;      /* 0xBDA720 */
extern struct mbnode *lbl_00BDB1B8;
extern float enemy_wall_collp[3];
extern struct worldobj *enemy_wall_colobj;
float fqdist(float x, float y);
void CopyMat3(float (*src)[4], float (*dst)[4]);
void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);
int WorldObjGetAllFlags(struct worldobj *wobj);
float NormalVector(float *v);
float NormalVector2D(float *v);
extern float lbl_00BD4B94;
void damage_enemy(struct enemy *e_ptr, float damage, int player, int type,
                  float *hitpos, float *damagedir, int audio);

static __forceinline void DeadEnd(int ii, int val)
{
    struct enemy *e = &enemies[ii];

    if (e->dead_end <= 0) {
        e->dead_end = val;
        if (val >= 60 && (e->daction == 3 || e->daction == 4))
            e->daction = 0;
    }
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

static void blocked08(int i, int short_wait, int long_wait)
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

static void blocked07(int i, int short_wait, int long_wait)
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

GDL_STATIC void blocked00(int i)
{
    struct enemy *e = &enemies[i];

    if (abs(e->route) <= 2) {
        e->collided++;
        DeadEnd(i, 5);
    } else {
        e->collided++;
        DeadEnd(i, 60);
    }
    if (e->collided >= 9) {
        e->route = -e->route * 2;
        e->collided = 0;
        if (abs(e->route) > 2) {
            e->ang = faceang;
            e->pyr[1] = faceang;
        }
    }
}

#pragma auto_inline(off)

static void EnemyWorldDamage(struct enemy *ep, struct worldobj *wobj, float *epos,
                             float *colpos)
{
    float kbdir[3];
    int flags = WorldObjGetAllFlags(wobj);
    int dtype;

    if (ep->type == 27)
        return;
    dtype = flags & 0xF0000;
    if (!dtype)
        return;
    if ((flags & 0x2000000) && !(flags & 0x8000000))
        return;
    kbdir[0] = epos[0] - colpos[0];
    kbdir[1] = 0;
    kbdir[2] = epos[2] - colpos[2];
    NormalVector2D(kbdir);
    switch (dtype) {
    case 0x10000:
        damage_enemy(ep, 5.0f, -1, 0, colpos, kbdir, 1);
        break;
    case 0x20000:
        damage_enemy(ep, 5.0f, -1, 0x10, colpos, kbdir, 1);
        break;
    case 0x30000:
    case 0x40000:
    case 0x50000:
        damage_enemy(ep, 15.0f, -1, 0x20, colpos, kbdir, 1);
        break;
    }
}

static int EnemyCollideWalls(struct enemy *ep, float *ppos, float *dpos, float erad)
{
    float npos[4];

    erad *= 1.5;
    npos[0] = ppos[0] + dpos[0];
    npos[1] = ppos[1] + dpos[1];
    npos[2] = ppos[2] + dpos[2];
    enemy_wall_colobj = EnemyWallCollide(ppos, npos, enemy_wall_collp, erad);
    if (!enemy_wall_colobj)
        return 0;
    EnemyWorldDamage(ep, enemy_wall_colobj, ppos, enemy_wall_collp);
    if (enemy_wall_colobj->flags & 0x38)
        return 0;
    if (ep->ai_flags & 1)
        return 1;
    if (SlideAlongWall(ppos, dpos, enemy_wall_collp, wall_col.mat[1], erad) >= 0)
        return 1;
    dpos[2] = 0;
    dpos[0] = 0;
    return 2;
}

/* EnemyCollideFloor (0x3FFA0): enemy.8c.c compiles it (non-matching). It
 * steps down onto the floor ahead: a step limit that halves when the enemy
 * walks away from its birth point, a second probe at the plain move when the
 * stretched one lands too far below, then the wall slide for hitwall 1 and 3.
 * Known from the target: the birth-distance test computes the stepped sum
 * first (s2*s2 + s1*s1 + s0*s0 > d2*d2 + ...); -hht - 5.0 and erad * 0.5
 * are recomputed at both FloorCollide calls (no named locals), which gives
 * the 0x24 frame; the tail tests hitwall 1, 2, 3 as an if chain (not a
 * switch, which cl turns into dec) and stores ep->floory twice on the slide
 * path. Written that way, cl passes ep in ecx and dpos on the stack, where
 * the original passes ppos in eax and dpos in esi, so it stays as below. */
GDL_STATIC struct worldobj *EnemyCollideFloor(struct enemy *ep, float *ppos, float *dpos,
                                              float erad, int hitwall, float moveamt)
{
    float dpos1[3];
    float floory;
    float stepdy;
    struct worldobj *floorcol;
    struct worldobj *wobj;
    float npos[3];
    float reach;
    float dy;
    float hrad;
    float bot;

    reach = erad + moveamt;
    stepdy = (reach + 0.1) * 2;
    if (ep->type == 29 || ep->hht <= 2.0) {
        float d0 = ep->birth_pos[0] - ppos[0];
        float d1 = ep->birth_pos[1] - ppos[1];
        float d2 = ep->birth_pos[2] - ppos[2];
        float s0 = d0 + dpos[0];
        float s1 = d1 + dpos[1];
        float s2 = d2 + dpos[2];

        if (d2 * d2 + d1 * d1 + d0 * d0 < s2 * s2 + s1 * s1 + s0 * s0)
            stepdy = reach * 0.5;
    }
    dpos1[0] = dpos[0];
    dpos1[1] = dpos[1];
    dpos1[2] = dpos[2];
    reach = NormalVector(dpos1) + erad;
    dpos1[0] *= reach;
    dpos1[1] *= reach;
    dpos1[2] *= reach;
    npos[0] = dpos1[0] + ppos[0];
    npos[1] = dpos1[1] + ppos[1];
    npos[2] = dpos1[2] + ppos[2];
    hrad = erad * 0.5;
    bot = -ep->hht - 5.0;
    floorcol = FloorCollide(npos, &enemy_floor_col, hrad, ep->hht, bot, 0, 2);
    if (!floorcol) {
        if (ep->pushmag2 < 0.01)
            goto stop;
        ep->floory = lbl_00BD4B94 - 1000.0;
        return 0;
    }
    EnemyWorldDamage(ep, floorcol, ppos, enemy_floor_col.mat[3]);
    floory = enemy_floor_col.mat[3][1];
    dy = floory - (ep->floory - ep->flooroffset);
    if (dy < 0)
        dy = -dy;
    if (dy > stepdy) {
        if (ep->pushmag2 < 0.01)
            goto stop;
        ep->floory = floory + ep->flooroffset;
        return 0;
    }
    wobj = floorcol;
    if (moveamt > 0 && moveamt * 0.1 < dy) {
        npos[0] = ppos[0] + dpos[0];
        npos[1] = ppos[1] + dpos[1];
        npos[2] = dpos[2] + ppos[2];
        wobj = FloorCollide(npos, &enemy_floor_col, hrad, ep->hht, bot, 0, 2);
        if (!wobj)
            goto stop;
        floory = enemy_floor_col.mat[3][1];
    }
    if (hitwall == 1 || (hitwall == 3 && enemy_wall_colobj != wobj)) {
        if (ep->ai_flags & 1)
            goto stop;
        if (SlideAlongWall(ppos, dpos, enemy_wall_collp, wall_col.mat[1], erad) < 0)
            goto stop;
    } else if (hitwall == 2) {
        goto stop;
    }
    ep->floory = floory + ep->flooroffset;
    if (ep->shadow)
        CopyMat3(enemy_floor_col.mat, (float (*)[4])ep->shadow);
    return wobj;
stop:
    dpos[2] = 0;
    dpos[0] = 0;
    return 0;
}

int do_enemy_collide(int i, float moveamt)
{
    struct enemy *e = &enemies[i];
    float *dpos = e->trans;
    int ai = e->algorithm;
    float ppos[4];
    float dy;
    float lim = SPF * -16.0;
    int hitwall = 0;
    float erad;
    struct worldobj *wobj;
    int surf;

    if (e->type == 31 || e->dead_end <= 0)
        e->area = 0;
    if (!e->moved && e->floor_wobj && !(e->floor_wobj->flags & 0x1000))
        goto done;
    {
        erad = e->rad;
        ppos[0] = e->objgrp.coll_pos[0];
        ppos[1] = e->objgrp.coll_pos[1];
        ppos[2] = e->objgrp.coll_pos[2];
        ppos[1] += 2.0 - e->flooroffset;
        if (e->moved) {
            if (e->type == 29)
                hitwall = EnemyCollideWalls(e, ppos, dpos, erad * 0.5);
            else
                hitwall = EnemyCollideWalls(e, ppos, dpos, erad);
        }
        wobj = EnemyCollideFloor(e, ppos, dpos, erad, hitwall, moveamt);
        if (wobj) {
            e->floor_wobj = wobj;
            if (e->hht <= 2.0 && (wobj->flags & 0x38)) {
                dpos[2] = 0;
                dpos[0] = 0;
                hitwall = 2;
            }
        } else if (!e->floor_wobj || (e->floor_wobj->flags & 0x1000)) {
            dpos[2] = 0;
            dpos[0] = 0;
            wobj = FloorCollide(ppos, &enemy_floor_col, erad * 0.5, e->hht,
                                -e->hht - 5.0, 0, 2);
            if (wobj) {
                e->floory = enemy_floor_col.mat[3][1] + e->flooroffset;
                if (e->shadow)
                    CopyMat3(enemy_floor_col.mat, (float (*)[4])e->shadow);
            }
        }
        if (wobj) {
            if (wobj->nodeptr && (wobj->flags & 0x1000))
                MBNodeSetParent(e->objgrp.node, wobj->nodeptr);
            else
                MBNodeSetParent(e->objgrp.node, lbl_00BDB1B8);
            surf = wobj->flags;
        } else {
            surf = 0;
        }
        e->floor_surf = surf;
        if (fqdist(dpos[0], dpos[2]) < 0.01) {
            if (ai == 0)
                blocked00(i);
            else if (ai == 7)
                blocked07(i, 10, 60);
            else if (ai == 8)
                blocked08(i, 5, 60);
            else if (ai == 10)
                blocked10(i, 10, 60);
            else if (ai == 20)
                blocked20(i, 3, 30);
            else if (e->dead_end <= 0)
                e->dead_end = 20;
            e->area = 1;
        }
    }
done:
    dy = e->floory - e->objgrp.worldmat[3][1];
    if (dy < -5.0)
        damage_enemy(e, 99999.0f, -1, 0, 0, 0, 0);
    if (dy < lim)
        dy = lim;
    dpos[1] += dy;
    e->floory = dy + e->objgrp.worldmat[3][1];
    return hitwall;
}

#pragma auto_inline(on)

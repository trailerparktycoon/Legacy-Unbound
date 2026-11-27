/* code\game\enemy.c, get_milestone_ang to EnemyCollidePlayer (0x3F1C0-0x3F9B0):
 * whole source for enemy.6.c (get_milestone_ang to turn_enemy_ang), enemy.6b.c
 * (xlate31) and enemy.6c.c (move_logic11). The statics take register
 * arguments; statics.txt exports them. find_neighbor_milestone,
 * blocked00 and EnemyCollidePlayer differ and stay asm; their
 * drafts are under #if 0. blocked20 is enemy.21.c. */
#include "shared/gdl_static.h"
#include "shared/enemy.h"
#include <math.h>
#include <stdlib.h>
#include "shared/player.h"
#include "shared/gamedefs.h"
#include "game/enemy.h"

#pragma auto_inline(off)

extern unsigned int vb_elapsed;
extern float faceang;
extern int right_path[128];
extern int MaxRightPathIndex;
extern float FWRDVAL[45];
/* Per-type turn rates (.rdata). */
extern float lbl_0011D390[];
float fqdist(float x, float y);
void GetMilestonePos(int ms, float *pos);
void RequestEnemyAction(struct enemy *e, int action);
void CreateYPRMatrix(float (*mat)[4], const float *pyr);
void CopyMat3(float (*src)[4], float (*dst)[4]);
void kill_enemy(int num);
int LineCylinderCollide(float *ppos, float *startp, float *endp, float *resp,
                        float rad, float hheight, int flag);

#define PI 3.141592654
#define FIXANG(a) ((a) > PI ? (a) - 2 * PI : (a) <= -PI ? (a) + 2 * PI : (a))

GDL_STATIC float get_milestone_ang(struct enemy *e, int ms)
{
    float mpos[3];

    GetMilestonePos(ms, mpos);
    return get_yaw(mpos, e->objgrp.worldmat[3]);
}

GDL_STATIC void set_enemy_trans(struct enemy *e, float spdmul, float dir)
{
    float dx, dz;

    if (e->type == BossType || e->action == 1)
        return;
    RequestEnemyAction(e, spdmul >= 1.25 ? 4 : 3);
    if (e->action != 3 && e->action != 4 && e->action != 0x16 &&
        e->action != 0x17 && e->coll_pnum < 0)
        return;
    if (e->prev_dir != dir) {
        e->prev_dir = dir;
        e->xspd = sin(dir);
        e->zspd = cos(dir);
    }
    dz = e->zspd * FWRDVAL[e->type] * spdmul;
    dx = e->xspd * FWRDVAL[e->type] * spdmul;
    e->trans[0] += dx;
    e->trans[2] += dz;
}

GDL_STATIC float turn_enemy_ang(struct enemy *e, float desty)
{
    float maxdy;
    float angle;
    float diff;
    int done = 0;
    int dir;

    if (e->action >= 0x1c)
        return e->pyr[1];
    angle = e->pyr[1];
    maxdy = lbl_0011D390[e->type];
    if (e->action != 1) {
        if (e->action == 4 || e->action == 0x1d)
            maxdy *= 3.0;
        diff = desty - angle;
        diff = FIXANG(diff);
        maxdy *= (float)vb_elapsed;
        if (diff >= 0.0f) {
            if (diff <= maxdy)
                done = 1;
            dir = 1;
        } else {
            if (diff >= -maxdy)
                done = 1;
            dir = -1;
        }
        if (done)
            angle = desty;
        else if (dir > 0)
            angle += maxdy;
        else
            angle -= maxdy;
        angle = FIXANG(angle);
    }
    return angle;
}

#if 0
/* Draft: the original keeps MaxRightPathIndex in edx and takes cur in eax and
 * numtries in ecx; cl gives this one edx/eax and other registers after. */
static int find_neighbor_milestone(int cur, int numtries)
{
    int i;
    int a, b;
    float x, y, z;
    float d1, d2;
    float p2[3];

    for (i = 0; i < MaxRightPathIndex; i++)
        if (right_path[i] == cur)
            break;
    if (i >= MaxRightPathIndex)
        return -1;
    if (i - numtries < 0)
        return right_path[i + numtries];
    if (i + numtries > MaxRightPathIndex - 1)
        return right_path[i - numtries];
    a = right_path[i - numtries];
    b = right_path[i + numtries];
    x = Milestones[a].objgrp.worldmat[3][0];
    y = Milestones[a].objgrp.worldmat[3][1];
    z = Milestones[a].objgrp.worldmat[3][2];
    d1 = sqrt(z * z + y * y + x * x);
    p2[0] = Milestones[b].objgrp.worldmat[3][0];
    p2[1] = Milestones[b].objgrp.worldmat[3][1];
    p2[2] = Milestones[b].objgrp.worldmat[3][2];
    d2 = sqrt(p2[2] * p2[2] + p2[1] * p2[1] + p2[0] * p2[0]);
    return d1 < d2 ? a : b;
}
#endif

GDL_STATIC void xlate31(struct enemy *e, float spd)
{
    float ang = e->ang;
    float dx, dz;

    if (ang != e->prev_dir) {
        e->xspd = sin(ang);
        e->zspd = cos(ang);
        e->prev_dir = ang;
    }
    dz = e->zspd * FWRDVAL[e->type] * spd;
    dx = e->xspd * FWRDVAL[e->type] * spd;
    e->trans[0] += dx;
    e->trans[2] += dz;
}

GDL_STATIC void move_logic11(int i)
{
    struct enemy *e = &enemies[i];
    float mat1[4][4];

    e->daction = 0;
    e->ang += (float)((float)vb_elapsed * PI) * (1.0 / 180.0);
    e->ang = FIXANG(e->ang);
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    CreateYPRMatrix(mat1, e->pyr);
    CopyMat3(mat1, e->objgrp.worldmat);
    if (!e->generator || (e->state == 7 && Options.gen_active > 1))
        kill_enemy(i);
}

/* blocked20 has DeadEnd (0x3EE30, enemy.5.c) inline, a __forceinline helper
 * outside the auto_inline(off) pragma. enemy.21.c keeps it; the stand-in
 * caller gives it the original's eax/edi/esi arguments, and objfix drops
 * it. */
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

GDL_STATIC void blocked20(int i, int short_wait, int long_wait)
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

GDL_STATIC void blocked10(int i, int short_wait, int long_wait)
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

#ifdef _MSC_VER
int do_enemy_collide(int i, float moveamt)
{
    blocked20(i, 3, 30);
    blocked10(i, 10, 60);
    return 0;
}
#endif

#pragma auto_inline(off)

#if 0
/* blocked00: cl hoists the collided++ above the enemy pointer setup (inc
 * [eax+abs] before the lea); the original does it after the abs. */
static void blocked00(int i)
{
    struct enemy *e = &enemies[i];

    e->collided++;
    if (abs(e->route) <= 2) {
        DeadEnd(i, 5);
    } else {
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

/* EnemyCollidePlayer: the frame differs (cl homes mindist in an argument
 * slot, 0x1C bytes of locals against 0x20) and the player walk uses other
 * registers. get_actual_closest_player is the esi static in enemy.19.c. */
int EnemyCollidePlayer(int idx, int checkall, float *ppos, float *npos,
                       float erad, float ehheight)
{
    struct enemy *e = &enemies[idx];
    float tpos[3];
    float colp[3];
    float mindist = 100000.0f;
    int res = -1;
    int i, start, end;

    if (checkall) {
        start = 0;
        end = 3;
    } else {
        if (e->closest < 0)
            return res;
        end = get_actual_closest_player(e);
        start = end;
    }
    for (i = start; i <= end; i++) {
        struct player *p = &players[i];

        if (p->state != 1)
            continue;
        if (LineCylinderCollide(p->objgrp.coll_pos, ppos, npos, colp,
                                erad + p->rad, ehheight + p->hht, 1)) {
            float d;

            tpos[0] = colp[0] - npos[0];
            tpos[2] = colp[2] - npos[2];
            d = fqdist(tpos[0], tpos[2]);
            if (d < mindist) {
                mindist = d;
                res = i;
            }
        }
    }
    return res;
}
#endif

/* Stand-in for the callers after this range; objfix drops it. 64-bit
 * builds use the real do_ai (enemy.17.c). */
#ifdef _MSC_VER
int do_ai(int ii)
{
    struct enemy *e = &enemies[ii];
    e->ang = get_milestone_ang(e, e->plr_ms);
    set_enemy_trans(e, e->rad, e->ang);
    e->pyr[1] = turn_enemy_ang(e, e->ang);
    xlate31(e, e->hht);
    move_logic11(ii);
    return e->state;
}
#else
int do_ai(int ii);
#endif

#pragma auto_inline(on)

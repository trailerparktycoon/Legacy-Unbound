/* code\game\pmotion.c (PMOTION.OBJ), 0x6BDA0-0x6C330: _PlayerCollideFloor.
 * PlayerCheckMovingFloor, PlayerNewFloor and _PlayerCollideEnemies after it
 * are parked. */
/* Non-matching unit (nonmatching.txt), from the matching pmotion-08 draft: 1424 of 1418 bytes. Everything matches
 * except that cl merges the second -1 return block (the dpos1 path) forward into
 * the third, where the original merges the third back into the second; a goto to
 * a shared label merges the first slide path's blocks as well (1392 bytes). */
#include <math.h>
#include "shared/player.h"
#include "game/worldcol.h"

extern struct worldcol player_floor_col;
extern float lbl_00BB4F48;
extern struct worldobj *lbl_00BB4F4C;
extern float lbl_00BD4B94;
extern struct worldobj *lbl_00136A6C;
extern float lbl_00136A88[3];

float fqdist(float x, float y);
float NormalVector(float *v);
int WorldObjGetAllFlags(struct worldobj *wobj);

int PlayerCollideFloor(struct player *pp, float *ppos, float *dpos, float prad,
                       float phheight, int hitwall)
{
    float dpos1[3];
    float dpos2[3];
    float npos[3];
    float boty;
    float dist;
    float floory;
    float d;
    float dp;
    struct worldobj *floorcol;
    int wstayon;
    int wflags;
    int f;

    boty = -(phheight + 3.0);
    npos[0] = ppos[0] + dpos[0];
    npos[1] = ppos[1] + dpos[1];
    npos[2] = ppos[2] + dpos[2];
    floorcol = FloorCollide(npos, &player_floor_col, prad, 0, boty, 1, 1);
    lbl_00BB4F4C = obj_col_obj;
    lbl_00BB4F48 = obj_col_pos[1];
    dist = fqdist(dpos[0], dpos[2]);
    f = WorldObjGetAllFlags(pp->floor_wobj);
    wflags = f & 0xc000000;
    wstayon = f & 0x20000000;
    if (wflags && wstayon && pp->floor_wobj != floorcol) {
        dpos[0] = 0;
        dpos[1] = 0;
        dpos[2] = 0;
        return floorcol ? -1 : -2;
    }
    if (floorcol == 0) {
        if (dist < 0.001)
            pp->floor_wobj = 0;
        if (!(pp->damagetype & 0x8000)) {
            dpos[0] = 0;
            dpos[2] = 0;
        }
        pp->floory = lbl_00BD4B94;
        return -2;
    }
    floory = player_floor_col.mat[3][1];
    d = fabs(floory - pp->floory);
    if (pp->damagetype & 0x8000) {
        if (pp->objgrp.worldmat[3][1] - floory < 0.2)
            pp->damagetype &= ~0x8000;
        else
            return 0;
    }
    if (dist < 0.001 && pp->pstate == 1) {
        if (d > 3.0 || (floorcol->flags & 0x1000))
            pp->floory = floory;
        if (d > 0.001)
            return 1;
        return 0;
    }
    {
        float lim = 3.0f;
        if (player_floor_col.wobj == pp->floor_wobj)
            lim = 4.0f;
        if (d > lim) {
            pp->floory = pp->objgrp.worldmat[3][1];
            dpos[0] = 0;
            dpos[2] = 0;
            return 0;
        }
    }
    if (hitwall == 2 && floorcol != lbl_00136A6C) {
        struct worldobj *hit;

        SlideAlongWall(ppos, dpos, lbl_00136A88, wall_col.mat[1], prad);
        npos[0] = ppos[0] + dpos[0];
        npos[1] = dpos[1] + ppos[1];
        npos[2] = dpos[2] + ppos[2];
        hit = FloorCollide(npos, &player_floor_col, prad, 0, boty, 0, 1);
        if (wflags && wstayon && pp->floor_wobj != hit) {
            dpos[0] = 0;
            dpos[1] = 0;
            dpos[2] = 0;
            return -1;
        }
        if (hit) {
            pp->floory = player_floor_col.mat[3][1];
            return 2;
        }
        dpos[0] = 0;
        dpos[2] = 0;
        return 0;
    }
    dpos2[0] = npos[0] - player_floor_col.mat[3][0];
    dpos2[1] = npos[1] - player_floor_col.mat[3][1];
    dpos2[2] = npos[2] - player_floor_col.mat[3][2];
    dp = dpos2[1] * dpos[1] + dpos2[2] * dpos[2] + dpos2[0] * dpos[0];
    dist = fqdist(dpos2[0], dpos2[2]);
    if (dist < 0.001 && hitwall == 0) {
        struct worldobj *hit;

        dpos1[0] = dpos[0];
        dpos1[1] = dpos[1];
        dpos1[2] = dpos[2];
        NormalVector(dpos1);
        dpos1[0] *= prad;
        dpos1[1] *= prad;
        dpos1[2] *= prad;
        npos[0] = dpos1[0] + npos[0];
        npos[1] = dpos1[1] + npos[1];
        npos[2] = dpos1[2] + npos[2];
        hit = FloorCollide(npos, 0, prad, 0, boty, 1, 1);
        if (wflags && wstayon && pp->floor_wobj != hit) {
            dpos[0] = 0;
            dpos[1] = 0;
            dpos[2] = 0;
            return -1;
        }
        if (hit) {
            if ((floor_col.wobj->flags & 8)
                && fabs(floor_col.mat[3][1] - floory) < 4.0) {
                dist = 0.0f;
            } else {
                dpos2[0] = npos[0] - floor_col.mat[3][0];
                dpos2[1] = npos[1] - floor_col.mat[3][1];
                dpos2[2] = npos[2] - floor_col.mat[3][2];
                dp = dpos2[1] * dpos[1] + dpos2[2] * dpos[2] + dpos2[0] * dpos[0];
                dist = fqdist(dpos2[0], dpos2[2]);
            }
        } else {
            dpos2[0] = dpos1[0];
            dpos2[2] = dpos1[2];
            dist = prad;
            dp = 0;
        }
    }
    if (!(dist < 0.001) && !(dp < 0)) {
        struct worldobj *hit;

        dpos[0] -= dpos2[0];
        dpos[2] -= dpos2[2];
        npos[0] = dpos[0] + ppos[0];
        npos[1] = dpos[1] + ppos[1];
        npos[2] = dpos[2] + ppos[2];
        hit = FloorCollide(npos, &player_floor_col, prad, 0, boty, 0, 1);
        if (wflags && wstayon && pp->floor_wobj != hit) {
            dpos[0] = 0;
            dpos[1] = 0;
            dpos[2] = 0;
            return -1;
        }
        if (hit) {
            pp->floory = player_floor_col.mat[3][1];
            return 2;
        }
        dpos[0] = 0;
        dpos[2] = 0;
        return 0;
    }
    pp->floory = floory;
    if (dist < 0.001)
        return 1;
    return dp > -0.25 ? 2 : 1;
}

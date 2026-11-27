/* code\game\enemy.c, continued: 0x40EC0-0x411C0 (closest_enemy to
 * find_enemy_slot). do_enemy_move (0x405F0) is parked before it. */
#include <math.h>
#include "game/enemy.h"
#include "game/menu.h"

void StartEnemyGrid(float *pos, float rad);
int NextGridEnemy(void);
float NormalVector(float *v);
float fqdist(float x, float y);
int find_closest_milestone(float *pos);
int find_next_milestone(int current, float range);

/* A global at 0xBD48F0 with no name yet. */
extern int lbl_00BD48F0;
extern unsigned int ene_vis_killed;
extern int right_path[0x80];
extern int MaxRightPathIndex;
extern float lbl_00BB4F50[3];

float closest_enemy(float *pos, float *dir, float cosang, float rad,
                     float *outvec, int *outidx, unsigned int flags)
{
    int i;
    int best_i = -1;
    float best = rad;
    float k = (1.0 - cosang) / rad;
    float dpos[3];
    float bestvec[3];
    float cur;

    StartEnemyGrid(pos, rad);
    while ((i = NextGridEnemy()) >= 0) {
        struct enemy *e = &enemies[i];
        float d;

        if (e->state != 1 && e->state != 6)
            continue;
        if (e->type == 0x1f)
            continue;
        if (e->type == 0x1e && !(flags & 0x80000))
            continue;
        dpos[0] = e->objgrp.coll_pos[0] - pos[0];
        dpos[1] = e->objgrp.coll_pos[1] - pos[1];
        dpos[2] = e->objgrp.coll_pos[2] - pos[2];
        if (fabs(dpos[1]) > 10.0)
            continue;
        cur = NormalVector(dpos) - e->rad;
        if (cur > rad)
            continue;
        d = fqdist(dpos[0], dpos[2]);
        if (dpos[2] * dir[2] + dpos[0] * dir[0] < (cur * k + cosang) * d)
            continue;
        if (cur < best) {
            best = cur;
            best_i = i;
            bestvec[0] = dpos[0];
            bestvec[1] = dpos[1];
            bestvec[2] = dpos[2];
        }
    }
    if (best_i >= 0) {
        outvec[0] = bestvec[0];
        outvec[1] = bestvec[1];
        outvec[2] = bestvec[2];
    }
    if (outidx)
        *outidx = best_i;
    return best;
}

void GetRightPath(void)
{
    int n;
    int start;
    int next;
    int j;

    for (j = 0; j < 0x80; j++)
        right_path[j] = -1;
    n = 0;
    next = find_closest_milestone(lbl_00BB4F50);
    do {
        start = next;
        right_path[n] = start;
        MaxRightPathIndex = ++n;
        next = find_next_milestone(start, 0.17453292f);
        n = MaxRightPathIndex;
        for (j = 0; j < n; j++)
            if (right_path[j] == next)
                break;
        if (j < n)
            return;
    } while (start != next);
}

int find_enemy_slot(int a, int b)
{
    int i;
    float best = 0.0f;
    int best_i = 0;
    int vis = 1;

    for (i = 0; i < NumEnemies; i++) {
        struct enemy *e = &enemies[i];
        float val;
        int v;

        if (e->state == 0)
            return i;
        if (e->type == 0x1f)
            continue;
        val = e->actual_dist;
        v = e->visactive;
        if (e->state == 8 || e->state == 6 || e->birth_style != 0)
            val = val * 0.01;
        else if (v == 0)
            val = val + 10000.0;
        if (val > best) {
            best = val;
            best_i = i;
            vis = v;
        }
    }
    lbl_00BD48F0 = 1;
    if (a < 0x1c && b < vis)
        return -1;
    if (vis)
        ene_vis_killed++;
    kill_enemy(best_i);
    {
        struct enemy *e = &enemies[best_i];

        e->close_dist = 1.0f;
        e->actual_dist = 1.0f;
    }
    return best_i;
}

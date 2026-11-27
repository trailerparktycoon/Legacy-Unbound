/* code\game\enemy.c, continued: 0x3E470-0x3E5B0 (adjust_msidx and
 * update_enemy_milestone). Both are statics with register arguments;
 * statics.txt exports update_enemy_milestone for move_logic10 (enemy.14.c),
 * its one caller. update_enemy_milestone is the only caller of
 * adjust_msidx. */
#include "shared/gdl_static.h"
#include "shared/enemy.h"
#include "shared/item.h"
#include <math.h>
#include "shared/player.h"
#include "game/enemy.h"

#pragma auto_inline(off)

float fqdist(float x, float y);
void GetMilestonePos(int ms, float *pos);

static void adjust_msidx(struct enemy *ep)
{
    struct player *pp = &players[ep->closest];
    int i;

    for (i = 0; i < 5; i++)
        if (ep->plr_ms == pp->milestone[i])
            break;
    if (i < 5) {
        ep->ms_idx = i;
        if (ep->max_msidx < i)
            ep->max_msidx = i;
    } else {
        ep->ms_idx = 0;
        ep->max_msidx = 4;
        ep->plr_ms = -1;
    }
}

GDL_STATIC void update_enemy_milestone(struct enemy *e)
{
    float pos[3];
    float mpos[3];

    if (e->plr_ms < 0)
        return;
    GetMilestonePos(e->plr_ms, mpos);
    pos[0] = e->objgrp.worldmat[3][0] - mpos[0];
    pos[1] = e->objgrp.worldmat[3][1] - mpos[1];
    pos[2] = e->objgrp.worldmat[3][2] - mpos[2];
    if (fabs(pos[1]) < 2.5 && fqdist(pos[0], pos[2]) < 1.4) {
        adjust_msidx(e);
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

/* Stand-in for the caller (enemy.14.c), so cl keeps the static; objfix
 * drops it. 64-bit builds use the real move_logic10. */
#ifdef _MSC_VER
void move_logic10(int i)
{
    update_enemy_milestone(&enemies[i]);
}
#endif

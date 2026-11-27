/* code\game\enemy.c, continued: 0x3C170-0x3C680 (calc_enemy_to_player_distance
 * to find_closest_chest). The statics take register arguments; statics.txt
 * exports them for the asm callers. EnemyDesc (0x3C050) is enemy.1c.c. */
#include "shared/gdl_static.h"
#include "shared/enemy.h"
#include "shared/player.h"
#include "shared/item.h"
#include <math.h>
#include <string.h>
#include "game/enemy.h"

#pragma auto_inline(off)

int sprintf(char *buf, const char *fmt, ...);
int toupper(int c);
extern int frame_main;
extern char mbdesc[0x20];
extern int It;
#define It It
extern char lbl_0011D4B4[];
extern char lbl_0011D4BC[];
extern char lbl_0011D4C4[];
extern char lbl_0011D4CC[];
char *EnemyTypeDesc(int type);
void StartItemGrid(float *pos, float rad);
int NextGridItem(void);

#define PI 3.141592654

#define EDIST(p, e, d)                                                       \
    do {                                                                     \
        float dx_, dy_, dz_;                                                 \
        if ((p)->mikey_dropped_flag > 2) {                                   \
            dx_ = (e)->objgrp.coll_pos[0] - (p)->mikey_objgrp.coll_pos[0];   \
            dy_ = (e)->objgrp.coll_pos[1] - (p)->mikey_objgrp.coll_pos[1];   \
            dz_ = (e)->objgrp.coll_pos[2] - (p)->mikey_objgrp.coll_pos[2];   \
        } else {                                                             \
            dx_ = (e)->objgrp.coll_pos[0] - (p)->objgrp.coll_pos[0];         \
            dy_ = (e)->objgrp.coll_pos[1] - (p)->objgrp.coll_pos[1];         \
            dz_ = (e)->objgrp.coll_pos[2] - (p)->objgrp.coll_pos[2];         \
        }                                                                    \
        (d) = (float)sqrt(dx_ * dx_ + dy_ * dy_ + dz_ * dz_);                \
    } while (0)

GDL_STATIC float calc_enemy_to_player_distance(struct player *p,
                                               struct enemy *e)
{
    float d;

    EDIST(p, e, d);
    return d;
}

GDL_STATIC int get_actual_closest_player(struct enemy *e)
{
    int ret = -1;
    float mindist = 100000.0f;
    struct player *p;
    int i;

    for (i = 0, p = players; i < 4; i++, p++) {
        float d;

        if (p->state != 1)
            continue;
        EDIST(p, e, d);
        if (d < mindist) {
            mindist = d;
            ret = i;
        }
    }
    return ret;
}

GDL_STATIC void find_closest_player(int i)
{
    struct enemy *e = &enemies[i];
    float mindist = 100000.0f;
    float dist, d2;
    struct player *p;
    int n, recheck;

    for (n = 0, p = players; n < 4; n++, p++) {
        if (p->state == 1)
            break;
    }
    if (n >= 4)
        e->recognized = 0;
    if (It >= 0 && players[It].state == 1 &&
        !(players[It].atts.special & 4) &&
        !(e->type == 0x1e && (players[It].atts.armortype & 0x80000))) {
        e->prev_closest = e->closest;
        e->closest = It;
        e->actual_dist = calc_enemy_to_player_distance(&players[It], e);
        e->close_dist = e->actual_dist + players[It].dist_offset;
    } else {
        if (((frame_main ^ i) & 7) && e->closest >= 0)
            recheck = 0;
        else
            recheck = 1;
        if ((e->closest < 0 || players[e->closest].state == 1) && !recheck) {
        } else {
            e->actual_dist = e->close_dist = 100000.0f;
            e->prev_closest = e->closest;
            e->closest = -1;
            if (e->type == 0x1e)
                e->counter2 = -1;
            for (; n < 4; n++, p++) {
                if (p->state != 1 || (p->atts.special & 4))
                    continue;
                EDIST(p, e, dist);
                d2 = dist;
                if (dist > e->sight)
                    continue;
                if (e->type == 0x1e && (p->atts.armortype & 0x80000)) {
                    if (dist < mindist) {
                        mindist = dist;
                        e->counter2 = n;
                    }
                    continue;
                }
                if (dist > e->rad * 5.0)
                    d2 = dist + p->dist_offset;
                if (d2 < e->close_dist) {
                    if (e->view < PI &&
                        fabs(get_yaw(p->objgrp.coll_pos, e->objgrp.coll_pos) -
                             e->pyr[1]) > e->view) {
                    } else {
                        e->close_dist = d2;
                        e->actual_dist = dist;
                        e->closest = n;
                    }
                }
            }
        }
    }
    if (e->closest >= 0) {
        if (e->actual_dist <= e->sight) {
            players[e->closest].num_approaching++;
            e->recognized = 1;
            players[e->closest].dist_offset += 2.0;
        }
    } else {
        e->actual_dist = 100000.0f;
        e->close_dist = 100000.0f;
    }
}

GDL_STATIC void find_closest_chest(int i)
{
    struct enemy *e = &enemies[i];
    float *pos;
    int idx;

    if (e->closest >= 0 && e->actual_dist <= 14.0) {
        e->guard_mode = 0;
        e->guard_closest = -1;
        e->guard_dist = 100000.0f;
        return;
    }
    if (e->guard_mode == 0) {
        pos = e->objgrp.worldmat[3];
        StartItemGrid(pos, 20.0f);
        for (idx = NextGridItem(); idx >= 0; idx = NextGridItem()) {
            struct item *it = &Items[idx];
            float dx, dy, dz, d;

            if (it->active == -1)
                continue;
            if (it->info->type != 2)
                continue;
            if (it->minoff)
                continue;
            dx = it->objgrp.worldmat[3][0] - pos[0];
            dy = it->objgrp.worldmat[3][1] - e->objgrp.worldmat[3][1];
            dz = it->objgrp.worldmat[3][2] - e->objgrp.worldmat[3][2];
            d = (float)sqrt(dx * dx + dy * dy + dz * dz);
            if (d < e->guard_dist) {
                e->guard_dist = d;
                e->guard_closest = idx;
                e->guard_mode = 1;
            }
        }
    }
}

/* Stand-ins for the callers (move_logic*, EnemyCollidePlayer); objfix drops
 * them. */
#ifdef _MSC_VER
float fqdist(float x, float y);
int LineCylinderCollide(float *ppos, float *startp, float *endp, float *resp,
                        float rad, float hheight, int flag);

int do_ai(int ii)
{
    struct enemy *e = &enemies[ii];

    find_closest_player(ii);
    find_closest_chest(ii);
    return e->state;
}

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

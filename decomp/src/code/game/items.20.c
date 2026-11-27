/* code\game\items.c: 0x50EC0-0x51040 (EnemyPickupItem and
 * DoEnemyPickupItems). EnemyPickupItem takes register arguments and only
 * DoEnemyPickupItems calls it, so the two are one unit. */
#include <math.h>
#include "game/items.h"

/* The enemy item's carried item index (data 0xEE). */
#define ENEMY_CARRIED(ip) (((short *)&(ip)->data)[9])

void StartItemGrid(float *pos, float rad);
int NextGridItem(void);
float fqdist(float x, float z);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);

static int EnemyPickupItem(int etype, float *pos)
{
    float tpos[3];
    float mind = 2.0f;
    struct item *ip;
    int best = -1;
    int idx;
    float d;

    if (etype != 0x21 && etype != 0x20 && etype != 0x1D)
        return -1;
    StartItemGrid(pos, -1.0f);
    for (idx = NextGridItem(); idx >= 0; idx = NextGridItem()) {
        ip = &Items[idx];
        if (ip->active == -1 || (ip->active & 0x8100) || ip->minoff || ip->info->type != 1)
            continue;
        tpos[0] = ip->objgrp.worldmat[3][0] - pos[0];
        tpos[1] = ip->objgrp.worldmat[3][1] - pos[1];
        tpos[2] = ip->objgrp.worldmat[3][2] - pos[2];
        d = fqdist(tpos[0], tpos[2]);
        if (d < mind && fabs(tpos[1]) < 3.0) {
            mind = d;
            best = idx;
        }
    }
    if (best >= 0) {
        Items[best].minoff = 10;
        MBTreeSetFlags(Items[best].objgrp.node, 2, 0);
    }
    return best;
}

void DoEnemyPickupItems(void)
{
    struct item *ip;
    int i;

    for (i = 0; i < NumItems; i++) {
        ip = &Items[i];
        if (ip->info && ip->info->type == 4)
            ENEMY_CARRIED(ip) = EnemyPickupItem(ITEM_DATA_KIND(ip), ip->objgrp.worldmat[3]);
    }
}

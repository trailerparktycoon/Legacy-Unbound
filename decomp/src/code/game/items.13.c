/* code\game\items.c, thirteenth part: 0x51410-0x51720 (FindExit and
 * closest_generator). */
#include <math.h>
#include "game/items.h"

#define EXIT_WAVE(ip) (((short *)&(ip)->data)[0])                   /* 0xDC */

/* iteminfo's item data (PDB iteminfodata, at iteminfo 0x04). */
#define INFO_SUBTYPE(inf) ((inf)->info.raw[0])                     /* 0x04 */
#define INFO_RADIUS(inf) (((float *)(inf))[3])                     /* 0x0C */
#define INFO_HEIGHT(inf) (((float *)(inf))[4])                     /* 0x10 */

void StartItemGrid(float *pos, float rad);
int NextGridItem(void);
float NormalVector(float *v);
float fqdist(float x, float z);

/* closest_generator switches on the info type with no local of its own. */
#define ty (info->type)

struct item *FindExit(int wave)
{
    struct item *ip;
    int i;

    for (i = 0; i < NumItems; i++) {
        ip = &Items[i];
        if (ip->active != -1 && ip->info->type == 9 && wave == EXIT_WAVE(ip))
            return ip;
    }
    return 0;
}

float closest_generator(float *pos, float *lookdir, float maxdp, float maxdist, float *dir,
                        struct item **colitem)
{
    float dist;
    float mindist;
    float mindir[3];
    float maxdpscale;
    float dpos[3];
    int closest;
    struct item *ip;
    struct iteminfo *info;
    int idx;
    float fd;

    maxdpscale = (1.0 - maxdp) / maxdist;
    closest = -1;
    mindist = maxdist;
    StartItemGrid(pos, maxdist);
    for (idx = NextGridItem(); idx >= 0; idx = NextGridItem()) {
        ip = &Items[idx];
        if (ip->active == -1 || (ip->active & 0x8100) || ip->armor == -1)
            continue;
        info = ip->info;
        if (ty == -1 || ip->minoff || !(ip->active & 0x4000))
            continue;
        switch (ty) {
        case 2:
        case 10:
            if (ty == 2 && INFO_SUBTYPE(info) != 0x2B && INFO_SUBTYPE(info) != 0x2C
                && INFO_SUBTYPE(info) != 0x2D)
                continue;
            if (ty == 10 && INFO_SUBTYPE(info) == 0x29)
                continue;
            if ((INFO_SUBTYPE(info) == 0x2B || INFO_SUBTYPE(info) == 0x2C
                 || INFO_SUBTYPE(info) == 0x2D) && ip->action > 0)
                continue;
        case 5:
            if (ty == 5 && INFO_SUBTYPE(info) != 0x1F)
                continue;
        case 3:
            break;
        default:
            continue;
        }
        dpos[0] = ip->objgrp.coll_pos[0] - pos[0];
        dpos[1] = ip->objgrp.coll_pos[1] - pos[1];
        dpos[2] = ip->objgrp.coll_pos[2] - pos[2];
        if (fabs(dpos[1]) > INFO_HEIGHT(info) + INFO_HEIGHT(info))
            continue;
        dist = NormalVector(dpos);
        if (ip->info->type != 3) {
            if (INFO_SUBTYPE(info) == 0x2C)
                dist *= 0.9;
            else if (INFO_SUBTYPE(info) == 0x2D)
                dist *= 0.9;
            else
                dist *= 1.2;
        }
        dist -= INFO_RADIUS(info) < 5.0 ? INFO_RADIUS(info) : 5.0;
        if (dist > maxdist)
            continue;
        fd = fqdist(dpos[0], dpos[2]);
        if (dpos[0] * lookdir[0] + dpos[2] * lookdir[2] < (dist * maxdpscale + maxdp) * fd)
            continue;
        if (dist < mindist) {
            mindist = dist;
            closest = idx;
            mindir[0] = dpos[0];
            mindir[1] = dpos[1];
            mindir[2] = dpos[2];
        }
    }
    if (closest >= 0) {
        dir[0] = mindir[0];
        dir[1] = mindir[1];
        dir[2] = mindir[2];
        if (colitem)
            *colitem = &Items[closest];
    } else if (colitem) {
        *colitem = 0;
    }
    return mindist;
}

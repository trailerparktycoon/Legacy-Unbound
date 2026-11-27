/* code\game\items.c, eleventh part: 0x4FDE0-0x500C0 (ItemCollide to
 * WeaponItemCollide). SkipItem (0x4FD90) takes its item in edx and is also
 * called from find_closest_item, so it stays asm; ItemCollide has it
 * inlined. */
#include "game/items.h"

float ItemCollSub(struct item *item, float *startp, float *endp, float *colp,
                  float rad, float hht);
void StartItemGrid(float *pos, float rad);
int NextGridItem(void);
void AudioRockFall(float *pos);

static __inline int SkipItem(struct item *item)
{
    switch (item->info->type) {
    case 1:
        if (ITEM_DATA_LINK(item))
            return 1;
        return 0;
    case 8:
        if ((item->action == 2 || item->action == 4) && (item->active & 1))
            return 0;
        return 1;
    case 13:
        return 1;
    }
    return 0;
}

struct item *ItemCollide(float *startp, float *endp, float *colp, float rad, int all)
{
    struct item *colitem = 0;
    struct item *item;
    float mindist;
    float hht;
    float dist;
    int i;

    hht = rad * 1.5;
    mindist = 100000.0f;
    StartItemGrid(endp, rad);
    while ((i = NextGridItem()) >= 0) {
        item = &Items[i];
        if (SkipItem(item))
            continue;
        dist = ItemCollSub(item, startp, endp, colp, rad, hht);
        if (dist >= 0.0 && dist < mindist) {
            mindist = dist;
            colitem = item;
            if (!all)
                break;
        }
    }
    return colitem;
}

int WeaponCheckItemCollision(struct item *item, int pidx)
{
    int ret = 0;

    switch (item->info->type) {
    case 1:
        if (item->activetime > 0 || ITEM_DATA_LINK(item))
            return 0;
        if (item->info->info.raw[0] == 4)
            ret = 1;
        break;
    case 3:
        if (((unsigned char *)&item->data)[6])
            return 1;
        break;
    case 10:
        switch (item->info->info.raw[0]) {
        case 0x1E:
            break;
        case 0x29:
            if (SAFEROCK_HITS(item) > 0)
                return 1;
            break;
        case 0x34:
            if (pidx >= 0 && !(item->active & 1)) {
                AudioRockFall(item->objgrp.worldmat[3]);
                item->active |= 1;
            }
            return 0;
        case 0x28:
        case 0x31:
        case 0x33:
        case 0x35:
            return 0;
        default:
            ret = 1;
            break;
        }
        break;
    case 8:
        if (item->info->info.raw[0] == 5 && (item->action == 1 || item->action == 2)) {
            item->daction = 3;
            return 1;
        }
        break;
    case 5:
        if (item->info->info.raw[0] == 0x1F)
            ret = 1;
        break;
    case 2:
    case 4:
    case 7:
        ret = 1;
        break;
    }
    return ret;
}

struct item *WeaponItemCollide(float *startp, float *endp, float *colp, float rad, int all,
                               int pidx)
{
    struct item *colitem = 0;
    struct item *item;
    float mindist;
    float dist;
    int i;

    mindist = 100000.0f;
    StartItemGrid(endp, rad);
    while ((i = NextGridItem()) >= 0) {
        item = &Items[i];
        if (!WeaponCheckItemCollision(item, pidx))
            continue;
        dist = ItemCollSub(item, startp, endp, colp, rad, rad);
        if (dist >= 0.0 && dist < mindist) {
            mindist = dist;
            colitem = item;
            if (!all)
                break;
        }
    }
    return colitem;
}

/* code\game\items.c, 0x50C10-0x50EC0 (CritterColItem, EnemyItemCollision). */
#include "game/items.h"
#include "shared/enemy.h"
#include "game/critter.h"

void damage_enemy(struct enemy *e_ptr, float damage, int player, int type,
                  float *hitpos, float *damagedir, int audio);

int CritterColItem(struct crit_inst *crit, struct item *item)
{
    struct iteminfo_row *info = ITEMINFO(item);
    int mode = crit->type->desc->etype; /* typed, so 64-bit builds get the host offsets */
    int ret = 1;

    switch (info->type) {
    case 10:
        switch (info->subtype) {
        case 0x28:
        case 0x31:
        case 0x33:
        case 0x34:
        case 0x35:
            { ret = 0; goto done; }
        case 0x29:
            if (SAFEROCK_HITS(item) > 0)
                { ret = 1; goto done; }
            break;
        case 0x2b:
        case 0x2c:
        case 0x2d:
            if (mode == 3 || mode == 7)
                { ret = 3; goto done; }
            { ret = 1; goto done; }
        default:
            { ret = 1; goto done; }
        }
        break;
    case 2:
        ret = 1;
        if (info->subtype == 0x2b) {
            if (mode == 3 || mode == 7)
                { ret = 3; goto done; }
        } else if (mode == 3 || mode == 7) {
            { ret = 2; goto done; }
        }
        break;
    case 3:
        ret = (!GEN_LEVEL(item)) == 0;
        if (info->height <= 3.0) {
            if (mode == 3 || mode == 7)
                ret = 3;
            else
                ret = 0;
        }
        break;
    case 1:
    case 5:
    case 8:
    case 9:
    case 11:
    case 12:
        { ret = 0; goto done; }
    }
done:
    return ret;
}

int EnemyItemCollision(int num, struct item *item)
{
    struct iteminfo_row *info = ITEMINFO(item);
    struct enemy *e;
    int ret;

    if (num >= 0)
        e = &enemies[num];
    else
        e = 0;
    ret = 1;

    switch (info->type) {
    case 10:
        switch (info->subtype) {
        case 0x28:
        case 0x31:
        case 0x33:
        case 0x34:
        case 0x35:
            { ret = 0; goto done; }
        case 0x29:
            if (SAFEROCK_HITS(item) > 0)
                { ret = 1; goto done; }
            break;
        default:
            { ret = 1; goto done; }
        }
        break;
    case 2:
        if (!e)
            break;
        if (e->type == 0x1d || e->type == 0x20)
            { ret = 0; goto done; }
        break;
    case 3:
        if (!e)
            break;
        ret = (!GEN_LEVEL(item)) == 0;
        if (ITEM_DATA_KIND(item) == 0x11)
            ret = 0;
        if (e->type == 0x1d || e->type == 0x20) {
            if (info->height <= 3.0)
                ret = 0;
        }
        break;
    case 8:
        if (!e)
            break;
        if (e->type == 0x1e || e->type == 0x1d || e->type == 0x20)
            { ret = 0; goto done; }
        if (e->type != 3 && e->type != 0)
            break;
        if (item->action == 2 || item->action == 4)
            damage_enemy(e, *(float *)&item->data, -1, 0, e->objgrp.attn_pos, 0, 2);
        { ret = 0; goto done; }
    case 1:
    case 5:
    case 9:
    case 11:
    case 12:
        { ret = 0; goto done; }
    }
done:
    return ret;
}

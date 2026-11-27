/* code\game\items.c, 0x54D40-0x55440 (PlayerItemCollision). Listed in
 * nonmatching.txt: the original keeps the constants 0 and 1 in ebp and ret
 * in its own stack slot (cl puts it in item's argument slot); the logic and
 * case layout are the same. */
#include <string.h>
#include "game/items.h"
#include "shared/gamedefs.h"
#include "shared/player.h"
#include "shared/world.h"

extern int lbl_00BD4C00;                 /* the current world */
#define CurWorld lbl_00BD4C00
extern float Time;
extern char lbl_0011E9C8[];              /* the world 3 tile that sounds as type 6 */

void GetPlayerPos(int plyr, float *pos);
float fqdist(float x, float y);
int NewHelp(int num, int pnum, float *pos);
void PlayerGiveGold(int pidx, int amount);
void AudioPickup(int player);
void add_got_it(int who, int what, int value);
int use_key(struct player *pp);
void AudioOpenChest(float *pos);
void OpenChest(struct item *item, struct player *pp);
void AudioDoor(float *pos, int type);
int damage_player(int plyr, float damage, int type, int flags, float *dir);
void AudioDamageTile(float *pos, int type);
void AudioLeafFall(float *pos);
void AudioRockFall(float *pos);
int SumnerHintsActivate(int pidx);

int PlayerItemCollision(struct player *pp, struct item *item)
{
    struct iteminfo_row *info = ITEMINFO(item);
    int ret = 0;
    int type;
    float ipos[3];
    float ppos[3];
    float dir[3];

    GetPlayerPos(pp->index, ppos);
    ipos[1] = item->objgrp.coll_pos[1];
    ipos[0] = item->objgrp.coll_pos[0];
    ipos[2] = item->objgrp.coll_pos[2];

    switch (info->type) {
    case 1:
        if (ITEM_DATA_SHORT8(item) <= 0 && !pp->grabbed)
            pp->grabbed = item;
        break;
    case 2:
        ret = 1;
        if (item->action == 2) {
            if (info->subtype == 0x2f) {
                int amt = ITEM_DATA_AMT(item);
                if (amt >= 25)
                    NewHelp(0x11, pp->index, pp->objgrp.attn_pos);
                PlayerGiveGold(pp->index, amt);
                AudioPickup(pp->index);
                add_got_it(pp->index, 1, amt);
                item->active |= 0x100;
                item->activetime = 8;
                pp->save.stats[pp->alttype].gold_found += amt;
            } else {
                struct item *link = ITEM_DATA_CONTENTS(item);   /* a type 2 container's item */
                if (link) {
                    ret = 0;
                    if (!pp->grabbed)
                        pp->grabbed = link;
                }
            }
        } else if ((item->active & 0x10) && !item->action && !(item->active & 1)) {
            if (use_key(pp)) {
                AudioOpenChest(ipos);
                item->active |= 1;
                item->opener = pp->index;
                if (ITEM_DATA_KIND(item) >= 0)
                    OpenChest(item, pp);
            } else if (!NewHelp(2, pp->index, pp->objgrp.attn_pos) && info->subtype == 0x30) {
                NewHelp(0x17, pp->index, pp->objgrp.attn_pos);
            }
        }
        break;
    case 3:
        ret = !(!GEN_LEVEL(item));
        break;
    case 4:
        if (item->data.enemy.rad >= 0.0)
            ENEMY_ITEM_FLAGS(item) |= 1;
        if (fqdist(ipos[0] - ppos[0], ipos[2] - ppos[2]) <= info->rad)
            ret = 1;
        break;
    case 5: {
        unsigned short flags = ITEM_DATA_FLAGS(item);
        if (flags & 0x100) {
            struct worldobj *wobj = (struct worldobj *)ITEM_DATA_PTR(item);
            if (wobj && pp->floor_wobj != wobj) {
                int idx = wobj->childidx;
                for (;;) {
                    struct worldobj *w;
                    if (idx < 0)
                        { ret = 0; goto done; }
                    w = &WorldInfo.wobjs[idx];
                    if (w == pp->floor_wobj)
                        break;
                    idx = w->nextidx;
                }
            }
            if (!item->playermask && NumActivePlayers > 1 && (flags & 0x400))
                NewHelp(0x7e, pp->index, pp->objgrp.attn_pos);
        } else {
            if (!item->playermask && NumActivePlayers > 1 && (flags & 0x400))
                NewHelp(0x7f, pp->index, pp->objgrp.attn_pos);
        }
        if (ITEM_DATA_FLAGS(item) & 0x40) {
            item->playermask |= 1 << pp->index;
        } else {
            struct item *ip = item;
            do {
                ip->playermask |= 1 << pp->index;
                ip = ITEM_DATA_NEXT(ip);
            } while (ip);
        }
        if (CurWorld == 13 && (unsigned char)GEN_LEVEL(item) == 0xf0) {
            if (item->playermask & 0xf) {
                if (!(item->playermask & 0x10) && SumnerHintsActivate(pp->index))
                    item->playermask |= 0x10;
            } else {
                item->playermask = 0;
            }
        }
        break;
    }
    case 7:
        ret = 1;
        if (!item->action && !(item->active & 1)) {
            float dx = ppos[0] - pp->prevpos[0];
            float dz = ppos[2] - pp->prevpos[2];
            if (!((ipos[0] - ppos[0]) * dx + (ipos[2] - ppos[2]) * dz < 0)) {
                if (use_key(pp)) {
                    item->active |= 1;
                    AudioDoor(ipos, info->subtype);
                } else {
                    NewHelp(1, pp->index, item->objgrp.worldmat[3]);
                }
            }
        }
        break;
    case 8:
        if (!(pp->atts.special & 1) && Time >= pp->fxhittime) {
            float dmg = item->data.trap.damage;
            int flags = info->magic | 0x80;
            int dtype;

            type = info->subtype;
            dtype = 2;
            if (type == 0 || type == 3 || type == 4)
                dtype = 3;
            if (flags & 0x30) {
                dir[0] = item->objgrp.worldmat[2][0] * -1.0;
                dir[1] = item->objgrp.worldmat[2][1] * -1.0;
                dir[2] = item->objgrp.worldmat[2][2] * -1.0;
                damage_player(pp->index, dmg, dtype, flags, dir);
            } else {
                damage_player(pp->index, dmg, dtype, flags, 0);
            }
            if (CurWorld == 3 && type == 1 && !strcmp(info->desc, lbl_0011E9C8))
                type = 6;
            AudioDamageTile(ipos, type);
            pp->fxhittime = Time + (item->activetime + 1) * 0.0333333333;
            NewHelp(0x15, pp->index, pp->objgrp.attn_pos);
        }
        break;
    case 9:
        ITEM_DATA_AMT(item) |= 1 << pp->index;
        { ret = 2; goto done; }
    case 10:
        switch (info->subtype) {
        case 0x31:
            if (!(item->active & 1)) {
                AudioLeafFall(item->objgrp.worldmat[3]);
                item->active |= 1;
            }
            break;
        case 0x28:
        case 0x35:
            if (!(item->active & 1)) {
                AudioRockFall(item->objgrp.worldmat[3]);
                item->active |= 1;
            }
            break;
        case 0x29:
            if (SAFEROCK_HITS(item) <= 0)
                break;
        default:
            { ret = 1; goto done; }
        case 0x33:
        case 0x34:
            break;
        }
        break;
    case 11:
        { ret = 2; goto done; }
    case 12:
        if (ITEMINFO(item)->subtype == 2 && !(item->active & 1))
            item->active |= 1;
        break;
    }
done:
    return ret;
}

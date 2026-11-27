/* code\game\items.c: 0x54A40-0x54D40 (OpenChest). Listed in nonmatching.txt:
 * cl keeps the constant 1 in ebx and item in ebp, where the original has
 * item in edi and the info table, then the new item, in ebx; the logic and
 * instruction order are the same. */
#include "game/items.h"
#include "game/atree.h"
#include "shared/mb_node.h"
#include "shared/world.h"
#include "shared/player.h"

extern unsigned int lbl_00BD4928;        /* RandItemIdx seed */
extern struct iteminfo_row *lbl_00BD1388; /* the type 2 subtype 0x2F info */
extern struct atreeheader *lbl_00BD48D8;  /* the gold chest's model */
extern struct atreelist *lbl_00BDAF80[45]; /* enemy models */
extern int lbl_0011D308[];               /* enemy type default generator kinds */
extern char lbl_0011E970[];              /* the big potion's description */
extern float unitmat[4][4];

struct iteminst;

struct item *NewItemPtr(void);
struct item *AddItemSub(struct iteminfo *info, float (*mat)[4]);
void SetItem(struct item *item, struct iteminst *inst, struct iteminfo *info, float (*mat)[4]);
int FindInfoIndex(int type, int subtype, char *desc);
struct anode *AtreeInit(struct atreeheader *atreeheader, struct atree *atree,
                        char *name, unsigned int mbflags);
void AtreeDelete(struct atree *atree);
void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void AudioTimeBomb(void);

/* A random info row: the count and the info indices to pick from. */
#define RAND_COUNT(r) (*(unsigned int *)&(r)->subtype)
#define RAND_IDX(r) ((short *)&(r)->visible)

void OpenChest(struct item *item, struct player *pp)
{
    struct iteminfo *info = item->info;
    struct iteminfo_row *base;
    struct iteminfo_row *ci;
    struct item *ip;
    unsigned int max;
    unsigned int r;

    if (item->data.container.index < 0)
        return;
    base = (struct iteminfo_row *)WorldInfo.iteminfo;
    ci = &base[item->data.container.index];
    while (ci->type == -1) {
        max = RAND_COUNT(ci);
        if (max)
            r = ((lbl_00BD4928 >> 5) + (item - Items)) % max;
        else
            r = 0;
        lbl_00BD4928 += 439;
        item->data.container.index = RAND_IDX(ci)[r];
        base = (struct iteminfo_row *)WorldInfo.iteminfo;
        ci = &base[item->data.container.index];
    }
    if (((struct iteminfo_row *)info)->subtype == 0x30
        && ci->type == 1 && ci->subtype == 1) {
        if (lbl_00BD48D8) {
            if (item->atree.root)
                AtreeDelete(&item->atree);
            item->atree.root = AtreeInit(lbl_00BD48D8, &item->atree, 0,
                                         ((struct iteminfo_row *)info)->mbflags | 0x800);
            MBNodeSetParent(item->atree.root->node, item->objgrp.node);
        }
        item->info = (struct iteminfo *)lbl_00BD1388;
        ITEM_DATA_AMT(item) = ci->value;
        return;
    }
    if (((struct iteminfo_row *)info)->subtype == 0x2F) {
        ITEM_DATA_AMT(item) = ci->value;
        return;
    }
    if (((struct iteminfo_row *)info)->subtype == 0x2C) {
        item->active |= 0x40;
        AudioTimeBomb();
        return;
    }
    if (ci->type == 1) {
        if (ci->subtype == 2 && item->data.container.value > 1)
            ci = &base[FindInfoIndex(1, 2, lbl_0011E970)];
        if (ci->type == 1 && item->data.container.attatch) {
            ip = NewItemPtr();
            SetItem(ip, 0, (struct iteminfo *)ci, unitmat);
            MBNodeSetParent(ip->objgrp.node, item->data.container.attatch);
            item->data.container.contents = ip;
            ip->data.powerup.container = item;
            ip->opener = pp ? pp->index : -1;
            MBTreeSetFlags(ip->objgrp.node, 8, 0);
            ip->objgrp.node->scale[0] = 0.2f;
            ip->objgrp.node->scale[1] = 0.2f;
            ip->objgrp.node->scale[2] = 0.2f;
            goto setup;
        }
    }
    ip = AddItemSub((struct iteminfo *)ci, item->objgrp.worldmat);
    if (((struct iteminfo_row *)info)->subtype == 0x2B) {
        ip->opener = pp ? pp->index : -2;
    } else {
        if (ci->type == 1)
            ip->data.powerup.container = item;
        ip->opener = pp ? pp->index : -1;
    }
setup:
    switch (ci->type) {
    case 1:
        switch (ci->subtype) {
        case 2:
            ip->data.powerup.value = item->data.container.value;
            if (ip->data.powerup.value < 1)
                ip->data.powerup.value = 1;
            break;
        case 14:
            ip->data.powerup.value = item->data.container.value;
            break;
        }
        ip->data.powerup.nograb = 30;
        break;
    case 4:
        ip->data.enemy.flags |= 1;
        if (ip->data.enemy.etype == 0x1E && lbl_00BDAF80[0x1E]) {
            MBTreeSetFlags(ip->atree.root->node, 2, 0);
            if (item->data.container.value) {
                ip->data.enemy.strength = 2;
                ip->data.enemy.ai = lbl_0011D308[0x1E];
            }
        }
        ip->data.enemy.pickup = -1;
        break;
    }
}

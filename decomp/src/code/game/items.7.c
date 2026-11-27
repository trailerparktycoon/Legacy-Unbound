/* code\game\items.c, seventh part: 0x4DBE0-0x4DDB0 (SafeRockActive to
 * FindInfoIndex). */
#include <string.h>
#include "game/items.h"
#include "shared/world.h"

/* Communal globals, by address (the .bss past the file statics is
 * reordered against the PDB). */
extern int lbl_00BED088;                 /* the current world */
extern int lbl_00BD48F4;
extern int lbl_00BD12C8;                 /* lowest free item */
extern char lbl_0011E7F0[];
extern char lbl_0011E7FC[];

struct worldobj *FindWorldObject(char *desc);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBRemoveNode(struct mbnode *node, int delchildren);
void AtreeDelete(struct atree *atree);

int SafeRockActive(int idx)
{
    struct item *ip = &Items[idx];

    if (ip->health > 0 && SAFEROCK_HITS(ip) > 0)
        return 1;
    return 0;
}

void DoWorldEffects(void)
{
    struct worldobj *wobj;

    switch (lbl_00BED088) {
    case 41:
        wobj = FindWorldObject(lbl_0011E7F0);
        break;
    case 42:
        lbl_00BD48F4++;
        return;
    case 44:
        wobj = FindWorldObject(lbl_0011E7FC);
        break;
    default:
        return;
    }
    if (wobj && wobj->nodeptr)
        MBTreeSetFlags(wobj->nodeptr, 1, 0);
}

struct mbnode *ItemGetNode(int idx)
{
    return Items[idx].objgrp.node;
}

void DeleteItem(struct item *item, int delchest)
{
    int idx;

    if (delchest) {
        if (item->info->type == 1 && ITEM_DATA_LINK(item))
            DeleteItem(ITEM_DATA_LINK(item), 0);
        if (item->info->type == 2 && ITEM_DATA_CONTENTS(item))
            DeleteItem(ITEM_DATA_CONTENTS(item), 0);
    }
    if (item->atree.root) {
        AtreeDelete(&item->atree);
        item->atree.root = 0;
    }
    if (item->objgrp.node) {
        MBRemoveNode(item->objgrp.node, 0);
        item->objgrp.node = 0;
    }
    item->active = -1;
    idx = item - Items;
    if (idx < lbl_00BD12C8)
        lbl_00BD12C8 = idx;
}

int FindInfoIndex(int type, int subtype, char *desc)
{
    struct iteminfo_row *info = (struct iteminfo_row *)WorldInfo.iteminfo;
    int i;

    for (i = 0; i < WorldInfo.niteminfos; i++, info++) {
        if (!strcmp(desc, info->desc) && type == info->type
            && (subtype <= 0 || subtype == info->subtype))
            return i;
    }
    return -1;
}
/* code\game\items.c, sixth part: 0x4D880-0x4DAC0 (NewItemPtr, PlaceItem and
 * SafeRockSetup). NewItemPtr is a file static without register arguments,
 * written as a global function so the other units call it by name. */
#include <string.h>
#include "game/items.h"
#include "shared/world.h"

#define printf ((void (*)())AudioEndGame)

extern unsigned __int64 AuxLevels;

/* Communal globals, by address (the .bss past the file statics is
 * reordered against the PDB). */
extern struct worldobj *lbl_00BAC144;    /* the world object items sit on */
extern char lbl_0011E7B8[];              /* item placement report */
extern int lbl_00BD12B8;                 /* item table size */
extern int lbl_00BD12C8;                 /* lowest free item */
extern char lbl_0011E798[];              /* out of items */

void AudioEndGame(void);
float FloorPos(float *pos, float defy, float rad, int nocol);
void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);
void UpdateObjWorldMat(struct OBJGRP *obj);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void FatalErrorC(const char *str, unsigned int color);

struct item *NewItemPtr(void)
{
    struct item *ip;
    int i;
    int gridnext;

    for (i = lbl_00BD12C8; i < NumItems && Items[i].active != -1; i++)
        ;
    if (i >= lbl_00BD12B8)
        FatalErrorC(lbl_0011E798, 0x800000);
    if (i == NumItems)
        NumItems++;
    lbl_00BD12C8 = i + 1;
    ip = &Items[i];
    gridnext = ip->gridnext;
    memset(ip, 0, sizeof(*ip));
    ip->ctriidx = -1;
    ip->gridnext = gridnext;
    return ip;
}

void PlaceItem(struct item *item)
{
    float tpos[3];

    if (!item || !item->objgrp.node || (ITEMINFO(item)->flags & 1))
        return;
    tpos[0] = item->objgrp.worldmat[3][0];
    tpos[1] = item->objgrp.worldmat[3][1];
    tpos[2] = item->objgrp.worldmat[3][2];
    item->objgrp.worldmat[3][1] = FloorPos(tpos, tpos[1], 1.0f, 0) + 0.1;
    if (!lbl_00BAC144 && (AuxLevels & 0x10))
        printf(lbl_0011E7B8, ITEMINFO(item)->desc, tpos[0], tpos[1], tpos[2]);
    if (lbl_00BAC144 && lbl_00BAC144->nodeptr && (lbl_00BAC144->flags & 0x1000))
        MBNodeSetParent(item->objgrp.node, lbl_00BAC144->nodeptr);
    UpdateObjWorldMat(&item->objgrp);
    if (item->info->type == 5 && (short)(ITEM_DATA_FLAGS(item) & 0x400) && ITEM_DATA_PTR(item)
        && lbl_00BAC144
        && ((struct worldobj *)ITEM_DATA_PTR(item) == lbl_00BAC144
            || (struct worldobj *)ITEM_DATA_PTR(item) == lbl_00BAC144->parent))
        ITEM_DATA_FLAGS(item) |= 0x100;
}

int SafeRockSetup(int *itemidx, int max, int hide)
{
    struct item *ip;
    int n = 0;
    int i;

    for (i = 0; i < NumItems; i++) {
        ip = &Items[i];
        if (ip->info->type == 10 && ITEM_DATA_KIND(ip) == 0x29) {
            itemidx[n] = i;
            if (hide) {
                MBTreeSetFlags(ip->objgrp.node, 1, 1);
                SAFEROCK_HITS(ip) = -1;
            }
            if (++n >= max)
                break;
        }
    }
    return n;
}
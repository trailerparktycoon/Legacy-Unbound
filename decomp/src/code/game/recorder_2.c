/* code\game\recorder.c, second unit: LoadStage (0x74D70-0x74E70).
 * SaveStage before it is in recorder.1b.c (non-matching). */
#include "shared/world.h"
#include "shared/item.h"

#define MAX_ITEMS 0x400
#define MAX_ITEM_WOBJS 0x96

void LoadAllRecords(void);
void LoadWorldData(int wave);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);

extern int recorded_wave;
extern short itemstatus[MAX_ITEMS];
extern int itemtype[MAX_ITEMS];
extern char wobjptrg[MAX_ITEM_WOBJS];
extern char wobjtrg[MAX_ITEM_WOBJS];
extern struct worldobj *item_wobjs[MAX_ITEM_WOBJS];
/* items.c (lane game-go) refers to it as lbl_00BD4924 */
#define num_item_wobjs lbl_00BD4924
extern int num_item_wobjs;

/* Restores the items and item wobj triggers SaveStage saved. An item whose
 * type changed is removed; a type 3 item saved without bit 0 of its active
 * state loses its armor and data byte 6 and is removed too. */
void LoadStage(void)
{
    struct item *ip;
    int i;

    LoadWorldData(recorded_wave);
    LoadAllRecords();

    ip = Items;
    for (i = 0; i < NumItems; i++, ip++) {
        if (ip->info && itemtype[i] == ip->info->type) {
            ip->active = itemstatus[i];
            if (ip->active == -1 && ip->objgrp.node)
                MBTreeSetFlags(ip->objgrp.node, 2, 0);
            if (ip->info->type != 3 || (ip->active & 1))
                continue;
            ip->armor = -1;
            ((char *)&ip->data)[6] = 0;
        }
        ip->active = -1;
        if (ip->objgrp.node)
            MBTreeSetFlags(ip->objgrp.node, 2, 0);
    }

    for (i = 0; i < num_item_wobjs; i++) {
        item_wobjs[i]->triggerstate = wobjtrg[i];
        item_wobjs[i]->ptriggerstate = wobjptrg[i];
    }
}

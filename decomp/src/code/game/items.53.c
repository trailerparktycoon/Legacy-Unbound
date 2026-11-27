/* code\game\items.c, 0x511B0-0x51410 (HideExits). */
/* shared/player.h carries its own copies of OBJGRP and atree. */
#include "shared/player.h"
#define SHARED_OBJGRP_H
#include "game/items.h"
#include "shared/world.h"
#include "shared/mb_node.h"
#include "shared/gdl_int.h"

#define printf ((void (*)())AudioEndGame)

extern int lbl_00136240;                 /* all exits open */
extern char lbl_0011EA98[];              /* the hidden exit's object */
extern char lbl_0011EAA4[];              /* exit object name format */
extern char lbl_0011EAB8[];              /* exit object not found */

void AudioEndGame(void);
int PlayerWaves(struct player *pp, int wld);
int WorldOpen(int wld);
int PlayerHasRune(int pidx, int runeidx);
void CopyMat4(float (*src)[4], float (*dst)[4]);
void AtreeDelete(struct atree *atree);
void MBRemoveNode(struct mbnode *node, int delchildren);
struct mbnode *MBOX_NewObject(char *name, float (*mat)[4], struct mbnode *parent,
                              unsigned int flags);
int sprintf(char *buf, const char *fmt, ...);
struct worldobj *FindWorldObject(char *desc);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);

void HideExits(void)
{
    char tbuf[0x20];
    int waves[14];
    int i;
    float tmat[4][4];
    struct player *pp;
    int w;

    for (w = 0; w < 14; w++)
        waves[w] = 0;
    for (pp = players; (intptr_t)pp < (intptr_t)(players + 4); pp++) {
        if (pp->state) {
            for (w = 0; w < 14; w++)
                waves[w] |= PlayerWaves(pp, w);
        }
    }

    for (i = 0; i < NumItems; i++) {
        struct item *ip = &Items[i];
        struct mbnode *parent;
        struct worldobj *wo;
        int val, wave, idx;

        if (ip->active == -1 || ip->info->type != 9)
            continue;
        val = ITEM_DATA_KIND(ip);
        wave = val >> 8;
        idx = val & 0xff;

        if (lbl_00136240) {
            switch (wave) {
            case 7:
                if (idx != 0)
                    goto hide;
                continue;
            case 10:
                if (idx != 5)
                    goto hide;
                continue;
            case 11:
                if (idx != 3)
                    goto hide;
                continue;
            }
        } else {
            idx--;

            if (wave >= 5) {
                if (wave > 6) {
                    if (wave == 8) {
                        if (!WorldOpen(wave))
                            goto hide;
                        if (idx + 1 == 3) {
                            if (PlayerHasRune(-1, 0x1fff))
                                continue;
                        } else {
                            if (idx < 0)
                                continue;
                            if (waves[8] & (1 << idx))
                                continue;
                        }
                        goto hide;
                    }
                } else {
                    if (WorldOpen(wave))
                        continue;
                    goto hide;
                }
            }
            if (idx < 0)
                continue;
            if (waves[wave] & (1 << idx))
                continue;
        }

hide:
        parent = ip->objgrp.node->parent;
        CopyMat4(ip->objgrp.node->mat, tmat);
        if (ip->atree.root) {
            AtreeDelete(&ip->atree);
            ip->atree.root = 0;
        }
        if (ip->objgrp.node) {
            MBRemoveNode(ip->objgrp.node, 0);
            ip->objgrp.node = 0;
        }
        ip->objgrp.node = MBOX_NewObject(lbl_0011EA98, tmat, parent, 0);
        ip->active = 0x8000;
        sprintf(tbuf, lbl_0011EAA4, wave + 0x40, (val & 0xff) + 1);
        wo = FindWorldObject(tbuf);
        if (wo)
            MBTreeSetFlags(wo->nodeptr, 2, 0);
        else
            printf(lbl_0011EAB8, tbuf);
    }
}

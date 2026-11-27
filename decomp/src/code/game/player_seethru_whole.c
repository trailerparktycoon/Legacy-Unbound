/* code\game\player.c: whole-file source for the see-through powerup's
 * chest view, ClosestChest, end_see_thru and do_see_thru (0x62890-0x62DA0).
 * player.19.c (ClosestChest and end_see_thru) and player.19b.c (do_see_thru)
 * include it and cc.py drops what lies outside the unit. All three take
 * register arguments (the player in esi, pidx in eax, the player in eax),
 * which cl gives only statics whose callers share the translation unit:
 * do_see_thru calls the other two, and a stand-in caller at the end keeps
 * do_see_thru; objfix drops it. statics.txt exports them for the asm and
 * the C in other units. */
#include "shared/gdl_static.h"
#include "game/player.h"
#include "game/atree.h"
#include "game/items.h"
#include "shared/item.h"
#include "shared/world.h"
#include "shared/mb_node.h"
#include <math.h>

/* The see-through state per player (player.c statics, as items_all.h and
 * player.15b.c have them): the chest shown, its old parent, the node that
 * stands in its place, the x-ray node, the contents' tree and its info row. */
extern struct mbnode *lbl_00BD13A0[4];
extern struct mbnode *lbl_00BD48E0[4];
extern struct atree lbl_00BD49A0[4];
extern struct mbnode *lbl_00BD4930[4];
extern struct item *lbl_00BD4980[4];
extern int lbl_00BD4910[4];
extern struct atreeheader *lbl_00BD13B4;         /* shown for an enemy inside */
extern struct atreeheader *lbl_00BD4900;         /* shown for a big gold pile */
extern float unitmat[4][4];

void StartItemGrid(float *pos, float rad);
int NextGridItem(void);
int PointVisible(float *pt, float rad);
int RandItemIdx(int idx, int max, int use);
struct anode *AtreeInit(struct atreeheader *atreeheader, struct atree *atree,
                        char *prefix, int flags);
void AtreeDelete(struct atree *atree);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);
void CopyMat3(float (*src)[4], float (*dst)[4]);
void CopyMat4(float (*src)[4], float (*dst)[4]);
void AudioPlayerXray(int player);

/* A random info row: the count and the info indices to pick from. */
#define RAND_COUNT(r) (*(unsigned int *)&(r)->subtype)
#define RAND_IDX(r) ((short *)&(r)->visible)

/* The nearest unopened chest within 10 units that holds a powerup or an
 * enemy (or a random pick), or -1. */
GDL_STATIC int ClosestChest(struct player *pp)
{
    float *pos = pp->objgrp.worldmat[3];
    float min_dist;
    float d, dx, dy, dz;
    struct iteminfo_row *ci;
    int found;
    int idx;

    found = -1;
    min_dist = 10.0f;
    StartItemGrid(pos, 10.0f);
    for (idx = NextGridItem(); idx >= 0; idx = NextGridItem()) {
        if (Items[idx].active == -1 || Items[idx].info->type != 2
            || Items[idx].minoff || Items[idx].action)
            continue;
        ci = &((struct iteminfo_row *)WorldInfo.iteminfo)[Items[idx].data.container.index];
        if (ci->type != -1 && ci->type != 4 && ci->type != 1)
            continue;
        dx = Items[idx].objgrp.worldmat[3][0] - pos[0];
        dy = Items[idx].objgrp.worldmat[3][1] - pp->objgrp.worldmat[3][1];
        dz = Items[idx].objgrp.worldmat[3][2] - pp->objgrp.worldmat[3][2];
        d = (float)sqrt(dx * dx + dy * dy + dz * dz);
        if (d < min_dist) {
            min_dist = d;
            found = idx;
        }
    }
    return found;
}

/* Puts the chest a player looked into back as it was. */
GDL_STATIC void end_see_thru(int pidx)
{
    if (lbl_00BD49A0[pidx].root)
        AtreeDelete(&lbl_00BD49A0[pidx]);
    MBTreeSetFlags(lbl_00BD4930[pidx], 1, 0);
    if (lbl_00BD4980[pidx] && lbl_00BD4980[pidx]->objgrp.node) {
        MBNodeSetParent(lbl_00BD4980[pidx]->objgrp.node, lbl_00BD48E0[pidx]);
        MBTreeSetAlpha(lbl_00BD4980[pidx]->objgrp.node, 0, 1);
        CopyMat3(lbl_00BD13A0[pidx]->mat, lbl_00BD4980[pidx]->objgrp.node->mat);
        lbl_00BD4980[pidx]->objgrp.node->mat[3][0] = lbl_00BD13A0[pidx]->mat[3][0];
        lbl_00BD4980[pidx]->objgrp.node->mat[3][1] = lbl_00BD13A0[pidx]->mat[3][1];
        lbl_00BD4980[pidx]->objgrp.node->mat[3][2] = lbl_00BD13A0[pidx]->mat[3][2];
    }
    lbl_00BD4980[pidx] = 0;
}

/* Shows what the nearest visible chest holds, inside the see-through
 * node, while the powerup lasts. */
GDL_STATIC void do_see_thru(struct player *pp)
{
    int plyr = pp->index;
    struct item *ip;
    struct iteminfo_row *ci;
    struct atreeheader *hdr;
    int changed;
    int info;
    int idx;

    if (!Items)
        return;
    idx = ClosestChest(pp);
    if (idx >= 0) {
        ip = &Items[idx];
        if (PointVisible(ip->objgrp.attn_pos, ITEMINFO(ip)->rad + ITEMINFO(ip)->rad)) {
            info = ip->data.container.index;
            ci = &((struct iteminfo_row *)WorldInfo.iteminfo)[info];
            while (ci->type == -1) {
                info = RAND_IDX(ci)[RandItemIdx(idx, RAND_COUNT(ci), 0)];
                ci = &((struct iteminfo_row *)WorldInfo.iteminfo)[info];
            }
            if (ci->type == 4)
                hdr = lbl_00BD13B4;
            else if (ci->type == 1 && ci->subtype == 2 && ip->data.container.value > 1)
                hdr = lbl_00BD4900;
            else
                hdr = ci->header;
            /* Another player already looks into this chest. */
            if (plyr != 0 && lbl_00BD4980[0] == ip)
                hdr = 0;
            if (plyr != 1 && lbl_00BD4980[1] == ip)
                hdr = 0;
            if (plyr != 2 && lbl_00BD4980[2] == ip)
                hdr = 0;
            if (plyr != 3 && lbl_00BD4980[3] == ip)
                hdr = 0;
            if (hdr) {
                changed = 0;
                if (lbl_00BD4980[plyr] != ip) {
                    if (lbl_00BD4980[plyr] && lbl_00BD4980[plyr]->objgrp.node) {
                        MBNodeSetParent(lbl_00BD4980[plyr]->objgrp.node, lbl_00BD48E0[plyr]);
                        MBTreeSetAlpha(lbl_00BD4980[plyr]->objgrp.node, 0, 1);
                        CopyMat3(lbl_00BD13A0[plyr]->mat, lbl_00BD4980[plyr]->objgrp.node->mat);
                        lbl_00BD4980[plyr]->objgrp.node->mat[3][0] = lbl_00BD13A0[plyr]->mat[3][0];
                        lbl_00BD4980[plyr]->objgrp.node->mat[3][1] = lbl_00BD13A0[plyr]->mat[3][1];
                        lbl_00BD4980[plyr]->objgrp.node->mat[3][2] = lbl_00BD13A0[plyr]->mat[3][2];
                    }
                    MBTreeSetAlpha(ip->objgrp.node, 0xc0, 1);
                    lbl_00BD48E0[plyr] = ip->objgrp.node->parent;
                    MBNodeSetParent(lbl_00BD13A0[plyr], lbl_00BD48E0[plyr]);
                    CopyMat3(ip->objgrp.node->mat, lbl_00BD13A0[plyr]->mat);
                    lbl_00BD13A0[plyr]->mat[3][0] = ip->objgrp.node->mat[3][0];
                    lbl_00BD13A0[plyr]->mat[3][1] = ip->objgrp.node->mat[3][1];
                    lbl_00BD13A0[plyr]->mat[3][2] = ip->objgrp.node->mat[3][2];
                    CopyMat4(unitmat, ip->objgrp.node->mat);
                    lbl_00BD4980[plyr] = ip;
                    changed = 1;
                }
                if ((changed && !lbl_00BD49A0[plyr].root) || info != lbl_00BD4910[plyr]) {
                    lbl_00BD4910[plyr] = info;
                    if (lbl_00BD49A0[plyr].root)
                        AtreeDelete(&lbl_00BD49A0[plyr]);
                    lbl_00BD49A0[plyr].root = AtreeInit(hdr, &lbl_00BD49A0[plyr], 0, 0x80);
                    MBTreeSetFlags(lbl_00BD49A0[plyr].root->node, 8, 0);
                    lbl_00BD49A0[plyr].root->node->scale[0] = 0.65f;
                    lbl_00BD49A0[plyr].root->node->scale[1] = 0.65f;
                    lbl_00BD49A0[plyr].root->node->scale[2] = 0.65f;
                } else if (!changed)
                    goto show;
                {
                    MBNodeSetParent(lbl_00BD4930[plyr], 0);
                    MBNodeSetParent(lbl_00BD4980[plyr]->objgrp.node, 0);
                    MBNodeSetParent(lbl_00BD49A0[plyr].root->node, lbl_00BD13A0[plyr]);
                    MBNodeSetParent(lbl_00BD4930[plyr], lbl_00BD13A0[plyr]);
                    MBNodeSetParent(lbl_00BD4980[plyr]->objgrp.node, lbl_00BD13A0[plyr]);
                    AudioPlayerXray(plyr);
                }
            show:
                MBTreeClearFlags(lbl_00BD4930[plyr], 1, 0);
            } else
                lbl_00BD4910[plyr] = -1;
        } else
            lbl_00BD4910[plyr] = -1;
    } else
        lbl_00BD4910[plyr] = -1;
    if (lbl_00BD4910[plyr] == -1)
        end_see_thru(plyr);
}

/* Stand-in caller, so cl keeps the statics; objfix drops it. */
#ifdef _MSC_VER
void PlayerProcessPowerups(struct player *pp)
{
    do_see_thru(pp);
    end_see_thru(pp->index);
}
#endif

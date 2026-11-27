/* code\game\player.c, sixth part: 0x62E10-0x63200 (_AppendItemToLevel to
 * _PlayerProcessMikeyPUP). do_see_thru and ReplaceTree (register arguments)
 * are parked. */
#include "game/player.h"
#include "game/atree.h"
#include "shared/item.h"
#include "game/player_iteminfo.h"

struct atreeheader;
struct atreelist;

struct plyr_bigape_pup {
    char desc[4];                                /* 0x00 */
    int idx;                                     /* 0x04 */
    float pos[3];                                /* 0x08 */
};

struct plyr_pupparam {
    char *desc;
    unsigned int props;
};

extern struct plyr_iteminfo gMikeyPUPInfo;
extern struct atreelist *lbl_00BD12C4;
extern struct mbnode *lbl_00BAE764;
extern char lbl_001242E8[];
extern int lbl_001242E4;
extern struct plyr_bigape_pup gBigapePowerups[];
extern struct plyr_pupparam gOverlayPUPParams[];
extern float unitmat[4][4];

int sprintf(char *buf, const char *fmt, ...);
int rand(void);
struct atreeheader *AtreeMatch(struct atreelist *list, char *desc, int warn);
struct anode *AtreeInit(struct atreeheader *atreeheader, struct atree *atree,
                        char *prefix, int flags);
void AtreeDelete(struct atree *atree);
int AnimateATree(struct atree *atree, int nextseq, int interrupt);
struct item *AddItemSub(struct plyr_iteminfo *info, float (*mat)[4]);
void PlaceItem(struct item *item);
int InLevel(char *desc);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);
struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
struct mbnode *MBRemoveNode(struct mbnode *node, int delchildren);
void CopyMat4(float (*a)[4], float (*b)[4]);
void StartGemFX(float *pos, int n);
void MBTreeSetScale(struct mbnode *node, float x, float y, float z);

void AppendItemToLevel(char *desc, unsigned int props, float px, float py,
                       float pz)
{
    struct item *item;

    gMikeyPUPInfo.type = 1;
    gMikeyPUPInfo.subtype = 9;
    gMikeyPUPInfo.flags = 1;
    gMikeyPUPInfo.unk0A = 0;
    gMikeyPUPInfo.unk0C = 0.5f;
    gMikeyPUPInfo.unk10 = 2.0f;
    gMikeyPUPInfo.unk14 = 0;
    gMikeyPUPInfo.unk18 = 0;
    gMikeyPUPInfo.unk24 = 0;
    gMikeyPUPInfo.unk20 = 0;
    gMikeyPUPInfo.unk1C = 0;
    sprintf(gMikeyPUPInfo.desc, desc);
    gMikeyPUPInfo.unk38 = 0;
    gMikeyPUPInfo.props = props;
    gMikeyPUPInfo.unk40 = 0;
    gMikeyPUPInfo.unk42 = -1;
    gMikeyPUPInfo.unk44 = 0;
    gMikeyPUPInfo.unk46 = 0x10;
    gMikeyPUPInfo.unk48 = 0;
    gMikeyPUPInfo.unk4A = 0x1E;
    gMikeyPUPInfo.atreehdr = AtreeMatch(lbl_00BD12C4, gMikeyPUPInfo.desc, 0);
    item = AddItemSub(&gMikeyPUPInfo, 0);
    item->minoff = 0;
    MBTreeClearFlags(item->objgrp.node, 2, 0);
    if (item->info->type == 1) {
        ((short *)&item->data)[8] = 0x3C;
    }
    item->objgrp.worldmat[3][0] = px;
    item->objgrp.worldmat[3][1] = py;
    item->objgrp.worldmat[3][2] = pz;
    PlaceItem(item);
}

void AppendBigapePowerupsToScene(void)
{
    int i;

    for (i = 0; i < lbl_001242E4; i++) {
        if (InLevel(gBigapePowerups[i].desc)) {
            AppendItemToLevel(gOverlayPUPParams[gBigapePowerups[i].idx].desc,
                              gOverlayPUPParams[gBigapePowerups[i].idx].props,
                              gBigapePowerups[i].pos[0],
                              gBigapePowerups[i].pos[1],
                              gBigapePowerups[i].pos[2]);
        }
    }
}

void DropMikey(struct player *dropping_player)
{
    float tpos[3];
    struct atreeheader *hdr = AtreeMatch(lbl_00BD12C4, lbl_001242E8, 1);
    struct player *pp = dropping_player;

    pp->mikey_obj_atree.root = AtreeInit(hdr, &pp->mikey_obj_atree, 0, 0);
    pp->mikey_obj_atree.animinfo.repeat = 1;
    pp->mikey_objgrp.node = MBNewNode(lbl_00BAE764, unitmat, 1);
    pp->mikey_objgrp.flags = 0;
    MBNodeSetParent(pp->mikey_obj_atree.root->node, pp->mikey_objgrp.node);
    tpos[0] = pp->objgrp.coll_pos[0];
    tpos[1] = pp->objgrp.coll_pos[1];
    tpos[2] = pp->objgrp.coll_pos[2];
    pp->mikey_objgrp.node->mat[3][0] = tpos[0];
    pp->mikey_objgrp.node->mat[3][1] = tpos[1];
    pp->mikey_objgrp.node->mat[3][2] = tpos[2];
    CopyMat4(pp->mikey_objgrp.node->mat, pp->mikey_objgrp.worldmat);
    pp->mikey_objgrp.attn_pos[0] = pp->mikey_objgrp.node->mat[3][0];
    pp->mikey_objgrp.attn_pos[1] = pp->mikey_objgrp.node->mat[3][1];
    pp->mikey_objgrp.attn_pos[2] = pp->mikey_objgrp.node->mat[3][2];
    pp->mikey_objgrp.coll_pos[0] = pp->mikey_objgrp.attn_pos[0];
    pp->mikey_objgrp.coll_pos[1] = pp->mikey_objgrp.attn_pos[1];
    pp->mikey_objgrp.coll_pos[2] = pp->mikey_objgrp.attn_pos[2];
}

int player_find_powerup_from_typemask(struct player *pp, int type, int mask)
{
    int i;

    for (i = 0; i < 32; i++) {
        if (pp->powerups[i].type == type && pp->powerups[i].specialflags == mask) {
            return i;
        }
    }
    return -1;
}

void PlayerProcessMikeyPUP(struct player *pp)
{
    int idx;

    switch (pp->mikey_dropped_flag) {
    case 0:
        return;
    case 1:
        idx = player_find_powerup_from_typemask(pp, 9, 0x100000);
        if (idx >= 0 && pp->powerup_states[idx] == 2) {
            DropMikey(pp);
            pp->mikey_dropped_flag = 2;
            pp->powerup_states[idx] = 1;
        }
        break;
    case 300:
        idx = player_find_powerup_from_typemask(pp, 9, 0x100000);
        AtreeDelete(&pp->mikey_obj_atree);
        MBRemoveNode(pp->mikey_objgrp.node, 1);
        pp->mikey_objgrp.node = 0;
        pp->mikey_dropped_flag = 0;
        pp->powerup_states[idx] = 1;
        break;
    default:
        MBTreeClearFlags(pp->mikey_obj_atree.root->node, 2, 0);
        AnimateATree(&pp->mikey_obj_atree, 0, 0);
        if (pp->mikey_dropped_flag < 60 && pp->mikey_dropped_flag % 10 == 0) {
            StartGemFX(pp->mikey_objgrp.coll_pos, rand() % 4 + 1);
        }
        pp->mikey_dropped_flag++;
        idx = player_find_powerup_from_typemask(pp, 9, 0x100000);
        if (idx >= 0 && pp->powerup_states[idx] == 2) {
            pp->mikey_dropped_flag = 300;
        }
        break;
    }
}

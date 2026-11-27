/* code\game\player.c, PlayerProcessPowerups (0x634D0-0x646F0).
 * Non-matching (nonmatching.txt). The original computes the missile
 * attributes in two branches (fight factor, or magic for classes 2 and 6)
 * whose missilespd tails are merged. Written that way, cl 13.00.9466 pops
 * the magic factor only after the last store, cannot merge the tails and
 * overruns the range by 16 bytes, so the factor is picked first here. Past
 * that the instructions are the original's except that 9466 swaps the stack
 * slots of i and damagetimeleft. */
#include <math.h>
#include "game/player.h"
#include "game/atree.h"
#include "game/items.h"
#include "shared/item.h"
#include "shared/world.h"
#include "shared/mb_node.h"

/* The head of a class's data file (file layout on every build). */
struct plyr_data {
    char pad00[0x68];
    float weapon_fx_offset[10][3];               /* 0x68, by lv / 10 */
    float weapon_fx_scale[10][3];                /* 0xE0 */
};

extern float fight_range[2];
extern float armor_range[2];
extern float magic_range[2];
extern float speed_range[2];
extern float missiledmg_range[2];
extern float lbl_00123EEC[2];                    /* missile speed range */
extern int lbl_00BD4C00;                         /* current world */
extern int lbl_00134218;
extern int lbl_00BD4CF0;
extern int lbl_00BED088;                         /* BossType */
extern int BossActive;
extern int BossIsDead;
extern float SPF;
extern int lbl_00BAF334;                         /* skin fx textures */
extern int lbl_00BAF338;
extern int lbl_00BD4B20;
extern struct plyr_data *lbl_00BB4EE0[4];        /* PlayerData */
extern struct atreeheader *lbl_00BEB0C0[4][5];   /* weapon fx trees */
extern struct atreeheader *lbl_00BEB0B4;         /* PojoTree */
extern struct atreeheader *lbl_00BEB190;
extern struct atreeheader *lbl_00BEB1C0;
extern struct atreeheader *lbl_00BEB1C4;
extern struct atreeheader *lbl_00BEB1F4;
extern struct atreeheader *lbl_00BEB1FC;
extern struct atreeheader *lbl_00BEB234;
extern char lbl_001242F4[];                      /* "BOSSGAUNTL" */
extern char lbl_00124300[];                      /* "RF_SHLD" */
extern char lbl_00124308[];                      /* "FW_SHLD" */
extern char lbl_00124310[];                      /* "L_SHLD" */
extern char lbl_00124318[];                      /* "HEAD_HANDOFDEATH" */
extern char lbl_0012432C[];                      /* "HEAD_HEALTHVAMP" */
extern char lbl_0012433C[];                      /* "BOSSHORNS" */
extern char lbl_00124348[];                      /* "BOSSMASK" */
extern char lbl_00124354[];                      /* "HEAD_HALO" */
extern char lbl_00124360[];                      /* "HEAD_GAS" */
extern char lbl_0012436C[];                      /* "HEAD_XRAY" */
extern char lbl_00124378[];                      /* "BOSSGAUNTR" */
extern char lbl_00124384[];                      /* "SUPERXBOW" */
extern char lbl_00124390[];                      /* "HAMMER_HD" */
extern char lbl_0012439C[];                      /* "IT_SIGN" */

#define PlayerData lbl_00BB4EE0

/* The see-through state per player, as in player.3d.c. */
extern struct mbnode *lbl_00BD13A0[4];
extern struct mbnode *lbl_00BD48E0[4];
extern struct atree lbl_00BD49A0[4];
extern struct mbnode *lbl_00BD4930[4];
extern struct item *lbl_00BD4980[4];
extern int lbl_00BD4910[4];
extern struct atreeheader *lbl_00BD13B4;
extern struct atreeheader *lbl_00BD4900;
extern float unitmat[4][4];

#define RAND_COUNT(r) (*(unsigned int *)&(r)->subtype)
#define RAND_IDX(r) ((short *)&(r)->visible)

void StartItemGrid(float *pos, float rad);
int NextGridItem(void);
int PointVisible(float *pt, float rad);
int RandItemIdx(int idx, int max, int use);
void CopyMat3(float (*src)[4], float (*dst)[4]);
void CopyMat4(float (*src)[4], float (*dst)[4]);
void AudioPlayerXray(int player);
void AtreeDelete(struct atree *atree);
struct anode *AtreeInit(struct atreeheader *atreeheader, struct atree *atree,
                        char *prefix, int flags);
void MBNodeSetParent(struct mbnode *node, struct mbnode *parent);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);

/* Register-argument statics of player.c: ReplaceTree (tree in esi, header
 * in edi, player.3c.c), do_see_thru and end_see_thru (eax, player.3d.c).
 * cl only gives a call that convention with the static's body in the same
 * translation unit, so they are written out here and cc.py drops these
 * copies (symbols.txt names them outside the unit). 64-bit builds declare
 * them. */
#ifdef _MSC_VER
static int ReplaceTree(struct atree *atree, struct atreeheader *header,
                       struct mbnode *mbnode, int flags)
{
    if (atree->root) {
        if (!header || (void *)atree->animinfo.animheader !=
                           (void *)GDL_FILEPTR_AT0(struct animheader, header,
                                                   header->animheader))
            AtreeDelete(atree);
    }
    if (!atree->root && header) {
        atree->root = AtreeInit(header, atree, 0, flags);
        MBTreeSetFlags(atree->root->node, 0x10, 0);
        MBNodeSetParent(atree->root->node, mbnode);
        MBTreeSetAlpha(atree->root->node, 0, 1);
        return 1;
    }
    return 0;
}

/* As in player.3d.c. */
static int ClosestChest(struct player *pp)
{
    float *pos = pp->objgrp.worldmat[3];
    float best = 10.0f;
    float d, dx, dy, dz;
    struct iteminfo_row *rows;
    struct item *it;
    int found = -1;
    int idx;
    int k;

    StartItemGrid(pos, 10.0f);
    for (idx = NextGridItem(); idx >= 0; idx = NextGridItem()) {
        it = &Items[idx];
        if (it->active == -1 || it->info->type != 2 || it->minoff || it->action)
            continue;
        rows = (struct iteminfo_row *)WorldInfo.iteminfo;
        k = rows[it->data.container.index].type;
        if (k != -1 && k != 4 && k != 1)
            continue;
        dx = it->objgrp.worldmat[3][0] - pos[0];
        dy = it->objgrp.worldmat[3][1] - pos[1];
        dz = it->objgrp.worldmat[3][2] - pos[2];
        d = (float)sqrt(dx * dx + dy * dy + dz * dz);
        if (d < best) {
            best = d;
            found = idx;
        }
    }
    return found;
}

static void end_see_thru(int plyr)
{
    struct item *ip;

    if (lbl_00BD49A0[plyr].root)
        AtreeDelete(&lbl_00BD49A0[plyr]);
    MBTreeSetFlags(lbl_00BD4930[plyr], 1, 0);
    ip = lbl_00BD4980[plyr];
    if (ip && ip->objgrp.node) {
        MBNodeSetParent(ip->objgrp.node, lbl_00BD48E0[plyr]);
        MBTreeSetAlpha(ip->objgrp.node, 0, 1);
        CopyMat3(lbl_00BD13A0[plyr]->mat, ip->objgrp.node->mat);
        ip->objgrp.node->mat[3][0] = lbl_00BD13A0[plyr]->mat[3][0];
        ip->objgrp.node->mat[3][1] = lbl_00BD13A0[plyr]->mat[3][1];
        ip->objgrp.node->mat[3][2] = lbl_00BD13A0[plyr]->mat[3][2];
    }
    lbl_00BD4980[plyr] = 0;
}

static void do_see_thru(struct player *pp)
{
    int plyr = pp->index;
    struct iteminfo_row *rows;
    struct iteminfo_row *ci;
    struct atreeheader *hdr;
    struct item *ip;
    struct item *old;
    struct mbnode *node;
    int changed;
    int info;
    int idx;

    if (!Items)
        return;
    idx = ClosestChest(pp);
    if (idx < 0)
        goto none;
    ip = &Items[idx];
    if (!PointVisible(ip->objgrp.attn_pos, ITEMINFO(ip)->rad + ITEMINFO(ip)->rad))
        goto none;
    info = ip->data.container.index;
    rows = (struct iteminfo_row *)WorldInfo.iteminfo;
    ci = &rows[info];
    while (ci->type == -1) {
        info = RAND_IDX(ci)[RandItemIdx(idx, RAND_COUNT(ci), 0)];
        rows = (struct iteminfo_row *)WorldInfo.iteminfo;
        ci = &rows[info];
    }
    if (ci->type == 4)
        hdr = lbl_00BD13B4;
    else if (ci->type == 1 && ci->subtype == 2 && ip->data.container.value > 1)
        hdr = lbl_00BD4900;
    else
        hdr = ci->header;
    if (plyr != 0 && lbl_00BD4980[0] == ip)
        hdr = 0;
    if (plyr != 1 && lbl_00BD4980[1] == ip)
        hdr = 0;
    if (plyr != 2 && lbl_00BD4980[2] == ip)
        hdr = 0;
    if (plyr != 3 && lbl_00BD4980[3] == ip)
        goto none;
    if (!hdr)
        goto none;

    changed = 0;
    if (lbl_00BD4980[plyr] != ip) {
        old = lbl_00BD4980[plyr];
        if (old && old->objgrp.node) {
            MBNodeSetParent(old->objgrp.node, lbl_00BD48E0[plyr]);
            MBTreeSetAlpha(old->objgrp.node, 0, 1);
            CopyMat3(lbl_00BD13A0[plyr]->mat, old->objgrp.node->mat);
            old->objgrp.node->mat[3][0] = lbl_00BD13A0[plyr]->mat[3][0];
            old->objgrp.node->mat[3][1] = lbl_00BD13A0[plyr]->mat[3][1];
            old->objgrp.node->mat[3][2] = lbl_00BD13A0[plyr]->mat[3][2];
        }
        node = ip->objgrp.node;
        MBTreeSetAlpha(node, 0xc0, 1);
        lbl_00BD48E0[plyr] = node->parent;
        MBNodeSetParent(lbl_00BD13A0[plyr], node->parent);
        CopyMat3(ip->objgrp.node->mat, lbl_00BD13A0[plyr]->mat);
        lbl_00BD13A0[plyr]->mat[3][0] = ip->objgrp.node->mat[3][0];
        lbl_00BD13A0[plyr]->mat[3][1] = ip->objgrp.node->mat[3][1];
        lbl_00BD13A0[plyr]->mat[3][2] = ip->objgrp.node->mat[3][2];
        CopyMat4(unitmat, ip->objgrp.node->mat);
        lbl_00BD4980[plyr] = ip;
        changed = 1;
        if (!lbl_00BD49A0[plyr].root)
            goto newtree;
    }
    if (info != lbl_00BD4910[plyr]) {
newtree:
        lbl_00BD4910[plyr] = info;
        if (lbl_00BD49A0[plyr].root)
            AtreeDelete(&lbl_00BD49A0[plyr]);
        lbl_00BD49A0[plyr].root = AtreeInit(hdr, &lbl_00BD49A0[plyr], 0, 0x80);
        MBTreeSetFlags(lbl_00BD49A0[plyr].root->node, 8, 0);
        lbl_00BD49A0[plyr].root->node->scale[0] = 0.65f;
        lbl_00BD49A0[plyr].root->node->scale[1] = 0.65f;
        lbl_00BD49A0[plyr].root->node->scale[2] = 0.65f;
    } else if (!changed) {
        goto show;
    }
    MBNodeSetParent(lbl_00BD4930[plyr], 0);
    MBNodeSetParent(lbl_00BD4980[plyr]->objgrp.node, 0);
    MBNodeSetParent(lbl_00BD49A0[plyr].root->node, lbl_00BD13A0[plyr]);
    MBNodeSetParent(lbl_00BD4930[plyr], lbl_00BD13A0[plyr]);
    MBNodeSetParent(lbl_00BD4980[plyr]->objgrp.node, lbl_00BD13A0[plyr]);
    AudioPlayerXray(plyr);
show:
    MBTreeClearFlags(lbl_00BD4930[plyr], 1, 0);
    goto check;
none:
    lbl_00BD4910[plyr] = -1;
check:
    if (lbl_00BD4910[plyr] == -1)
        end_see_thru(plyr);
}
#else
int ReplaceTree(struct atree *atree, struct atreeheader *header,
                struct mbnode *mbnode, int flags);
void do_see_thru(struct player *pp);
void end_see_thru(int plyr);
#endif

void PlayerProcessFamiliar(struct player *pp);
void PlayerProcessMikeyPUP(struct player *pp);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
void MBTreeSetScale(struct mbnode *node, float x, float y, float z);
void SetSkinFX(struct skinfx *skinfx, int texidx, int nframes, float rate, int repeat);
int MBOX_FindObject(char *name);
struct mbnode *MBOX_NewObject(char *name, float (*mat)[4], struct mbnode *parent,
                              unsigned int flags);
struct mbnode *MBNewObject(int mbidx, float (*mat)[4], struct mbnode *parent,
                           unsigned int flags);
void MBSetObject(struct mbnode *node, int mbidx);
struct mbnode *MBRemoveNode(struct mbnode *node, int delchildren);
void StartGemFX(float *pos, int n);
int StartDeathFX(struct mbnode *node, int lvl, int flag);
int DeleteEffect(int idx, int force);
void do_death_sound(float *pos, int pnum);
void kill_death_sound(void);
void AtreeDelete(struct atree *atree);
int AnimateATree(struct atree *atree, int nextseq, int interrupt);
void AudioUnpojo(int player);
void AudioUngrow(int player);
void AudioLevitatedown(int player);

/* Shown steadily, not blinking out over the last three seconds. */
#define STEADY(t) ((t) < 0.0f || (t) > 3.0 || ((int)((t) * 8.0) & 1))

/* Make sure the attachment node exists and shows model mbidx. */
#define SET_ATTACH(slot, mbidx, parent, flags)                                \
    do {                                                                      \
        int obj_ = (mbidx);                                                   \
        if ((slot) == 0)                                                      \
            (slot) = MBNewObject(obj_, 0, (parent), (flags));                 \
        else                                                                  \
            MBSetObject((slot), obj_);                                        \
    } while (0)

#define REMOVE_ATTACH(slot)                                                   \
    do {                                                                      \
        if (slot)                                                             \
            MBRemoveNode((slot), 0);                                          \
        (slot) = 0;                                                           \
    } while (0)

#define CLAMP_ATT(v, range)                                                   \
    ((v) = (v) < (range)[0] ? (range)[0] : (v) > (range)[1] ? (range)[1] : (v))

void PlayerProcessPowerups(struct player *pp)
{
    int oldspecial;
    float invultimeleft;
    int index;
    int i;
    float damagetimeleft;
    float timeleft;
    float atreetimeleft;
    float invistimeleft;
    int hadshield;
    int nextseq, interrupt;
    int lvl;
    double f;
    struct P_POWERUP *pu;

    atreetimeleft = -1.0f;
    index = pp->index;
    invistimeleft = 0.0f;
    invultimeleft = 0.0f;
    damagetimeleft = -1.0f;

    pp->atts.fight = (fight_range[1] - fight_range[0]) * (pp->atts.base_fight * 0.001)
                     + fight_range[0];
    pp->atts.armor = (armor_range[1] - armor_range[0]) * (pp->atts.base_armor * 0.001)
                     + armor_range[0];
    pp->atts.magic = (magic_range[1] - magic_range[0]) * (pp->atts.base_magic * 0.001)
                     + magic_range[0];
    pp->atts.speed = (speed_range[1] - speed_range[0]) * (pp->atts.base_speed * 0.001)
                     + speed_range[0];
    f = (pp->type == 2 || pp->type == 6) ? pp->atts.base_magic * 0.001
                                         : pp->atts.base_fight * 0.001;
    pp->atts.missiledmg = (missiledmg_range[1] - missiledmg_range[0]) * f
                          + missiledmg_range[0];
    pp->atts.missilespd = (lbl_00123EEC[1] - lbl_00123EEC[0]) * f + lbl_00123EEC[0];

    oldspecial = pp->atts.special;
    pp->atts.damagetype = 0;
    pp->atts.armortype = 0;
    pp->atts.special = 0;

    for (i = 0; i < 32; i++) {
        pu = &pp->powerups[i];
        if (pu->timeleft == 0.0 || pp->powerup_states[i] != 2)
            continue;
        if (lbl_00BD4C00 != 13 && lbl_00134218 == 0 && lbl_00BD4CF0 == 0 &&
            pu->timeleft > 0.0) {
            if (lbl_00BED088 >= 0) {
                if (BossActive && !BossIsDead)
                    pu->timeleft -= SPF * 3.0;
            } else {
                pu->timeleft -= SPF;
            }
            if (pu->timeleft < 0.0)
                pu->timeleft = 0.0f;
        }
        timeleft = pu->timeleft;
        switch (pu->type) {
        case 5:
            if (pu->specialflags & 0xF) {
                if (damagetimeleft < 0.0f ||
                    (timeleft > 0.0f && timeleft > damagetimeleft)) {
                    damagetimeleft = timeleft;
                    pp->atts.damagetype &= ~0xF;
                    pp->atts.damagetype |= pu->specialflags;
                }
                pp->atts.damagetype |= pu->specialflags & ~0xF;
            } else {
                pp->atts.damagetype |= pu->specialflags;
            }
            break;
        case 6:
            pp->atts.armortype |= pu->specialflags;
            if (pu->specialflags & 0x10000) {
                if (timeleft < 0.0f || timeleft > invultimeleft)
                    invultimeleft = timeleft;
            }
            if (pu->specialflags & 0x200000) {
                if (timeleft > atreetimeleft)
                    atreetimeleft = timeleft;
            }
            break;
        case 8:
            pp->atts.magic += pu->attributeadd;
            break;
        case 7:
            pp->atts.speed += pu->attributeadd;
            pp->atts.special |= 0x10000;
            break;
        case 9:
            pp->atts.special |= pu->specialflags;
            if (pu->specialflags & 0x80000) {
                pp->power += 100.0;
                if (pp->power > 100.0)
                    pp->power = 100.0f;
                if (pu->timeleft >= 0.0)
                    pu->timeleft = 0.0f;
            }
            if (pu->specialflags & 4) {
                if (timeleft < 0.0f || timeleft > invistimeleft)
                    invistimeleft = timeleft;
            }
            if (pu->specialflags & 0x7004F1) {
                if (timeleft < 0.0)
                    atreetimeleft = 99999.0f;
                else if (timeleft > atreetimeleft)
                    atreetimeleft = timeleft;
            }
            break;
        }
        if (pu->timeleft == 0.0)
            pp->powerup_states[i] = 3;
    }

    if (pp->objgrp.node) {
        if (pp->atts.special & 2)
            do_see_thru(pp);
        else if (oldspecial & 2)
            end_see_thru(index);

        /* transparency: the pojo pose, invisibility (blinking out at the
         * end) or none */
        if (pp->action == 0x92) {
            MBTreeSetAlpha(pp->objgrp.node, 0x5F, 1);
        } else if (pp->atts.special & 4) {
            MBTreeSetAlpha(pp->objgrp.node,
                           (int)(STEADY(invistimeleft)
                                     ? (float)(160 - (int)(sin(invistimeleft * 6.283185308)
                                                           * -16.0))
                                     : 0.0f),
                           1);
        } else if (pp->objgrp.node) {
            MBTreeSetAlpha(pp->objgrp.node, 0, 1);
        }

        /* invulnerability skins */
        if (pp->atts.armortype & 0x100000) {
            if (STEADY(invultimeleft))
                SetSkinFX(&pp->skinfx, lbl_00BAF338, 1, 1.0f, 1);
        } else if (pp->atts.armortype & 0x10000) {
            if (STEADY(invultimeleft))
                SetSkinFX(&pp->skinfx, lbl_00BAF334, 1, 1.0f, 1);
        }

        /* shield */
        hadshield = pp->shield != 0;
        if (pp->atts.special & 0x8000)
            SET_ATTACH(pp->shield, MBOX_FindObject(lbl_001242F4), pp->lhand, 0x9010);
        else if (pp->atts.armortype & 0x20000)
            SET_ATTACH(pp->shield, MBOX_FindObject(lbl_00124300), pp->lhand, 0x810);
        else if (pp->atts.armortype & 0x200000)
            SET_ATTACH(pp->shield, MBOX_FindObject(lbl_00124308), pp->lhand, 0x810);
        else if (pp->atts.armortype & 0x400000)
            SET_ATTACH(pp->shield, MBOX_FindObject(lbl_00124310), pp->lhand, 0x810);
        else
            REMOVE_ATTACH(pp->shield);

        /* hide the class's own shield while a powerup shield shows */
        if (pp->shield && !hadshield) {
            if (pp->type == 1 || pp->type == 5)
                pp->lhand->parent->flags |= 1;
            else if (pp->type == 7)
                pp->lhand->flags |= 1;
        } else if (!pp->shield && hadshield) {
            if (pp->type == 1 || pp->type == 5)
                pp->lhand->parent->flags &= ~1;
            else if (pp->type == 7)
                pp->lhand->flags &= ~1;
        }

        if ((pp->atts.special & 0x100000) && pp->mikey_dropped_flag == 0)
            pp->mikey_dropped_flag = 1;

        /* hand of death / health vampire head pieces */
        if (pp->atts.special & 0x200000) {
            if (pp->hand_of_death_flag == 0) {
                SET_ATTACH(pp->hand_of_death, MBOX_FindObject(lbl_00124318), pp->head, 0x810);
                pp->hand_of_death_flag = 1;
                StartGemFX(pp->objgrp.coll_pos, 1);
            }
        } else if (pp->atts.special & 0x400000) {
            if (pp->health_vamp_flag == 0) {
                SET_ATTACH(pp->hand_of_death, MBOX_FindObject(lbl_0012432C), pp->head, 0x810);
                pp->health_vamp_flag = 1;
                StartGemFX(pp->objgrp.coll_pos, 1);
            }
        } else {
            if (pp->hand_of_death)
                MBRemoveNode(pp->hand_of_death, 0);
            pp->health_vamp_flag = 0;
            pp->hand_of_death_flag = 0;
            pp->hand_of_death = 0;
        }

        /* helmet */
        if (pp->atts.special & 0x1000)
            SET_ATTACH(pp->helmet, MBOX_FindObject(lbl_0012433C), pp->head, 0x9010);
        else if (pp->atts.special & 0x2000)
            SET_ATTACH(pp->helmet, MBOX_FindObject(lbl_00124348), pp->head, 0x9010);
        else if (pp->atts.armortype & 0x80000)
            SET_ATTACH(pp->helmet, MBOX_FindObject(lbl_00124354), pp->head, 0x810);
        else if (pp->atts.armortype & 0x2000)
            SET_ATTACH(pp->helmet, MBOX_FindObject(lbl_00124360), pp->head, 0x810);
        else if (pp->atts.special & 2)
            SET_ATTACH(pp->helmet, MBOX_FindObject(lbl_0012436C), pp->head, 0x810);
        else
            REMOVE_ATTACH(pp->helmet);

        /* special weapon */
        if (lbl_00BD4B20 == 0 || pp->quest_item == 0) {
            if (pp->atts.special & 0x4000)
                SET_ATTACH(pp->weapspecial, MBOX_FindObject(lbl_00124378), pp->rhand, 0x9010);
            else if (pp->atts.damagetype & 0x100000)
                SET_ATTACH(pp->weapspecial, MBOX_FindObject(lbl_00124384), pp->rhand, 0x810);
            else if (pp->atts.damagetype & 0x10000000)
                SET_ATTACH(pp->weapspecial, MBOX_FindObject(lbl_00124390), pp->rhand, 0x10);
            else
                REMOVE_ATTACH(pp->weapspecial);
        }

        /* weapon effect tree */
        if (pp->weapspecial) {
            if (pp->weapnode)
                MBTreeSetFlags(pp->weapnode, 2, 0);
            AtreeDelete(&pp->weapfxtree);
        } else {
            if (pp->atts.damagetype & 0xF) {
                if (ReplaceTree(&pp->weapfxtree,
                                lbl_00BEB0C0[index][pp->atts.damagetype & 0xF],
                                pp->rhand, 0x81880) &&
                    pp->weapfxtree.root) {
                    int k = pp->lv / 10;
                    struct mbnode *node = pp->weapfxtree.root->node;

                    node->mat[3][0] = PlayerData[pp->index]->weapon_fx_offset[k][0];
                    pp->weapfxtree.root->node->mat[3][1] =
                        PlayerData[pp->index]->weapon_fx_offset[k][1];
                    pp->weapfxtree.root->node->mat[3][2] =
                        PlayerData[pp->index]->weapon_fx_offset[k][2];
                    if (PlayerData[pp->index]->weapon_fx_scale[k][0] != 0.0f) {
                        pp->weapfxtree.root->node->flags |= 8;
                        pp->weapfxtree.root->node->scale[0] =
                            PlayerData[pp->index]->weapon_fx_scale[k][0];
                        pp->weapfxtree.root->node->scale[1] =
                            PlayerData[pp->index]->weapon_fx_scale[k][1];
                        pp->weapfxtree.root->node->scale[2] =
                            PlayerData[pp->index]->weapon_fx_scale[k][2];
                    }
                }
            } else if (pp->weapfxtree.root) {
                AtreeDelete(&pp->weapfxtree);
            }
            if (pp->weapfxtree.root)
                AnimateATree(&pp->weapfxtree, 0, 0);
            if (pp->weapnode)
                MBTreeClearFlags(pp->weapnode, 2, 0);
        }

        /* special animation tree */
        if (pp->atts.special & 0x400)
            ReplaceTree(&pp->special_anim, lbl_00BEB0B4, pp->objgrp.node, 0x800);
        else if ((pp->atts.armortype & 0x200000) && pp->action == 0x16)
            ReplaceTree(&pp->special_anim, lbl_00BEB1C0, pp->objgrp.node, 0x800);
        else if (pp->atts.special & 0x80)
            ReplaceTree(&pp->special_anim, lbl_00BEB234, pp->objgrp.node, 0x800);
        else if (pp->atts.special & 0x10)
            ReplaceTree(&pp->special_anim, lbl_00BEB190, pp->head, 0x800);
        else if (pp->atts.special & 0x20)
            ReplaceTree(&pp->special_anim, lbl_00BEB1FC, pp->head, 0x800);
        else if (pp->atts.special & 0x40)
            ReplaceTree(&pp->special_anim, lbl_00BEB1F4, pp->head, 0x800);
        else if (pp->atts.special & 1)
            ReplaceTree(&pp->special_anim, lbl_00BEB1C4, pp->objgrp.node->child->child, 0x800);
        else if (pp->special_anim.root)
            AtreeDelete(&pp->special_anim);

        if (pp->special_anim.root) {
            nextseq = 0;
            interrupt = 0;
            if (pp->atts.special & 0x400) {
                switch (pp->action) {
                case 8: case 17: case 18: case 19: case 20: case 22: case 25: case 26:
                    nextseq = 1;
                    break;
                case 110:
                    nextseq = 3;
                    interrupt = 2;
                    break;
                case 27: case 127: case 128: case 129: case 130: case 131: case 133:
                case 135: case 148:
                    nextseq = 4;
                    interrupt = 2;
                    break;
                case 126:
                    nextseq = 5;
                    interrupt = 2;
                    break;
                }
                if (pp->attack_flag & 0x20000000) {
                    nextseq = 2;
                    interrupt = 2;
                }
                pp->attack_flag &= ~0x20000000;
            } else if ((pp->attack_flag & 0x10000000) &&
                       pp->special_anim.animinfo.numseqs > 1) {
                nextseq = 1;
                interrupt = 2;
            }
            if (pp->special_anim.animinfo.animseq == 0)
                interrupt = 2;
            AnimateATree(&pp->special_anim, nextseq, interrupt);
            if (atreetimeleft >= 0.0 && atreetimeleft < 1.0)
                MBTreeSetAlpha(pp->special_anim.root->node,
                               (int)((1.0 - atreetimeleft) * 255.0), 1);
        }

        PlayerProcessFamiliar(pp);
        PlayerProcessMikeyPUP(pp);

        /* death power */
        if (pp->atts.powerused & 1) {
            lvl = (pp->atts.powerused & 2) ? 2 : 1;
            if (pp->specialfx < 0)
                pp->specialfx = StartDeathFX(pp->objgrp.node, lvl, 0x10);
            do_death_sound(pp->objgrp.worldmat[3], index);
        } else {
            if (pp->specialfx >= 0)
                pp->specialfx = DeleteEffect(pp->specialfx, 0);
            if (pp->atts.oldpowerused & 1)
                kill_death_sound();
        }

        /* "it" sign */
        if (pp->is_it && !(pp->anim_flag & 2)) {
            if (pp->ittag == 0)
                pp->ittag = MBOX_NewObject(lbl_0012439C, 0, pp->objgrp.node, 0x10);
        } else {
            REMOVE_ATTACH(pp->ittag);
        }

        /* pojo hides the player's own model */
        if (pp->atts.special & 0x400) {
            MBTreeSetFlags(pp->atree.root->node, 2, 0);
        } else {
            MBTreeClearFlags(pp->atree.root->node, 2, 0);
            if (oldspecial & 0x400)
                AudioUnpojo(index);
        }

        /* size */
        if (pp->alttype == 12) {
            MBTreeSetScale(pp->objgrp.node, 1.6f, 1.6f, 1.6f);
        } else if (pp->atts.special & 0x100) {
            MBTreeSetScale(pp->objgrp.node, 1.3f, 1.3f, 1.3f);
        } else if (pp->lv >= 99) {
            MBTreeSetScale(pp->objgrp.node, 1.2f, 1.2f, 1.2f);
        } else {
            MBTreeClearFlags(pp->objgrp.node, 8, 0);
            pp->objgrp.node->scale[0] = 1.0f;
            pp->objgrp.node->scale[1] = 1.0f;
            pp->objgrp.node->scale[2] = 1.0f;
            if (oldspecial & 0x100)
                AudioUngrow(pp->index);
        }
        if (!(pp->atts.special & 1) && (oldspecial & 1))
            AudioLevitatedown(index);
        if (pp->lv >= 99) {
            MBTreeSetFlags(pp->head, 8, 0);
            pp->head->scale[0] = 1.5f;
            pp->head->scale[1] = 1.5f;
            pp->head->scale[2] = 1.5f;
        }
    }

    pp->atts.oldpowerused = pp->atts.powerused;
    pp->atts.powerused = 0;
    if (!(pp->atts.armortype & 0x80000))
        pp->halo_flag = 0;
    pp->hourglass_flag = (unsigned short)(char)(pp->atts.special & 8) >> 3;
    CLAMP_ATT(pp->atts.fight, fight_range);
    CLAMP_ATT(pp->atts.armor, armor_range);
    CLAMP_ATT(pp->atts.magic, magic_range);
    CLAMP_ATT(pp->atts.speed, speed_range);
    CLAMP_ATT(pp->atts.missiledmg, missiledmg_range);
    CLAMP_ATT(pp->atts.missilespd, lbl_00123EEC);
}

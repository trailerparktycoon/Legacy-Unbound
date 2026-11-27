/* code\game\tower.c, EnterTower (0x88480-0x88C70), a file static in the
 * PDB, kept global while asm calls it. Non-matching (48 bytes short): the
 * original loads each door count with movsx and tests the register, and
 * tests each player's state in a register; cl folds the door test into a
 * `cmp word ptr [mem], 0` (or against a register it knows is zero) and keeps
 * a zero in ebp for the state tests, pushes and the `old_shards` test.
 * Logic, loop shape, store order and the rest of the code are the same. */
#include "shared/player.h"
#include "shared/objgrp.h"
#include "game/items.h"
#include "shared/item.h"
#include "shared/world.h"
#include "game/anim.h"

struct atreelist;

/* Only the effect's atree is touched here. */
#include "game/effect.h"
extern struct effect Effects[64];

extern struct player players[4];
extern char *player_sumner_desc;
extern float Time;
extern float tower_haveall_mtime;
extern int MAX_CRYSTALS[8];
extern int TowerStartPos;
extern unsigned int TowerCounter;
extern float SumnerHintTime;
extern float tower_door_mtime[8];
extern float tower_garg_mtime[3];
extern int WorldOrder[14];
extern float ATime;
extern struct mbnode *MBObjectParentNode;
extern char tbuf_00137BBC[0x20];

/* Communal globals, by address. */
extern int lbl_00BD4BAC;                /* the world the players came from */
extern int lbl_00136240;                /* all exits open */
extern char lbl_00129D4C[];             /* the shard pedestal objects and effects */
extern char lbl_00129D5C[];
extern char lbl_00129D64[];
extern char lbl_00129D7C[];
extern char lbl_00129D8C[];             /* the rune objects and effects */
extern char lbl_00129D98[];
extern char lbl_00129DA0[];
extern char lbl_00129DB8[];             /* the end-game rune */
extern char lbl_00129DC4[];
extern char lbl_00129DCC[];

int sprintf(char *buf, const char *fmt, ...);
struct worldobj *FindWorldObject(char *desc);
void ActivateSpecialTrigger(int id, int now);
void SetPlayerStartPos(int idx);
void GetWorldMat(struct mbnode *node, float (*mat)[4], float *offset);
int InitCustomEffect(struct atreelist *anim_list, char *fxdesc, int zmod, int alpha);
int StartFXSub(int type, float *pos, float maxlen, int flags, int mbflags);
void SfxSetParent(int sfx, struct mbnode *node);
void AtreeKillPsys(struct atree *atree);
void AudioEndGame(char *fmt, ...);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void HideExits(void);
void TowerCheckMessages(int start);

/* tower.c's PlayerNumGargItems and PlayerNumCrystals, inlined here. */
static __inline int PlayerNumGargItems(int pidx, int idx)
{
    struct player *pl = &players[pidx];

    return pl->save.stuff[pl->alttype].garg_items[idx];
}

static __inline int PlayerNumCrystals(int pidx, int idx)
{
    struct player *pl = &players[pidx];

    return pl->save.stuff[pl->alttype].crystals[idx];
}

/* tower.c's GetWorldOrder, which cl inlines here. */
static __inline int GetWorldOrder_inl(int wld)
{
    unsigned int i;

    for (i = 0; i < 14; i++) {
        if (WorldOrder[i] == wld)
            return i;
    }
    return 0;
}

/* Entering the tower: places the players, opens the gargoyle and crystal
 * doors they have earned, lights the shards and runes they have brought
 * back, then checks the messages for them. */
void EnterTower(void)
{
    float tmat[4][4];
    struct worldobj *wobj;
    struct atree *at;
    struct animinfo *ai;
    struct player *pp;
    unsigned short old_shards;
    unsigned short old_runes;
    int wld;
    int fx;
    int i;
    int j;

    TowerCounter++;
    SumnerHintTime = 0;
    SetPlayerStartPos(TowerStartPos >= 0 ? TowerStartPos
                                         : GetWorldOrder_inl(lbl_00BD4BAC));
    tower_haveall_mtime = Time + 1.0;
    for (i = 0; i < 8; i++)
        tower_door_mtime[i] = 0;
    TowerStartPos = -1;
    for (i = 0; i < 3; i++)
        tower_garg_mtime[i] = 0;
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 4; j++) {
            if (lbl_00136240)
                break;
            pp = &players[j];
            if (pp->state) {
                if (pp->hidden == player_sumner_desc)
                    break;
                if (PlayerNumGargItems(j, i) < 0)
                    break;
            }
        }
        if (j < 4) {
            ActivateSpecialTrigger(i + 0x65, 1);
            if (i == 2) {
                ActivateSpecialTrigger(0x68, 1);
                ActivateSpecialTrigger(0xC7, 1);
            }
        }
    }
    for (i = 0; i < 8; i++) {
        wld = WorldOrder[i];
        if (!MAX_CRYSTALS[i])
            continue;
        for (j = 0; j < 4; j++) {
            if (lbl_00136240 && (wld == 7 || wld == 11 || wld == 10))
                break;
            pp = &players[j];
            if (pp->state) {
                if (pp->hidden == player_sumner_desc)
                    break;
                if (PlayerNumCrystals(j, i) < 0)
                    break;
            }
        }
        if (j < 4)
            ActivateSpecialTrigger(i, 1);
    }
    old_shards = 0;
    for (j = 0; j < 4; j++) {
        if (players[j].state) {
            if (players[j].hidden == player_sumner_desc)
                old_shards = 0x7FE;
            else
                old_shards |= players[j].save_backup.stuff[players[j].alttype].shards;
        }
    }
    if (old_shards) {
        wobj = FindWorldObject(lbl_00129D4C);
        if (wobj) {
            GetWorldMat(wobj->nodeptr, tmat, 0);
            for (i = 1; i < 9; i++) {
                if (old_shards & (1 << i)) {
                    sprintf(tbuf_00137BBC, lbl_00129D5C, i);
                    fx = InitCustomEffect(0, tbuf_00137BBC, 0, 0);
                    if (fx >= 0) {
                        fx = StartFXSub(fx, tmat[3], 0, 0x80000, 0x800);
                        SfxSetParent(fx, MBObjectParentNode);
                        at = &Effects[fx].atree;
                        at->animinfo.starttime =
                            ATime - at->animinfo.numframes * 0.0333333333;
                        at->animinfo.frame = at->animinfo.numframes;
                        AtreeKillPsys(at);
                    }
                }
            }
        } else {
            AudioEndGame(lbl_00129D64);
        }
    }
    if ((old_shards & 0x1FE) != 0x1FE)
        MBTreeSetFlags(FindWorldObject(lbl_00129D7C)->nodeptr, 2, 0);
    old_runes = 0;
    for (j = 0; j < 4; j++) {
        if (players[j].state) {
            if (players[j].hidden == player_sumner_desc)
                old_runes = 0x1FFF;
            else
                old_runes |= players[j].save_backup.stuff[players[j].alttype].runes;
        }
    }
    if (old_runes) {
        if (old_runes & 0x1000)
            ActivateSpecialTrigger(0xFF, 1);
        wobj = FindWorldObject(lbl_00129D8C);
        if (wobj) {
            GetWorldMat(wobj->nodeptr, tmat, 0);
            for (i = 0; i < 12; i++) {
                if (old_runes & (1 << i)) {
                    sprintf(tbuf_00137BBC, lbl_00129D98, i + 1);
                    fx = InitCustomEffect(0, tbuf_00137BBC, 0, 0);
                    if (fx >= 0) {
                        fx = StartFXSub(fx, tmat[3], 0, 0x80000, 0x800);
                        SfxSetParent(fx, MBObjectParentNode);
                        ai = &Effects[fx].atree.animinfo;
                        ai->starttime = ATime - ai->numframes * 0.0333333333;
                        ai->frame = ai->numframes;
                    }
                }
            }
        } else {
            AudioEndGame(lbl_00129DA0);
        }
        wobj = FindWorldObject(lbl_00129DB8);
        if (wobj) {
            if (old_runes & 0x1000) {
                GetWorldMat(wobj->nodeptr, tmat, 0);
                fx = InitCustomEffect(0, lbl_00129DC4, 0, 0);
                if (fx >= 0) {
                    fx = StartFXSub(fx, tmat[3], 0, 0x80000, 0x800);
                    SfxSetParent(fx, MBObjectParentNode);
                    ai = &Effects[fx].atree.animinfo;
                    ai->starttime = ATime - ai->numframes * 0.0333333333;
                    ai->frame = ai->numframes;
                }
            }
        } else {
            AudioEndGame(lbl_00129DCC);
        }
    }
    HideExits();
    TowerCheckMessages(1);
}

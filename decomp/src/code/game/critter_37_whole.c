/* code\game\critter.c: ProcessCritter (0x3A490) and the statics it calls,
 * whole: CritterUpdateColnodes, CritterUpdateSkinfx, CritterAnimate,
 * CritterGetNextMove, CritterRotate, CritterUpdateHealthMeter,
 * CritterUpdateCounters, CritterDoKnockback, CritterUpdateChild,
 * CritterKill, CritterBossAI and CritterGolemAI. Not a unit itself:
 * critter.37.c includes it, and cc.py drops the functions outside its
 * range. The statics take register arguments in the original (PDB):
 * CritterUpdateColnodes critter in edi, CritterUpdateSkinfx and
 * CritterGolemAI in eax, CritterUpdateHealthMeter, CritterDoKnockback and
 * CritterKill in esi, CritterUpdateCounters in ecx, CritterUpdateChild
 * critter and child in edi and eax; CritterAnimate and CritterBossAI take
 * the critter on the stack. The ones outside the unit are still asm on the
 * Xbox; symbols_manual.txt names them by their COFF names so the copies
 * here are dropped. critter_ai_whole.c, included below, holds their AI
 * callees (CritterLookForBlock and the rest). */
#include "shared/gdl_static.h"
#include "shared/mb_node.h"
#include "shared/world.h"
#include "game/items.h"
#include "game/critter.h"
#include "game/atree.h"
#include "game/effect.h"
#include "game/glue.h"
#include "game/worldcol.h"
#include "game/fontmsg.h"
#include "shared/gauntworld.h"
#include "shared/gamedefs.h"
#include "shared/player.h"
#include "shared/gdl_int.h"

extern unsigned __int64 AuxLevels;
extern struct level_data *level_data;
extern float Time;
extern float SPF;
extern float EnemyShrink;
extern unsigned int vb_elapsed;
extern float unitmat[4][4];
extern int BossIsDead;

/* critter.c's other globals (unnamed in the PDB). */
extern short lbl_00BEAB40;           /* frame counter (ProcessCritterList) */
extern float lbl_00BEAD34;           /* when the boss may activate */
extern int lbl_00BD4B20;             /* the boss fight's stage */
extern int lbl_00BD4C40;             /* a boss camera is running */
extern int lbl_00134218;             /* trigger camera state */
extern int lbl_00BD4D40;             /* show the critter debug text */
extern int lbl_00BAE834;             /* the flash-white texture */

/* The strings in .data. */
extern char lbl_0011C1D0[];          /* "Critter has seq < 0 (shouldn't happen)" */
extern char lbl_0011C21C[];          /* "CRIT %s:%s HT:%d D:%d FR:%d TGT:%d DST:%d ANG:%d    " */
extern char lbl_0011C254[];          /* "-1" */
extern char lbl_0011C258[];          /* "CHLD %d %s:%s HT:%d D:d FR:%d TGT:%d DST:%d ANG:%d    " */

extern void FatalErrorC(const char *str, unsigned int color);
extern int AnimDone(struct animinfo *info);
extern int AnimateATree(struct atree *atree, int nextseq, int interrupt);
extern int AnimateATreeFrame(struct atree *atree, int seq, int frame, int update);
extern void AtreeDelete(struct atree *atree);
extern void HealthMeterUpdate(int idx, float health);
extern void MBTreeSetScale(struct mbnode *node, float x, float y, float z);
extern void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
extern void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
extern void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
extern void MBTreeSetAltTex(struct mbnode *node, int texchangeidx, int texaltidx, int subtree);
extern void MBTreeSetAmbientAdd(struct mbnode *node, int ambientadd, int subtree);
extern int ProcessSkinFX(struct skinfx *fx, struct mbnode *mb, void *n);
extern float NormalVector(float *v);
extern void DoTexMods(struct atreelist *list);
extern void LockCamera(int time, int zoom);
extern void BossDying(void);
extern void BossActivate(struct crit_inst *critter, int aud);
extern void CopyMat3(float (*src)[4], float (*dst)[4]);
extern void YawMat3(float angle, float (*uv)[4]);
extern void GetPlayerColPos(int player, float *pos);
extern double atan2(double y, double x);
extern int CritterDelInst(struct crit_inst *critter);
extern int CritterFindMoveType(struct crit_inst *critter, int movetype, int force);
extern void CritterProcessSafeRocks(void);

/* critter.c statics in other units (critter.5.c, statics.txt exports them). */
extern void CritterLookForReady(struct crit_inst *critter);

#define CRIT_MOVE(c, idx) (&(c)->type->moves[idx])

/* The AI statics (CritterAnimInterrupt to CritterTranslate). */
#include "critter_ai_whole.c"

/* CritterLookForCriticalMove and CritterChildCriticalMove are critter.5.c's;
 * these copies are here so cl gives them their register argument (critter
 * in esi) at the calls below, and cc.py drops them. Other compilers link
 * to critter.5.c's. */
#ifdef _MSC_VER
extern int lbl_00BED088;             /* the boss type */
extern int lbl_00134A80;
extern float crit_player_roar_damage_mul[];

#pragma auto_inline(off)

GDL_STATIC void CritterLookForCriticalMove(struct crit_inst *critter)
{
    short cur = critter->move;
    struct crit_type *type = critter->type;
    struct crit_move *move = &type->moves[cur];
    int etype = type->desc->etype;
    short idx;
    struct crit_inst *child;

    if (cur < 0 || critter->state == 0 || critter->state == 2)
        idx = CritterFindMoveType(critter, 0, 1);
    else if (move->type == 0)
        idx = CritterFindMoveType(critter, 0x10, 0);
    else if (critter->state == 1)
        idx = CritterFindMoveType(critter, 0x11, 1);
    else {
        idx = move->nextidx;
        if (idx < 0) {
            if (lbl_00BD4B20 == 1 || lbl_00BD4B20 == 2)
                idx = CritterFindMoveType(critter, 0x20, 1);
            else if (lbl_00BD4B20 == 3 && move->type != 0x22)
                idx = CritterFindMoveType(critter, 0x22, 1);
            else if (lbl_00BD4B20 >= 3 && lbl_00BD4B20 <= 5 && lbl_00BED088 == 0x23)
                idx = CritterFindMoveType(critter, 0x20, 0);
            else if (move->type == 0x10 && etype == 4)
                idx = CritterFindMoveType(critter, 0x20, 0);
            else
                goto check;
        }
    }
    critter->dmove = idx;
check:
    if (critter->dmove < 0) {
        if (critter->dmgtype & 0x120) {
            if (critter->dmgtype & 0x100)
                critter->dmove = CritterFindMoveType(critter, 0x42, 0);
            if (critter->dmove >= 0)
                goto done;
            critter->dmove = CritterFindMoveType(critter, 0x41, 0);
        }
        if (critter->dmove >= 0)
            goto done;
        if ((int)(crit_player_roar_damage_mul[lbl_00BEACB8] * 50.0)
                <= critter->dmgtaken)
            critter->dmove = CritterFindMoveType(critter, 0x22, 0);
        if (critter->dmove >= 0)
            goto done;
        if (critter->dmgtype & 0x10)
            critter->dmove = CritterFindMoveType(critter, 0x40, 0);
    }
done:
    idx = critter->dmove;
    if (idx <= 1 && idx >= 0)
        lbl_00134A80++;
    if (idx >= 0 && critter->pattern >= 0) {
        critter->pattern = -1;
        critter->patidx = -1;
        for (child = critter->child; child; child = child->child) {
            child->pattern = -1;
            child->patidx = -1;
        }
    }
    critter->dmgtype &= ~0x130;
}

GDL_STATIC void CritterChildCriticalMove(struct crit_inst *critter)
{
    struct crit_type *type = critter->type;
    struct crit_move *move = &type->moves[critter->move];
    short idx;

    if (critter->state == 1)
        idx = CritterFindMoveType(critter, 0x11, 1);
    else if (lbl_00BD4B20 >= 3 && lbl_00BD4B20 <= 5 && lbl_00BED088 == 0x23)
        idx = CritterFindMoveType(critter, 0x20, 0);
    else {
        idx = move->nextidx;
        if (idx < 0)
            goto check;
    }
    critter->dmove = idx;
check:
    if (critter->dmove < 0) {
        if (critter->dmgtype & 0x120) {
            if (critter->dmgtype & 0x100)
                critter->dmove = CritterFindMoveType(critter, 0x42, 0);
            if (critter->dmove >= 0)
                goto done;
            critter->dmove = CritterFindMoveType(critter, 0x41, 0);
        }
        if (critter->dmove >= 0)
            goto done;
        if ((int)(crit_player_roar_damage_mul[lbl_00BEACB8] * 50.0)
                <= critter->dmgtaken)
            critter->dmove = CritterFindMoveType(critter, 0x22, 0);
        if (critter->dmove >= 0)
            goto done;
        if (critter->dmgtype & 0x10)
            critter->dmove = CritterFindMoveType(critter, 0x40, 0);
        if (critter->dmove < 0)
            return;
    }
done:
    critter->dpattern = -2;
}

#pragma auto_inline()
#else
extern void CritterLookForCriticalMove(struct crit_inst *critter);
extern void CritterChildCriticalMove(struct crit_inst *critter);
#endif

/* The attention and collision points from the world matrix. */
#define CRIT_SETPOS(c)                                                                  \
    do {                                                                                \
        (c)->objgrp.attn_pos[0] = (c)->objgrp.worldmat[3][0];                           \
        (c)->objgrp.attn_pos[1] = (c)->type->y_attn + (c)->objgrp.worldmat[3][1];       \
        (c)->objgrp.attn_pos[2] = (c)->objgrp.worldmat[3][2];                           \
        WorldVector((c)->type->coll, (c)->objgrp.coll_pos, (c)->objgrp.worldmat);       \
        (c)->objgrp.coll_pos[0] = (c)->objgrp.worldmat[3][0] + (c)->objgrp.coll_pos[0]; \
        (c)->objgrp.coll_pos[1] = (c)->objgrp.coll_pos[1] + (c)->objgrp.worldmat[3][1]; \
        (c)->objgrp.coll_pos[2] = (c)->objgrp.coll_pos[2] + (c)->objgrp.worldmat[3][2]; \
    } while (0)

/* The difficulty from the health left. */
#define CRIT_SETDIFFICULTY(c)                                                           \
    do {                                                                                \
        double d_ = (float)(1.0 - (c)->health / (level_data->ene_health                 \
                                                * (c)->type->health + 1.0)) * 4.5f + 0.5f; \
        (c)->invdifficulty = 1.0 / d_;                                                  \
        (c)->difficulty = d_;                                                           \
    } while (0)

GDL_STATIC void CritterUpdateColnodes(struct crit_inst *critter)
{
    struct crit_colnode_inst *cn;
    int i;

    for (i = 0; i < critter->type->ncolnodes; i++) {
        cn = &critter->colnodes[i];
        if (cn->mbnode)
            GetWorldMat(cn->mbnode, cn->worldmat, cn->colnode->offset);
        else
            CopyMat4(critter->objgrp.worldmat, cn->worldmat);
    }
}

GDL_STATIC void CritterUpdateSkinfx(struct crit_inst *critter)
{
    struct crit_colnode_inst *cn;
    unsigned int oldflags = 0;
    int amb;
    int i;

    ProcessSkinFX(&critter->skinfx, critter->root, critter->noskinfxnode);
    if (critter->noskinfxnode) {
        oldflags = critter->noskinfxnode->flags;
        critter->noskinfxnode->flags = oldflags | 0x10;
    }
    for (i = 0; i < critter->type->ncolnodes; i++) {
        cn = &critter->colnodes[i];
        if (cn->flashwhite > 0) {
            MBTreeSetAltTex(cn->flashnode, -4, lbl_00BAE834, 1);
            MBTreeSetAmbientAdd(cn->flashnode, 0xFF, 1);
            cn->flashwhite--;
        } else if (cn->flashwhite == 0) {
            MBTreeSetAltTex(cn->flashnode, -1, 0, 1);
            MBTreeSetAmbientAdd(cn->flashnode, 0, 1);
            cn->flashwhite = -1;
        }
    }
    if (critter->flashwhite > 0) {
        MBTreeSetAltTex(critter->root, -4, lbl_00BAE834, 1);
        MBTreeSetAmbientAdd(critter->root, 0xFF, 1);
        critter->flashwhite--;
    } else if (critter->flashwhite == 0) {
        MBTreeSetAltTex(critter->root, -1, 0, 1);
        MBTreeSetAmbientAdd(critter->root, 0, 1);
        critter->flashwhite = -1;
    }
    if (critter->freezetime > 0) {
        critter->freezetime -= (short)vb_elapsed;
        if (critter->freezetime <= 0) {
            MBTreeSetAltTex(critter->root, -1, 0, 1);
            critter->freezetime = 0;
        } else if (critter->freezetime < 0xB4 && (critter->freezetime & 8)) {
            MBTreeSetAltTex(critter->root, -1, 0, 1);
        } else {
            MBTreeSetAltTex(critter->root, -4, critter->freezetex, 1);
        }
    }
    if (critter->addambient > 0) {
        amb = critter->addambient;
        critter->addambient -= 16;
        if (critter->addambient < 0) {
            critter->addambient = 0;
            amb = 0;
        }
        MBTreeSetAmbientAdd(critter->root, amb, 1);
    }
    if (critter->noskinfxnode)
        critter->noskinfxnode->flags = oldflags;
}

/* Static in the original, which takes the critter on the stack; global
 * here, as cl gives the static a register argument. */
void CritterAnimate(struct crit_inst *critter)
{
    int dmoveidx;
    struct crit_move *dmoveptr;
    struct crit_move *moveptr;
    struct crit_animinst *ai;
    int moveidx = critter->move;
    int interrupt;
    int seq;
    int done;

    moveptr = 0;
    dmoveptr = 0;
    if (critter->dpattern >= 0 && critter->patidx >= 0 && critter->patidx < 8
        && (dmoveidx = critter->type->patterns[critter->dpattern].moveidx[critter->patidx + 1])
               >= 0)
        ;
    else
        dmoveidx = critter->dmove;
    if (moveidx >= 0)
        moveptr = CRIT_MOVE(critter, moveidx);
    if (dmoveidx >= 0 && (dmoveptr = CRIT_MOVE(critter, dmoveidx)) != 0) {
        if (!(AuxLevels & 0x80) && dmoveptr != moveptr && dmoveptr->priority >= 0xF00
            && (!moveptr || moveptr->interrupt)) {
            seq = dmoveptr->seqidx;
            interrupt = 3;
        } else if (Time < critter->holdtime) {
            seq = moveptr ? moveptr->seqidx : -1;
            dmoveidx = moveidx;
            interrupt = 0;
        } else {
            seq = dmoveptr->seqidx;
            if (AuxLevels & 0x80) {
                if (!moveptr)
                    interrupt = 3;
                else if (moveptr != dmoveptr && moveptr->type == 1)
                    interrupt = 3;
                else
                    interrupt = 1;
            } else if (!moveptr) {
                interrupt = 3;
            } else {
                interrupt = CritterAnimInterrupt(moveptr, dmoveptr);
            }
        }
    } else {
        seq = moveptr->seqidx;
        interrupt = 0;
    }
    if (seq < 0)
        FatalErrorC(lbl_0011C1D0, 0x800000);
    if (moveptr != dmoveptr && !interrupt && Time > critter->holdtime
        && AnimDone(&critter->atree.animinfo))
        interrupt = 1;
    if (critter->freezetime > 0) {
        critter->atree.animinfo.starttime += SPF;
        done = 0;
    } else {
        done = AnimateATree(&critter->atree, seq, interrupt);
    }
    if (moveptr && moveptr == dmoveptr && moveptr->type == 0)
        done = 0;
    for (ai = critter->addaniminst; ai; ai = ai->next) {
        if (seq >= ai->atree.animinfo.numseqs)
            seq = 0;
        AnimateATree(&ai->atree, seq, interrupt);
    }
    critter->didtrans = done & 3;
    if (critter->didtrans)
        CritterMoveDone(critter, dmoveidx);
    else if (dmoveidx < 0 && AnimDone(&critter->atree.animinfo))
        critter->move = -1;
}

/* The next move of a scripted critter (AuxLevels 0x80). */
GDL_STATIC void CritterGetNextMove(struct crit_inst *critter)
{
    short cur = critter->move;
    struct crit_move *moves = critter->type->moves;
    int nmoves = critter->type->nmoves;
    struct crit_move *move = &moves[cur];
    struct crit_inst *child;
    int done;
    short idx;

    if (cur < 0) {
        critter->dmove = 0;
        return;
    }
    if (move->nextidx >= 0) {
        critter->dmove = move->nextidx;
        return;
    }
    if (move->type == 1) {
        done = 1;
        for (child = critter->child; child; child = child->child) {
            idx = child->move;
            if (idx >= 0 || child->dmove >= 0) {
                child->dmove = idx + 1;
                if ((short)(idx + 1) >= child->type->nmoves) {
                    child->dmove = -1;
                    if (idx >= 0)
                        done = 0;
                } else {
                    done = 0;
                }
            }
        }
        if (!done) {
            critter->dmove = critter->move;
            return;
        }
    }
    cur = critter->move;
    critter->dmove = cur + 1;
    for (;;) {
        idx = critter->dmove;
        move = &moves[idx];
        if (idx >= nmoves)
            critter->dmove = 0;
        else if (move->type == 0xF0)
            critter->dmove++;
        else if (move->nextidx == cur)
            critter->dmove++;
        else
            break;
    }
    for (child = critter->child; child; child = child->child)
        child->dmove = -1;
    cur = critter->move;
    if (cur >= 0 && moves[cur].type == 0x11) {
        MBTreeClearFlags(critter->root, 1, 0);
        MBTreeClearFlags(critter->root->child, 2, 2);
    }
}

GDL_STATIC void CritterRotate(struct crit_inst *critter, struct crit_move *move)
{
    float turn = move->turn;
    float max = critter->type->maxyaw;
    float a, d;
    float pos[4];
    struct LOOKOUT *tgt;
    short p;

    if (move->flags & 0x20) {
        d = critter->inityaw - critter->curyaw;
    } else if (critter->grabpidx >= 0) {
        d = 0.0f;
    } else if ((p = critter->tgtpidx) >= 0 && turn > 0.0) {
        GetPlayerColPos(p, pos);
        pos[0] -= critter->objgrp.worldmat[3][0];
        pos[1] -= critter->objgrp.worldmat[3][1];
        pos[2] -= critter->objgrp.worldmat[3][2];
        if (critter->type->flags & 0x400) {
            d = (float)atan2(pos[0], pos[2]) - critter->curyaw;
        } else {
            a = (float)atan2(pos[0], pos[2]) - critter->inityaw;
            if (a > 3.141592654)
                a -= 6.283185308;
            else if (a <= -3.141592654)
                a += 6.283185308;
            if (-max > a)
                a = -max;
            else if (a > max)
                a = max;
            d = a + critter->inityaw - critter->curyaw;
        }
    } else if ((tgt = critter->waypoint) != 0 && critter->ntargets == 0) {
        pos[0] = tgt->objgrp.worldmat[3][0] - critter->objgrp.worldmat[3][0];
        pos[1] = tgt->objgrp.worldmat[3][1] - critter->objgrp.worldmat[3][1];
        pos[2] = tgt->objgrp.worldmat[3][2] - critter->objgrp.worldmat[3][2];
        d = (float)atan2(pos[0], pos[2]) - critter->curyaw;
    } else {
        d = 0.0f;
    }
    if (d == 0.0)
        return;
    if (d > 3.141592654)
        d -= 6.283185308;
    else if (d <= -3.141592654)
        d += 6.283185308;
    max = SPF * turn;
    if (critter->blindtime > 0)
        max *= 0.1;
    turn = -max;
    if (d < turn)
        d = turn;
    else if (d > max)
        d = max;
    critter->curyaw = d + critter->curyaw;
    CopyMat3(unitmat, critter->objgrp.worldmat);
    YawMat3(critter->curyaw, critter->objgrp.worldmat);
}

GDL_STATIC void CritterUpdateHealthMeter(struct crit_inst *critter)
{
    float scale;

    if (critter->meteridx >= 0)
        HealthMeterUpdate(critter->meteridx, critter->health);
    if (critter->geometer_bar) {
        scale = critter->health / (critter->type->health * level_data->ene_health);
        if (critter->health <= 0.0) {
            AtreeDelete(&critter->geometer);
            critter->geometer_bar = 0;
            return;
        }
        MBTreeSetScale(critter->geometer_bar, scale, 1.0f, 1.0f);
    }
}

GDL_STATIC void CritterUpdateCounters(struct crit_inst *critter)
{
    int type = CRIT_MOVE(critter, critter->move)->type;
    int i;
    float t;

    if ((critter->dmgtime > 0.0 && Time - critter->dmgtime > 3.0) || type == 0x22
        || (type >= 0x40 && type < 0x7F)) {
        critter->dmgtaken = 0;
        critter->dmgtype = 0;
        critter->dmgtime = 0;
    }
    for (i = 0; i < 4; i++) {
        t = critter->playerDamage[i].f[1];
        if (t > 0.0 && Time - t > 15.0) {
            critter->playerDamage[i].f[0] = 0;
            critter->playerDamage[i].f[1] = 0;
        }
        t = critter->playerDamage[i].f[3];
        if (t > 0.0 && Time - t > 15.0) {
            critter->playerDamage[i].f[2] = 0;
            critter->playerDamage[i].f[3] = 0;
        }
    }
}

GDL_STATIC void CritterDoKnockback(struct crit_inst *critter)
{
    float mag = 0.0f;
    int etype = critter->type->desc->etype;

    if (etype == 4)
        return;
    if (critter->health <= 0.0)
        mag = 20.0f;
    else if (critter->dmgtype & 0x10140)
        mag = 10.0f;
    else if (critter->dmgtype & 0x20)
        mag = 7.5f;
    else if (critter->dmgtype & 0x10)
        mag = 5.0f;
    if (etype == 3)
        mag -= 5.0;
    if (mag > 0.0) {
        critter->kbvel[0] += mag * critter->dmgdir[0];
        critter->kbvel[1] += mag * critter->dmgdir[1];
        critter->kbvel[2] += mag * critter->dmgdir[2];
        if ((double)critter->kbvel[0] * critter->kbvel[0]
            + ((double)critter->kbvel[1] * critter->kbvel[1]
               + (double)critter->kbvel[2] * critter->kbvel[2]) > 1600.0) {
            NormalVector(critter->kbvel);
            critter->kbvel[0] *= 40.0;
            critter->kbvel[1] *= 40.0;
            critter->kbvel[2] *= 40.0;
        }
        critter->dmgdir[0] = 0;
        critter->dmgdir[1] = 0;
        critter->dmgdir[2] = 0;
    }
}

GDL_STATIC void CritterUpdateChild(struct crit_inst *critter, struct crit_inst *child)
{
    CopyMat4(critter->objgrp.worldmat, child->objgrp.worldmat);
    child->objgrp.attn_pos[0] = critter->objgrp.attn_pos[0];
    child->objgrp.attn_pos[1] = critter->objgrp.attn_pos[1];
    child->objgrp.attn_pos[2] = critter->objgrp.attn_pos[2];
    child->objgrp.coll_pos[0] = critter->objgrp.coll_pos[0];
    child->objgrp.coll_pos[1] = critter->objgrp.coll_pos[1];
    child->objgrp.coll_pos[2] = critter->objgrp.coll_pos[2];
    if (child->movenode) {
        GetWorldMat(child->movenode, child->nodemat, 0);
        child->objgrp.worldmat[3][0] = child->nodemat[3][0];
        child->objgrp.worldmat[3][1] = child->nodemat[3][1];
        child->objgrp.worldmat[3][2] = child->nodemat[3][2];
    } else {
        CopyMat4(critter->objgrp.worldmat, child->nodemat);
    }
}

GDL_STATIC void CritterKill(struct crit_inst *critter)
{
    struct crit_inst *child;

    if (critter->state == 1)
        return;
    critter->state = 1;
    CritterAwardExp(-1, critter->type->base_exp * 0.2);
    if (!critter->parent)
        for (child = critter->child; child; child = child->child)
            child->health = 1.0f;
    if (critter->type->desc->etype == 4 && !critter->parent)
        BossDying();
}

GDL_STATIC int CritterBossAI(struct crit_inst *critter)
{
    struct crit_inst *child;
    struct crit_move *move;
    struct crit_move *cmove;
    struct worldobj *wobj;
    float maxdist;
    float dhold;
    float tgtdist;
    float ang;
    char mvstr[4];
    int childmove;
    int frame;
    int done;
    int flags;
    int i;
    int y;
    int r;

    CritterGetTargetPlayers(critter);
    CRIT_SETDIFFICULTY(critter);
    for (child = critter->child; child; child = child->child) {
        CritterGetTargetPlayers(child);
        CRIT_SETDIFFICULTY(child);
    }
    CritterResolveMultipleTargets(critter);
    CritterProcessSafeRocks();
    if (critter->state == 0) {
        if (lbl_00BEAD34 == 0.0) {
            if (!(critter->type->flags & 0x80))
                lbl_00BEAD34 = Time + 2.0;
        } else if (Time >= lbl_00BEAD34) {
            maxdist = critter->type->activedist;
            if (maxdist <= 0.0 || MaxPlayerDist(critter) < maxdist)
                CritterActivate(critter);
        }
    }
    if (critter->grabpidx >= 0)
        LockCamera(0x1E, 2);
    move = CRIT_MOVE(critter, critter->move >= 0 ? critter->move : 0);
    if (AuxLevels & 0x80) {
        CritterGetNextMove(critter);
    } else {
        critter->dmove = -1;
        critter->dpattern = -1;
        critter->dtgtpidx = -1;
        CritterLookForCriticalMove(critter);
        if (critter->dmove < 0) {
            CritterLookForBlock(critter);
            if (critter->dmove < 0) {
                CritterLookForAttack(critter);
                childmove = 0;
                for (child = critter->child; child; child = child->child) {
                    child->dmove = -1;
                    child->dpattern = -1;
                    child->dtgtpidx = -1;
                    if (critter->pattern >= 0) {
                        if (critter->pattern < child->type->npatterns) {
                            child->pattern = critter->pattern;
                            child->patidx = critter->patidx;
                            child->dmove = child->type->patterns[child->pattern]
                                               .moveidx[child->patidx];
                        }
                    } else if (critter->dmove < 0) {
                        CritterChildCriticalMove(child);
                        if (child->dmove < 0)
                            CritterLookForAttack(child);
                        if (child->dmove < 0) {
                            if (!(child->difficulty < 0.8)
                                || (r = CritterFindMoveType(child, 0x21, 0)) < 0)
                                r = CritterFindMoveType(child, 0x20, 1);
                            child->dmove = r;
                        } else if (child->pattern >= 0
                                   || CRIT_MOVE(child, child->dmove)->type >= 0x7F) {
                            childmove++;
                        }
                    }
                }
                if (childmove)
                    critter->dmove = CritterFindMoveType(critter, 1, 1);
                if (critter->dmove < 0) {
                    if (move->type < 0x7F)
                        CritterLookForTranslate(critter);
                    if (critter->dmove < 0) {
                        if (!(critter->difficulty < 0.8)
                            || (r = CritterFindMoveType(critter, 0x21, 0)) < 0)
                            r = CritterFindMoveType(critter, 0x20, 1);
                        critter->dmove = r;
                    }
                }
            }
        }
    }
    CritterAnimate(critter);
    if (critter->move < 0)
        critter->move = 0;
    move = CRIT_MOVE(critter, critter->move);
    for (child = critter->child; child; child = child->child) {
        if (child->state == 1) {
            child->dmove = CritterFindMoveType(child, 0x11, 1);
            CritterAnimate(child);
        } else if ((move->type == 1 || critter->pattern >= 0)
                   && (lbl_00BD4B20 < 2 || lbl_00BD4B20 > 3)
                   && (child->move >= 0 || child->dmove >= 0)) {
            CritterAnimate(child);
        } else {
            AnimateATreeFrame(&child->atree, critter->atree.animinfo.animseq,
                              (int)(critter->atree.animinfo.frame + 0.5), 1);
            child->didtrans = critter->didtrans;
            child->move = -1;
            child->pattern = -1;
            child->patidx = -1;
            if (move->type == 1)
                child->dmove = 0;
        }
    }
    frame = (int)critter->atree.animinfo.frame;
    dhold = move->holdtime;
    done = AnimDone(&critter->atree.animinfo);
    if (dhold > 0.0) {
        if (move->type != 0x11) {
            if (!done || critter->holdtime == 0.0)
                critter->holdtime = Time + dhold;
        } else if (!done) {
            critter->holdtime = Time + dhold;
        } else if (Time >= critter->holdtime) {
            if (!(AuxLevels & 0x80)) {
                CritterDelInst(critter);
                return 0;
            }
        } else if (!(AuxLevels & 0x80)) {
            dhold = critter->holdtime - Time;
            BossIsDead = 1;
            if (dhold < 0.5)
                MBTreeSetAlpha(critter->root, 0xFF - (int)(dhold * 510.0), 1);
        }
    } else {
        critter->holdtime = 0;
    }
    switch (move->type) {
    case 0x10:
        if (move->nextidx < 0 && done && lbl_00BD4B20 == 1)
            lbl_00BD4B20 = 2;
        break;
    case 0x22:
        if (done && lbl_00BD4B20 == 3)
            lbl_00BD4B20 = 4;
        break;
    }
    if (lbl_00BD4B20 >= 2 && lbl_00BD4B20 <= 3)
        critter->addambient = 0xFF;
    CritterDoTransition(critter, move);
    CritterDoActions(critter, move, frame);
    CritterTranslate(critter, move);
    CritterRotate(critter, move);
    CritterLookAtPlayer(critter, move);
    for (child = critter->child; child; child = child->child) {
        cmove = 0;
        if (child->move >= 0) {
            cmove = CRIT_MOVE(child, child->move);
            frame = (int)child->atree.animinfo.frame;
            CritterDoTransition(child, cmove);
            CritterDoActions(child, cmove, frame);
            CritterTranslate(child, cmove);
            CritterRotate(child, cmove);
        }
        CritterLookAtPlayer(child, cmove);
    }
    if (FloorCollide(critter->objgrp.worldmat[3], 0, 5.0f, 4.0f, -1000.0f, 0, 2)) {
        critter->objgrp.worldmat[3][1] = floor_col.mat[3][1] + critter->type->y_offset;
        if (critter->state == 0 && lbl_00BEAD34 == 0.0 && (critter->type->flags & 0x80)) {
            flags = 0;
            wobj = floor_col.wobj;
            if (wobj) {
                flags = wobj->triggerstate;
                if (wobj->parent)
                    flags |= wobj->parent->triggerstate;
            }
            if (flags & 0x10) {
                lbl_00BEAD34 = Time + 2.0;
                BossActivate(critter, 0);
            }
        }
        if (critter->shadow) {
            CopyMat3(floor_col.mat, critter->shadow->mat);
            critter->shadow->mat[3][0] = critter->objgrp.worldmat[3][0];
            critter->shadow->mat[3][1] = critter->objgrp.worldmat[3][1];
            critter->shadow->mat[3][2] = critter->objgrp.worldmat[3][2];
            critter->shadow->mat[3][1] = floor_col.mat[3][1] + 0.1;
        }
    }
    if ((AuxLevels & 0x10) && lbl_00BD4D40) {
        CritGetTgtPrintInfo(critter, &ang, &tgtdist, mvstr);
        DrawText(8, 0xD6, 0, 0xFFFFFF, lbl_0011C21C, mvstr,
                 CRIT_MOVE(critter, critter->move)->name, (int)critter->health,
                 (int)(critter->difficulty * 10.0f), (int)(critter->atree.animinfo.frame + 0.5),
                 critter->tgtpidx, (int)(tgtdist + 0.5), (int)(ang + 0.5));
        y = 0xE0;
        i = 0;
        for (child = critter->child; child; child = child->child) {
            CritGetTgtPrintInfo(child, &ang, &tgtdist, mvstr);
            frame = child->move >= 0 ? (int)child->atree.animinfo.frame : -1;
            DrawText(8, y, 0, 0xFFFFFF, lbl_0011C258, i, mvstr,
                     child->move >= 0 ? CRIT_MOVE(child, child->move)->name : lbl_0011C254,
                     (int)child->health, (int)(child->difficulty * 10.0f), frame,
                     child->tgtpidx, (int)(tgtdist + 0.5), (int)(ang + 0.5));
            y += 10;
            i++;
        }
    }
    return 1;
}

GDL_STATIC int CritterGolemAI(struct crit_inst *critter)
{
    struct crit_move *move;
    struct crit_move *dmove;
    int frame;
    int a, b;

    CritterGetSingleTargetPlayer(critter);
    CRIT_SETDIFFICULTY(critter);
    if (critter->state == 0)
        CritterActivate(critter);
    move = CRIT_MOVE(critter, critter->move >= 0 ? critter->move : 0);
    critter->dmove = -1;
    critter->dpattern = -1;
    critter->dtgtpidx = -1;
    CritterLookForCriticalMove(critter);
    if (lbl_00134218 || !lbl_00BD4C40) {
        if (!lbl_00134218 && critter->dmove < 0) {
            CritterLookForBlock(critter);
            if (critter->dmove < 0) {
                CritterLookForAttack(critter);
                if (critter->dmove < 0)
                    CritterLookForTranslate(critter);
            }
        }
        if (critter->dmove < 0)
            CritterLookForReady(critter);
    }
    if (critter->dmove < 0)
        critter->dmove = critter->move;
    dmove = CRIT_MOVE(critter, critter->dmove);
    if (!lbl_00BD4C40 || critter->move < 0 || move->type == 0x11 || dmove->type == 0x11
        || move->type == 0x10 || dmove->type == 0x10)
        CritterAnimate(critter);
    if (critter->move < 0)
        critter->move = 0;
    move = CRIT_MOVE(critter, critter->move);
    frame = (int)critter->atree.animinfo.frame;
    if (move->type == 0x11) {
        if (AnimDone(&critter->atree.animinfo)) {
            CritterDropItem(critter);
            CritterDelInst(critter);
            return 0;
        }
        if (move->actionframe > 0) {
            a = frame - move->actionframe;
            b = critter->atree.animinfo.numframes - move->actionframe;
            if (a > 0 && b > 0)
                MBTreeSetAlpha(critter->root, 0xFF - a * 0xFF / b, 1);
        }
    }
    if (move->type == 0x11 || !lbl_00BD4C40) {
        CritterDoTransition(critter, move);
        CritterDoActions(critter, move, frame);
        if (!CritterTranslate(critter, move))
            CritterRotate(critter, move);
        CritterLookAtPlayer(critter, move);
    }
    if (EnemyShrink != 1.0) {
        if (critter->objgrp.node)
            MBTreeSetScale(critter->objgrp.node, EnemyShrink, EnemyShrink, EnemyShrink);
        if (critter->shadow)
            MBTreeSetScale(critter->shadow, EnemyShrink, EnemyShrink, EnemyShrink);
    } else {
        if (critter->objgrp.node)
            MBTreeClearFlags(critter->objgrp.node, 8, 0);
        if (critter->shadow)
            MBTreeClearFlags(critter->shadow, 8, 0);
    }
    return 1;
}

int ProcessCritter(struct crit_inst *critter)
{
    struct crit_inst *child;
    int n;

    if (critter->parent)
        return 0;
    n = 0;
    for (child = critter->child; child; child = child->child)
        if (child->health > 0.0f)
            n++;
    critter->activekids = n;
    GetWorldMat(critter->objgrp.node, critter->objgrp.worldmat, 0);
    CRIT_SETPOS(critter);
    CritterUpdateColnodes(critter);
    CritterDoKnockback(critter);
    CritterUpdateCounters(critter);
    CritterUpdateHealthMeter(critter);
    for (child = critter->child; child; child = child->child) {
        CritterUpdateChild(critter, child);
        CritterUpdateColnodes(child);
        CritterUpdateCounters(child);
        CritterUpdateHealthMeter(child);
    }
    if (critter->state == 3) {
        n = 1;
        for (child = critter->child; child; child = child->child) {
            if (n > 0 && child->health <= 0.0f)
                n++;
            else
                n = 0;
        }
        if (n > 1)
            critter->health = -1.0f;
        if (critter->health <= 0.0f)
            CritterKill(critter);
    }
    switch (critter->type->desc->etype) {
    case 3:
    case 7:
    case 8:
        if (!CritterGolemAI(critter))
            return 0;
        break;
    case 4:
        if (!CritterBossAI(critter))
            return 0;
        break;
    case 0:
    case 1:
    case 2:
    case 5:
    case 6:
        CritterAnimate(critter);
        if (FloorCollide(critter->objgrp.worldmat[3], 0, 5.0f, 4.0f, -1000.0f, 0, 2))
        {
            critter->objgrp.worldmat[3][1] = floor_col.mat[3][1] + critter->type->y_offset;
            if (critter->shadow) {
                CopyMat3(floor_col.mat, critter->shadow->mat);
                critter->shadow->mat[3][0] = critter->objgrp.worldmat[3][0];
                critter->shadow->mat[3][1] = critter->objgrp.worldmat[3][1];
                critter->shadow->mat[3][2] = critter->objgrp.worldmat[3][2];
                critter->shadow->mat[3][1] = floor_col.mat[3][1] + 0.1;
            }
        }
        break;
    }
    if (CRIT_MOVE(critter, critter->move)->flags & 8) {
        if (!(critter->root->flags & 0x40))
            MBTreeSetFlags(critter->root, 0x40, 1);
    } else if (critter->root->flags & 0x40) {
        MBTreeClearFlags(critter->root, 0x40, 1);
    }
    CritterUpdateSkinfx(critter);
    for (child = critter->child; child; child = child->child)
        CritterUpdateSkinfx(child);
    if (critter->type->desc->didcount != lbl_00BEAB40) {
        if (critter->type->desc->atreelist)
            DoTexMods(critter->type->desc->atreelist);
        critter->type->desc->didcount = lbl_00BEAB40;
    }
    CopyMat4(critter->objgrp.worldmat, critter->objgrp.node->mat);
    UnparentMatrix(critter->objgrp.node->mat, critter->objgrp.node->parent);
    CRIT_SETPOS(critter);
    return 1;
}

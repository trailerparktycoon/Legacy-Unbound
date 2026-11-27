/* code\game\pmotion.c (PMOTION.OBJ), 0x6EB50-0x72D90: _PlayerMotion, with
 * the pmotion.c statics it calls (PlayerFacePlayer to UpdatePlayerShadow,
 * 0x6B470-0x6E050). Non-matching unit (nonmatching.txt): functional C for the
 * port. The statics take register arguments in the original; here they are
 * ordinary functions with the PDB parameter lists. symbols_manual.txt names
 * them `_name`, so cc.py drops these copies on the Xbox (they lie outside the
 * unit's range) and the asm serves them there. */

/* ---- statics, 0x6B470-0x6D450 ---- */
/* code\game\pmotion.c (PMOTION.OBJ): the statics PlayerFacePlayer (0x6B470)
 * to PlayerGetTarget (0x6CF40), less _PlayerCheckFloor,
 * _PlayerCollideFloor, _PlayerCollideEnemies and _PlayerCollidePlayers.
 * Functional C for the port: a fragment for the whole-file pmotion unit,
 * ahead of PlayerMotion. Every one is a register-argument static in the
 * original; here each has the PDB's parameter list. */
#include <math.h>
#include "shared/player.h"
#include "shared/item.h"
#include "shared/enemy.h"
#include "shared/gamedefs.h"
#include "shared/playercontrol.h"
#include "game/gamemain.h"
#include "game/worldcol.h"
#include "game/critter.h"
#include "game/items.h"
#include "game/memcard.h"
/* pmotion.c's strings, in its .data (still asm). */
extern char lbl_00124DF8[];   /* "Ack!" */
extern char lbl_00124E00[];   /* "Bad Player Matrix" */
extern char lbl_00124E28[];   /* "CHIMKEY_PART" */
extern char lbl_00124E44[];   /* "PARTICLE1_A" */
extern char lbl_00124E50[];   /* "POJOBODY1_HE#1" */

#ifndef PMOTION_TYPE_PMOTION
#define PMOTION_TYPE_PMOTION
/* PDB enum TYPE_PMOTION (player.pmotion). */
typedef enum TYPE_PMOTION {
    PMOTION_START = 0x0,
    PMOTION_READY = 0x1,
    PMOTION_DEFEND = 0x2,
    PMOTION_DEFENDL = 0x3,
    PMOTION_DEFENDR = 0x4,
    PMOTION_DEFENDB = 0x5,
    PMOTION_DEFENDF = 0x6,
    PMOTION_SHOVE = 0x7,
    PMOTION_WALK = 0x8,
    PMOTION_STRAFE_WLKF = 0x9,
    PMOTION_STRAFE_WLKB = 0xA,
    PMOTION_STRAFE_WLKL = 0xB,
    PMOTION_STRAFE_WLKR = 0xC,
    PMOTION_RUN = 0xD,
    PMOTION_PICKUP = 0xE,
    PMOTION_ATTACK_QUICK = 0xF,
    PMOTION_ATTACK_SLOW = 0x10,
    PMOTION_STRAFE_ATKF = 0x11,
    PMOTION_STRAFE_ATKB = 0x12,
    PMOTION_STRAFE_ATKL = 0x13,
    PMOTION_STRAFE_ATKR = 0x14,
    PMOTION_ATTACK_POWER = 0x15,
    PMOTION_COMBO_ACTIVE = 0x16,
    PMOTION_COMBO_ACTIVE2 = 0x17,
    PMOTION_MAGIC = 0x18,
    PMOTION_MAGIC_THROW = 0x19,
    PMOTION_MAGIC_SHIELD = 0x1A,
    PMOTION_DEATHSUCK = 0x1B,
    PMOTION_VICTORY = 0x1C,
    PMOTION_FLY = 0x1D,
    PMOTION_FALL = 0x1E,
    PMOTION_STUN = 0x1F,
    PMOTION_STUN2 = 0x20,
    PMOTION_STUCK = 0x21,
    PMOTION_KNOCKBACK = 0x22,
    PMOTION_KNOCKDOWN = 0x23,
    PMOTION_KNOCKDOWN_FWD = 0x24,
    PMOTION_WHIRLWIND = 0x25,
    PMOTION_COMBO_PASSIVE = 0x26,
    PMOTION_COMBO_PASSIVE2 = 0x27,
    PMOTION_COMBO_PASSIVE3 = 0x28,
    PMOTION_GRABBED = 0x29
} TYPE_PMOTION;
#endif

/* pmotion.c file statics (PDB wall_colobj, wall_normal, wall_collp); they
 * have no name in symbols.txt, so they keep their addresses' labels, as in
 * pmotion.8.c. */
extern struct worldobj *lbl_00136A6C;
extern float lbl_00136A74[3];
extern float lbl_00136A88[3];
#define wall_colobj lbl_00136A6C
#define wall_normal lbl_00136A74
#define wall_collp lbl_00136A88

extern unsigned __int64 AuxLevels;
extern int someone_wants_to_exit;
extern int auto_exit_flag;
extern int lbl_00134218;                 /* bosscam.c: trigger camera state */
extern struct mbnode *PlayerRootNode;
extern struct crit_inst *BossCritInst;
#define CINSTP(i) (&CritterInsts[i])

float SlowNormalVector(float *v);
float NormalVector(float *v);
float NormalVector2D(float *v);
float fqdist(float x, float y);
void YawMat3(float angle, float (*uv)[4]);
void CopyMat3(float (*a)[4], float (*b)[4]);
void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
void FatalErrorC(const char *str, unsigned int color);
int OtherPlayerOnOtherMovingObject(int idx, struct worldobj *wobj0);
void StartItemGrid(float *pos, float rad);
int NextGridItem(void);
float ItemCollSub(struct item *item, float *startp, float *endp, float *colp,
                  float rad, float hht);
int PlayerItemCollision(struct player *pp, struct item *item);
int SumnerActive(void);
int player_collis_exit(struct player *p_ptr);
struct item *player_collis_trans(struct player *p_ptr);
void NewHelp(int num, int pnum, float *pos);
int PointVisible(float *pt, float rad);
void AudioTransport(float *pos);
float closest_enemy(float *pos, float *lookdir, float maxdp, float maxdist,
                    float *dir, int *enemyidx, int special);
float closest_generator(float *pos, float *lookdir, float maxdp, float maxdist,
                        float *dir, struct item **colitem);
float CritterGetTargetSub(struct crit_inst *critter, float *pos, float *facedir,
                          float maxdp, float maxdist, float *resdir);
struct crit_inst *CritterGetTarget(float *pos, float *facedir, float maxdp,
                                   float maxdist, float *resdir, float *resdist);

/* Original: p1 in esi, p2 in eax, ang on the stack. */
void PlayerFacePlayer(struct player *p1, struct player *p2, float ang)
{
    float dvec[3];
    float destyaw;

    dvec[0] = p2->objgrp.worldmat[3][0] - p1->objgrp.worldmat[3][0];
    dvec[1] = p2->objgrp.worldmat[3][1] - p1->objgrp.worldmat[3][1];
    dvec[2] = p2->objgrp.worldmat[3][2] - p1->objgrp.worldmat[3][2];
    SlowNormalVector(dvec);
    destyaw = atan2(dvec[0], dvec[2]) + ang;
    ang = destyaw > 3.141592654 ? destyaw - 6.283185308 :
          destyaw <= -3.141592654 ? destyaw + 6.283185308 : destyaw;
    destyaw = ang - atan2(p1->objgrp.worldmat[2][0], p1->objgrp.worldmat[2][2]);
    YawMat3(destyaw > 3.141592654 ? destyaw - 6.283185308 :
            destyaw <= -3.141592654 ? destyaw + 6.283185308 : destyaw,
            p1->objgrp.worldmat);
    p1->faceang = ang;
}

/* Original: pp in edi, maxdist and mindp on the stack. The player another
 * one can team up with for a combo: the nearest active one within maxdist,
 * on about the same level, in front of pp by at least mindp, and free to
 * join. Returns its index, or -1. */
int combo_player(struct player *pp, float maxdist, float mindp)
{
    float mindist = maxdist;
    float zuv[3];
    float dpos[3];
    float d;
    int closest = -1;
    int i;

    if (pp->partner || pp->dpartner || !pp->dummy || (pp->atts.special & 0x400) ||
        pp->state != 1)
        return -1;
    if (pp->power < 50.0)
        return -1;
    if (!pp->floor_wobj || (pp->floor_wobj->flags & 0x1000))
        return -1;
    zuv[0] = pp->objgrp.worldmat[2][0];
    zuv[1] = pp->objgrp.worldmat[2][1];
    zuv[2] = pp->objgrp.worldmat[2][2];
    NormalVector2D(zuv);
    for (i = 0; i < 4; i++) {
        if (i == pp->index || players[i].state != 1 || players[i].partner ||
            (players[i].anim_flag & 0x50))
            continue;
        if (players[i].action >= 0x54 && players[i].action < 0x5b)
            continue;
        if (players[i].action >= 0x6b)
            continue;
        if (players[i].atts.special & 0x400)
            continue;
        if (pp->quest_item && BossType >= 0)
            continue;
        if (!players[i].floor_wobj || (players[i].floor_wobj->flags & 0x1000))
            continue;
        dpos[0] = players[i].objgrp.worldmat[3][0] - pp->objgrp.worldmat[3][0];
        dpos[1] = players[i].objgrp.worldmat[3][1] - pp->objgrp.worldmat[3][1];
        dpos[2] = players[i].objgrp.worldmat[3][2] - pp->objgrp.worldmat[3][2];
        if (fabs(dpos[1]) > 3.0)
            continue;
        d = NormalVector2D(dpos);
        if (d > mindist)
            continue;
        if (dpos[2] * zuv[2] + dpos[0] * zuv[0] < mindp)
            continue;
        mindist = d;
        closest = i;
    }
    return closest;
}

/* Original: pp in eax, camyaw on the stack. Turns the pad's state into the
 * motion the player wants this frame. */
TYPE_PMOTION GetPlayerDMotion(struct player *pp, float camyaw)
{
    PLAYERCONTROL *pc = &PlayerControl[pp->index];
    TYPE_PMOTION m;
    float dang;
    float a;
    int idx;

    a = camyaw + pc->joyang - pp->faceang;
    dang = a > 3.141592654 ? a - 6.283185308 : a <= -3.141592654 ? a + 6.283185308 : a;

    if (pp->quest_item && BossType >= 0) {
        pc->edges &= ~0x900;
        pc->levels &= ~0x900;
    }
    if ((pp->atts.special & 0x400) && (pc->levels & 0x400))
        pc->levels = (pc->levels & ~0x400) | 0x200;
    if (((AuxLevels & 0x10) || Options.fly) && (pc->edges & 0x2000))
        pc->edges = (pc->edges & ~0x2000) | 0x800;

    if (pp->anim_flag & 0x40) {
        m = PMOTION_COMBO_PASSIVE2;
        goto done;
    }
    if (pp->anim_flag & 0x10) {
        m = PMOTION_COMBO_PASSIVE;
        goto done;
    }
    if (pp->anim_flag & 0x80) {
        m = PMOTION_COMBO_ACTIVE2;
        goto done;
    }
    if (((AuxLevels & 0x10) || Options.fly) && (pc->levels & 0x8000000)) {
        m = PMOTION_FLY;
        goto done;
    }

    if (pc->levels & 0x10000) {
        if (!(pp->start_magic & 0x80)) {
            m = PMOTION_MAGIC_THROW;
            goto done;
        }
    } else if (pc->levels & 0x8000) {
        if (!(pp->start_magic & 0x80)) {
            m = PMOTION_MAGIC_SHIELD;
            goto done;
        }
    } else if (pc->levels & 0x100) {
        if (!(pp->start_magic & 0x80)) {
            m = PMOTION_MAGIC;
            goto done;
        }
    } else if (pp->start_magic == 0x80) {
        pp->start_magic = 0;
    }

    if ((pc->levels & 0x20000) && pp->power >= 50.0) {
        idx = combo_player(pp, 5.0f, 0.707f);
        if (idx >= 0) {
            m = PMOTION_COMBO_ACTIVE;
            pp->dpartner = &players[idx];
            goto done;
        }
    }
    if ((pc->levels & 0x800) && (pc->edges & 0x200) && pp->power >= 0.0) {
        m = PMOTION_ATTACK_POWER;
        goto done;
    }
    if (pc->edges & 0x1000) {
        m = PMOTION_DEFEND;
        goto done;
    }

    if (pc->firemag > 0.0) {
        if (pc->joymag > 0.0) {
            /* attacking one way while moving another: a strafing attack */
            a = pc->fireang - pc->joyang;
            dang = a > 3.141592654 ? a - 6.283185308 : a <= -3.141592654 ? a + 6.283185308 : a;
            if (dang > 2.3561944905 || dang < -2.3561944905)
                m = PMOTION_STRAFE_ATKB;
            else if (dang > 0.7853981635)
                m = PMOTION_STRAFE_ATKR;
            else if (dang < -0.7853981635)
                m = PMOTION_STRAFE_ATKL;
            else
                m = PMOTION_STRAFE_ATKF;
        } else {
            m = (pc->levels & 0x400) ? PMOTION_ATTACK_SLOW : PMOTION_ATTACK_QUICK;
        }
        goto done;
    }
    if ((pc->levels & 0x4000) && pc->joymag > 0.0) {
        if (pc->levels & 0x600) {
            if (dang > 2.3561944905 || dang < -2.3561944905)
                m = PMOTION_STRAFE_ATKB;
            else if (dang > 0.7853981635)
                m = PMOTION_STRAFE_ATKR;
            else if (dang < -0.7853981635)
                m = PMOTION_STRAFE_ATKL;
            else
                m = PMOTION_STRAFE_ATKF;
        } else {
            if (dang > 2.3561944905 || dang < -2.3561944905)
                m = PMOTION_STRAFE_WLKB;
            else if (dang > 0.7853981635)
                m = PMOTION_STRAFE_WLKR;
            else if (dang < -0.7853981635)
                m = PMOTION_STRAFE_WLKL;
            else
                m = PMOTION_STRAFE_WLKF;
        }
        goto done;
    }

    if ((pc->edges & 0x2000) && pp->power >= 5.0)
        m = PMOTION_SHOVE;
    else if (pc->levels & 0x200)
        m = PMOTION_ATTACK_QUICK;
    else if (pc->levels & 0x400)
        m = PMOTION_ATTACK_SLOW;
    else if (pc->joymag > 0.75)
        m = PMOTION_RUN;
    else if (pc->joymag > 0.0)
        m = PMOTION_WALK;
    else
        m = PMOTION_READY;

done:
    switch (pp->action) {
    case 0x73:
        if (m == PMOTION_MAGIC) {
            if (pp->start_magic & 4)
                pp->start_magic |= 2;
        } else {
            pp->start_magic |= 4;
        }
        break;
    case 0x75:
        if (m != PMOTION_MAGIC_THROW && m != PMOTION_MAGIC)
            pp->start_magic |= 8;
        else if (!(pp->start_magic & 8))
            pp->magic_hold_frames += vb_elapsed;
        break;
    }

    if (pc->levels & 0x600) {
        pp->attack_btn_hit |= pp->attack_btn_held ^ pc->levels;
        pp->attack_btn_held |= pc->levels;
    } else if (pp->attack_btn_held) {
        pp->attack_btn_held = 0;
    }
    return m;
}

/* Original: ppos in edi, dpos in eax, pp and prad on the stack. Slides dpos
 * along any wall the move from ppos would hit. Returns 0 for no wall, 1 for
 * a wall, and for a wall flagged 0x38 2 (1 while the player's action is
 * 0x8F) without sliding. */
int PlayerCollideWalls(struct player *pp, float *ppos, float *dpos, float prad)
{
    float npos[3];
    struct worldobj *wobj;
    int ret = 0;

    npos[0] = ppos[0] + dpos[0];
    npos[1] = ppos[1] + dpos[1];
    npos[2] = ppos[2] + dpos[2];
    wall_colobj = PlayerWallCollide(ppos, npos, wall_collp, prad);
    if (wall_colobj) {
        ((int *)wall_normal)[0] = ((int *)wall_col.mat[1])[0];
        ((int *)wall_normal)[1] = ((int *)wall_col.mat[1])[1];
        ((int *)wall_normal)[2] = ((int *)wall_col.mat[1])[2];
        ret = 1;
        if (wall_colobj->flags & 0x38)
            return (pp->action != 0x8f) + 1;
        if (wall_colobj->flags & 0x1000) {
            float d = -(wall_normal[0] * dpos[0] + wall_normal[1] * dpos[1] +
                        wall_normal[2] * dpos[2]);

            dpos[0] += wall_normal[0] * d;
            dpos[1] += wall_normal[1] * d;
            dpos[2] += wall_normal[2] * d;
        } else {
            SlideAlongWall(ppos, dpos, wall_collp, wall_normal, prad);
        }
        npos[0] = ppos[0] + dpos[0];
        npos[1] = ppos[1] + dpos[1];
        npos[2] = ppos[2] + dpos[2];
        WorldInfo.coltrichecked[col_tri_idx]++;
        wobj = PlayerWallCollide(ppos, npos, wall_collp, prad * 0.95);
        if (wobj) {
            wall_colobj = wobj;
            if (wall_normal[0] * wall_col.mat[1][0] + wall_normal[1] * wall_col.mat[1][1] +
                    wall_normal[2] * wall_col.mat[1][2] < 0.5) {
                dpos[0] = 0;
                dpos[1] = 0;
                dpos[2] = 0;
            }
        }
    }
    return ret;
}

/* Original: pp in edi, wobj in esi, dpos on the stack. Parents the player to
 * a moving floor object; returns 1 (and clears dpos's x and z) when another
 * player already rides a different moving object. */
int PlayerCheckMovingFloor(struct player *pp, struct worldobj *wobj, float *dpos)
{
    struct worldobj *cur;
    int ret = 0;

    if (wobj && wobj->nodeptr && (wobj->flags & 0x1000)) {
        if (OtherPlayerOnOtherMovingObject(pp->index, wobj)) {
            cur = pp->floor_wobj;
            ret = 1;
        } else {
            MBNodeSetParent(pp->objgrp.node, wobj->nodeptr);
            cur = wobj;
        }
    } else {
        cur = wobj;
    }
    if (!cur || !(cur->flags & 0x1000))
        MBNodeSetParent(pp->objgrp.node, PlayerRootNode);
    if (wobj != pp->floor_wobj)
        pp->anim_flag |= 1;
    pp->floor_wobj = wobj;
    if (ret) {
        dpos[0] = 0;
        dpos[2] = 0;
    }
    return ret;
}

/* Original: floor on the stack, pp in eax, dpos in ebx. */
int PlayerNewFloor(struct worldcol *floor, struct player *pp, float *dpos)
{
    struct worldobj *fw = pp->floor_wobj;
    float xzdist;
    float dist;
    int ret;

    if (fw && (fw->flags & 0xc000000) && (fw->flags & 0x20000000) && fw != floor->wobj) {
        dpos[0] = 0;
        dpos[1] = 0;
        dpos[2] = 0;
        return 0;
    }
    CopyMat3(floor->mat, pp->shadow->mat);
    ret = PlayerCheckMovingFloor(pp, floor->wobj, dpos);
    if (floor->wobj && (floor->wobj->flags & 8)) {
        xzdist = fqdist(dpos[0], dpos[2]);
        dist = fqdist(xzdist, dpos[1]);
        if (xzdist > 0.01 && dist > 0.01 &&
            (!(pp->floor_surf & 8) || fabs(dpos[1]) > 0.01))
            pp->floorslope = dpos[1] / dist;
    } else {
        float *z = pp->objgrp.worldmat[2];
        float *n = floor->mat[1];

        pp->floorslope = (z[1] * n[0] - z[0] * n[1]) * n[0] -
                         (z[2] * n[1] - z[1] * n[2]) * n[2];
    }
    pp->floor_surf = floor->wobj ? floor->wobj->flags : 0;
    return ret;
}

/* Original: colp in ebx, the rest on the stack. Collides the move from ppos
 * to npos with the items in the grid; returns how many collisions
 * PlayerItemCollision scored 1, and leaves the nearest item in pp->colitem
 * (unless any) and *res. */
int PlayerCollideItems(struct player *pp, float *ppos, float *npos, float *colp,
                       float rad, float hht, int any, struct item **res)
{
    float tpos[3];
    float dist;
    struct item *best = 0;
    int bestr = 0;
    int itemcol = 0;
    float mindist = 0;
    int idx;
    int r;
    struct item *item;

    if (BossType == 0x2a || BossType == 0x2b)
        StartItemGrid(npos, rad + 50.0);
    else
        StartItemGrid(npos, rad);
    for (idx = NextGridItem(); idx >= 0; idx = NextGridItem()) {
        item = &Items[idx];
        switch (item->info->type) {
        case 1:
            if (item->data.powerup.container)
                continue;
            break;
        case 8:
            if (item->action == 2 || item->action == 4) {
                if (item->active & 1)
                    break;
            }
            continue;
        }
        dist = ItemCollSub(item, ppos, npos, tpos, rad, hht);
        if (!(dist >= 0.0))
            continue;
        r = PlayerItemCollision(pp, item);
        if (r) {
            if (r == 1)
                itemcol++;
            switch (item->info->type) {
            case 9:
            case 11:
                pp->colexit = item;
                break;
            }
        }
        if (best) {
            if (!r)
                continue;
            if (!(dist < mindist) && bestr && item->info->type != 10)
                continue;
        }
        best = item;
        bestr = r;
        mindist = dist;
        if (colp) {
            colp[0] = tpos[0];
            colp[1] = tpos[1];
            colp[2] = tpos[2];
        }
        if (any && itemcol)
            break;
    }
    if (!any)
        pp->colitem = best;
    if (res)
        *res = best;
    return itemcol;
}

/* Original: titem in eax, ppos in edx, ddpos in ecx. 0 when the item is
 * behind the move (type 7 items always count). */
int VerifyItemCol(struct item *titem, float *ppos, float *ddpos)
{
    int ret = 1;
    float dx, dz;

    if (titem->info->type != 7) {
        dx = titem->objgrp.coll_pos[0] - ppos[0];
        dz = titem->objgrp.coll_pos[2] - ppos[2];
        if (dx * ddpos[0] + dz * ddpos[2] < 0)
            ret = 0;
    }
    return ret;
}

/* Original: pp in esi. */
void DoExit(struct player *pp)
{
    if (skip_wave && (someone_wants_to_exit || auto_exit_flag)) {
        pp->state = 4;
        pp->timer.exit = 0;
        return;
    }
    if (SumnerActive() || lbl_00134218)
        return;
    if (auto_exit_flag) {
        pp->touching_exit += vb_elapsed;
    } else if (player_collis_exit(pp)) {
        if (someone_wants_to_exit || PlayerControl[pp->index].joymag == 0.0)
            pp->touching_exit += vb_elapsed;
    } else {
        pp->touching_exit = 0;
    }
    if (pp->touching_exit >= 6) {
        pp->state = 4;
        pp->timer.exit = 0;
        if (BossType < 0 && NumInGamePlayers > 1 && !end_of_stage && skip_wave < 3)
            NewHelp(0xb, pp->index, pp->objgrp.attn_pos);
    } else if (pp->state == 4) {
        pp->state = 1;
    }
}

/* Original: pp in esi, dpos in edi, ppos, prad and phheight on the stack.
 * Returns 2 on the frame the player arrives (dpos then moves them to the
 * destination), 1 while transporting, 0 otherwise. */
int DoTransporter(struct player *pp, float *ppos, float *dpos, float prad,
                  float phheight)
{
    float npos[3];
    struct item *dest;
    int old;

    (void)phheight;
    if (pp->trans_count > 0) {
        old = pp->trans_count;
        pp->trans_count -= vb_elapsed * 2;
        if (pp->trans_count < 0)
            pp->trans_count = 0;
        if (pp->trans_count >= 30)
            MBTreeSetAlpha(pp->objgrp.node, (30 - pp->trans_count) * 255 / 30 + 255, 1);
        else
            MBTreeSetAlpha(pp->objgrp.node, pp->trans_count * 255 / 29, 1);
        if (old >= 30 && pp->trans_count < 30) {
            npos[0] = pp->trans_pos[0];
            npos[1] = pp->trans_pos[1];
            npos[2] = pp->trans_pos[2];
            FloorCollide(npos, 0, prad, 4.0f, -10.0f, 0, 1);
            dpos[0] = npos[0] - ppos[0];
            dpos[2] = npos[2] - ppos[2];
            dpos[1] = floor_col.mat[3][1] - pp->objgrp.worldmat[3][1];
            pp->trans_away = 1;
            NewHelp(9, pp->index, pp->objgrp.attn_pos);
            return 2;
        }
        return 1;
    }
    dest = player_collis_trans(pp);
    if (dest) {
        if (pp->trans_away > 0)
            return 0;
        npos[0] = dest->objgrp.worldmat[3][0];
        npos[1] = dest->objgrp.worldmat[3][1];
        npos[2] = dest->objgrp.worldmat[3][2];
        pp->trans_pos[0] = npos[0];
        pp->trans_pos[1] = npos[1];
        pp->trans_pos[2] = npos[2];
        if (!PointVisible(npos, -prad))
            return 0;
        if (FloorCollide(npos, 0, prad, 4.0f, -10.0f, 0, 1)) {
            AudioTransport(npos);
            pp->trans_count = 60;
        }
        return 1;
    }
    if (pp->trans_away > 0)
        pp->trans_away--;
    return 0;
}

/* Original: ppos in edi, attdir in esi, pp, facedir, enemyidx and tgtitem on
 * the stack. Picks what the player's attack aims at: keeps the current
 * enemy, critter or item if still in front, else the closest enemy, critter
 * or generator, else (in versus mode) another player. Sets attdir to the
 * aim, *enemyidx (critters | 0x10000, -1 for none) and *tgtitem; returns the
 * distance, maxdist when nothing was found. */
float PlayerGetTarget(struct player *pp, float *ppos, float *facedir, float *attdir,
                      int *enemyidx, struct item **tgtitem)
{
    struct item *item;
    struct crit_inst *critter;
    struct enemy *ep;
    struct player *op;
    float tdir[3];
    float epos[3]; /* the original reads it uninitialised below when the target
                    * came from closest_enemy */
    float trans[3];
    float dist;
    float maxdist;
    float tdist;
    float maxdp;
    float d;
    int eidx;
    int i;

    eidx = *enemyidx;
    item = tgtitem ? *tgtitem : 0;
    maxdist = 30.0f;
    dist = 30.0f;
    if (BossCritInst) {
        maxdist = 200.0f;
        dist = 200.0f;
    }
    if (eidx >= 0x10000) {
        critter = CINSTP(eidx & 0xffff);
        epos[0] = critter->objgrp.coll_pos[0];
        epos[1] = critter->objgrp.coll_pos[1];
        epos[2] = critter->objgrp.coll_pos[2];
        dist = CritterGetTargetSub(critter, ppos, facedir, 0.707f, 0.0f, attdir);
    } else if (eidx >= 0) {
        if (enemies[eidx].type != 0x1f) {
            ep = &enemies[eidx];
            epos[0] = ep->objgrp.coll_pos[0];
            epos[1] = ep->objgrp.coll_pos[1];
            epos[2] = ep->objgrp.coll_pos[2];
            attdir[0] = epos[0] - ppos[0];
            attdir[1] = epos[1] - ppos[1];
            attdir[2] = epos[2] - ppos[2];
            dist = NormalVector(attdir) - ep->rad;
            if ((dist > 0 || ep->type == 0x1e) &&
                facedir[2] * attdir[2] + facedir[1] * attdir[1] + facedir[0] * attdir[0] < 0.5f)
                dist = maxdist;
        }
    }

    if (dist >= maxdist) {
        if (item && item->armor >= 0) {
            attdir[0] = item->objgrp.coll_pos[0] - ppos[0];
            attdir[1] = item->objgrp.coll_pos[1] - ppos[1];
            attdir[2] = item->objgrp.coll_pos[2] - ppos[2];
            dist = NormalVector2D(attdir) - ITEMINFO(item)->rad;
            if (facedir[2] * attdir[2] + facedir[1] * attdir[1] + facedir[0] * attdir[0] < 0.707f)
                dist = maxdist;
        }
        if (dist >= maxdist) {
            maxdp = 0.707f;
            if (GamePrefs.difficulty < 1)
                maxdp = 0.5f;
            dist = closest_enemy(ppos, facedir, maxdp, maxdist, attdir, &eidx,
                                 (int)pp->atts.armor);
            critter = CritterGetTarget(ppos, facedir, maxdp, maxdist, tdir, &tdist);
            if (critter && tdist < dist) {
                if (!critter->type)
                    FatalErrorC(lbl_00124DF8, 0x800000);
                dist = tdist;
                attdir[0] = tdir[0];
                attdir[1] = tdir[1];
                attdir[2] = tdir[2];
                eidx = critter->index | 0x10000;
            }
            tdist = closest_generator(ppos, facedir, maxdp, maxdist, tdir, &item);
            if (tdist < dist) {
                dist = tdist;
                attdir[0] = tdir[0];
                attdir[1] = tdir[1];
                attdir[2] = tdir[2];
                eidx = -1;
            }
        }
    }

    if (GamePrefs.multiplayer == 2 && dist >= maxdist) {
        for (i = 0; i < 4; i++) {
            op = &players[i];
            if (op == pp || op->state != 1)
                continue;
            attdir[0] = op->objgrp.worldmat[3][0] - ppos[0];
            attdir[1] = op->objgrp.worldmat[3][1] - ppos[1];
            attdir[2] = op->objgrp.worldmat[3][2] - ppos[2];
            tdist = NormalVector(attdir);
            if (facedir[2] * attdir[2] + facedir[1] * attdir[1] + facedir[0] * attdir[0] < 0.707f)
                continue;
            if (!((tdist -= op->rad) >= dist))
                dist = tdist;
        }
    }
    if (dist >= maxdist) {
        /* nothing to aim at: straight ahead */
        eidx = -1;
        trans[0] = ppos[0] - pp->objgrp.coll_pos[0];
        trans[1] = ppos[1] - pp->objgrp.coll_pos[1];
        trans[2] = ppos[2] - pp->objgrp.coll_pos[2];
        d = fqdist(trans[0], trans[2]);
        if (d < 0.05)
            attdir[1] = 0;
        else
            attdir[1] = trans[1] / d;
        attdir[0] = sin(pp->pyr[1]);
        attdir[2] = cos(pp->pyr[1]);
        NormalVector(attdir);
    }

    if (eidx >= 0 && pp->colitem && pp->colitem->info->type == 7) {
        /* an item of type 7 the player touches stands in the way */
        float r;

        tdir[0] = epos[0] - ppos[0];
        tdir[1] = epos[1] - ppos[1];
        tdir[2] = epos[2] - ppos[2];
        NormalVector(tdir);
        r = pp->rad + pp->rad;
        tdir[0] = r * tdir[0] + ppos[0];
        tdir[1] = r * tdir[1] + ppos[1];
        tdir[2] = r * tdir[2] + ppos[2];
        if (ItemCollSub(pp->colitem, ppos, tdir, 0, pp->rad, pp->hht) >= 0.0) {
            eidx = -1;
            dist = maxdist;
        }
    }
    *enemyidx = eidx;
    if (tgtitem)
        *tgtitem = item;
    return dist;
}

/* ---- statics, 0x6D450-0x6E050 ---- */
/* code\game\pmotion.c (PMOTION.OBJ), 0x6D450-0x6E050: PlayerDamageEnemy,
 * PlayerDamageItem, PlayerDamagePlayer, PlayerKnockback, PlayerWorldDamage,
 * ModifyPlayerDpos, GetAttackDir, UpdatePlayerShadow. All register-argument
 * statics in the original; here plain C with the PDB parameter lists, for a
 * pmotion translation unit ahead of PlayerMotion. Functional, not matching. */
#include <math.h>
#include "shared/player.h"
#include "shared/enemy.h"
#include "shared/item.h"
#include "game/items.h"

extern float Time;
extern float FPS;
extern int did_action;
extern int lbl_00BAE834;                 /* a skinfx texture index (the hit flash) */
extern int lbl_00BAF340;                 /* the shadow's water texture */

#define CINST(i) ((char *)&CritterInsts[i])

int CritterNoHit(char *crit, int fx);
int CritterDamage(char *crit, float amt, int pidx, int type, float *hitpos,
                  float *damagedir, int audio);
void CritterSetFxHitTime(char *crit, int fx, float t);
int damage_enemy(struct enemy *e_ptr, float damage, int player, int type,
                 float *hitpos, float *damagedir, int audio);
void PlayerDamagedEnemy(struct player *pp, struct enemy *ep, int e_oldstate, int kill,
                        int close);
float DamageItem(struct item *item, float damage, int dmgtype, int player);
void PlayerDamagedItem(struct player *pp, struct item *ip, int kill);
void NewHelp(int num, int pnum, float *pos);
int damage_player(int pnum, float damage, int show, unsigned int flags, float *dir);
float NormalVector(float *v);
float NormalVector2D(float *v);
float fqdist(float x, float y);
float smallsqrt(float x);
int AddPlayerHitCol(float *pos, int type, int kill);
void SetSkinFX(struct skinfx *skinfx, int texidx, int nframes, float rate, int repeat);
int WorldObjGetAllFlags(struct worldobj *wobj);
void AudioWorldHitPlyr(float *pos);
void MBTreeSetAltTex(struct mbnode *node, int texchangeidx, int texaltidx, int subtree);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);

/* Original: pp in edi, enemyidx in eax. enemyidx >= 0x10000 names a critter. */
int PlayerDamageEnemy(struct player *pp, int enemyidx, float amt, int type, float *hitpos,
                      int close, float dtime)
{
    float vel[3];
    struct enemy *ep;
    char *crit;
    int oldstate;
    int ret = -1;

    if (enemyidx >= 0x10000) {
        crit = CINST(enemyidx & 0xFFFF);
        ep = 0;
    } else {
        if (enemyidx < 0)
            return -1;
        ep = &enemies[enemyidx];
        crit = 0;
    }
    if (dtime > 0.0) {
        if (ep) {
            if (Time < ep->fxhittime[pp->index + 1])
                return -1;
        } else if (crit) {
            if (CritterNoHit(crit, pp->index + 1))
                return -1;
        }
    }
    if (amt == 0.0f)
        amt = pp->atts.fight;
    if (pp->atts.special & 0x100)
        amt += amt;
    vel[0] = pp->objgrp.worldmat[2][0];
    vel[1] = amt * 0.05;
    vel[2] = pp->objgrp.worldmat[2][2];
    if (vel[1] > 2.0)
        vel[1] = 2.0f;
    if (ep) {
        oldstate = ep->state;
        if (ep->health > 0.0 && (oldstate == 1 || oldstate == 6)) {
            ret = damage_enemy(ep, amt, pp->index, type, hitpos, vel, 1);
            if (ret >= 0)
                PlayerDamagedEnemy(pp, ep, oldstate, ret, close);
        }
        if (dtime > 0.0)
            ep->fxhittime[pp->index + 1] = Time + dtime;
    } else if (crit) {
        ret = CritterDamage(crit, amt, pp->index, type, hitpos, vel, 1);
        if (dtime > 0.0)
            CritterSetFxHitTime(crit, pp->index + 1, dtime);
    }
    return ret;
}

/* Original: pp in edi, item in eax. type is the PDB's DMG_TYPE. */
void PlayerDamageItem(struct player *pp, struct item *item, float amt, int type)
{
    float ipos[3];
    float left;
    int kill;

    if (amt == 0.0f)
        amt = pp->atts.fight;
    if (!item)
        return;
    ipos[0] = item->objgrp.attn_pos[0];
    ipos[1] = item->objgrp.attn_pos[1] + 3.0;
    ipos[2] = item->objgrp.attn_pos[2];
    left = DamageItem(item, amt, type, pp->index);
    kill = left == 0.0;
    if (left >= 0.0) {
        PlayerDamagedItem(pp, item, kill);
        if (ITEMINFO(item)->type == 3) {
            did_action = 1;
        } else if (ITEMINFO(item)->type == 10) {
            if (ITEMINFO(item)->desc[0] == 0)
                NewHelp(0x14, pp->index, ipos);
            did_action = 1;
        }
    }
}

/* Original: pp in edi. */
void PlayerDamagePlayer(struct player *pp, float *facedir, float amt, int dmgtype)
{
    float attdir[3];
    int minp;
    float mindist;
    float dist;
    int i;
    struct player *op;

    mindist = pp->rad + 2.0;
    minp = -1;
    for (i = 0; i < 4; i++) {
        op = &players[i];
        if (op == pp || op->state != 1)
            continue;
        attdir[0] = op->objgrp.worldmat[3][0] - pp->objgrp.worldmat[3][0];
        attdir[1] = op->objgrp.worldmat[3][1] - pp->objgrp.worldmat[3][1];
        attdir[2] = op->objgrp.worldmat[3][2] - pp->objgrp.worldmat[3][2];
        dist = NormalVector(attdir);
        if (attdir[2] * facedir[2] + attdir[1] * facedir[1] + attdir[0] * facedir[0] < 0.707)
            continue;
        dist -= op->rad;
        if (dist >= mindist)
            continue;
        mindist = dist;
        minp = i;
    }
    /* unsure: attdir is the direction to the last player looked at, not to
     * minp; the original passes it as is. */
    if (minp >= 0)
        damage_player(minp, amt, 2, dmgtype, attdir);
}

/* Original: pp in esi. */
int PlayerKnockback(struct player *pp, float *kbyaw, float pyaw)
{
    int ret = 0;
    int dt;
    int pdt;
    float ang;
    float d;

    if (pp->damagedir[1] > 0.0)
        pp->damagedir[1] = 0;
    dt = pp->damagetype;
    pdt = pp->pdamagetype;
    pp->pdamagetype = dt;
    if (dt & 0x4000) {
        pp->damagetype = dt & 0x4000;
        return 300;
    }
    if (dt & 0x8000) {
        pp->damagetype = dt & 0x8000;
        if (!(pdt & 0x8000)) {
            pp->knockback[0] = pp->damagedir[0];
            pp->knockback[1] = pp->damagedir[1];
            pp->knockback[2] = pp->damagedir[2];
        }
        return 301;
    }
    if (pdt & 0x8000) {
        damage_player(pp->index, pp->damage, 1, 0, 0);
        pp->damage = 0;
    }
    if (pp->atts.armortype & 0x10000) {
        pp->damage = 0;
        pp->damagetype = 0;
        return 0;
    }
    dt = pp->damagetype;
    if (dt & 0x4000000)
        ret = 200;
    if (pp->damage > 1.0f) {
        if (((dt & 0x10000) && (ret = 30)) || ((dt & 0x40) && (ret = 20))) {
            pp->knockback[0] += pp->damagedir[0] * 100.0f;
            pp->knockback[1] += pp->damagedir[1] * 100.0f;
            pp->knockback[2] += pp->damagedir[2] * 100.0f;
        } else if (dt & 0x120) {
            float k;

            ret = 20;
            k = (pp->atts.special & 0x400) ? 80.0 : 32.0;
            pp->knockback[0] += k * pp->damagedir[0];
            pp->knockback[1] += k * pp->damagedir[1];
            pp->knockback[2] += k * pp->damagedir[2];
        } else if (dt & 0x10) {
            ret = 10;
            pp->knockback[0] += pp->damagedir[0] * 16.0f;
            pp->knockback[1] += pp->damagedir[1] * 16.0f;
            pp->knockback[2] += pp->damagedir[2] * 16.0f;
        } else {
            if (dt & 0x2000)
                ret = 3;
            else
                ret = (dt & 0x80) ? 2 : 1;
            goto hit;
        }
        ang = atan2(pp->damagedir[0], pp->damagedir[2]);
        d = ang - pyaw;
        if (d > 3.141592654)
            d -= 6.283185308;
        else if (d <= -3.141592654)
            d += 6.283185308;
        if (fabs(d) > 1.570796327) {
            ang += 3.141592654;
            ret++;
        }
        if (ang > 3.141592654)
            ang -= 6.283185308;
        else if (ang <= -3.141592654)
            ang += 6.283185308;
        *kbyaw = ang;
hit:
        if (!(pp->damagetype & 0x1000000))
            AddPlayerHitCol(pp->objgrp.attn_pos, pp->damagetype, 0);
        SetSkinFX(&pp->skinfx, lbl_00BAE834, 1, 1.0f, 1);
    } else if (dt & 0x80) {
        ret = 2;
    }
    pp->damagedir[0] = 0;
    pp->damagedir[1] = 0;
    pp->damagedir[2] = 0;
    pp->damage = 0;
    pp->damagetype = 0;
    return ret;
}

/* Original: pp on the stack, wobj in eax, ppos in ebx, colpos in edi. */
void PlayerWorldDamage(struct player *pp, struct worldobj *wobj, float *ppos, float *colpos)
{
    float kbdir[3];
    int flags;
    int type;

    flags = WorldObjGetAllFlags(wobj);
    type = flags & 0xF0000;
    if (!type)
        return;
    if ((flags & 0x2000000) && !(flags & 0x8000000))
        return;
    if (pp->pmotion >= 0x1F)
        return;
    if (Time < pp->wobjhittime)
        return;
    kbdir[0] = ppos[0] - colpos[0];
    kbdir[1] = 0;
    kbdir[2] = ppos[2] - colpos[2];
    NormalVector2D(kbdir);
    switch (type) {
    case 0x20000:
        damage_player(pp->index, 10.0f, 1, 0x10, kbdir);
        pp->wobjhittime = Time + 1.0;
        break;
    case 0x30000:
    case 0x40000:
    case 0x50000:
        pp->wobjhittime = Time + 1.0;
        damage_player(pp->index, 15.0f, 1, 0x20, kbdir);
        AudioWorldHitPlyr(pp->objgrp.coll_pos);
        break;
    default:
        pp->wobjhittime = Time + 1.0;
        damage_player(pp->index, 5.0f, 1, 0, 0);
        break;
    }
}

/* Original: pp in edx, ppos on the stack, dpos in ecx, npos in ebx, newpos in
 * edi. ppos is not read. */
int ModifyPlayerDpos(struct player *pp, float *ppos, float *dpos, float *npos, float *newpos)
{
    float dx;
    float dz;
    int ret = 0;

    (void)ppos;
    dx = newpos[0] - npos[0];
    dz = newpos[2] - npos[2];
    if (dx > 0.0f && dpos[0] < 0.0f) {
        dpos[0] += dx;
        if (dpos[0] > 0.0f)
            dpos[0] = 0;
        ret = 1;
    } else if (dx < 0.0f && dpos[0] > 0.0f) {
        dpos[0] += dx;
        if (dpos[0] < 0.0f)
            dpos[0] = 0;
        ret = 1;
    } else {
        pp->push_next[0] += dx * FPS;
        dpos[0] = 0;
    }
    if (dz > 0.0f && dpos[2] < 0.0f) {
        dpos[2] += dz;
        if (dpos[2] > 0.0f)
            dpos[2] = 0;
        ret++;
    } else if (dz < 0.0f && dpos[2] > 0.0f) {
        dpos[2] += dz;
        if (dpos[2] < 0.0f)
            dpos[2] = 0;
        ret++;
    } else {
        pp->push_next[2] += (newpos[2] - npos[2]) * FPS;
        dpos[2] = 0;
    }
    return ret;
}

/* Original: pp in ebx, facedir in edi, attdir in esi. attdist is not read. */
float GetAttackDir(struct player *pp, float *facedir, float *attdir, float attdist,
                   float dtime, int dmgtype, int enemyidx, struct item *tgtitem)
{
    float dp;
    float floorslope;
    float hdist;

    (void)attdist;
    dp = facedir[0] * attdir[0] + attdir[2] * facedir[2];
    hdist = fqdist(attdir[0], attdir[2]);
    floorslope = pp->floorslope;
    if (floorslope > 0.707)
        floorslope = 0.707f;
    if ((pp->floor_surf & 8) && floorslope > 0.0f && floorslope < 0.5)
        floorslope = 0.5f;
    if (pp->type == 4)
        floorslope += 0.2;
    if (dp < hdist * 0.866 || (dmgtype & 0x100000)) {
        attdir[0] = facedir[0];
        attdir[2] = facedir[2];
        attdir[1] = floorslope;
    } else if (enemyidx < 0 && !tgtitem) {
        float s = smallsqrt(1.0f - floorslope * floorslope);

        attdir[0] *= s;
        attdir[2] *= s;
        attdir[1] = floorslope;
    } else {
        if (attdir[1] > 0.0f)
            attdir[1] *= 1.2;
        if (fabs(floorslope) > fabs(attdir[1]))
            attdir[1] = (floorslope + attdir[1]) * 0.5;
    }
    if (attdir[1] < 0.0f)
        attdir[1] *= 0.5;
    NormalVector(attdir);
    if (attdir[1] > 0.866) {
        attdir[0] = facedir[0];
        attdir[1] = facedir[1];
        attdir[2] = facedir[2];
    }
    return dtime * 200.0 + 15.0;
}

/* Original: pp in esi, pmat in ecx. */
void UpdatePlayerShadow(struct player *pp, float (*pmat)[4])
{
    pp->shadow->mat[3][0] = pmat[3][0];
    pp->shadow->mat[3][1] = pmat[3][1];
    pp->shadow->mat[3][2] = pmat[3][2];
    if (pp->watery > pp->floory) {
        pp->shadow->mat[3][1] = pp->watery + 0.1;
        MBTreeSetAltTex(pp->shadow, -2, lbl_00BAF340, 1);
        MBTreeClearFlags(pp->shadow, 2, 0);
        return;
    }
    pp->shadow->mat[3][1] = pp->floory + 0.1;
    MBTreeSetAltTex(pp->shadow, -1, 0, 1);
    MBTreeClearFlags(pp->shadow, 2, 0);
}

/* ---- PlayerMotion ---- */
/* code\game\pmotion.c (PMOTION.OBJ), 0x6EB50-0x72D85: _PlayerMotion, the
 * per-frame player driver: movement from the stick, knockback and pushes,
 * world/item/player/enemy collision, exits and transporters, targeting and
 * attacks, the quest weapon, turbo and missile attacks, magic, facing, and
 * the combo partner links. Functional C for the 64-bit port (not matching).
 *
 * The pmotion.c statics it calls take register arguments in the original;
 * here they are ordinary C functions with the PDB parameter lists. */
#include <math.h>
#include <stddef.h>
#include "shared/player.h"
#include "shared/playercontrol.h"
#include "shared/enemy.h"
#include "shared/item.h"
#include "shared/world.h"
#include "shared/gamedefs.h"
#include "shared/fakelib.h"
#include "shared/mb_node.h"
#include "game/items.h"
#include "game/critter.h"
#include "game/effect.h"
#include "game/atree.h"
#include "game/worldcol.h"
#include "mb/mb_window.h"

#if defined(_MSC_VER) && defined(_M_IX86)
int isnan(double x);   /* the game's own isnan (0xAA980); cl 13's math.h has none */
#endif

/* enum TYPE_PMOTION: defined above. */

/* enum player_action_type (PDB) */
enum player_action_type {
    P_READY, P_IDLE1, P_IDLE2, P_IDLE2_LOOP, P_DEFENDL, P_DEFENDR, P_DEFENDB,
    P_DEFENDF, P_SHOVE, P_STRAFE_WLKF, P_STRAFE_WLKF2, P_STRAFE_WLKB,
    P_STRAFE_WLKB2, P_STRAFE_WLKL, P_STRAFE_WLKL2, P_STRAFE_WLKR,
    P_STRAFE_WLKR2, P_WALK, P_WALK2, P_RUN, P_RUN2, P_SHIELD_READY,
    P_SHIELD_RUN, P_PIVOTL, P_PIVOTR, P_PUSH, P_PUSHED, P_HIT_REACT, P_PICKUP,
    P_DEATHGRAB, P_DEATHGRAB2, P_DEATHGRAB_R, P_ATTACK_SLOW, P_ATTACK_SLOW1,
    P_ATTACK_SLOW1_R, P_ATTACK_PWRA_CLOSE, P_ATTACK_PWRA_CLOSE_R,
    P_ATTACK_PWRA_MED, P_ATTACK_PWRA_MED_R, P_ATTACK_QUICK, P_ATTACK_QUICK2,
    P_ATTACK_QUICK3, P_ATTACK_QUICK2_R, P_ATTACK_QUICK3_R, P_ATTACK_RIGHT,
    P_ATTACK_RIGHT2, P_ATTACK_RIGHT_R, P_ATTACK_RIGHT2_R, P_ATTACK_LEFT,
    P_ATTACK_LEFT2, P_ATTACK_LEFT_R, P_ATTACK_LEFT2_R, P_ATTACK_180,
    P_ATTACK_1802, P_ATTACK_180_R, P_ATTACK_1802_R, P_ATTACK_180L,
    P_ATTACK_180L2, P_ATTACK_180L_R, P_ATTACK_180L2_R, P_ATTACK_360,
    P_ATTACK_360_R, P_ATTACK_STEP, P_ATTACK_STEP2, P_ATTACK_STEP3,
    P_ATTACK_STEP2_R, P_ATTACK_STEP3_R, P_ATTACK_Q3TOSTEP1,
    P_ATTACK_Q3TOSTEP1_R, P_ATTACK_WALK2, P_ATTACK_WALK2_R, P_STRAFE_ATKF,
    P_STRAFE_ATKF2, P_STRAFE_ATKB, P_STRAFE_ATKB2, P_STRAFE_ATKL,
    P_STRAFE_ATKL2, P_STRAFE_ATKR, P_STRAFE_ATKR2, P_ATTACK_LOW,
    P_ATTACK_LOW2, P_ATTACK_LOW_R, P_ATTACK_KICK, P_ATTACK_KICK_R,
    P_ATTACK_PWRA_LOW, P_ATTACK_PWRA_LOW_R, P_ATTACK_PWRB, P_ATTACK_PWRC,
    P_COMBO_ACTIVE1, P_COMBO_ACTIVE2, P_COMBO_ACTIVE3, P_THROW, P_THROWQ,
    P_THROW2, P_THROW2Q, P_THROW_RELEASE, P_THROW2_RELEASE, P_THROW_RECOVER,
    P_THROW2_RECOVER, P_ATTACK_PWRA_THROW, P_ATTACK_PWRA_THROW_R, P_THROW_STEP,
    P_THROW_STEP2, P_FIREL, P_FIRER, P_FIREL_R, P_FIRER_R, P_SSHOT, P_SSHOT2,
    P_SSHOT_R, P_BREATHE, P_BREATHE_R, P_HAMMER, P_HAMMER_R, P_LAST_ATTACK,
    P_USE_MAGIC, P_MAGIC_RELEASE, P_THROW_MAGIC, P_THROW_MAGIC_RELEASE,
    P_DEFEND1, P_DEFEND2, P_DEFEND3, P_DEATH_REACT, P_VICTORY, P_ACTION_START,
    P_ACTION_INIT, P_ACTION_DEATH, P_STUN_REACT, P_STUCK, P_SPIKE_HIT,
    P_KNOCKBACK, P_FALL_DOWN, P_GET_UP, P_FALL_DOWN_FWD, P_GET_UP_FWD,
    P_WHIRLWIND, P_COMBO_WAR1, P_COMBO_WAR2, P_COMBO_WAR3, P_COMBO_VAL,
    P_COMBO_WIZ, P_COMBO_ARC, P_COMBO_DWF1, P_COMBO_DWF2, P_COMBO_DWF3,
    P_COMBO_KNI, P_COMBO_SOR, P_COMBO_JES, P_GRABBED, P_NACTIONS
};

/* enum DMG_TYPE (PDB), the values used here */
#define DMG_NORMAL      0x0
#define DMG_ELEC        0x2
#define DMG_KNOCKBACK   0x10
#define DMG_KNOCKDOWN   0x20

/* struct plyr_data (PDB): a character's per-type sfx and offsets */
struct plyr_sfx;
struct plyr_damage;
struct plyr_data {
    short numsfx;                            /* 0x00 */
    short numdamage;                         /* 0x02 */
    struct plyr_sfx *sfx;                    /* 0x04 */
    struct plyr_damage *damage;              /* 0x08 */
    short turboAclose;                       /* 0x0C */
    short turboAlow;                         /* 0x0E */
    short turboAstep;                        /* 0x10 */
    short turboA360;                         /* 0x12 */
    short turboAthrow;                       /* 0x14 */
    short turboB;                            /* 0x16 */
    short turboC1;                           /* 0x18 */
    short turboC2;                           /* 0x1A */
    short combo1;                            /* 0x1C */
    short combo2;                            /* 0x1E */
    short combohit;                          /* 0x20 */
    short victory;                           /* 0x22 */
    int initflag;                            /* 0x24 */
    float fight_min;                         /* 0x28 */
    float fight_max;                         /* 0x2C */
    float speed_min;                         /* 0x30 */
    float speed_max;                         /* 0x34 */
    float armor_min;                         /* 0x38 */
    float armor_max;                         /* 0x3C */
    float magic_min;                         /* 0x40 */
    float magic_max;                         /* 0x44 */
    float height;                            /* 0x48 */
    float width;                             /* 0x4C */
    float attny;                             /* 0x50 */
    float coly;                              /* 0x54 */
    float powerup_time;                      /* 0x58 */
    float weapon_offset[3];                  /* 0x5C */
    float weapon_fx_offset[10][3];           /* 0x68 */
    float weapon_fx_scale[10][3];            /* 0xE0 */
    float turboa_offset[3];                  /* 0x158 */
    float familiar_offset[3];                /* 0x164 */
    float fam_proj_offset[3];                /* 0x170 */
    float streakfwdmul;                      /* 0x17C */
};


#define PI   3.141592654
#define PI2  6.283185308

/* CheckMat4 (code\game\glue.c) returns 1 in this build; /OPT:ICF folded it
 * into the fakelib stub at 0x8F030, so the call goes to sceGsSyncV. */
#define CheckMat4 ((int (*)(float (*)[4]))sceGsSyncV)

/* globals */
extern window *lbl_00B891C4;                 /* the current window */
extern int lbl_00BD4B20;                     /* boss-level mode (2: face the boss) */
extern int lbl_00BED088;                     /* the boss type, -1 when none */
#define BossType lbl_00BED088
extern int lbl_00BED368;
#define GoodWizard lbl_00BED368
extern int lbl_00BDA700;                     /* help-message level gate */
extern float lbl_00BD4B94;                   /* FloorPos's default height */
extern struct worldobj *lbl_00BB4F4C;        /* the floor test's object (obj_col_obj) */
extern float lbl_00BB4F48;                   /* the floor test's y (obj_col_pos[1]) */
extern struct worldobj *lbl_00136A6C;        /* PlayerCollideWalls' hit object */
extern float lbl_00136A7C;                   /* its wall normal z */
extern float lbl_00136A88[3];                /* its hit point */
extern float lbl_0014E320[4];                /* the camera position */
extern struct plyr_data *lbl_00BB4EE0[4];
#define PlayerData lbl_00BB4EE0
extern struct worldcol player_floor_col;
extern struct crit_inst *BossCritInst;
#ifndef CINSTP
#define CINSTP(i) (&CritterInsts[i])
#endif
extern struct effect Effects[64];
extern unsigned __int64 AuxLevels;
extern struct mbnode *PlayerRootNode;
extern float unitmat[4][4];
extern float SPF;
extern float Time;
extern float EnemyShrink;
extern int vb_elapsed;
extern int It;
extern int BossActive;
extern int BossIndex;
extern int BossIsDead;
extern int SecretWorld;
extern int skip_wave;
extern int someone_wants_to_exit;
extern int auto_exit_flag;
extern int powerup_model;
extern int QuestWeaponSfx;
extern int QuestWallSfx;

/* the pmotion.c statics this calls (written by the other pmotion helpers) */
enum TYPE_PMOTION GetPlayerDMotion(struct player *pp, float camyaw);
int PlayerCollideWalls(struct player *pp, float *ppos, float *dpos, float prad);
int PlayerNewFloor(struct worldcol *floor, struct player *pp, float *dpos);
int PlayerCollideItems(struct player *pp, float *ppos, float *npos, float *colp,
                       float rad, float hht, int any, struct item **res);
int VerifyItemCol(struct item *titem, float *ppos, float *ddpos);
void DoExit(struct player *pp);
int DoTransporter(struct player *pp, float *ppos, float *dpos, float prad, float phheight);
float PlayerGetTarget(struct player *pp, float *ppos, float *facedir, float *attdir,
                      int *enemyidx, struct item **tgtitem);
int PlayerDamageEnemy(struct player *pp, int enemyidx, float amt, int type, float *hitpos,
                      int close, float dtime);
void PlayerDamageItem(struct player *pp, struct item *item, float amt, int type);
void PlayerDamagePlayer(struct player *pp, float *facedir, float amt, int dmgtype);
int PlayerKnockback(struct player *pp, float *kbyaw, float pyaw);
void PlayerWorldDamage(struct player *pp, struct worldobj *wobj, float *ppos, float *colpos);
int ModifyPlayerDpos(struct player *pp, float *ppos, float *dpos, float *npos, float *newpos);
float GetAttackDir(struct player *pp, float *facedir, float *attdir, float attdist,
                   float dtime, int dmgtype, int enemyidx, struct item *tgtitem);
void UpdatePlayerShadow(struct player *pp, float (*pmat)[4]);
void PlayerFacePlayer(struct player *p1, struct player *p2, float ang);

/* pmotion.c's globals */
int PlayerCollideFloor(struct player *pp, float *ppos, float *dpos, float prad,
                       float phheight, int hitwall);
int PlayerCollideEnemies(struct player *pp, float *ppos, float *npos, float *colp,
                         float prad, float phheight);
int PlayerCollidePlayers(struct player *pp, float *ppos, float *npos, float *colp,
                         float prad, float phheight, int any);
void PushPlayer(int pidx, float *dpos);
void get_player_pos(int num, int start_mode);

/* other files */
void FatalErrorC(const char *str, unsigned int color);
void GetObjWorldMat(struct OBJGRP *obj, float *coll_offset, float *attn_offset);
int CameraLimitPlayerDpos(int pidx, float *dpos, int slideok);
float fqdist(float x, float y);
float NormalVector(float *v);
float NormalVector2D(float *v);
void ReflectVector2D(float *v1, float *norm, float *v2);
void MulVecMat4(float *vin, float *vout, float (*M)[4]);
void CreateYPRMatrix(float (*mat)[4], float *pyr);
void CreateDirMatrix(float (*mat)[4], float *dir, float *camz);
void GetWorldMat(struct mbnode *node, float (*mat)[4], float *offset);
void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);
void MBTreeSetAmbientAdd(struct mbnode *node, int ambientadd, int subtree);
void MBTreeSetColor(struct mbnode *node, unsigned int color, int subtree);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
struct mbnode *MBNewPsysDefault(float (*mtx)[4], struct mbnode *parent, int flags, int dynamic);
void MBPsysSetPTime(struct mbnode *node, float p_life, float p_fade);
void MBPsysSetPParm(struct mbnode *node, int parm, float a, float b, float c, float d);
void MBPsysSetPTex(struct mbnode *node, int mbidx);
void MBPsysSetERate4(struct mbnode *node, float a, float b, float c, float d);
void MBPsysSetETime(struct mbnode *node, float e_life, float e_fade);
void MBPsysSetPSpeed(struct mbnode *node, float p_speed);
int MBOX_FindObject_Sub(char *string, int model_min, int model_max, int err);
struct anode *AtreeFindMbidxNode(struct anode *anode, int mbidx);
int StartFXSub(int type, float *pos, float maxlen, int flags, int mbflags);
int StartFXNoLoop(int fx, float *pos);
int StartComboFX(float *pos, int idx1, int idx2);
int StartMagicPlayerFX(float *pos);
int DeleteEffect(int idx, int force);
void SfxSetParent(int fxidx, struct mbnode *parent);
void SfxSetMorph(int idx, int fxmorph, int fxmorph2, float morphtime);
void SfxSetDamage(int idx, float damage, int type, float radius, float delay, int owner);
void SfxSetPhysics(int idx, float *vel, float *pyrvel, float weight, float colrad);
void SfxSetHitTarget(int idx, struct mbnode *tgt, float speed);
void CalcTargetDir(float *dvec, float speed, float invspeed, float weight, float deltay);
void StartFamiliarFireBall(int idx, int pidx, float *pos, float *dir, float speed, float amt,
                           float weight);
void PlayerStartMissile(struct player *pp, float *dir, float attdist, float power, int dmgtype,
                        int offsetflag);
int FastWallCollide(float *startp, float *endp, float *collp, int nocol);
void PlyrSfxDoDamage(struct player *pp, int dmgidx, float pframe, float frame,
                     struct player *partner, float *loc);
int PlayerUsePowerup(struct player *pp, int type, int flags, float dvalue);
void PlayerSetParent(struct player *pp, struct mbnode *node, float *offset);
void PlayerUnsetParent(struct player *pp, int restorepos);
void DoPlayerAction(struct player *pp);
void start_magic(int num, float *pos, float rangemod, int dmgtype, int type);
void ShakeCamera(int type, int delay, int time, float val, int pri);
void NewHelp(int num, int pnum, float *pos);
void AudioItSwap(float *pos);
void AudioPlayerHalo(int player);
void AudioDeathHurt(float *pos);
void AudioLegendItem(int id, float *pos);
void AudioFireShield(int player);
void AudioHorn(int player);
void AudioMask(int player);
void AudioPlayerBreath(int player);
void AudioPlayerTurbo(int player, int level, int dist);
void AudioGauntletL(int player);
void AudioGauntletR(int player);
void AudioThrowWeapon(int player);
void AudioTurboDefense(int player);
void AudioWalk(int player, int rightflag, int floortype);

/* the partner's combo-hit sound when a combo hits something (inline in the
 * original) */
#define PartnerComboHit(pp, loc)                                          \
    do {                                                                  \
        if ((pp)->partner) {                                                  \
            int sfx_ = PlayerData[(pp)->partner->index]->combohit;            \
            if (sfx_ >= 0)                                                    \
                PlyrSfxDoDamage((pp)->partner, sfx_, -1.0f, 1.0f, (pp), (loc)); \
        }                                                                 \
    } while (0)

void PlayerMotion(struct player *pp)
{
    int paction;
    int lowattack;
    float reflectnorm[3];
    float tpos[3];
    int knockback;
    float frame;
    float faceang;
    int curattack;
    enum TYPE_PMOTION dmotion;
    float camyaw;
    float pspeed;
    float attdist;
    float ppos[3];
    float nang;
    float pang;
    float kbyaw;
    int notrans;
    float joymag;
    float attdir[3];
    float joystickmag;
    float prad;
    int reflectfaceang;
    float facedir[3];
    float tmat[4][4];
    int itemcol;
    int autoattack;
    float origdpos[3];
    float attdistadd;
    struct item *titem;
    float attrad;
    float phheight;
    float maxspeed;
    float dpos[3];
    int newfloor;
    int enemyidx;
    struct item *tgtitem;
    PLAYERCONTROL *pctl;
    float moveang;
    float dy;
    int hitwall;
    float npos[3];
    struct item *oldgrabbed;
    int olditemcol;
    float trad;
    float tdir[3];
    /* register locals of the original (no PDB names) */
    float jang;                 /* the stick angle, camera relative */
    float basespeed;            /* SPF * atts.speed */
    float d;
    int trans;                  /* DoTransporter's result */
    int hitp;                   /* the player PlayerCollidePlayers hit */
    int critidx;                /* enemyidx's critter, or -1 */
    struct enemy *enemy;        /* enemyidx's enemy, or NULL */
    int satt;                   /* the special attack action, or 0 */
    int fx;
    int ptype;

    pctl = &PlayerControl[pp->index];
    prad = pp->rad;
    phheight = pp->hht;
    paction = pp->action;
    lowattack = 0;
    enemyidx = -1;
    tgtitem = NULL;
    reflectfaceang = 0;
    notrans = 0;
    itemcol = 0;
    pspeed = 0;
    kbyaw = 0;
    trans = 0;
    reflectnorm[0] = reflectnorm[1] = reflectnorm[2] = 0;
    attdir[0] = attdir[1] = attdir[2] = 0;

    if (!CheckMat4(pp->objgrp.worldmat)) {
        FatalErrorC(lbl_00124E00, 0x800000);
        get_player_pos(pp->index, 0);
    }
    pp->anim_flag &= ~1;

    /* line 1360: the camera yaw and the wanted motion */
    camyaw = atan2(lbl_00B891C4->worldcammat[2][0], lbl_00B891C4->worldcammat[2][2]) + PI;
    dmotion = GetPlayerDMotion(pp, camyaw);
    if (dmotion == PMOTION_ATTACK_QUICK)
        curattack = 1;
    else
        curattack = (dmotion == PMOTION_ATTACK_SLOW) ? 2 : 0;
    pang = atan2(pp->objgrp.worldmat[2][0], pp->objgrp.worldmat[2][2]);

    /* the stick: a dwarf combo steers with the partner's stick */
    if (paction == P_COMBO_DWF2 && pp->partner &&
        PlayerControl[pp->partner->index].joymag > 0) {
        joystickmag = PlayerControl[pp->partner->index].joymag;
        jang = PlayerControl[pp->partner->index].joyang;
    } else if (paction == P_SHOVE) {
        if (pctl->joymag < 0.25)
            jang = pp->faceang - camyaw;
        else
            jang = pctl->joyang;
        joystickmag = 1.0f;
    } else if (pctl->joymag == 0 && pp->type == 0 &&
               (paction == P_ATTACK_PWRA_CLOSE || paction == P_ATTACK_PWRA_MED)) {
        jang = pp->faceang - camyaw;
        joystickmag = 0.5f;
    } else {
        joystickmag = pctl->joymag;
        jang = pctl->joyang;
    }
    joymag = joystickmag * pp->joy_mul;

    if (lbl_00BD4B20 == 2) {
        /* face the boss */
        joymag = 0;
        dpos[0] = BossCritInst->objgrp.worldmat[3][0] - pp->objgrp.worldmat[3][0];
        dpos[1] = BossCritInst->objgrp.worldmat[3][1] - pp->objgrp.worldmat[3][1];
        dpos[2] = BossCritInst->objgrp.worldmat[3][2] - pp->objgrp.worldmat[3][2];
        faceang = moveang = atan2(dpos[0], dpos[2]);
    } else if (pctl->firemag > 0) {
        /* the fire stick sets the facing */
        faceang = camyaw + pctl->fireang;
        moveang = jang + camyaw;
        if (moveang > PI)
            moveang -= PI2;
        else if (moveang <= -PI)
            moveang += PI2;
    } else if ((dmotion >= PMOTION_DEFEND && dmotion <= PMOTION_DEFENDF) ||
               (dmotion >= PMOTION_STRAFE_WLKF && dmotion <= PMOTION_STRAFE_WLKR) ||
               (dmotion >= PMOTION_STRAFE_ATKF && dmotion <= PMOTION_STRAFE_ATKR)) {
        /* defend and strafe keep the facing */
        faceang = pp->faceang;
        moveang = jang + camyaw;
        if (moveang > PI)
            moveang -= PI2;
        else if (moveang <= -PI)
            moveang += PI2;
    } else if (joymag > 0) {
        moveang = jang + camyaw;
        if (moveang > PI)
            moveang -= PI2;
        else if (moveang <= -PI)
            moveang += PI2;
        faceang = moveang;
    } else {
        faceang = moveang = pp->faceang;
        if (paction >= P_ATTACK_STEP && paction < P_ATTACK_LOW)
            joymag = 0.5f;
    }

    /* line 1445: knockback and pushes */
    if (pp->attack_type >= 11 && !(pp->pdamagetype & 0x8000)) {
        dpos[0] = 0;
        dpos[1] = 0;
        dpos[2] = 0;
    } else {
        dpos[0] = SPF * pp->knockback[0];
        dpos[1] = SPF * pp->knockback[1];
        dpos[2] = SPF * pp->knockback[2];
        if (dpos[2] * dpos[2] + dpos[1] * dpos[1] + dpos[0] * dpos[0] >= 0.05 * 0.05) {
            kbyaw = atan2(dpos[0], dpos[2]) - moveang;
            if (kbyaw > PI)
                kbyaw -= PI2;
            else if (kbyaw <= -PI)
                kbyaw += PI2;
            /* knocked from more than 120 degrees off the motion: stop walking */
            if (kbyaw < -(PI2 / 3) || kbyaw > PI2 / 3)
                joymag = 0;
        }
        dpos[0] = SPF * pp->pushed[0] + dpos[0];
        dpos[2] = SPF * pp->pushed[2] + dpos[2];
    }

    if (isnan(dpos[0]) || isnan(dpos[1]) || isnan(dpos[2])) {
        pp->pushed[0] = 0;
        pp->pushed[1] = 0;
        pp->pushed[2] = 0;
        pp->push_next[0] = 0;
        pp->push_next[1] = 0;
        pp->push_next[2] = 0;
        dpos[0] = 0;
        dpos[1] = 0;
        dpos[2] = 0;
    }

    /* line 1467: the speed limits */
    basespeed = SPF * pp->atts.speed;
    maxspeed = basespeed * 1.5;
    if (pp->pdamagetype & 0x18160)
        maxspeed = SPF * 40.0;
    if (lbl_00BD4B20 >= 1 && lbl_00BD4B20 <= 4 && BossType == 0x23 && BossActive != 0)
        maxspeed = SPF + SPF;
    if (dpos[1] < 0)
        dpos[1] = 0;
    else if (dpos[1] > maxspeed)
        dpos[1] = maxspeed;

    /* line 1476: walking */
    if (paction == P_COMBO_WAR2) {
        pspeed = SPF * 30.0;
        dpos[0] = sin(moveang) * pspeed;
        dpos[2] = cos(moveang) * pspeed;
    } else if (dmotion == PMOTION_FLY) {
        pspeed = basespeed * joymag * 4.0;
        dpos[0] = sin(moveang) * pspeed;
        dpos[1] = (joymag != 0) ? 0.0 : SPF * 15.0;
        dpos[2] = cos(moveang) * pspeed;
    } else {
        pspeed = pp->speed_mul * pp->atts.speed * SPF * joymag;
        dpos[0] = sin(moveang) * pspeed + dpos[0];
        dpos[2] = cos(moveang) * pspeed + dpos[2];
        if (dpos[0] < -maxspeed)
            dpos[0] = -maxspeed;
        else if (dpos[0] > maxspeed)
            dpos[0] = maxspeed;
        if (dpos[2] < -maxspeed)
            dpos[2] = -maxspeed;
        else if (dpos[2] > maxspeed)
            dpos[2] = maxspeed;
    }

    /* line 1493: fell out of the world, or a broken matrix */
    if (pp->objgrp.worldmat[3][1] <= lbl_00BD4B94)
        get_player_pos(pp->index, 0);
    if (isnan(pp->objgrp.worldmat[2][1])) {
        FatalErrorC(lbl_00124E00, 0x800000);
        get_player_pos(pp->index, 0);
    }

    origdpos[0] = dpos[0];
    origdpos[1] = dpos[1];
    origdpos[2] = dpos[2];
    pp->ddpos[0] = dpos[0];
    pp->ddpos[1] = dpos[1];
    pp->ddpos[2] = dpos[2];
    /* The collision point (coll_pos, coll_y above the feet), as the original
     * reads it: the floor line starts there, so a rising slope ahead is above
     * its start and the step up is found. */
    ppos[0] = pp->objgrp.coll_pos[0];
    ppos[1] = pp->objgrp.coll_pos[1];
    ppos[2] = pp->objgrp.coll_pos[2];

    /* line 1505: collision */
    if (pp->anim_flag & 0x20) {
        /* parented to something (a partner or a grab) */
        GetObjWorldMat(&pp->objgrp, pp->coll_offset, pp->attn_offset);
        if (skip_wave && (someone_wants_to_exit || auto_exit_flag)) {
            pp->state = 4;
            pp->timer.exit = 0;
        }
    } else if (dmotion != PMOTION_FLY) {
        /* items */
        npos[0] = ppos[0] + dpos[0];
        npos[1] = ppos[1] + dpos[1];
        npos[2] = ppos[2] + dpos[2];
        notrans = 0;
        pp->colexit = NULL;
        itemcol = PlayerCollideItems(pp, ppos, npos, npos, prad, phheight, 0, &titem);
        if (itemcol) {
            if (titem->armor >= 0 && titem->health > 0 && (curattack || pp->attack_type)) {
                dpos[0] = 0;
                dpos[2] = 0;
            } else {
                dpos[0] = npos[0] - ppos[0];
                dpos[2] = npos[2] - ppos[2];
            }
            if (paction == P_COMBO_WAR2 || paction == P_COMBO_DWF2) {
                PlayerDamageItem(pp, titem, (paction == P_COMBO_WAR2) ? 50.0f : 10.0f,
                                 DMG_KNOCKDOWN);
                PartnerComboHit(pp, npos);
                reflectfaceang = 1;
            }
        }

        /* players */
        npos[0] = ppos[0] + dpos[0];
        npos[1] = ppos[1] + dpos[1];
        npos[2] = ppos[2] + dpos[2];
        hitp = PlayerCollidePlayers(pp, ppos, npos, npos, prad, phheight, 0);
        if (hitp >= 0 &&
            !(paction == P_COMBO_WAR2 && pp->partner == &players[hitp] &&
              Time < pp->attack_start_time + 1.5)) {
            if (players[hitp].touching_exit == 0)
                PushPlayer(hitp, dpos);
            dpos[0] = npos[0] - ppos[0];
            dpos[2] = npos[2] - ppos[2];
            if (paction == P_COMBO_WAR2)
                reflectfaceang = 1;
            /* tag: pass "it" on */
            if (pp->is_it > 60) {
                It = hitp;
                players[hitp].is_it = 1;
                pp->is_it = 0;
                NewHelp(0x32, players[It].index, players[It].objgrp.attn_pos);
                AudioItSwap(players[It].objgrp.attn_pos);
            }
        }
        if (pp->is_it)
            pp->is_it += vb_elapsed;

        /* walls */
        ppos[1] += 1.0;
        hitwall = PlayerCollideWalls(pp, ppos, dpos, prad);
        if (hitwall) {
            pp->wall_wobj = lbl_00136A6C;
            PlayerWorldDamage(pp, pp->wall_wobj, ppos, lbl_00136A88);
            if (paction == P_COMBO_WAR2) {
                reflectfaceang = 2;
                reflectnorm[0] = lbl_00136A74[0];
                reflectnorm[1] = 0;
                reflectnorm[2] = lbl_00136A7C;
            }
        } else {
            pp->wall_wobj = NULL;
        }

        /* the floor */
        ppos[1] -= 1.0;
        newfloor = PlayerCollideFloor(pp, ppos, dpos, prad, phheight, hitwall);
        if (lbl_00BB4F4C) {
            tpos[0] = ppos[0];
            tpos[2] = ppos[2];
            tpos[1] = pp->floory;
            PlayerWorldDamage(pp, lbl_00BB4F4C, ppos, tpos);
            pp->watery = lbl_00BB4F48;
        } else {
            pp->watery = pp->floory;
        }
        if (pp->floor_wobj)
            PlayerWorldDamage(pp, pp->floor_wobj, ppos, player_floor_col.mat[3]);
        if (newfloor >= 1 ||
            (newfloor == 0 && !(pp->floor_wobj && (pp->floor_wobj->flags & 0x1000))) ||
            (newfloor == -2 && (!pp->floor_wobj || (pp->damagetype & 0x8000)))) {
            /* step up or fall to the floor, falling at most 16/s */
            dy = pp->floory - pp->objgrp.worldmat[3][1];
            if (dy < SPF * -16.0)
                dy = SPF * -16.0;
            dpos[1] = dy + dpos[1];
        }
        if (newfloor != 1)
            hitwall = 1;

        /* the screen edges */
        if (!(pp->pdamagetype & 0x8000)) {
            pp->limscr_res = CameraLimitPlayerDpos(pp->index, dpos, hitwall == 0);
            if (pp->limscr_res == 5 && paction == P_COMBO_WAR2)
                reflectfaceang = 1;
            if (hitwall)
                pp->limscr_res = -pp->limscr_res;
        } else {
            pp->limscr_res = 0;
        }

        /* climbing: keep the speed along the slope */
        if (dpos[1] > pspeed * 0.1) {
            d = fqdist(pspeed, dpos[1]);
            if (d > 0.01) {
                d = pspeed / d;
                dpos[0] = dpos[0] * d;
                dpos[2] = d * dpos[2];
            }
        }

        if (newfloor > 0)
            notrans = PlayerNewFloor(&player_floor_col, pp, dpos);
        if (!notrans) {
            /* items again, along the final motion */
            npos[0] = ppos[0] + dpos[0];
            npos[1] = ppos[1] + dpos[1];
            npos[2] = ppos[2] + dpos[2];
            oldgrabbed = pp->grabbed;
            olditemcol = itemcol;
            if (PlayerCollideItems(pp, ppos, npos, tpos, prad * 0.9, phheight, 1, &titem) &&
                VerifyItemCol(titem, ppos, origdpos)) {
                if (!curattack && !pp->attack_type && !pp->limscr_res) {
                    ModifyPlayerDpos(pp, ppos, dpos, npos, tpos);
                } else {
                    dpos[0] = 0;
                    dpos[2] = 0;
                }
                if (paction == P_COMBO_WAR2 || paction == P_COMBO_DWF2) {
                    PlayerDamageItem(pp, titem, (paction == P_COMBO_WAR2) ? 50.0f : 10.0f,
                                     DMG_KNOCKDOWN);
                    PartnerComboHit(pp, npos);
                    reflectfaceang = 1;
                }
            }
            if (olditemcol)
                pp->grabbed = oldgrabbed;
        }

        /* line 1715: transporters and exits */
        trans = DoTransporter(pp, ppos, dpos, prad, phheight);
        DoExit(pp);
        if (!notrans && trans != 1) {
            if (trans) {
                ppos[0] = dpos[0] + pp->objgrp.coll_pos[0];
                ppos[1] = dpos[1] + pp->objgrp.coll_pos[1];
                ppos[2] = dpos[2] + pp->objgrp.coll_pos[2];
                npos[0] = ppos[0];
                npos[1] = ppos[1];
                npos[2] = ppos[2];
            } else {
                npos[0] = ppos[0] + dpos[0];
                npos[1] = ppos[1] + dpos[1];
                npos[2] = ppos[2] + dpos[2];
            }
            if (PlayerCollidePlayers(pp, ppos, npos, tpos, prad * 0.9, phheight, 1) >= 0) {
                if (trans) {
                    dpos[0] = 0;
                    dpos[1] = 0;
                    dpos[2] = 0;
                } else if (paction == P_COMBO_WAR2) {
                    if (pp->attack_start_time + 1.5 < Time) {
                        reflectfaceang = 1;
                        ModifyPlayerDpos(pp, ppos, dpos, npos, tpos);
                    }
                } else {
                    ModifyPlayerDpos(pp, ppos, dpos, npos, tpos);
                }
                trans = 0;
            }

            /* line 1759: enemies */
            trad = prad;
            if (paction == P_COMBO_WAR2)
                trad = 4.0f;
            else if (paction == P_COMBO_DWF2)
                trad = 3.0f;
            npos[0] = ppos[0] + dpos[0];
            npos[1] = ppos[1] + dpos[1];
            npos[2] = ppos[2] + dpos[2];
            enemyidx = PlayerCollideEnemies(pp, ppos, npos, tpos, trad, phheight);
            if (enemyidx >= 0) {
                int isboss = 0;

                if (enemyidx >= 0x10000) {
                    critidx = enemyidx & 0xffff;
                    if (CINSTP(critidx)->type->desc->etype == 4)
                        isboss = 1;
                } else {
                    critidx = -1;
                }
                if (trans) {
                    /* arrived on top of it */
                    PlayerDamageEnemy(pp, enemyidx, 9999.0f, 0, NULL, 0, 0);
                } else if (paction == P_SHOVE && !isboss && critidx < 0) {
                    dpos[0] = dpos[0] * 0.75;
                    dpos[2] = dpos[2] * 0.75;
                } else if (paction == P_COMBO_WAR2 || paction == P_COMBO_DWF2) {
                    if (PlayerDamageEnemy(pp, enemyidx,
                                          (paction == P_COMBO_WAR2) ? 50.0f : 20.0f,
                                          DMG_KNOCKDOWN, tpos, 0, 1.0f) >= 0)
                        PartnerComboHit(pp, tpos);
                    if (isboss || critidx >= 0) {
                        reflectfaceang = 1;
                        dpos[0] = 0;
                        dpos[2] = 0;
                    }
                } else if (pctl->autoattack == 0 && hitwall == 0) {
                    ModifyPlayerDpos(pp, ppos, dpos, npos, tpos);
                } else {
                    dpos[0] = 0;
                    dpos[2] = 0;
                }
            }
        } else {
            enemyidx = -1;
        }
        if (trans == 2) {
            pp->floory = floor_col.mat[3][1];   /* the floor y a transporter leaves */
            if (lbl_00BB4F4C)
                pp->watery = lbl_00BB4F48;
            else
                pp->watery = pp->floory;
        }
    } else {
        /* flying: no collision */
        pp->floor_wobj = NULL;
        MBNodeSetParent(pp->objgrp.node, PlayerRootNode);
        pp->anim_flag |= 1;
        pp->floory = lbl_00BD4B94;
        pp->watery = lbl_00BD4B94;
    }

    /* line 1847: knockback reactions and targeting */
    pp->attack_target = 0;
    if ((pp->anim_flag & 0x20) && !(pp->damagetype & 0x4000)) {
        attdist = 999999.0f;
        attrad = 0;
        attdistadd = 0;
        knockback = 0;
        autoattack = 0;
        goto set_pmotion;
    }

    pp->knockback[0] = pp->knockback[0] * 0.667;
    pp->knockback[1] = pp->knockback[1] * 0.667;
    pp->knockback[2] = pp->knockback[2] * 0.667;
    kbyaw = faceang;
    knockback = PlayerKnockback(pp, &kbyaw, pang);
    if (knockback < 300) {
        if (paction == P_FALL_DOWN)
            knockback = 20;
        else if (paction == P_FALL_DOWN_FWD)
            knockback = 11;
        else if (knockback < 10 && paction == P_KNOCKBACK)
            knockback = 10;
        else if (Time < pp->stuntime && dmotion == PMOTION_READY)
            knockback = 100;
        else if (knockback < 1) {
            if (paction == P_SPIKE_HIT)
                knockback = 3;
            else if (paction == P_STUN_REACT)
                knockback = 2;
        }
    }
    attrad = prad;
    attdistadd = curattack ? 1.0f : 0.0f;
    autoattack = 0;
    attdist = 999.0f;
    npos[0] = ppos[0] + dpos[0];
    npos[1] = ppos[1] + dpos[1];
    npos[2] = ppos[2] + dpos[2];
    if (knockback >= 2) {
        attdir[0] = pp->objgrp.worldmat[2][0];
        attdir[1] = pp->objgrp.worldmat[2][1];
        attdir[2] = pp->objgrp.worldmat[2][2];
    }

    if (knockback == 300) {
        dmotion = PMOTION_GRABBED;
        goto attacks_done;
    }
    if (knockback == 301) {
        dmotion = PMOTION_KNOCKDOWN;
        goto attacks_done;
    }
    if (knockback == 200) {
        if (dmotion == PMOTION_SHOVE)
            goto special;
        dmotion = PMOTION_STUCK;
        goto attacks_done;
    }
    if (knockback == 100) {
        dpos[0] = 0;
        dpos[1] = 0;
        dpos[2] = 0;
        dmotion = PMOTION_STUN2;
        goto attacks_done;
    }
    if (knockback == 30 || knockback == 31) {
        faceang = kbyaw;
        dmotion = PMOTION_WHIRLWIND;
        goto attacks_done;
    }
    if (knockback == 21) {
        faceang = kbyaw;
        dmotion = PMOTION_KNOCKDOWN;
        goto attacks_done;
    }
    if (knockback == 20) {
        faceang = kbyaw;
        dmotion = PMOTION_KNOCKDOWN_FWD;
        goto attacks_done;
    }
    if (knockback == 10 || knockback == 11) {
        faceang = kbyaw;
        dmotion = PMOTION_KNOCKBACK;
        goto attacks_done;
    }
    if (knockback == 2 || knockback == 3) {
        dpos[0] = 0;
        dpos[1] = 0;
        dpos[2] = 0;
        if (paction == P_STUN_REACT || paction == P_SPIKE_HIT) {
            dmotion = PMOTION_READY;
            knockback = 0;
            goto special;
        }
        dmotion = PMOTION_STUN;
        goto attacks_done;
    }

    /* line 1914: find a target */
    facedir[0] = sin(faceang);
    facedir[1] = 0;
    facedir[2] = cos(faceang);
    tgtitem = pp->colitem;
    {
        int isboss = 0;

        attdist = PlayerGetTarget(pp, npos, facedir, attdir, &enemyidx, &tgtitem);
        if (enemyidx >= 0x10000) {
            critidx = enemyidx & 0xffff;
            enemy = NULL;
        } else if (enemyidx >= 0) {
            enemy = &enemies[enemyidx];
            critidx = -1;
        } else {
            critidx = -1;
            enemy = NULL;
        }
        /* no auto-aim: attack the way the player faces */
        if ((pp->anim_flag & 0xc000) || (pctl->levels & 0x5000) || pctl->autoaim == 0 ||
            pctl->firemag > 0) {
            attdir[0] = facedir[0];
            attdir[2] = facedir[2];
        }
        nang = atan2(attdir[0], attdir[2]);
        d = nang - pang;
        pp->attack_dang = d;
        if (d > PI)
            d -= PI2;
        else if (d <= -PI)
            d += PI2;
        pp->attack_dang = d;

        if (critidx >= 0) {
            pp->attack_target |= 0x10;
            if (CINSTP(critidx)->type->desc->etype == 4)
                isboss = 1;
        } else if (enemy) {
            pp->attack_target |= 0x10;
            if ((enemy->hht <= 2.0 || EnemyShrink < 1.0) && attdist < prad + 2.0)
                pp->attack_target |= 2;
        } else if (tgtitem) {
            pp->attack_target |= 0x20;
            if (ITEMINFO(tgtitem)->height <= 3.5 && attdist < prad + 2.0)
                pp->attack_target |= 2;
        }
        if (AuxLevels & 0x80)
            pp->attack_target |= 2;
        lowattack = pp->attack_target & 2;

        /* line 1963: the halo armor kills the undead it faces */
        if ((pp->atts.armortype & 0x80000) && enemy && enemy->type == 0x1e &&
            fabs(d) < PI / 2) {
            faceang = nang;
            dmotion = PMOTION_READY;
            damage_enemy(enemy, 1.0f, pp->index, 0, NULL, NULL, 1);
            if (pp->halo_flag == 0) {
                AudioPlayerHalo(pp->index);
                pp->halo_flag = 1;
            }
            AudioDeathHurt(enemy->objgrp.coll_pos);
            pp->atts.powerused |= 1;
            if (enemy->org_lvl == 2)
                pp->atts.powerused |= 2;
            pp->specialaction = 2;
            goto special;
        }

        /* line 1977: in reach */
        if (attdist < prad + 1.0) {
            if ((pp->atts.armortype & 0x200000) && enemyidx >= 0) {
                /* spiked armor */
                if (dmotion == PMOTION_READY) {
                    dmotion = PMOTION_WALK;
                    PlayerDamageEnemy(pp, enemyidx, 3.0f, 1, npos, 0, 0);
                } else if (dmotion == PMOTION_WALK || dmotion == PMOTION_RUN) {
                    PlayerDamageEnemy(pp, enemyidx, 3.0f, 1, npos, 0, 0);
                }
            } else if ((pp->atts.armortype & 0x400000) && enemyidx >= 0) {
                /* electric armor */
                if (PlayerDamageEnemy(pp, enemyidx, 20.0f, 0x22, npos, 0, 1.0f) >= 0) {
                    fx = StartFXNoLoop(0x37, NULL);
                    if (critidx >= 0) {
                        tpos[0] = CINSTP(critidx)->objgrp.worldmat[3][0] - pp->objgrp.worldmat[3][0];
                        tpos[1] = CINSTP(critidx)->objgrp.worldmat[3][1] - pp->objgrp.worldmat[3][1];
                        tpos[2] = CINSTP(critidx)->objgrp.worldmat[3][2] - pp->objgrp.worldmat[3][2];
                    } else if (enemy) {
                        tpos[0] = enemy->objgrp.worldmat[3][0] - pp->objgrp.worldmat[3][0];
                        tpos[1] = enemy->objgrp.worldmat[3][1] - pp->objgrp.worldmat[3][1];
                        tpos[2] = enemy->objgrp.worldmat[3][2] - pp->objgrp.worldmat[3][2];
                    } else {
                        tpos[0] = npos[0] - pp->objgrp.worldmat[3][0];
                        tpos[1] = npos[1] - pp->objgrp.worldmat[3][1];
                        tpos[2] = npos[2] - pp->objgrp.worldmat[3][2];
                    }
                    /* unsure: fx is not checked for -1 in the original either */
                    CreateDirMatrix(Effects[fx].node->mat, tpos, NULL);
                    GetWorldMat(pp->lhand, tmat, NULL);
                    Effects[fx].node->mat[3][0] = tmat[3][0];
                    Effects[fx].node->mat[3][1] = tmat[3][1];
                    Effects[fx].node->mat[3][2] = tmat[3][2];
                }
            } else if (paction == P_SHOVE && enemyidx >= 0 && !isboss) {
                PlayerDamageEnemy(pp, enemyidx, 3.0f, DMG_KNOCKDOWN, npos, 0, 1.0f);
            } else if ((dmotion == PMOTION_WALK || dmotion == PMOTION_RUN) &&
                       !pp->attack_btn_hit &&
                       !(paction >= P_ATTACK_QUICK && paction <= P_LAST_ATTACK) &&
                       pctl->autoattack) {
                /* auto attack whatever is in reach */
                if ((enemyidx >= 0 && (!isboss || BossType == 0x25 || BossType == 0x29)) ||
                    (tgtitem && ITEMINFO(tgtitem)->type == 3 && tgtitem->armor >= 0)) {
                    dmotion = PMOTION_ATTACK_QUICK;
                    autoattack = 1;
                    attdistadd = 0;
                    goto special;
                }
            }
        }
    }
    if (dmotion >= PMOTION_STUN)
        goto attacks_done;

special:
    /* line 2022: a special action asked for elsewhere */
    if (pp->specialaction == 2)
        dmotion = PMOTION_DEATHSUCK;
    else if (pp->specialaction == 3)
        dmotion = PMOTION_STUN2;
    else if (pp->specialaction == 1 && !SecretWorld)
        dmotion = PMOTION_PICKUP;
    else
        goto attacks_done;
    pp->specialaction = 0;

attacks_done:
    /* line 2034: the turbo power bar */
    if (pp->attack_type < 11) {
        if (paction == P_SHOVE) {
            pp->power = pp->power - SPF * 20.0;
            if (pp->power < 0)
                pp->power = 0;
        } else if (!(paction >= P_DEFEND2 && paction < P_SHOVE)) {
            /* unsure: the range is empty as compiled, so this always runs */
            if (pp->power < 100.0) {
                if (AuxLevels & 0x10)
                    pp->power = SPF * 15.0 + pp->power;
                else
                    pp->power = (SPF + SPF) + pp->power;
            }
            if (pp->power >= 100.0) {
                if (lbl_00BDA700 >= 15)
                    NewHelp(0x6e, pp->index, pp->objgrp.attn_pos);
                pp->power = 100.0f;
            } else if (pp->power >= 40.0 && NumActivePlayers > 1 && lbl_00BDA700 >= 15) {
                NewHelp(0x6f, pp->index, pp->objgrp.attn_pos);
            }
        }
    }

    /* line 2057: walk before running */
    if (dmotion == PMOTION_WALK) {
        pp->movetime += SPF;
    } else if (dmotion == PMOTION_RUN) {
        if (pp->movetime < 0.1 && BossType < 0)
            dmotion = PMOTION_WALK;
        pp->movetime += SPF;
    } else {
        pp->movetime = 0;
    }

    if (BossType >= 0 && BossIndex >= 0 && GoodWizard <= 1 && BossIsDead &&
        !(pp->anim_flag & 0x800))
        dmotion = PMOTION_VICTORY;

set_pmotion:
    /* line 2075 */
    pp->pmotion = dmotion;
    if (pp->quest_item >= 2)
        dmotion = PMOTION_READY;
    else if (dmotion == PMOTION_ATTACK_POWER)
        attdistadd = 0;

    if (AuxLevels & 0x40) {
        if (joystickmag != 0)
            attdist = attdistadd + attrad + 1.0;
        else
            attdist = 0;
    }
    d = attdistadd + attrad;
    if (attdist < d + 1.0)
        pp->attack_target |= 1;
    else if (attdist < d + 2.0)
        pp->attack_target |= 4;
    else
        pp->attack_target |= 8;

    /* line 2095: a powerup's own attack */
    if (autoattack == 0) {
        if (pp->atts.special & 0x1000)
            satt = P_BREATHE;
        else if (pp->atts.special & 0x2000)
            satt = P_BREATHE;
        else if (pp->atts.special & 0x8000)
            satt = P_FIREL;
        else if (pp->atts.special & 0x4000)
            satt = P_FIRER;
        else if (pp->atts.damagetype & 0x100000)
            satt = P_SSHOT;
        else if (pp->atts.damagetype & 0x10000000)
            satt = P_HAMMER;
        else if (pp->atts.special & 0x70)
            satt = P_BREATHE;
        else
            satt = 0;
    } else {
        satt = 0;
    }

    /* line 2113: the action for the motion */
    switch (dmotion) {
    case PMOTION_VICTORY:
        pp->daction = P_VICTORY;
        break;
    case PMOTION_GRABBED:
        pp->daction = P_GRABBED;
        break;
    case PMOTION_STUCK:
        pp->daction = P_STUCK;
        break;
    case PMOTION_PICKUP:
        pp->daction = P_PICKUP;
        break;
    case PMOTION_DEATHSUCK:
        pp->daction = P_DEATHGRAB;
        break;
    case PMOTION_SHOVE:
        pp->daction = P_SHOVE;
        break;
    case PMOTION_DEFEND:
        pp->daction = P_DEFEND1;
        break;
    case PMOTION_DEFENDL:
        pp->daction = P_DEFENDL;
        break;
    case PMOTION_DEFENDR:
        pp->daction = P_DEFENDR;
        break;
    case PMOTION_DEFENDB:
        pp->daction = P_DEFENDB;
        break;
    case PMOTION_DEFENDF:
        pp->daction = P_DEFENDF;
        break;
    case PMOTION_STRAFE_WLKF:
        pp->daction = P_STRAFE_WLKF;
        break;
    case PMOTION_STRAFE_WLKB:
        pp->daction = P_STRAFE_WLKB;
        break;
    case PMOTION_STRAFE_WLKL:
        pp->daction = P_STRAFE_WLKL;
        break;
    case PMOTION_STRAFE_WLKR:
        pp->daction = P_STRAFE_WLKR;
        break;
    case PMOTION_STRAFE_ATKF:
        if (satt)
            pp->daction = satt;
        else
            pp->daction = P_STRAFE_ATKF;
        break;
    case PMOTION_STRAFE_ATKB:
        if (satt)
            pp->daction = satt;
        else
            pp->daction = P_STRAFE_ATKB;
        break;
    case PMOTION_STRAFE_ATKL:
        if (satt)
            pp->daction = satt;
        else
            pp->daction = P_STRAFE_ATKL;
        break;
    case PMOTION_STRAFE_ATKR:
        if (satt)
            pp->daction = satt;
        else
            pp->daction = P_STRAFE_ATKR;
        break;
    case PMOTION_COMBO_PASSIVE:
        /* line 2185: the partner's class picks the combo */
        if (pp->partner == NULL) {
            pp->daction = 0;
            break;
        }
        switch (pp->partner->type) {
        case 0:
            pp->daction = P_COMBO_WAR1;
            break;
        case 1:
            pp->daction = P_COMBO_VAL;
            break;
        case 2:
            pp->daction = P_COMBO_WIZ;
            break;
        case 3:
            pp->daction = P_COMBO_ARC;
            break;
        case 4:
            pp->daction = P_COMBO_DWF1;
            break;
        case 5:
            pp->daction = P_COMBO_KNI;
            break;
        case 6:
            pp->daction = P_COMBO_SOR;
            break;
        case 7:
            pp->daction = P_COMBO_JES;
            break;
        default:
            pp->daction = 0;
            break;
        }
        break;
    case PMOTION_COMBO_PASSIVE2:
        if (pp->partner == NULL) {
            pp->daction = 0;
            break;
        }
        if (pp->partner->type == 0)
            pp->daction = P_COMBO_WAR2;
        else
            pp->daction = (pp->partner->type == 4) ? P_COMBO_DWF2 : 0;
        break;
    case PMOTION_COMBO_ACTIVE:
        pp->daction = P_COMBO_ACTIVE1;
        pp->powsub = 50.0f;
        break;
    case PMOTION_COMBO_ACTIVE2:
        pp->daction = P_COMBO_ACTIVE2;
        break;
    case PMOTION_ATTACK_POWER:
        /* line 2232: turbo attacks, by the power they cost */
        if (pp->atts.special & 0x400) {
            if (pp->power >= 40.0) {
                pp->powsub = 40.0f;
                pp->daction = P_BREATHE;
            }
        } else if (pp->power >= 100.0) {
            pp->daction = P_ATTACK_PWRC;
            pp->powsub = 100.0f;
        } else if (pp->power >= 40.0) {
            pp->daction = P_ATTACK_PWRB;
            pp->powsub = 40.0f;
        }
        break;
    case PMOTION_ATTACK_SLOW:
        /* line 2264 */
        if (satt) {
            pp->daction = satt;
        } else if (!autoattack && (pp->atts.damagetype & 0x480000)) {
            pp->daction = P_THROWQ;
        } else if (pp->attack_count && joystickmag != 0 && (pp->attack_target & 5)) {
            pp->daction = P_ATTACK_SLOW;
        } else if ((pp->attack_target & 4) && !lowattack && joystickmag != 0) {
            d = faceang - pang;
            pp->attack_dang = d;
            if (d > PI)
                d -= PI2;
            else if (d <= -PI)
                d += PI2;
            pp->attack_dang = d;
            pp->daction = P_ATTACK_STEP;
        } else if (pp->attack_target & 1) {
            pp->daction = lowattack ? P_ATTACK_LOW : P_ATTACK_SLOW;
        } else if (autoattack) {
            pp->daction = lowattack ? P_ATTACK_LOW : P_ATTACK_SLOW;
        } else {
            pp->daction = P_ATTACK_PWRA_THROW;
        }
        break;
    case PMOTION_ATTACK_QUICK:
        /* line 2308 */
        if (satt) {
            pp->daction = satt;
        } else if ((pp->attack_target & 4) && !lowattack && joystickmag != 0) {
            d = faceang - pang;
            pp->attack_dang = d;
            if (d > PI)
                d -= PI2;
            else if (d <= -PI)
                d += PI2;
            pp->attack_dang = d;
            pp->daction = P_ATTACK_STEP;
        } else if ((pp->attack_target & 1) || autoattack) {
            pp->daction = lowattack ? P_ATTACK_KICK : P_ATTACK_QUICK;
        } else {
            pp->daction = P_THROWQ;
        }
        break;
    case PMOTION_MAGIC:
    case PMOTION_MAGIC_THROW:
    case PMOTION_MAGIC_SHIELD:
        /* line 2331 */
        if (pp->numpotions == 0 && !(Options.unlimited & 2)) {
            /* no potions: say so and keep moving */
            NewHelp(6, pp->index, pp->objgrp.attn_pos);
            if (pctl->joymag > 0.75)
                dmotion = PMOTION_RUN;
            else if (pctl->joymag > 0)
                dmotion = PMOTION_WALK;
            else
                dmotion = PMOTION_READY;
            goto move_action;
        }
        if (dmotion == PMOTION_MAGIC_THROW) {
            pp->daction = P_THROW_MAGIC;
        } else {
            pp->daction = P_USE_MAGIC;
            if (dmotion == PMOTION_MAGIC_SHIELD)
                pp->start_magic |= 2;
        }
        break;
    case PMOTION_READY:
    case PMOTION_WALK:
    case PMOTION_RUN:
    move_action:
        /* line 2355 */
        if (fqdist(dpos[0], dpos[2]) > 0.01 && (pp->anim_flag & 8)) {
            pp->daction = P_PUSHED;
            faceang = atan2(dpos[0], dpos[2]);
        } else if (knockback == 3) {
            pp->daction = P_SPIKE_HIT;
            faceang = kbyaw;
        } else if (knockback) {
            pp->daction = P_HIT_REACT;
            faceang = kbyaw;
        } else if (dmotion == PMOTION_RUN) {
            pp->daction = P_RUN;
        } else {
            pp->daction = (dmotion == PMOTION_WALK) ? P_WALK : 0;
        }
        break;
    case PMOTION_STUN:
        pp->daction = (knockback == 3) ? P_SPIKE_HIT : P_STUN_REACT;
        break;
    case PMOTION_STUN2:
        pp->daction = P_DEATH_REACT;
        break;
    case PMOTION_KNOCKBACK:
        pp->daction = P_KNOCKBACK;
        faceang = kbyaw;
        break;
    case PMOTION_KNOCKDOWN:
        pp->daction = P_FALL_DOWN;
        faceang = kbyaw;
        break;
    case PMOTION_KNOCKDOWN_FWD:
        pp->daction = P_FALL_DOWN_FWD;
        faceang = kbyaw;
        break;
    case PMOTION_WHIRLWIND:
        pp->daction = P_WHIRLWIND;
        faceang = kbyaw;
        break;
    default:
        pp->daction = 0;
        break;
    }

    /* line 2402: the quest (legend) weapon against the boss */
    if (pp->quest_item && BossType >= 0) {
        if (QuestWeaponSfx < 0 && pp->quest_item < 4) {
            if (BossType >= 0x22 && BossType <= 0x27) {
                QuestWeaponSfx = StartFXSub(0x5c, NULL, 999999.0f, 0, 0x800);
                if (QuestWeaponSfx >= 0) {
                    MBTreeSetAmbientAdd(Effects[QuestWeaponSfx].node, 0x1ff, 1);
                    SfxSetParent(QuestWeaponSfx, pp->rhand);
                    pp->weapspecial = Effects[QuestWeaponSfx].node;
                }
            } else {
                tpos[0] = 0;
                tpos[1] = 8.0f;
                tpos[2] = 0;
                QuestWeaponSfx = StartFXSub(0x5c, tpos, 999999.0f, 0, 0x880);
                if (QuestWeaponSfx >= 0) {
                    MBTreeSetAmbientAdd(Effects[QuestWeaponSfx].node, 0x1ff, 1);
                    SfxSetParent(QuestWeaponSfx, pp->objgrp.node);
                }
            }
        }
        if (pp->quest_item == 2) {
            fx = StartComboFX(pp->objgrp.attn_pos, pp->plyr_color, pp->plyr_color);
            if (fx >= 0)
                Effects[fx].atree.animinfo.animscale = 0.333f;
            pp->quest_item = 3;
            pp->timer.move = 60;
            AudioLegendItem(0, pp->objgrp.attn_pos);
        }
        if (pp->quest_item == 3 && pp->timer.move <= 0) {
            pp->quest_item = 4;
            AudioLegendItem(1, pp->objgrp.attn_pos);
        }
        if (pp->quest_item >= 4 && !(pp->attack_flag & ~1)) {
            /* swing it */
            switch (BossType) {
            case 0x24:
            case 0x25:
                if (pp->action != P_SSHOT) {
                    pp->daction = P_SSHOT;
                    pp->action = 0;
                }
                break;
            case 0x22:
            case 0x23:
            case 0x26:
            case 0x27:
                if (pp->action != P_ATTACK_PWRA_THROW && pp->action != P_ATTACK_PWRA_THROW_R) {
                    pp->daction = P_ATTACK_PWRA_THROW;
                    pp->action = 0;
                }
                break;
            default:
                if (pp->action != P_USE_MAGIC && pp->action != P_MAGIC_RELEASE) {
                    pp->daction = P_USE_MAGIC;
                    pp->action = 0;
                }
                break;
            }
        }
    }

    DoPlayerAction(pp);

    /* line 2463: the quest weapon strikes */
    if (pp->quest_item >= 4) {
        UpdatePlayerShadow(pp, pp->objgrp.worldmat);
        if (pp->attack_flag & ~1) {
            int ptexidx = -1;
            float speed = 0;
            float amt = 0;
            float weight = 0;
            float rad = 2.0f;
            float pyrvel[3];
            struct mbnode *tnode = NULL;
            int fxflags = 0;
            struct mbnode *ps;

            fx = -1;
            if (BossType >= 0x22 && (BossType <= 0x27 || BossType == 0x29)) {
                if (QuestWeaponSfx >= 0) {
                    QuestWeaponSfx = DeleteEffect(QuestWeaponSfx, 1);
                    pp->weapspecial = NULL;
                }
            }
            pp->quest_item = 0;
            pp->attack_flag = 0;
            AudioLegendItem(2, pp->objgrp.attn_pos);
            pyrvel[0] = 0;
            pyrvel[1] = 0;
            pyrvel[2] = 0;
            switch (BossType) {
            case 0x22:
                tnode = BossCritInst->root;
                pyrvel[0] = 12.566371f;
                pyrvel[1] = 0;
                pyrvel[2] = 1.5707964f;
                amt = BossCritInst->health * 0.1;
                speed = 20.0f;
                ptexidx = MBOX_FindTexture(lbl_00124E44, NULL);
                break;
            case 0x23:
                tnode = BossCritInst->child->child->headnode;
                while (tnode->child)
                    tnode = tnode->child;
                pyrvel[0] = 12.566371f;
                pyrvel[1] = 0;
                pyrvel[2] = 1.5707964f;
                amt = BossCritInst->child->child->health * 1.5;
                speed = 20.0f;
                ptexidx = MBOX_FindTexture(lbl_00124E28, NULL);
                break;
            case 0x24:
                tpos[0] = BossCritInst->objgrp.attn_pos[0];
                tpos[1] = BossCritInst->objgrp.attn_pos[1];
                tpos[2] = BossCritInst->objgrp.attn_pos[2];
                amt = BossCritInst->health * 0.1;
                speed = 20.0f;
                weight = 5.0f;
                rad = 5.0f;
                break;
            case 0x25:
                tpos[0] = 0;
                tpos[1] = 0;
                tpos[2] = 5.0f;
                fx = StartFXSub(0x5d, tpos, 0, 0, 0x80880);
                if (fx >= 0) {
                    SfxSetParent(fx, pp->objgrp.node);
                    SfxSetMorph(fx, 0x5a, 0, 3.0f);
                }
                MBTreeSetColor(BossCritInst->objgrp.node, 0xff40ff40, 1);
                MBTreeSetFlags(BossCritInst->objgrp.node, 8, 1);
                BossCritInst->objgrp.node->scale[0] = 0.8f;
                BossCritInst->objgrp.node->scale[1] = 0.8f;
                BossCritInst->objgrp.node->scale[2] = 0.8f;
                amt = BossCritInst->health * 0.1;
                CritterDamage((char *)BossCritInst, amt, pp->index, 0, NULL, NULL, 0);
                BossCritInst->maxfballtime = 0.5f;
                break;
            case 0x26:
                tnode = BossCritInst->eyenode;
                amt = BossCritInst->health * 0.1;
                speed = 20.0f;
                fxflags = 0x20000;
                ptexidx = MBOX_FindTexture(lbl_00124E44, NULL);
                break;
            case 0x27:
                tpos[0] = BossCritInst->initpos[0];
                tpos[1] = BossCritInst->initpos[1];
                tpos[2] = BossCritInst->initpos[2] + 85.0;
                tpos[1] = tpos[1] - 5.0;
                tpos[0] = tpos[0] - 7.0;
                fx = StartFXSub(0x5a, tpos, 0, 0, 0x80000);
                if (fx >= 0) {
                    SfxSetMorph(fx, 0x5b, 0, 30.0f);
                    MBTreeSetAmbientAdd(Effects[fx].node, 0x1ff, 1);
                    QuestWallSfx = fx;
                }
                amt = BossCritInst->health * 0.1;
                CritterDamage((char *)BossCritInst, amt, pp->index, 0, NULL, NULL, 0);
                BossCritInst->maxfballtime = 0.5f;
                tpos[0] = BossCritInst->initpos[0];
                tpos[1] = BossCritInst->initpos[1];
                tpos[1] = tpos[1] + 10.0;
                tpos[2] = BossCritInst->initpos[2];
                speed = 20.0f;
                weight = 10.0f;
                break;
            case 0x28:
                tpos[0] = BossCritInst->initpos[0];
                tpos[1] = BossCritInst->initpos[1];
                tpos[2] = BossCritInst->initpos[2] + 10.0;
                tpos[1] = tpos[1] - 5.0;
                fx = StartFXSub(0x5d, tpos, 0, 0, 0x880);
                if (fx >= 0) {
                    SfxSetMorph(fx, 0x5a, 0, 30.0f);
                    QuestWallSfx = fx;
                }
                amt = BossCritInst->health * 0.1;
                CritterDamage((char *)BossCritInst, 500.0f, pp->index, 0, NULL, NULL, 0);
                BossCritInst->maxfballtime = 0.25f;
                break;
            case 0x29:
                tpos[0] = BossCritInst->initpos[0];
                tpos[1] = BossCritInst->initpos[1];
                tpos[2] = BossCritInst->initpos[2];
                fx = StartFXSub(0x5d, tpos, 0, 0, 0x1000000);
                if (fx >= 0)
                    SfxSetMorph(fx, 0x5a, 0, 5.0f);
                amt = BossCritInst->health * 0.25;
                CritterDamage((char *)BossCritInst, amt, pp->index, 0, NULL, NULL, 0);
                break;
            case 0x2a:
                tpos[0] = BossCritInst->initpos[0];
                tpos[1] = BossCritInst->initpos[1];
                tpos[2] = BossCritInst->initpos[2] + 3.0;
                tpos[1] = tpos[1] + 17.0;
                fx = StartFXSub(0x5d, tpos, 0, 0, 0x880);
                if (fx >= 0) {
                    SfxSetMorph(fx, 0x5a, 0, 30.0f);
                    QuestWallSfx = fx;
                }
                amt = BossCritInst->health * 0.1;
                CritterDamage((char *)BossCritInst, amt, pp->index, 0, NULL, NULL, 0);
                BossCritInst->maxfballtime = 0.1f;
                break;
            }

            /* line 2590: a projectile at the boss */
            if (speed > 0) {
                if (tnode == NULL) {
                    tdir[0] = tpos[0] - pp->objgrp.attn_pos[0];
                    tdir[1] = tpos[1] - pp->objgrp.attn_pos[1];
                    tdir[2] = tpos[2] - pp->objgrp.attn_pos[2];
                    NormalVector(tdir);
                    tpos[0] = tdir[0] + pp->objgrp.attn_pos[0];
                    tpos[1] = tdir[1] + pp->objgrp.attn_pos[1] + 2.0;
                    tpos[2] = tdir[2] + pp->objgrp.attn_pos[2];
                    fxflags |= 8;
                    fx = StartFXSub(0x5d, tpos, 6.0f, fxflags, 0);
                    tdir[0] = tdir[0] * speed;
                    tdir[1] = tdir[1] * speed;
                    tdir[2] = tdir[2] * speed;
                    SfxSetPhysics(fx, tdir, pyrvel, weight, rad);
                } else {
                    tpos[0] = pp->objgrp.worldmat[2][0] + pp->objgrp.attn_pos[0];
                    tpos[1] = pp->objgrp.attn_pos[1] + pp->objgrp.worldmat[2][1] + 2.0;
                    tpos[2] = pp->objgrp.attn_pos[2] + pp->objgrp.worldmat[2][2];
                    fxflags |= 8;
                    fx = StartFXSub(0x5d, tpos, 6.0f, fxflags, 0);
                    SfxSetPhysics(fx, NULL, pyrvel, 0, rad);
                    SfxSetHitTarget(fx, tnode, speed);
                }
                SfxSetDamage(fx, amt, 0, 0, 0, pp->index);
            }
            if (fx >= 0) {
                MBTreeSetAmbientAdd(Effects[fx].node, 0x1ff, 1);
                if (ptexidx >= 0) {
                    ps = MBNewPsysDefault(unitmat, Effects[fx].node, 0, 1);
                    if (ps) {
                        MBTreeSetFlags(ps, 0x880, 1);
                        MBPsysSetPTime(ps, 0.5f, 0.5f);
                        MBPsysSetPParm(ps, 3, 1.0f, 1.0f, 1.0f, 0);
                        MBPsysSetPParm(ps, 4, 2.0f, 2.0f, 2.0f, 2.0f);
                        MBPsysSetPTex(ps, ptexidx);
                        MBPsysSetERate4(ps, 30.0f, 30.0f, 30.0f, 30.0f);
                        MBPsysSetETime(ps, 3.0f, 0.034f);
                        MBPsysSetPSpeed(ps, 1.0f);
                    }
                }
            }
        }
        /* line 2625 */
        pp->faceang = faceang;
        pp->pyr[1] = faceang;
        CreateYPRMatrix(pp->objgrp.worldmat, pp->pyr);
        pp->anim_flag |= 1;
        goto partners;
    }
    if (pp->anim_flag & 0x20) {
        UpdatePlayerShadow(pp, pp->objgrp.worldmat);
        goto partners;
    }

    /* line 2640: auto-aim turns an attack with no stick input */
    if (pp->attack_type > 0 && pp->attack_type < 11 && pp->attack_type != 7 &&
        !(pctl->levels & 0x5000) && pctl->autoaim) {
        if (joymag == 0 && pctl->firemag == 0)
            faceang = atan2(attdir[0], attdir[2]);
    }
    npos[0] = ppos[0] + dpos[0];
    npos[1] = ppos[1] + dpos[1];
    npos[2] = ppos[2] + dpos[2];

    /* line 2648: the fire shield */
    if (pp->attack_flag & 0x2000000) {
        fx = StartFXSub(0x1c, NULL, 0, 0x2a, 0x880);
        SfxSetParent(fx, pp->objgrp.node);
        SfxSetDamage(fx, 100.0f, DMG_KNOCKDOWN, 35.0f, 0.1f, pp->index + 1);
        pp->attack_flag &= ~0x2000000;
        PlayerUsePowerup(pp, 5, 0x10000000, 1.0f);
        ShakeCamera(0, 0, 30, 0.3f, 200);
        AudioFireShield(pp->index);
    }

    /* line 2657: breath and horn powerups */
    if (pp->attack_flag & 0x1000000) {
        if (pp->atts.special & 0x3000) {
            fx = StartFXSub(0x38, NULL, 0, 0x2a, 0x800);
            SfxSetDamage(fx, 50.0f, 0x21, 20.0f, 0, pp->index + 1);
            if (pp->atts.special & 0x1000)
                AudioHorn(pp->index);
            else
                AudioMask(pp->index);
        } else if (pp->atts.special & 0x410) {
            fx = StartFXSub(0x34, NULL, 0, 0x2a, 0x800);
            SfxSetDamage(fx, 40.0f, 0x21, 20.0f, 0, pp->index + 1);
            AudioPlayerBreath(pp->index);
        } else if (pp->atts.special & 0x20) {
            fx = StartFXSub(0x35, NULL, 0, 0x2a, 0x800);
            SfxSetDamage(fx, 40.0f, 0x24, 20.0f, 0, pp->index + 1);
            AudioPlayerBreath(pp->index);
        } else if (pp->atts.special & 0x40) {
            fx = StartFXSub(0x36, NULL, 0, 0x2a, 0x800);
            SfxSetDamage(fx, 40.0f, 0x22, 20.0f, 0, pp->index + 1);
            AudioPlayerBreath(pp->index);
        } else {
            fx = -1;
        }
        if (fx >= 0) {
            if ((pp->atts.special & 0x400) && pp->special_anim.root) {
                struct anode *an;

                an = AtreeFindMbidxNode(pp->special_anim.root,
                                        MBOX_FindObject_Sub(lbl_00124E50, powerup_model,
                                                            powerup_model, 1));
                if (an)
                    SfxSetParent(fx, an->node);
                pp->power = pp->power - pp->powsub;
                pp->powsub = 0;
                AudioPlayerTurbo(pp->index, 0, 0);
            } else {
                SfxSetParent(fx, pp->head);
            }
            Effects[fx].mindp = 0.866f;
            PlayerUsePowerup(pp, 9, 0x70, 1.0f);
        }
        pp->attack_flag &= ~0x1000000;
    }

    /* line 2690: the familiar's fireball */
    facedir[0] = sin(pang);
    facedir[1] = 0;
    facedir[2] = cos(pang);
    if (pp->attack_flag & 0x10000000) {
        if ((pp->atts.special & 0x80) || pp->familiar.root) {
            float tdir2[3];
            float weight;

            tdir[0] = pp->objgrp.node->scale[0] * PlayerData[pp->index]->fam_proj_offset[0];
            tdir[1] = pp->objgrp.node->scale[1] * PlayerData[pp->index]->fam_proj_offset[1];
            tdir[2] = pp->objgrp.node->scale[2] * PlayerData[pp->index]->fam_proj_offset[2];
            MulVecMat4(tdir, tpos, pp->objgrp.worldmat);
            tdir[0] = attdir[0];
            tdir[1] = attdir[1];
            tdir[2] = attdir[2];
            if (BossType >= 0) {
                d = GetAttackDir(pp, facedir, tdir, attdist, 0.03f, pp->atts.damagetype,
                                 enemyidx, tgtitem);
                weight = 0;
                tdir2[0] = tdir[0] * d;
                tdir2[1] = tdir[1] * d;
                tdir2[2] = tdir[2] * d;
                CalcTargetDir(tdir2, 50.0f, 0.02f, 0, 0);
            } else {
                d = GetAttackDir(pp, facedir, tdir, attdist, 0.03f, pp->atts.damagetype,
                                 enemyidx, tgtitem);
                weight = 10.0f;
                tdir2[0] = tdir[0] * d;
                tdir2[1] = tdir[1] * d;
                tdir2[2] = tdir[2] * d;
                CalcTargetDir(tdir2, 50.0f, 0.02f, 10.0f, -0.5f);
            }
            if (pp->atts.special & 0x80)
                StartFamiliarFireBall(4, pp->index, tpos, tdir2, 35.0f, 10.0f, weight);
            else
                StartFamiliarFireBall(pp->index, pp->index, tpos, tdir2, 35.0f,
                                      (pp->lv - 25) * 0.1 + 2.5, weight);
        }
        pp->attack_flag &= ~0x10000000;
    }

    /* line 2718: a melee hit lands */
    if (pp->attack_flag & 0xff) {
        if (pp->attack_flag & 0xfe) {
            float dmgamt = pp->atts.fight;
            int dmgtype = pp->atts.damagetype;

            if (pp->colitem == NULL && pctl->joymag == 0) {
                d = pp->rad + pp->rad;
                tpos[0] = facedir[0] * d + ppos[0];
                tpos[1] = facedir[1] * d + ppos[1];
                tpos[2] = facedir[2] * d + ppos[2];
                PlayerCollideItems(pp, ppos, tpos, NULL, prad, phheight, 0, NULL);
            }
            attdist = PlayerGetTarget(pp, npos, facedir, attdir, &enemyidx, &tgtitem);
            if (enemyidx >= 0x10000) {
                critidx = enemyidx & 0xffff;
                enemy = NULL;
            } else {
                critidx = -1;
                if (enemyidx >= 0)
                    enemy = &enemies[enemyidx];
                else
                    enemy = NULL;
            }
            if (pp->attack_flag & 0xf0) {
                /* a turbo hit */
                dmgamt = dmgamt * 3.0;
                pp->power = pp->power - pp->powsub;
                pp->powsub = 0;
                dmgtype |= DMG_KNOCKDOWN;
            } else if (pp->attack_flag & 4) {
                dmgtype |= DMG_KNOCKBACK;
                dmgamt = dmgamt + dmgamt;
            } else if ((pp->attack_flag & 8) && enemy && enemy->hht <= 2.0) {
                dmgtype |= DMG_KNOCKDOWN;
            }
            d = prad + 2.0;
            npos[0] = facedir[0] * d + ppos[0];
            npos[1] = facedir[1] * d + ppos[1];
            npos[2] = facedir[2] * d + ppos[2];
            if (attdist < d) {
                if (enemyidx >= 0) {
                    if (critidx >= 0) {
                        tpos[0] = CINSTP(critidx)->objgrp.coll_pos[0];
                        tpos[1] = CINSTP(critidx)->objgrp.coll_pos[1];
                        tpos[2] = CINSTP(critidx)->objgrp.coll_pos[2];
                    } else {
                        tpos[0] = enemy->objgrp.coll_pos[0];
                        tpos[1] = enemy->objgrp.coll_pos[1];
                        tpos[2] = enemy->objgrp.coll_pos[2];
                    }
                    if (!FastWallCollide(ppos, tpos, NULL, 0)) {
                        int r;

                        r = PlayerDamageEnemy(pp, enemyidx, dmgamt, dmgtype, npos, 1, 0);
                        if (enemy == NULL || enemy->hht <= 2.0) {
                            pp->close_kill_count += r ? 3 : 1;
                            pp->close_kill_time = Time;
                        }
                    }
                } else if (tgtitem) {
                    PlayerDamageItem(pp, tgtitem, dmgamt, dmgtype);
                } else if (GamePrefs.multiplayer == 2) {
                    PlayerDamagePlayer(pp, facedir, dmgamt, dmgtype);
                }
            }
        }
        if (pp->attack_flag & 1) {
            pp->attack_start_time = Time;
            if (pp->atts.special & 0x400)
                pp->attack_flag |= 0x20000000;
        }
        pp->attack_flag &= ~0xff;
    }

    /* line 2793: a missile attack */
    if (pp->attack_flag & 0xff00) {
        int mdmgtype = pp->atts.damagetype;
        int offsetflag = 1;
        float mpower;
        float dtime;

        if (pp->attack_flag & 0x6000) {
            dtime = 0.06f;
            offsetflag = 0;
            mpower = 1.0f;
        } else if (pp->attack_flag & 0x1000) {
            mdmgtype |= 0x2000010;
            dtime = 0.06f;
            mpower = 2.0f;
            offsetflag = 2;
        } else if (pp->attack_flag & 0x800) {
            dtime = 0;
            if (PlayerUsePowerup(pp, 5, 0x100000, 1.0f)) {
                mpower = 1.5f;
                if (BossType < 0)
                    mpower = 2.0f;
                mdmgtype |= 0x100000;
            } else {
                mpower = 1.0f;
            }
            offsetflag = 0;
        } else {
            dtime = Time - pp->attack_start_time - 0.27;
            if (dtime < 0)
                dtime = 0;
            if (dtime > 0.1)
                dtime = 0.1f;
            mpower = 1.0f;
        }
        attdist = GetAttackDir(pp, facedir, attdir, attdist, dtime, mdmgtype, enemyidx, tgtitem);
        PlayerStartMissile(pp, attdir, attdist, mpower, mdmgtype, offsetflag);
        if (pp->atts.special & 0x8000)
            AudioGauntletL(pp->index);
        else if (pp->atts.special & 0x4000)
            AudioGauntletR(pp->index);
        else
            AudioThrowWeapon(pp->index);
        pp->attack_flag &= ~0xff00;
        pp->attack_flag |= 0x10000000;
    }

    /* line 2842: the magic glow in the hand */
    if (pp->attack_flag & 0x10000) {
        fx = StartMagicPlayerFX(lbl_0014E320);
        if (fx >= 0) {
            if (pp->lhand)
                MBNodeSetParent(Effects[fx].node, pp->lhand);
            MBTreeSetFlags(Effects[fx].node, 0x4000000, 0);
        }
        pp->attack_flag &= ~0x10000;
    }

    /* line 2851: cast magic */
    if (pp->attack_flag & 0x60000) {
        if (pp->quest_item == 0 && (lbl_00BD4B20 <= 0 || lbl_00BD4B20 >= 5)) {
            int magtype;

            if (pp->attack_flag & 0x40000) {
                magtype = ((pctl->levels >> 16) & 1) | 2;
            } else if (pp->start_magic & 2) {
                magtype = 1;
                AudioTurboDefense(pp->index);
            } else {
                magtype = 0;
            }
            if (pp->numpotions > 0) {
                pp->numpotions--;
                start_magic(pp->index, pp->objgrp.worldmat[3], 1.0f,
                            pp->potion_type[pp->numpotions], magtype);
            } else {
                start_magic(pp->index, pp->objgrp.worldmat[3], 1.0f, 0, magtype);
            }
            pp->start_magic = 0x80;
        }
        pp->attack_flag &= ~0x60000;
    }

    /* line 2876: move */
    pp->prevpos[0] = pp->objgrp.worldmat[3][0];
    pp->prevpos[1] = pp->objgrp.worldmat[3][1];
    pp->prevpos[2] = pp->objgrp.worldmat[3][2];
    pp->objgrp.worldmat[3][0] = dpos[0] + pp->objgrp.worldmat[3][0];
    pp->objgrp.worldmat[3][1] = dpos[1] + pp->objgrp.worldmat[3][1];
    pp->objgrp.worldmat[3][2] = dpos[2] + pp->objgrp.worldmat[3][2];
    if (dpos[2] * dpos[2] + dpos[1] * dpos[1] + dpos[0] * dpos[0] > 0.0001)
        pp->anim_flag |= 1;

    /* line 2890: turn */
    if (reflectfaceang && pp->timer.reflect <= 0) {
        /* bounced off something: turn away from it */
        if (reflectfaceang == 2) {
            NormalVector2D(reflectnorm);
            ReflectVector2D(pp->objgrp.worldmat[2], reflectnorm, tpos);
            nang = atan2(tpos[0], tpos[2]);
        } else {
            nang = pp->faceang + 2.3561944905;
        }
        if (nang > PI)
            nang -= PI2;
        else if (nang <= -PI)
            nang += PI2;
        faceang = nang;
        pp->timer.reflect = 10;
        pp->faceang = faceang;
    } else {
        float maxturn = pp->turn_mul * SPF * 15.70796327;

        d = faceang - pang;
        if (d > PI)
            d -= PI2;
        else if (d <= -PI)
            d += PI2;
        if (d > maxturn)
            nang = pang + maxturn;
        else if (d < -maxturn)
            nang = pang - maxturn;
        else
            nang = faceang;
        if (dmotion == PMOTION_KNOCKBACK || dmotion == PMOTION_KNOCKDOWN)
            pp->faceang = faceang;
        else
            pp->faceang = nang;
    }
    if (fabs(pp->pyr[1] - nang) > 0.0001)
        pp->anim_flag |= 1;
    pp->pyr[1] = nang;
    CreateYPRMatrix(pp->objgrp.worldmat, pp->pyr);
    UpdatePlayerShadow(pp, pp->objgrp.worldmat);

    /* line 2923: levitation lifts the model */
    if (pp->atts.special & 1)
        pp->atree.root->node->mat[3][1] = pp->atree.root->data.anim->xpos[1] + 1.5;
    else
        pp->atree.root->node->mat[3][1] = pp->atree.root->data.anim->xpos[1];

    /* line 2929: footsteps */
    if (pp->step_flag & 3) {
        int surf;

        if (pp->watery > pp->floory)
            surf = 4;
        else if (pp->atts.armortype & 0x10000)
            surf = 3;
        else
            surf = ((signed char)pp->floor_surf & 8) >> 2;
        if (!(pp->atts.special & 1))
            AudioWalk(pp->index, (pp->step_flag & 2) >> 1, surf);
        pp->step_flag &= ~3;
    }

partners:
    /* line 2944: combo partner links */
    if ((pp->atts.special & 0x400) && pp->partner == NULL)
        ptype = -1;
    else
        ptype = pp->type;
    frame = pp->atree.animinfo.frame;
    if (pp->action >= P_COMBO_ACTIVE1 && pp->action <= P_COMBO_ACTIVE2 && pp->dpartner) {
        pp->partner = pp->dpartner;
        pp->partner->anim_flag |= 0x10;
        pp->partner->partner = pp;
        pp->power = pp->power - pp->powsub;
        pp->powsub = 0;
    }
    pp->dpartner = NULL;

    switch (ptype) {
    case 2:
    case 5:
    case 6:
    case 7:
        /* line 2974: the partner rides on this player */
        if (pp->action >= P_COMBO_ACTIVE1 && pp->action <= P_COMBO_ACTIVE2) {
            if (pp->partner && !(pp->partner->anim_flag & 0x20)) {
                PlayerSetParent(pp->partner, pp->dummy, NULL);
                break;
            }
            if (ptype != 7)
                break;
        }
        if (pp->partner && (pp->partner->anim_flag & 0x10)) {
            if (pp->partner->anim_flag & 0x20)
                PlayerUnsetParent(pp->partner, 1);
            pp->partner->anim_flag &= ~0x10;
            pp->partner->partner = NULL;
            pp->partner = NULL;
        }
        break;
    case 1:
    case 3:
        /* line 2999: this player rides on the partner */
        if (pp->action >= P_COMBO_ACTIVE1 && pp->action <= P_COMBO_ACTIVE2) {
            if (pp->partner && !(pp->anim_flag & 0x20)) {
                PlayerFacePlayer(pp->partner, pp, PI);
                PlayerSetParent(pp, pp->partner->dummy, NULL);
            }
            break;
        }
        if (pp->partner && (pp->partner->anim_flag & 0x10)) {
            if (pp->anim_flag & 0x20)
                PlayerUnsetParent(pp, 1);
            pp->partner->anim_flag &= ~0x10;
            pp->partner->partner = NULL;
            pp->partner = NULL;
        }
        break;
    case 0:
        /* line 3021: the warrior carries the partner, then throws */
        if (pp->action == P_COMBO_ACTIVE1 && frame < 30.0f) {
            if (pp->partner && !(pp->partner->anim_flag & 0x20)) {
                PlayerSetParent(pp->partner, pp->dummy, NULL);
                pp->partner->attack_start_time = Time;
            }
            break;
        }
        if (pp->partner == NULL)
            break;
        if (pp->partner->anim_flag & 0x10) {
            if (pp->partner->anim_flag & 0x20)
                PlayerUnsetParent(pp->partner, 0);
            pp->partner->anim_flag &= ~0x10;
            pp->partner->anim_flag |= 0x40;
            pp->timer.move = 0xf0;
        }
        if ((pp->partner->anim_flag & 0x40) && pp->timer.move <= 0) {
            pp->partner->anim_flag &= ~0x40;
            pp->partner->partner = NULL;
            pp->anim_flag &= ~0x80;
            pp->partner = NULL;
        }
        break;
    case 4:
        /* line 3056: the dwarf rides the partner */
        if (pp->action == P_COMBO_ACTIVE1) {
            if (pp->partner && !(pp->anim_flag & 0x20)) {
                PlayerFacePlayer(pp->partner, pp, PI);
                PlayerSetParent(pp, pp->partner->dummy, NULL);
                pp->anim_flag |= 0x80;
                pp->partner->attack_start_time = Time;
            }
            pp->timer.move = 0xf0;
            break;
        }
        if (pp->partner == NULL)
            break;
        if (pp->partner->anim_flag & 0x10) {
            pp->partner->anim_flag &= ~0x10;
            pp->partner->anim_flag |= 0x40;
        } else if ((pp->partner->anim_flag & 0x40) && pp->timer.move <= 0) {
            if (pp->anim_flag & 0x20)
                PlayerUnsetParent(pp, 0);
            pp->partner->anim_flag &= ~0x40;
            pp->anim_flag &= ~0x80;
            pp->partner->partner = NULL;
            pp->partner = NULL;
        }
        break;
    }

    /* line 3090: attack sounds and effects keyed to the animation frame */
    if (pp->quest_item < 2) {
        int sfx1 = -1;
        int sfx2 = -1;
        struct plyr_data *pd = PlayerData[pp->index];

        switch (pp->action) {
        case P_ATTACK_PWRA_CLOSE:
            sfx1 = pd->turboAclose;
            break;
        case P_ATTACK_PWRA_MED:
            sfx1 = pd->turboAstep;
            break;
        case P_ATTACK_360:
            sfx1 = pd->turboA360;
            break;
        case P_ATTACK_PWRA_LOW:
            sfx1 = pd->turboAlow;
            break;
        case P_ATTACK_PWRB:
            sfx1 = pd->turboB;
            break;
        case P_ATTACK_PWRC:
            sfx1 = pd->turboC1;
            sfx2 = pd->turboC2;
            break;
        case P_COMBO_ACTIVE1:
            sfx1 = pd->combo1;
            if (frame >= 0 && pp->prev_frame < 0) {
                if (pp->type == 4 || pp->type == 7) {
                    tpos[0] = pp->attn_offset[0] + pp->rootpos[0];
                    tpos[1] = pp->attn_offset[1] + pp->rootpos[1];
                    tpos[2] = pp->attn_offset[2] + pp->rootpos[2];
                    StartComboFX(tpos, pp->plyr_color, pp->partner->plyr_color);
                } else {
                    StartComboFX(pp->objgrp.attn_pos, pp->plyr_color, pp->partner->plyr_color);
                }
            }
            break;
        case P_COMBO_ACTIVE3:
            sfx1 = pd->combo2;
            break;
        case P_ATTACK_PWRA_THROW:
            sfx1 = pd->turboAthrow;
            break;
        case P_VICTORY:
            sfx1 = pd->victory;
            break;
        default:
            goto done;
        }
        if (sfx1 >= 0)
            PlyrSfxDoDamage(pp, sfx1, pp->prev_frame, frame, pp->partner, NULL);
        if (sfx2 >= 0)
            PlyrSfxDoDamage(pp, sfx2, pp->prev_frame, frame, pp->partner, NULL);
    }
done:
    pp->prev_frame = frame;
}

/* code\game\critter.c: the critter AI statics that ProcessCritter's
 * CritterBossAI and CritterGolemAI call, from CritterAnimInterrupt
 * (0x33400) to CritterTranslate (0x39420). Not a unit itself:
 * critter_37_whole.c includes it ahead of its own functions, and cc.py
 * drops the functions outside each including unit's range (they stay asm
 * on the Xbox; symbols_manual.txt names them by their COFF names). The
 * PDB has register arguments for most of them: CritterAnimInterrupt
 * curmove and dmove in ecx and eax, CritterMoveDone critter and dmoveidx
 * in esi and ebx, CritterActivate critter in ecx, CritterDropItem,
 * CritGetTgtPrintInfo (with mvstr in edi), MaxPlayerDist, CritterCalcTarget
 * (vis, ppos, tgt in esi, ecx, ebx) and CritterMoveTargetPos (tgtpos in
 * edi) critter in eax, CritterPlayerAnger critter and pidx in ecx and eax,
 * CritterGetTargetPlayers and the CritterLookFor statics critter in edi,
 * CritterReCalcTarget critter, vis, tgtidx in ecx, esi, eax, CritterAwardExp
 * pidx in eax, NodeLookAtPos node, pos, ppitch in edi, esi, ebx,
 * CritterLookAtPlayer move in eax, CritterDoActions and CritterDoTransition
 * critter in esi (CritterDoActions move in edi), CritterTranslate critter
 * and move in esi and eax. */

/* PDB: CritterPlayerAnger's static maxinvanger (.data). */
extern float lbl_0011C2CC;
/* The strings in .data. */
extern char lbl_0011C20C[];          /* the dropped key's name format */
extern char lbl_0011C214[];          /* the pattern number format */
extern char lbl_0011C218[];          /* the no-pattern string (3 bytes) */

extern float CritterPlayerNTargets[4];
extern int lbl_00BEACB8;             /* players in game */

extern int sprintf(char *buf, const char *fmt, ...);
extern int toupper(int c);
extern double acos(double x);
extern double fabs(double x);
extern float fqdist(float x, float y);
extern float SlowNormalVector(float *v);
extern void YawVec3(float *src, float *dst, float yaw);
extern void GetYawPitch(float *dvec, float *yawp, float *pitp);
extern void ExtractPYR(float (*mat)[4], float *pyr);
extern void CreatePYRMatrix(float (*mat)[4], float *pyr);
extern void AddExp(int player, int xp, int close);
extern int DeleteEffect(int idx, int force);
extern char *LevelEnemyDesc(int type);
extern struct item *AddItem(int type, int subtype, char *desc, float (*mat)[4]);
extern void PlaceItem(struct item *item);
extern void NewHelp(int num, int pnum, float *pos);
extern int StartBagFX(float *pos, float speed, int owner);
extern struct LOOKOUT *NextWaypoint(struct LOOKOUT *lp);
extern int PlayerAttacking(int pidx, int any);
extern void MBRemoveNode(struct mbnode *node, int delchildren);
extern void DmgFxNodeUpdate(struct mbnode *node, float x, float y, float pitch, float yaw,
                            int flag);
int CritterCollideWorld(struct crit_inst *critter, float *dpos, int hit);
extern int CritterCollideItems(struct crit_inst *critter, float *dpos, int hit);
extern int CritterCollidePlayers(struct crit_inst *critter, float *dpos, int hit);
extern int CritterCollideEnemies(struct crit_inst *critter, float *dpos, int hit);
extern int CritterCollideCritters(struct crit_inst *critter, float *dpos, int hit);
#ifdef _MSC_VER
/* Not the original: a stand-in so cl gives CritterGetDoAction its register
 * arguments (critter, move, frame in edx, ecx, eax); cc.py drops it. */
extern void GetPlayerColPos(int player, float *pos);
double fmod(double x, double y);
#pragma auto_inline(off)
GDL_STATIC int CritterGetDoAction(struct crit_inst *critter, struct crit_move *move, int frame)
{
    int ret = 0;
    int af2;
    short flags;
    short p;

    switch (move->type) {
    case 0x80:
    case 0x83:
    case 0x86:
        if (frame >= move->actionframe && frame <= move->endframe)
            ret = 1;
        if (move->actionframe2 >= 0 && frame >= move->actionframe2 && frame <= move->endframe2)
            ret |= 2;
        break;
    case 0x81:
        if (frame >= move->actionframe && frame <= move->endframe)
            ret = 1;
        af2 = move->actionframe2;
        if (af2 >= 0 && !(critter->didaction & 2) && frame >= af2)
            ret |= 2;
        break;
    case 0x85:
        if (frame >= move->actionframe && frame <= move->endframe
                && (move->delay <= 0.0 || (int)fmod(frame - move->actionframe, move->delay) == 0))
            ret = 1;
        af2 = move->actionframe2;
        if (af2 >= 0 && frame >= af2 && frame <= move->endframe2
                && (move->delay <= 0.0 || (int)fmod(frame - af2, move->delay) == 0))
            ret |= 2;
        break;
    case 0x88:
        if (!(critter->didaction & 1) && frame >= move->actionframe
                && (p = critter->tgtpidx) >= 0) {
            GetPlayerColPos(p, critter->tgtpos);
            ret = 1;
        }
        af2 = move->actionframe2;
        if (af2 >= 0) {
            flags = critter->didaction;
            if ((flags & 1) && !(flags & 2) && frame >= af2)
                ret |= 2;
        }
        break;
    default:
        flags = critter->didaction;
        if (!(flags & 1) && frame >= move->actionframe)
            ret = 1;
        af2 = move->actionframe2;
        if (af2 >= 0 && !(flags & 2) && frame >= af2)
            ret |= 2;
        break;
    }
    return ret;
}
#pragma auto_inline()
#else
extern int CritterGetDoAction(struct crit_inst *critter, struct crit_move *move, int frame);
#endif
extern int WorldObjGetAllFlags(struct worldobj *wobj);
extern float NormalVector2D(float *v);
extern void MBNodeSetParent(struct mbnode *node, struct mbnode *parent);
extern struct mbnode *lbl_00BDB1B8;  /* the critters' parent node (enemy.2.c) */
int CritterDamage(struct crit_inst *critter, float amt, int pidx, int type, float *hitpos,
                  float *damagedir, int audio);

extern struct effect Effects[];
extern struct mbnode *MBPreSortParentNode;
extern int lbl_00BD4C00;             /* CurWorld */
extern int lbl_00BB2F60[5];          /* TextureDeath, by base damage type */
extern char lbl_0011C178[];          /* the no-particle-system message */
extern char lbl_0011C198[];          /* the kill-effect-running message */
extern void AudioEndGame(char *fmt, ...);
extern void AudioPlaySound(int snd, int vol, float *pos, int distvol);
extern void ShakeCamera(int mode, int delay, int time, float amp, int pri);
extern void DoWorldEffects(void);
extern int StartFXSub(int type, float *pos, float maxlen, int flags, int mbflags);
extern void SfxSetOwner(int idx, int owner);
extern void SfxSetMat(int fxidx, float (*mat)[4], float *pos);
extern void SfxSetParent(int sfx, struct mbnode *node);
extern void MBTreeSetColor(struct mbnode *node, unsigned int color, int subtree);
extern struct mbnode *MBNewPsysDefault(float (*mtx)[4], struct mbnode *parent, int flags,
                                       int dynamic);
extern void MBPsysSetPTime(struct mbnode *node, float p_life, float p_fade);
extern void MBPsysSetPParm(struct mbnode *node, int parm, float a, float b, float c, float d);
extern void MBPsysSetPTex(struct mbnode *node, int mbidx);
extern void MBPsysSetERate4(struct mbnode *node, float a, float b, float c, float d);
extern void MBPsysSetETime(struct mbnode *node, float e_life, float e_fade);
extern void MBPsysSetPSpeed(struct mbnode *node, float p_speed);
extern void SetSkinFX(struct skinfx *skinfx, int texidx, int nframes, float rate, int repeat);

extern int lbl_00BEAB00[16];         /* the safe rocks' item indices (critter.6.c) */
extern float lbl_00BEAB80[16];       /* their timers */
extern int lbl_00BEABC0;             /* how many */
extern int lbl_00BEAD3C;             /* the one the boss aims at */
extern float lbl_0014E320[4];        /* the safe rock effect's offset */
extern struct mbnode *ItemGetNode(int idx);
extern struct mbnode *SfxGetNode(int idx);
extern void PitchVec3(float *src, float *dst, float pitch);
extern void BossSpewCoins(float *pos, float *vel, float yawrange);
extern void DmgFxCircleUpdate(struct mbnode *node, float size, int cone);
extern struct mbnode *DmgFxCircleAdd(float size, float a2, float a3, struct mbnode *parent,
                                     float *pos, int alpha);
extern void DmgFxConeUpdate(struct mbnode *node, float x, float y, float pitch, float yaw,
                            int flag);
extern struct mbnode *DmgFxConeAdd(float x, float y, float pitch, float yaw,
                                   struct mbnode *parent, float *pos, int alpha);

extern void MulBodyVecMat4(float *vin, float *vout, float (*M)[4]);
extern void WorldVector(float *bodvec, float *uvec, float (*uvs)[4]);
extern void MulVecMat4(float *vin, float *vout, float (*M)[4]);
extern void CritterSetFxHitTime(struct crit_inst *critter, int fx, float t);
extern void PlaceEffectOnFloor(int idx, float (*mat)[4]);
extern void WPitchMat3(float a, float (*m)[4]);
extern void CalcTargetDir(float *dvec, float speed, float invspeed, float weight, float deltay);
extern float Random(float max);
extern void SfxSetHit(int idx, int fxhit, int hitaudio, int wallsnd);
extern void SfxSetMorph(int idx, int fxmorph, int fxmorph2, float morphtime);
extern void SfxSetPhysics(int idx, float *vel, float *pyrvel, float weight, float colrad);
extern void DmgFxAdd(int idx);
extern float ATime;
extern void ModifyDamage(float *dmgp, int *typep, int armortype, float armor);
extern int MBOX_FindObject_Sub(char *string, int model_min, int model_max, int err);
extern void MBSetObject(struct mbnode *node, int mbidx);
extern void do_heal_players(float amt, struct player *pp, struct OBJGRP *obj);
extern void AddEnemyHitCol(float *pos, struct OBJGRP *grp, int a, int b, int type, float hht);
extern float crit_player_damage_mul[5];
extern char lbl_0011C2C4[];          /* the broken colnode's object name format */
GDL_STATIC void CritterKill(struct crit_inst *critter);
GDL_STATIC int CritterDoSfx(struct crit_inst *critter, int fxidx, float *fxpos, int parent,
                            int psfxidx);
extern int player_can_be_damaged(struct player *pp);
extern int damage_player(int pnum, float damage, int show, unsigned int flags, float *dir);
extern int ItemLineCollide(float *startpos, float *endpos, float *tgtpos, float rad, int any);
extern void PlayerSetGrabbed(struct player *p, struct mbnode *parent, float *pos);
extern void PlayerUnsetGrabbed(struct player *p);
extern int SafeRockActive(int idx);
#include "shared/enemy.h"
extern int lbl_00BD4C40;             /* the enemies in state 8 count (bosscam.3.c) */
extern int lbl_00134A84;             /* CritterLineCollide's next instance */
extern struct crit_inst *lbl_00134A88; /* the instance CritterLineCollide skips */
extern void StartEnemyGrid(float *pos, float rad);
extern int NextGridEnemy(void);
extern int damage_enemy(struct enemy *e_ptr, float damage, int player, int type, float *hitpos,
                        float *damagedir, int audio);
extern int LineCylinderCollide(float *ppos, float *startp, float *endp, float *resp, float rad,
                               float hht, int flag);
extern struct crit_inst *CritterLineCollide(float *startp, float *endp, float *resp, float tgtrad,
                                            int fxid, float dtime, int towards);
/* critter_34_whole.c's static, with its register arguments here too; other
 * compilers link to critter_34_whole.c's global one. */
#ifdef _MSC_VER
#include "critter_movenodecol.c"
#else
int CritterMoveNodeCol(struct crit_inst *critter, float *dpos, float *tgtpos, float *colp,
                       float tgtrad, float tgthht, int any);
#endif

/* The debug circle of a damage, while AuxLevels 0x10 and the debug text
 * are on. */
#define CRIT_DMGDBG_ON() ((AuxLevels & 0x10) && lbl_00BD4D40)

/* A colnode's mbnode is going: the anim nodes that point at it, and the
 * moves that run on those, drop it. */
GDL_STATIC void CritterColnodeUpdateMoves(struct crit_inst *critter, struct mbnode *node)
{
    int i, j;

    for (i = 0; i < critter->atree.nanodes; i++) {
        if (critter->atree.firstanode[i].node == node) {
            critter->atree.firstanode[i].type = 0;
            critter->atree.firstanode[i].node = 0;
            for (j = 0; j < critter->type->nmoves; j++) {
                if (critter->type->moves[j].nodeidx == i)
                    critter->type->moves[j].nodeidx = -1;
            }
        }
    }
}

/* Removes node (and, with subtree 2, its siblings) with their children. */
GDL_STATIC void CritterRemoveColnodeSub(struct crit_inst *critter, struct mbnode *node, int subtree)
{
    struct mbnode *next;
    int i;

    if (!node)
        return;
    do {
        if (node->child)
            CritterRemoveColnodeSub(critter, node->child, 2);
        next = node->next;
        MBRemoveNode(node, 0);
        CritterColnodeUpdateMoves(critter, node);
        for (i = 0; i < critter->type->ncolnodes; i++) {
            if (critter->colnodes[i].mbnode == node)
                critter->colnodes[i].mbnode = 0;
        }
    } while (subtree == 2 && (node = next));
}

/* A damage's hit on a player: the damage, its hit effect, and the player's
 * share of the critter's damage record. */
GDL_STATIC int CritterDamagePlayer(struct player *pp, struct crit_inst *critter,
                                   struct crit_damage *damage, int dtype, float *damagedir,
                                   float hittime, int dohitfx)
{
    int type = damage->dmgtype | dtype;
    float amount = level_data->ene_damage * damage->f[9];
    int pidx = pp->index;
    int res;

    if (dohitfx && damage->hitfxidx >= 0) {
        CritterDoSfx(critter, damage->hitfxidx, pp->objgrp.worldmat[3], 0, -1);
        type |= 0x1000000;
    }
    if (critter->type->desc->etype != 4 && EnemyShrink < 1.0)
        amount *= 0.5;
    res = damage_player(pidx, amount, 1, type, damagedir);
    players[pidx].bossdamage = 0;
    players[pidx].fxhittime = Time + 0.25;
    critter->playerDamage[pidx].f[0] += amount;
    critter->playerDamage[pidx].f[1] = Time;
    return res;
}

GDL_STATIC void CritterAwardExp(int pidx, float exp)
{
    struct player *pp;
    int end;

    if (pidx >= 0) {
        end = pidx + 1;
    } else {
        pidx = 0;
        end = 4;
    }
    pp = &players[pidx];
    for (; pidx < end; pidx++, pp++)
        if (pp->state == 1)
            AddExp(pidx, (int)exp, 0);
}

/* A node damage (type 0) against the players, at the damage's point on the
 * node. Returns the nearest player it hit, or -1. */
GDL_STATIC int CritterNodePlayerCollide(struct crit_inst *critter, struct crit_damage *damage,
                                        int hurt)
{
    struct player *pp;
    float dpos1[4];
    float tpos[4];
    float ppos[4];
    float plyrpos[4];
    float dpos2[4];
    float npos[4];
    float rad;
    float amt;
    float mindist;
    float d;
    int res;
    int i;

    amt = hurt ? level_data->ene_damage * damage->f[9] : 0.0;
    rad = damage->f[1];
    mindist = 2e21f;
    res = -1;
    WorldVector(&damage->f[6], tpos, critter->nodemat);
    ppos[0] = tpos[0] + critter->prevpos[0];
    ppos[1] = tpos[1] + critter->prevpos[1];
    ppos[2] = tpos[2] + critter->prevpos[2];
    npos[0] = tpos[0] + critter->nodemat[3][0];
    npos[1] = tpos[1] + critter->nodemat[3][1];
    npos[2] = tpos[2] + critter->nodemat[3][2];
    for (i = 0; i < 4; i++) {
        pp = &players[i];
        if (pp->state != 1 || !player_can_be_damaged(pp))
            continue;
        if (amt > 0.0 && Time < pp->fxhittime)
            continue;
        plyrpos[0] = pp->objgrp.coll_pos[0];
        plyrpos[1] = pp->objgrp.coll_pos[1];
        plyrpos[2] = pp->objgrp.coll_pos[2];
        /* The original passes the new point as both ends. */
        if (!LineCylinderCollide(plyrpos, npos, npos, tpos, rad + pp->rad, rad + pp->hht, 0))
            continue;
        dpos1[0] = npos[0] - ppos[0];
        dpos1[1] = npos[1] - ppos[1];
        dpos1[2] = npos[2] - ppos[2];
        dpos2[0] = plyrpos[0] - critter->objgrp.coll_pos[0];
        dpos2[1] = 1.0f;
        dpos2[2] = plyrpos[2] - critter->objgrp.coll_pos[2];
        NormalVector(dpos1);
        d = NormalVector(dpos2);
        if (d < mindist) {
            mindist = d;
            res = i;
        }
        if (amt > 0.0) {
            tpos[0] = dpos2[0] + dpos1[0];
            tpos[1] = dpos2[1] + dpos1[1];
            tpos[2] = dpos2[2] + dpos1[2];
            tpos[0] *= 2;
            tpos[1] *= 2;
            tpos[2] *= 2;
            CritterDamagePlayer(pp, critter, damage, 0, tpos, 2.0f, 1);
        }
    }
    return res;
}

/* A fire damage (type 4): a line from the node out to range, against the
 * players between minrad and range away, unless an item is in the way. */
GDL_STATIC void CritterFirePlayerCollide(struct crit_inst *critter, struct crit_damage *damage)
{
    struct player *pp;
    float tpos[4];
    float headpos[4];
    float plyrpos[4];
    float endpos[4];
    float dpos[4];
    float range = damage->f[1];
    float rad = damage->f[0];
    float minrad = damage->f[2];
    float d;
    int i;

    dpos[0] = critter->nodemat[2][0];
    dpos[1] = critter->nodemat[2][1];
    dpos[2] = critter->nodemat[2][2];
    NormalVector(dpos);
    YawVec3(dpos, dpos, damage->f[3]);
    PitchVec3(dpos, dpos, damage->f[5]);
    WorldVector(&damage->f[6], tpos, critter->nodemat);
    headpos[0] = tpos[0] + critter->nodemat[3][0];
    headpos[1] = tpos[1] + critter->nodemat[3][1];
    headpos[2] = tpos[2] + critter->nodemat[3][2];
    endpos[0] = dpos[0] * range + headpos[0];
    endpos[1] = dpos[1] * range + headpos[1];
    endpos[2] = dpos[2] * range + headpos[2];
    for (i = 0; i < 4; i++) {
        pp = &players[i];
        if (pp->state != 1 || Time < pp->fxhittime)
            continue;
        plyrpos[0] = pp->objgrp.coll_pos[0];
        plyrpos[1] = pp->objgrp.coll_pos[1];
        plyrpos[2] = pp->objgrp.coll_pos[2];
        dpos[0] = plyrpos[0] - headpos[0];
        dpos[1] = plyrpos[1] - headpos[1];
        dpos[2] = plyrpos[2] - headpos[2];
        d = fqdist(dpos[0], dpos[2]);
        if (d < minrad || d > range)
            continue;
        if (!LineCylinderCollide(plyrpos, headpos, endpos, tpos, rad + pp->rad, rad + pp->hht, 0))
            continue;
        if (ItemLineCollide(headpos, plyrpos, plyrpos, 0.5f, 1) >= 0)
            continue;
        dpos[0] = endpos[0] - headpos[0];
        dpos[1] = endpos[1] - headpos[1];
        dpos[2] = endpos[2] - headpos[2];
        NormalVector2D(dpos);
        CritterDamagePlayer(pp, critter, damage, 0, dpos, 0.1f, 1);
    }
}

/* A grab damage (type 7, action 1): holds the nearest player the node
 * reaches. Returns the held player, or -1. */
GDL_STATIC int CritterGrabPlayer(struct crit_inst *critter, struct crit_damage *damage)
{
    struct player *pp;
    int sfx;
    int pidx;

    if (critter->grabpidx >= 0)
        return critter->grabpidx;
    pidx = CritterNodePlayerCollide(critter, damage, 0);
    if (pidx >= 0) {
        pp = &players[pidx];
        PlayerSetGrabbed(pp, critter->movenode, &damage->f[6]);
        critter->grabpidx = pidx;
        if (damage->hitfxidx >= 0) {
            sfx = CritterDoSfx(critter, damage->hitfxidx, 0, 0, -1);
            SfxSetParent(sfx, pp->objgrp.node);
        }
    }
    return pidx;
}

/* A grab damage's release (action 2): throws the held player forward and
 * damages them. Returns the player that was held, or -1. */
GDL_STATIC int CritterReleasePlayer(struct crit_inst *critter, struct crit_damage *damage)
{
    struct player *pp;
    float dpos[4];
    int pidx = critter->grabpidx;

    if (pidx < 0)
        return pidx;
    pp = &players[pidx];
    PlayerUnsetGrabbed(pp);
    dpos[0] = critter->objgrp.node->mat[2][0];
    dpos[1] = critter->objgrp.node->mat[2][1];
    dpos[2] = critter->objgrp.node->mat[2][2];
    dpos[1] = -0.1f;
    NormalVector(dpos);
    dpos[0] *= damage->f[10];
    dpos[1] *= damage->f[10];
    dpos[2] *= damage->f[10];
    CritterDamagePlayer(pp, critter, damage, 0x8050, dpos, 0.5f, 0);
    critter->grabpidx = -1;
    return pidx;
}

/* The safe rock the boss aims at: with no player, the next one after the
 * last; else the inactive one nearest the player. */
GDL_STATIC int SafeRockNearestTarget(int pidx)
{
    float ppos[4];
    float tmat[4][4];
    float mindist = 1e21f;
    float dpos[4];
    float d;
    struct mbnode *node;
    int res = -1;
    int i = 0;

    if (pidx < 0) {
        for (; i < lbl_00BEABC0; i++) {
            res = (lbl_00BEAD3C + i + 1) % lbl_00BEABC0;
            /* The original tests the rock at i, not at res. */
            if (!SafeRockActive(lbl_00BEAB00[i]))
                return res;
        }
        return -1;
    }
    ppos[0] = players[pidx].objgrp.worldmat[3][0];
    ppos[2] = players[pidx].objgrp.worldmat[3][2];
    for (; i < lbl_00BEABC0; i++) {
        if (SafeRockActive(lbl_00BEAB00[i]))
            continue;
        node = ItemGetNode(lbl_00BEAB00[i]);
        if (!node)
            continue;
        GetWorldMat(node, tmat, 0);
        dpos[0] = tmat[3][0] - ppos[0];
        dpos[2] = tmat[3][2] - ppos[2];
        d = fqdist(dpos[0], dpos[2]);
        if (d < mindist) {
            mindist = d;
            res = i;
        }
    }
    return res;
}

/* A node damage against the enemies near the node. Returns how many it
 * hit. */
GDL_STATIC int CritterNodeEnemyCollide(struct crit_inst *critter, struct crit_damage *damage)
{
    struct enemy *e;
    float tpos[4];
    float ppos[4];
    float dpos[4];
    float npos[4];
    float rad;
    float amt;
    int n = 0;
    int i;

    amt = level_data->ene_damage * damage->f[9];
    rad = damage->f[1];
    WorldVector(&damage->f[6], tpos, critter->nodemat);
    ppos[0] = tpos[0] + critter->prevpos[0];
    ppos[1] = tpos[1] + critter->prevpos[1];
    ppos[2] = tpos[2] + critter->prevpos[2];
    npos[0] = tpos[0] + critter->nodemat[3][0];
    npos[1] = tpos[1] + critter->nodemat[3][1];
    npos[2] = tpos[2] + critter->nodemat[3][2];
    StartEnemyGrid(npos, rad);
    for (i = NextGridEnemy(); i >= 0; i = NextGridEnemy()) {
        e = &enemies[i];
        if (e->state != 1 && e->state != 6 && (e->state != 8 || !lbl_00BD4C40))
            continue;
        if (e->type == 0x1F)
            continue;
        if (amt > 0.0 && Time < e->fxhittime[0])
            continue;
        /* The original passes the new point as both ends. */
        if (!LineCylinderCollide(e->objgrp.coll_pos, npos, npos, tpos, rad + e->rad,
                                 rad + e->hht, 0))
            continue;
        dpos[0] = npos[0] - ppos[0];
        dpos[1] = npos[1] - ppos[1];
        dpos[2] = npos[2] - ppos[2];
        dpos[0] *= 2;
        dpos[1] *= 2;
        dpos[2] *= 2;
        damage_enemy(e, amt, -1, 0, tpos, dpos, 1);
        n++;
    }
    return n;
}

/* The critter moving by dpos against the players: pushes each one it
 * meets out of the way. Returns how many it met; any stops the move. */
int CritterCollidePlayers(struct crit_inst *critter, float *dpos, int hit)
{
    struct player *pp;
    float dpos1[3];
    float colp[3];
    float rad;
    int ncol;
    float crithht;
    float hht;
    float critrad;
    float npos[3];
    float d;
    int col = 0;
    int i;

    critrad = critter->type->rad;
    crithht = critter->type->hht;
    ncol = 0;
    npos[0] = critter->objgrp.coll_pos[0] + dpos[0];
    npos[1] = critter->objgrp.coll_pos[1] + dpos[1];
    npos[2] = critter->objgrp.coll_pos[2] + dpos[2];
    for (i = 0; i < 4; i++) {
        pp = &players[i];
        if ((pp->state != 1 && pp->state != 4) || (pp->anim_flag & 0x20))
            continue;
        rad = critrad + pp->rad;
        hht = crithht + pp->hht;
        if (critter->type->flags & 0x100) {
            col = CritterMoveNodeCol(critter, dpos, pp->objgrp.coll_pos, colp, pp->rad, pp->hht, 0);
            if (!col)
                continue;
            dpos1[0] = pp->objgrp.coll_pos[0] - critter->colnodes[col - 1].worldmat[3][0];
            dpos1[1] = pp->objgrp.coll_pos[1] - critter->colnodes[col - 1].worldmat[3][1];
            dpos1[2] = pp->objgrp.coll_pos[2] - critter->colnodes[col - 1].worldmat[3][2];
        } else {
            col = LineCylinderCollide(pp->objgrp.coll_pos, critter->objgrp.coll_pos, npos, colp, rad, hht, 1);
            if (!col)
                continue;
            dpos1[0] = pp->objgrp.coll_pos[0] - npos[0];
            dpos1[1] = pp->objgrp.coll_pos[1] - npos[1];
            dpos1[2] = pp->objgrp.coll_pos[2] - npos[2];
        }
        ncol++;
        d = critrad - NormalVector(dpos1);
        d = d < 1.0 ? 1.0 : d > 3.0 ? 3.0 : d;
        dpos1[0] *= d;
        dpos1[1] *= d;
        dpos1[2] *= d;
        pp->knockback[0] += dpos1[0] + dpos1[0];
        pp->knockback[1] += dpos1[1] + dpos1[1];
        pp->knockback[2] += dpos1[2] + dpos1[2];
    }
    if (col) {
        dpos[2] = 0;
        dpos[0] = 0;
    }
    return ncol;
}

/* The critter moving by dpos against the enemies near it: stops at the
 * nearest one it meets (a golem tramples small ones instead). */
int CritterCollideEnemies(struct crit_inst *critter, float *dpos, int hit)
{
    struct enemy *e;
    float tpos[3];
    float colp[3];
    float tcol[3];
    float npos[3];
    float rad;
    float hht;
    float critrad;
    float crithht;
    float mindist;
    float d;
    int res;
    int col;
    int i;
    float *cpos;

    critrad = critter->type->rad;
    crithht = critter->type->hht;
    cpos = critter->objgrp.coll_pos;
    npos[0] = dpos[0] + cpos[0];
    npos[1] = cpos[1] + dpos[1];
    npos[2] = cpos[2] + dpos[2];
    res = -1;
    mindist = 0;
    StartEnemyGrid(npos, critrad);
    for (i = NextGridEnemy(); i >= 0; i = NextGridEnemy()) {
        e = &enemies[i];
        if (e->state != 1 && e->state != 6 && (e->state != 8 || !lbl_00BD4C40))
            continue;
        if (e->type == 0x1F)
            continue;
        rad = critrad + e->rad;
        hht = crithht + e->hht;
        if (critter->type->flags & 0x100) {
            col = CritterMoveNodeCol(critter, dpos, e->objgrp.coll_pos, tcol, rad, hht, 1);
        } else {
            tcol[0] = e->objgrp.coll_pos[0] - npos[0];
            tcol[1] = e->objgrp.coll_pos[1] - npos[1];
            tcol[2] = e->objgrp.coll_pos[2] - npos[2];
            if (tcol[2] * tcol[2] + tcol[0] * tcol[0] > rad * rad)
                continue;
            col = LineCylinderCollide(e->objgrp.coll_pos, cpos, npos, tcol,
                                      rad, hht, 1);
        }
        if (!col)
            continue;
        tpos[0] = tcol[0] - npos[0];
        tpos[2] = tcol[2] - npos[2];
        d = fqdist(tpos[0], tpos[2]);
        if (res < 0 || d < mindist) {
            mindist = d;
            res = i;
            colp[0] = tcol[0];
            colp[1] = tcol[1];
            colp[2] = tcol[2];
        }
    }
    if (res < 0)
        return 0;
    if (critter->type->desc->etype == 3 && enemies[res].hht <= 2.0) {
        damage_enemy(&enemies[res], critter->type->fight * level_data->ene_damage, -1, 0, colp,
                     0, 1);
        return 0;
    }
    dpos[2] = 0;
    dpos[0] = 0;
    return 1;
}

/* The critter moving by dpos against the other critters. */
int CritterCollideCritters(struct crit_inst *critter, float *dpos, int hit)
{
    float colp[3];
    float critrad;
    float npos[3];
    float *cpos;

    cpos = critter->objgrp.coll_pos;
    critrad = critter->type->rad;
    npos[0] = cpos[0] + dpos[0];
    lbl_00134A88 = critter;
    npos[1] = cpos[1] + dpos[1];
    npos[2] = cpos[2] + dpos[2];
    lbl_00134A84 = 0;
    if (CritterLineCollide(cpos, npos, colp, critrad, -1, 0, 1)) {
        dpos[2] = 0;
        dpos[0] = 0;
        return 1;
    }
    return 0;
}

/* Starts a damage's effect (its fxidx sfx) at loc plus the damage's offset,
 * in the critter's body space when parent is set, and gives it the damage's
 * hit, morph and physics settings. */
GDL_STATIC int CritterDoDamageFX(struct crit_inst *critter, int dmgidx, int parent, float *loc)
{
    struct crit_header *header = critter->type->header;
    struct crit_damage *dmg = &header->damage[dmgidx];
    struct crit_sfx *sfx;
    struct crit_sfx *hsfx;
    struct mbnode *node;
    float pos[4];
    float vel[4];
    float offset[4];
    float pyrvel[3];
    float critscale;
    float speed;
    float amount;
    float hitrad;
    float len;
    float yaw;
    int sfxidx;
    int flags;
    int morph;
    int morph2;

    if ((dmg->flags & 0x4000) && critter->maxfballtime > 0.0 && dmg->type != 1)
        return -1;
    node = critter->objgrp.node;
    if (node && (node->flags & 8))
        critscale = node->scale[1];
    else
        critscale = 1.0f;
    offset[0] = critscale * dmg->f[6];
    offset[1] = critscale * dmg->f[7];
    offset[2] = critscale * dmg->f[8];
    if (parent) {
        pos[0] = offset[0];
        pos[1] = offset[1];
        pos[2] = offset[2];
        if (loc) {
            MulBodyVecMat4(loc, loc, critter->objgrp.worldmat);
            pos[0] += loc[0];
            pos[1] += loc[1];
            pos[2] += loc[2];
        }
    } else if (loc) {
        WorldVector(offset, pos, critter->objgrp.worldmat);
        pos[0] += loc[0];
        pos[1] += loc[1];
        pos[2] += loc[2];
    } else {
        MulVecMat4(offset, pos, critter->objgrp.worldmat);
    }
    sfxidx = CritterDoSfx(critter, dmg->fxidx, pos, parent, -1);
    if (sfxidx < 0)
        goto done;
    sfx = &header->sfx[dmg->fxidx];
    amount = dmg->f[9];
    flags = 0x801;
    if (critter->type->desc->etype != 4) {
        flags = 0x809;
        CritterSetFxHitTime(critter, Effects[sfxidx].id, 999.0f);
    }
    switch (dmg->type) {
    case 1:
        flags |= 6;
        if ((dmg->flags & 0x4000) && critter->maxfballtime > 0.0)
            Effects[sfxidx].endtime = ATime + critter->maxfballtime;
        break;
    case 2:
        flags |= 0x30;
        break;
    case 3:
    case 5:
    case 6:
    case 8:
        flags |= 0x20;
        break;
    case 4:
        amount = -1.0f;
        flags = 0;
        break;
    case 7:
        break;
    }
    if (dmg->dmgtype & 0x20000)
        flags |= 0x20000;
    if (dmg->flags & 0x40)
        flags &= ~6;
    if (dmg->flags & 0x1000)
        flags &= ~1;
    if (dmg->flags & 0x2000)
        flags |= 0x400;
    Effects[sfxidx].flags |= flags;
    if ((sfx->flags & 0x10) && dmg->hitfxidx < 0)
        PlaceEffectOnFloor(sfxidx, Effects[sfxidx].node->mat);
    if (dmg->type != 1) {
        if (dmg->f[3] != 0.0f)
            YawMat3(dmg->f[3], Effects[sfxidx].node->mat);
        if (dmg->f[5] != 0.0f)
            WPitchMat3(dmg->f[5], Effects[sfxidx].node->mat);
    }
    if (!(amount >= 0.0f))
        goto done;
    hitrad = critscale * dmg->f[0];
    Effects[sfxidx].damage = amount * level_data->ene_damage;
    Effects[sfxidx].mindp = dmg->f[4];
    Effects[sfxidx].damageradius = critscale * dmg->f[1];
    Effects[sfxidx].damagetype = dmg->dmgtype;
    if (dmg->hitfxidx >= 0) {
        hsfx = &header->sfx[dmg->hitfxidx];
        SfxSetHit(sfxidx, hsfx->sfxidx, hsfx->sndidx, hsfx->sndidx);
        if (hsfx->flags & 0x10)
            Effects[sfxidx].flags |= 0x200000;
    }
    if (dmg->loopfxidx >= 0) {
        morph = header->sfx[dmg->loopfxidx].sfxidx;
        morph2 = 0;
        if (dmg->endfxidx >= 0)
            morph2 = header->sfx[dmg->endfxidx].sfxidx;
        len = dmg->f[13];
        if (len <= 0.0)
            len = 15.0f;
        SfxSetMorph(sfxidx, morph, morph2, len);
        if (dmg->flags & 0x800)
            Effects[sfxidx].flags |= 0x8000;
        if (dmg->dmgtype & 0x4000000) {
            Effects[sfxidx].webtime = len;
            Effects[sfxidx].flags &= ~0x20;
        }
    }
    if (dmg->f[10] > 0.0f) {
        speed = ((critter->difficulty < 0.5 ? 0.5
                  : critter->difficulty > 1.5 ? 1.5 : critter->difficulty) - 0.5) * 0.75 *
                    (dmg->f[11] - dmg->f[10]) + dmg->f[10];
        if (dmg->flags & 4) {
            vel[1] = critter->objgrp.worldmat[2][1];
            vel[2] = critter->objgrp.worldmat[2][2];
            goto velx;
        } else if ((dmg->flags & 1) && critter->tgtpidx >= 0) {
            GetPlayerColPos(critter->tgtpidx, vel);
            node = Effects[sfxidx].node;
            vel[0] -= node->mat[3][0];
            vel[1] -= node->mat[3][1];
            vel[2] -= node->mat[3][2];
        } else {
            vel[2] = critter->objgrp.worldmat[2][2];
            vel[1] = -0.5f;
        velx:
            vel[0] = critter->objgrp.worldmat[2][0];
        }
        if (!(dmg->flags & 8))
            CalcTargetDir(vel, speed, 1.0 / speed, dmg->f[12], 0);
        else
            NormalVector(vel);
        if (dmg->type == 1) {
            if (dmg->f[3] != 0.0f || dmg->dyaw != 0.0f) {
                yaw = dmg->f[3];
                if (dmg->dyaw > 0.0f)
                    yaw += Random(dmg->dyaw) - dmg->dyaw * 0.5;
                YawVec3(vel, vel, yaw);
            }
            if ((dmg->flags & 8) && dmg->f[5] != 0.0f)
                PitchVec3(vel, vel, dmg->f[5]);
        }
        vel[0] *= speed;
        vel[1] *= speed;
        vel[2] *= speed;
        if (sfx->flags & 8) {
            pyrvel[0] = Random(1.5707964f);
            pyrvel[1] = 0;
            pyrvel[2] = Random(1.5707964f);
            SfxSetPhysics(sfxidx, vel, pyrvel, dmg->f[12], hitrad);
        } else {
            SfxSetPhysics(sfxidx, vel, 0, dmg->f[12], hitrad);
        }
    } else {
        SfxSetPhysics(sfxidx, 0, 0, dmg->f[12], hitrad);
    }
    if (CRIT_DMGDBG_ON())
        DmgFxAdd(sfxidx);
done:
    return sfxidx;
}

GDL_STATIC void CritterDoDamage(struct crit_inst *critter, int dmgidx, int action, int dofx)
{
    struct crit_damage *dmg = &critter->type->header->damage[dmgidx];
    float vel[4];
    float arc;
    int fx;
    int i;

    switch (dmg->type) {
    case 5:
        if (!dofx)
            return;
        for (i = 0; i < lbl_00BEABC0; i++) {
            fx = CritterDoDamageFX(critter, dmgidx, 0, lbl_0014E320);
            if (fx >= 0)
                MBNodeSetParent(SfxGetNode(fx), ItemGetNode(lbl_00BEAB00[i]));
        }
        return;
    case 6:
        if (!dofx || !lbl_00BEABC0)
            return;
        lbl_00BEAD3C = SafeRockNearestTarget(critter->tgtpidx);
        if (lbl_00BEAD3C < 0)
            return;
        fx = CritterDoDamageFX(critter, dmgidx, 0, lbl_0014E320);
        if (fx < 0)
            return;
        MBNodeSetParent(SfxGetNode(fx), ItemGetNode(lbl_00BEAB00[lbl_00BEAD3C]));
        lbl_00BEAB80[lbl_00BEAD3C] = (Effects[fx].atree.animinfo.numframes - 1) * 0.0333333;
        return;
    case 8:
        if (dofx)
            CritterDoDamageFX(critter, dmgidx, 0, critter->tgtpos);
        return;
    case 0:
        CritterNodePlayerCollide(critter, dmg, 1);
        CritterNodeEnemyCollide(critter, dmg);
        if (dofx)
            CritterDoDamageFX(critter, dmgidx, 1, 0);
        if (critter->dmgdbgnode)
            DmgFxCircleUpdate(critter->dmgdbgnode, dmg->f[1], 1);
        else if (CRIT_DMGDBG_ON())
            critter->dmgdbgnode = DmgFxCircleAdd(dmg->f[1], dmg->f[5], dmg->f[3],
                                                 critter->movenode, &dmg->f[6], 0);
        return;
    case 4:
        CritterFirePlayerCollide(critter, dmg);
        if (dofx)
            CritterDoDamageFX(critter, dmgidx, 1, 0);
        if (critter->dmgdbgnode)
            DmgFxConeUpdate(critter->dmgdbgnode, dmg->f[0], dmg->f[1], dmg->f[5], dmg->f[3], 1);
        else if (CRIT_DMGDBG_ON())
            critter->dmgdbgnode = DmgFxConeAdd(dmg->f[0], dmg->f[1], dmg->f[5], dmg->f[3],
                                               critter->movenode, &dmg->f[6], 0);
        return;
    case 1:
        if (dofx)
            CritterDoDamageFX(critter, dmgidx, 0, critter->nodemat[3]);
        return;
    case 7:
        if (action == 1) {
            CritterGrabPlayer(critter, dmg);
            if (dofx)
                CritterDoDamageFX(critter, dmgidx, 0, critter->nodemat[3]);
            if (critter->dmgdbgnode)
                DmgFxCircleUpdate(critter->dmgdbgnode, dmg->f[1], 1);
            else if (CRIT_DMGDBG_ON())
                critter->dmgdbgnode = DmgFxCircleAdd(dmg->f[1], dmg->f[5], dmg->f[3],
                                                     critter->movenode, &dmg->f[6], 0);
        } else if (action == 2) {
            CritterReleasePlayer(critter, dmg);
        }
        return;
    case 9:
        if (!dofx)
            return;
        arc = acos(dmg->f[4]);
        vel[0] = critter->initmat[2][0];
        vel[1] = critter->initmat[2][1];
        vel[2] = critter->initmat[2][2];
        YawVec3(vel, vel, dmg->f[3]);
        PitchVec3(vel, vel, dmg->f[5]);
        vel[0] *= dmg->f[10];
        vel[1] *= dmg->f[10];
        vel[2] *= dmg->f[10];
        BossSpewCoins(critter->nodemat[3], vel, arc);
        return;
    default:
        if (dofx)
            CritterDoDamageFX(critter, dmgidx, 1, 0);
        return;
    }
}

GDL_STATIC void CritterDoParticle(struct crit_inst *critter, struct crit_sfx *sfx, int pfxidx)
{
    int tex = sfx->sfxidx;
    struct mbnode *parent;
    int ptype = sfx->flags & 0xF000000;
    struct mbnode *node;
    float rate = sfx->rate * 30.0;
    float speed = sfx->alphamod * 0.01;
    float time = sfx->maxlen;

    if ((sfx->flags & 0x4000) && pfxidx >= 0) {
        parent = Effects[pfxidx].node;
    } else {
        parent = critter->movenode;
        if (!parent)
            parent = critter->objgrp.node;
    }
    if (ptype != 0x2000000) {
        node = MBNewPsysDefault(unitmat, parent, 0, 1);
        MBPsysSetPTime(node, 0.5f, 0.5f);
    } else {
        node = MBNewPsysDefault(unitmat, parent, 0, 1);
        if (node) {
            MBPsysSetPTime(node, 0.2f, 0.2f);
            MBTreeSetFlags(node, 0x880, 1);
            MBPsysSetPParm(node, 3, 1.0f, 1.0f, 1.0f, 0);
        }
    }
    if (!node) {
        AudioEndGame(lbl_0011C178);
        return;
    }
    node->mat[3][0] = sfx->offset[0];
    node->mat[3][1] = sfx->offset[1];
    node->mat[3][2] = sfx->offset[2];
    MBPsysSetPTex(node, tex);
    MBPsysSetERate4(node, rate, rate, rate, rate);
    MBPsysSetETime(node, time, 0.034f);
    MBPsysSetPSpeed(node, speed);
}

GDL_STATIC void CritterDoTexmodNode(struct crit_inst *critter, struct crit_sfx *sfx)
{
    if (sfx->sfxidx >= 0)
        SetSkinFX(&critter->skinfx, sfx->sfxidx, (int)(sfx->maxlen * 30.0), sfx->rate, sfx->zmod);
    else
        SetSkinFX(&critter->skinfx, lbl_00BB2F60[critter->dmgtype & 0xF], 10, 0.5f, 0);
}

GDL_STATIC int CritterDoSfxSub(struct crit_inst *critter, struct crit_sfx *sfx, float *tpos,
                               int parent, int fxflags)
{
    struct mbnode *node;
    float scale;
    int flags;
    int mbflags;
    int fx;
    int idx = sfx->sfxidx;

    if (idx >= 0) {
        flags = 0;
        mbflags = 0x800;
        if (fxflags & 4)
            mbflags = 0x80880;
        if (fxflags & 0x100000)
            mbflags |= 0x80040;
        if (fxflags & 0x1000)
            mbflags |= 0x801000;
        if (fxflags & 0x80000)
            mbflags |= 0x40000000;
        if (fxflags & 0x2000)
            mbflags &= ~0x800;
        if (fxflags & 0x10)
            flags = 0x200000;
        if (fxflags & 0x8000)
            flags |= lbl_00BD4C00 == 8 ? 0x8000000 : 0x10000;
        if (fxflags & 0x10000)
            flags |= 0x400000;
        if (fxflags & 0x20000)
            flags |= 0x2000000;
        if (fxflags & 0x400000)
            flags |= 0x4000000;
        if (fxflags & 0x800000)
            flags |= 0x20000000;
        fx = StartFXSub(idx, tpos, sfx->maxlen, flags, mbflags);
        SfxSetOwner(fx, critter->id | 0x1000);
        if (fxflags & 0x2000) {
            SfxSetParent(fx, MBPreSortParentNode);
        } else if (fxflags & 0x40) {
            SfxSetMat(fx, critter->objgrp.node->mat, 0);
        } else if (parent) {
            if (fxflags & 0x800)
                node = critter->root->parent;
            else if (fxflags & 1)
                node = critter->root;
            else
                node = critter->movenode;
            SfxSetParent(fx, node);
        }
        /* No Effects[-1] accesses off the Xbox when no slot was found (as in
         * StartDeathFX, sfx.24.c). */
#if !defined(_M_IX86) && !defined(__i386__)
        if (fx < 0)
            return fx;
#endif
        if (sfx->color != (unsigned int)-1)
            MBTreeSetColor(Effects[fx].atree.root->node, sfx->color, 1);
        scale = sfx->scale;
        if (critter->objgrp.node && (critter->objgrp.node->flags & 8))
            scale *= critter->objgrp.node->scale[1];
        if (scale != 1.0)
            MBTreeSetScale(Effects[fx].node, scale, scale, scale);
        return fx;
    }
    return -1;
}

GDL_STATIC int CritterDoSfx(struct crit_inst *critter, int fxidx, float *fxpos, int parent,
                            int psfxidx)
{
    struct crit_sfx *sfx;
    struct crit_colnode_inst *cn;
    float tmat[4][4];
    float offset[4];
    float tpos[4];
    float s;
    int sfxidx = -1;
    int fxflags;
    int i;

    if (fxidx < 0)
        return -1;
    sfx = &critter->type->header->sfx[fxidx];
    fxflags = sfx->flags;
    if (fxflags & 0x400) {
        if (AuxLevels & 0x80)
            return -1;
        MBTreeSetFlags(critter->root, 1, 0);
        MBTreeSetFlags(critter->root->child, 2, 2);
    }
    if (critter->objgrp.node && (critter->objgrp.node->flags & 8))
        s = critter->objgrp.node->scale[1];
    else
        s = 1.0f;
    offset[0] = s * sfx->offset[0];
    offset[1] = s * sfx->offset[1];
    offset[2] = s * sfx->offset[2];
    if (fxflags & 0xF000000) {
        CritterDoParticle(critter, sfx, psfxidx);
    } else if (fxflags & 0x100) {
        CritterDoTexmodNode(critter, sfx);
    } else if (fxflags & 0x200) {
        for (i = 0; i < critter->type->ncolnodes; i++) {
            cn = &critter->colnodes[i];
            if (cn->colnode->flags & 1)
                continue;
            tpos[0] = offset[0] + cn->worldmat[3][0];
            tpos[1] = offset[1] + cn->worldmat[3][1];
            tpos[2] = offset[2] + cn->worldmat[3][2];
            sfxidx = CritterDoSfxSub(critter, sfx, tpos, 0, fxflags);
        }
    } else if (sfx->sfxidx >= 0) {
        if (fxflags & 0x801) {
            parent = 1;
            tpos[0] = offset[0];
            tpos[1] = offset[1];
            tpos[2] = offset[2];
        } else if (fxflags & 0x80) {
            parent = 0;
            tpos[0] = offset[0] + critter->initpos[0];
            tpos[1] = offset[1] + critter->initpos[1];
            tpos[2] = offset[2] + critter->initpos[2];
        } else if (fxflags & 0x40) {
            if (critter->movenode) {
                GetWorldMat(critter->movenode, tmat, offset);
                tpos[0] = tmat[3][0];
                tpos[1] = tmat[3][1];
                tpos[2] = tmat[3][2];
            } else {
                tpos[0] = critter->objgrp.worldmat[3][0];
                tpos[1] = critter->objgrp.worldmat[3][1];
                tpos[2] = critter->objgrp.worldmat[3][2];
            }
            if (fxpos) {
                tpos[0] += fxpos[0];
                tpos[1] += fxpos[1];
                tpos[2] += fxpos[2];
            }
            parent = 0;
        } else if (fxpos) {
            tpos[0] = offset[0] + fxpos[0];
            tpos[1] = offset[1] + fxpos[1];
            tpos[2] = offset[2] + fxpos[2];
        } else {
            tpos[0] = offset[0];
            tpos[1] = offset[1];
            tpos[2] = offset[2];
        }
        sfxidx = CritterDoSfxSub(critter, sfx, tpos, parent, fxflags);
    } else {
        sfxidx = -1;
    }
    if (sfx->sndidx >= 0) {
        if (critter->move >= 0 && CRIT_MOVE(critter, critter->move)->type == 0x11)
            AudioPlaySound(sfx->sndidx, 0xE0, critter->objgrp.worldmat[3], 0);
        else
            AudioPlaySound(sfx->sndidx, 0xE0, critter->objgrp.worldmat[3], 1);
    }
    if (fxflags & 2)
        ShakeCamera(0, 0, 0x5A, 0.1f, 0x64);
    if (fxflags & 0x20)
        DoWorldEffects();
    if (sfx->flags & 0x40000) {
        if (critter->killfxidx >= 0)
            AudioEndGame(lbl_0011C198);
        else
            critter->killfxidx = sfxidx;
    }
    if (sfx->nextfxidx >= 0)
        CritterDoSfx(critter, sfx->nextfxidx, fxpos, parent, sfxidx);
    return sfxidx;
}

/* CritterCalcTarget's misses, each its own large distance. */
#define CRIT_NOTGT_DIFF 1.2e21f
#define CRIT_NOTGT_MIN 1.01e21f
#define CRIT_NOTGT_MAX 1.02e21f
#define CRIT_NOTGT_DY 1.03e21f
#define CRIT_NOTGT_ARC 1.1e21f

#define CRIT_WRAP(a)                                                                    \
    do {                                                                                \
        if ((a) > 3.141592654)                                                          \
            (a) -= 6.283185308;                                                         \
        else if ((a) <= -3.141592654)                                                   \
            (a) += 6.283185308;                                                         \
    } while (0)

GDL_STATIC int CritterAnimInterrupt(struct crit_move *curmove, struct crit_move *dmove)
{
    int cpri = curmove->priority;
    int dpri = dmove->priority;
    int ret = 1;

    switch (curmove->interrupt) {
    case 0:
        return 0;
    case 20:
        dpri &= ~0xFF;
        cpri &= ~0xFF;
        break;
    case 60:
        if (dpri >= cpri)
            ret = 2;
        return ret;
    case 80:
        if (dpri > 0)
            ret = 2;
        return ret;
    case 90:
        return 2;
    }
    if (dpri > cpri)
        ret = 2;
    return ret;
}

GDL_STATIC void CritterMoveDone(struct crit_inst *critter, int dmoveidx)
{
    struct crit_move *move;
    struct crit_inst *child;
    int moveidx = critter->move;
    short p;

    if (moveidx >= 0 && (move = CRIT_MOVE(critter, moveidx)) != 0) {
        switch (move->type) {
        case 0x10:
            if (move->nextidx < 0 && lbl_00BD4B20 == 1)
                lbl_00BD4B20 = 2;
            break;
        case 0x22:
            if (lbl_00BD4B20 == 3)
                lbl_00BD4B20 = 4;
            break;
        }
    }
    p = critter->pattern;
    if (p >= 0) {
        if (!critter->parent || critter->parent->pattern < 0) {
            critter->patidx++;
            if (critter->patidx >= 8
                || critter->type->patterns[p].moveidx[critter->patidx] < 0) {
                critter->pattern = -1;
                critter->patidx = -1;
                for (child = critter->child; child; child = child->child) {
                    child->pattern = -1;
                    child->patidx = -1;
                }
            }
        }
    } else if (critter->dpattern >= 0) {
        critter->patterntime[critter->dpattern] = Time;
        critter->pattern = critter->dpattern;
        critter->patidx = 0;
    } else {
        critter->movetime[dmoveidx] = (critter->atree.animinfo.numframes - 2) * 0.0333333333
                                      + Time;
    }
    if (critter->killfxidx >= 0)
        critter->killfxidx = DeleteEffect(critter->killfxidx, 1);
    critter->move = dmoveidx;
    critter->holdtime = 0;
}

GDL_STATIC void GetVectorNormalXZ(float *v, float *x, float *z)
{
    float zz;
    float xx;
    float d;

    xx = v[0];
    zz = v[2];
    d = fqdist(xx, zz);
    if (d > 0.0) {
        d = 1.0 / d;
        xx *= d;
        zz *= d;
    }
    *x = xx;
    *z = zz;
}

GDL_STATIC void CritterActivate(struct crit_inst *critter)
{
    struct crit_inst *child;

    critter->state = 3;
    for (child = critter->child; child; child = child->child)
        child->state = 3;
    if (critter->type->desc->etype == 4)
        BossActivate(critter, 1);
}

GDL_STATIC void CritterDropItem(struct crit_inst *critter)
{
    char tbuf[32];
    struct item *item;
    char *p;
    int bag;

    if ((item = critter->gotitem) != 0) {
        critter->gotitem = 0;
        bag = 1;
    } else {
        if (critter->type->desc->etype != 7)
            return;
        sprintf(tbuf, lbl_0011C20C, LevelEnemyDesc(0x20));
        for (p = tbuf; *p; p++)
            *p = toupper(*p);
        item = AddItem(1, 0x10, tbuf, 0);
        bag = 2;
    }
    if (!item)
        return;
    switch (critter->type->desc->etype) {
    case 7:
        NewHelp(0x8A, -1, 0);
        break;
    case 8:
        NewHelp(0x86, -1, 0);
        break;
    }
    if (bag) {
        item->minoff = 10;
        /* The effect's owner is an int; 64-bit builds keep the low half. */
        StartBagFX(critter->floorpos, 0.0f, (int)(intptr_t)item);
        return;
    }
    item->minoff = 0;
    MBTreeClearFlags(item->objgrp.node, 2, 0);
    if (item->info->type == 1)
        *(short *)&item->data.raw[4] = 0x3C;
    item->objgrp.worldmat[3][0] = critter->floorpos[0];
    item->objgrp.worldmat[3][1] = critter->floorpos[1];
    item->objgrp.worldmat[3][2] = critter->floorpos[2];
    PlaceItem(item);
}

struct str3 { char c[3]; };  /* "-1" with its nul */

GDL_STATIC void CritGetTgtPrintInfo(struct crit_inst *critter, float *angptr, float *distptr,
                                    char *mvstr)
{
    float ang = -1.0f;
    float dist = -1.0f;

    if (critter->ntargets > 0) {
        dist = critter->targets[0].dist;
        if (dist >= 1e21)
            dist = -1.0f;
        ang = critter->targets[0].dp < -1.0 ? -1.0
            : critter->targets[0].dp > 1.0 ? 1.0 : critter->targets[0].dp;
        ang = acos(ang) * 180.0;
        ang *= 1.0 / 3.141592654;
    }
    if (critter->pattern >= 0)
        sprintf(mvstr, lbl_0011C214, critter->pattern);
    else
        *(struct str3 *)mvstr = *(struct str3 *)lbl_0011C218;
    *angptr = ang;
    *distptr = dist;
}

GDL_STATIC float CritterPlayerAnger(struct crit_inst *critter, int pidx)
{
    float r;
    float total = critter->playerDamage[pidx].f[2];

    if (total < 1.0)
        return lbl_0011C2CC + 1.0;
    r = critter->playerDamage[pidx].f[0] / total;
    return r < 0.01 ? 0.01 : r > lbl_0011C2CC ? lbl_0011C2CC : r;
}

GDL_STATIC float CritterCalcTarget(struct crit_inst *critter, struct crit_vis *vis, float *ppos,
                                   struct crit_target *tgt)
{
    float zuv[4];
    float dpos[4];
    float dist;
    float dp;
    float dy;
    float testdist;

    if (vis && (critter->difficulty < vis->dif_min
                || (vis->dif_max > 0.0 && critter->difficulty >= vis->dif_max)))
        return CRIT_NOTGT_DIFF;
    dpos[0] = ppos[0] - critter->objgrp.coll_pos[0];
    dpos[1] = 0;
    dy = ppos[1] - critter->objgrp.coll_pos[1];
    dpos[2] = ppos[2] - critter->objgrp.coll_pos[2];
    dist = SlowNormalVector(dpos);
    if (vis) {
        if (dist < vis->min)
            return CRIT_NOTGT_MIN;
        if (vis->max > 0.0 && dist > vis->max)
            return CRIT_NOTGT_MAX;
        if (dy < 0.0f)
            dy = -dy;
        if (vis->maxdy > 0.0 && dy > vis->maxdy)
            return CRIT_NOTGT_DY;
        YawVec3(critter->objgrp.worldmat[2], zuv, -vis->ang);
        zuv[1] = 0;
        SlowNormalVector(zuv);
        dp = zuv[2] * dpos[2] + zuv[0] * dpos[0];
        if (dp < vis->arc)
            return CRIT_NOTGT_ARC;
    } else {
        zuv[0] = critter->objgrp.worldmat[2][0];
        zuv[1] = 0;
        zuv[2] = critter->objgrp.worldmat[2][2];
        SlowNormalVector(zuv);
        dp = zuv[2] * dpos[2] + zuv[0] * dpos[0];
    }
    if (dp > 0.5)
        testdist = dist / fabs(dp);
    else
        testdist = dist + dist;
    if (tgt) {
        tgt->testdist = testdist;
        tgt->dp = dp;
        tgt->dist = dist;
        tgt->dpos[0] = dpos[0];
        tgt->dpos[1] = dpos[1];
        tgt->dpos[2] = dpos[2];
    }
    return testdist;
}

GDL_STATIC void CritterInsertTarget(struct crit_inst *critter, struct crit_target *tgt)
{
    float testdist = tgt->testdist;
    int i, j;

    for (i = 0; i < critter->ntargets; i++)
        if (testdist < critter->targets[i].testdist)
            break;
    for (j = critter->ntargets; j > i; j--)
        if (j < 4)
            critter->targets[j] = critter->targets[j - 1];
    if (critter->ntargets < 4)
        critter->ntargets++;
    if (i < 4)
        critter->targets[i] = *tgt;
}

GDL_STATIC void CritterGetTargetPlayers(struct crit_inst *critter)
{
    float plyrpos[4];
    struct crit_target ttarget;
    struct player *pp;
    float dist;
    int i;

    critter->ntargets = 0;
    if (critter->health <= 0.0f)
        return;
    for (i = 0, pp = players; i < 4; i++, pp++) {
        if (pp->state != 1)
            continue;
        if ((pp->atts.special & 4) && critter->state != 0
            && critter->type->desc->etype != 4)
            continue;
        plyrpos[0] = pp->objgrp.coll_pos[0];
        plyrpos[1] = pp->objgrp.coll_pos[1];
        plyrpos[2] = pp->objgrp.coll_pos[2];
        dist = CritterCalcTarget(critter, &critter->type->vis, plyrpos, &ttarget);
        if (critter->waypoint && critter->visrad > 0.0 && dist > critter->visrad)
            continue;
        if (Time < pp->fxhittime)
            ttarget.testdist *= 1000.0;
        if (dist < 1e21) {
            ttarget.pidx = i;
            ttarget.invanger = CritterPlayerAnger(critter, i);
            ttarget.testdist = ttarget.invanger * ttarget.testdist;
            CritterInsertTarget(critter, &ttarget);
        }
    }
    for (i = 0; i < critter->ntargets; i++)
        if (critter->targets[i].pidx >= 0)
            CritterPlayerNTargets[critter->targets[i].pidx] += 1.0f;
}

GDL_STATIC void CritterResolveMultipleTargets(struct crit_inst *critter)
{
    struct crit_inst *child;
    struct crit_inst *best;
    float bestdist;
    float fmax;
    int maxtargets;
    int bestidx;
    int pidx;
    int i, j;

    if (critter->activekids <= 0 || critter->pattern >= 0)
        return;
    for (i = 0; i < critter->ntargets; i++) {
        pidx = critter->targets[i].pidx;
        if (critter->targets[i].invanger > 1.0)
            maxtargets = 2;
        else if (critter->targets[i].invanger > 0.75)
            maxtargets = 3;
        else
            maxtargets = 4;
        fmax = (float)maxtargets;
        while (CritterPlayerNTargets[pidx] > fmax) {
            bestdist = 0.0f;
            best = 0;
            bestidx = 0;
            for (child = critter->child; child; child = child->child) {
                if (child->pattern >= 0)
                    continue;
                for (j = 0; j < child->ntargets; j++) {
                    if (child->targets[j].pidx != pidx)
                        continue;
                    if (!best || bestdist < child->targets[j].testdist) {
                        best = child;
                        bestdist = child->targets[j].testdist;
                        bestidx = j;
                        break;
                    }
                }
            }
            if (!best)
                break;
            for (j = bestidx; j < best->ntargets - 1; j++)
                best->targets[j] = best->targets[j + 1];
            best->ntargets--;
            CritterPlayerNTargets[pidx] -= 1.0f;
        }
    }
}

GDL_STATIC void CritterGetSingleTargetPlayer(struct crit_inst *critter)
{
    float plyrpos[4];
    struct crit_target ttarget;
    struct player *pp;
    float dist;
    int i;

    critter->ntargets = 0;
    if (critter->health <= 0.0f)
        return;
    for (i = 0, pp = players; i < 4; i++, pp++) {
        if (pp->state != 1 || (pp->atts.special & 4))
            continue;
        plyrpos[0] = pp->objgrp.coll_pos[0];
        plyrpos[1] = pp->objgrp.coll_pos[1];
        plyrpos[2] = pp->objgrp.coll_pos[2];
        dist = CritterCalcTarget(critter, &critter->type->vis, plyrpos, &ttarget);
        if (critter->waypoint && critter->visrad > 0.0 && dist > critter->visrad)
            continue;
        if (Time < pp->fxhittime)
            dist *= 1000.0;
        if (critter->ntargets == 0 || dist < critter->targets[0].testdist) {
            ttarget.testdist = dist;
            ttarget.pidx = i;
            ttarget.invanger = 1.0f;
            critter->targets[0] = ttarget;
            critter->ntargets = 1;
        }
    }
    if (critter->ntargets) {
        critter->waypoint = 0;
        CritterPlayerNTargets[critter->targets[0].pidx] += 1.0f;
    }
}

GDL_STATIC float CritterReCalcTarget(struct crit_inst *critter, struct crit_vis *vis, int tgtidx)
{
    struct crit_target *tgt = &critter->targets[tgtidx];
    float zuv[4];
    float dist;

    if (vis && (critter->difficulty < vis->dif_min
                || (vis->dif_max > vis->dif_min && critter->difficulty >= vis->dif_max)))
        return CRIT_NOTGT_DIFF;
    dist = tgt->dist;
    if (vis) {
        if (dist < vis->min)
            return CRIT_NOTGT_MIN;
        if (vis->max > 0.0 && dist > vis->max)
            return CRIT_NOTGT_MAX;
        YawVec3(critter->objgrp.worldmat[2], zuv, -vis->ang);
        zuv[1] = 0;
        SlowNormalVector(zuv);
        if (zuv[0] * tgt->dpos[0] + zuv[2] * tgt->dpos[2] < vis->arc)
            return CRIT_NOTGT_ARC;
    }
    return dist * tgt->invanger;
}

/* Static in the PDB, but the original takes its arguments on the stack;
 * cl here gives a static register arguments, so it is defined global. */
int CritterMoveGetTarget(struct crit_inst *critter, struct crit_vis *vis, int any)
{
    float mindist = 2e21f;
    float d;
    int best = -1;
    int i;

    if (vis && vis->maxrad > 0.0 && critter->moverad > vis->maxrad)
        return -1;
    for (i = 0; i < critter->ntargets; i++) {
        d = CritterReCalcTarget(critter, vis, i);
        if (best < 0 || d < mindist) {
            mindist = d;
            best = i;
        }
    }
    if (!any && mindist >= 1e21)
        best = -1;
    else if (best >= 0)
        best = critter->targets[best].pidx;
    else if (any && critter->parent)
        best = CritterMoveGetTarget(critter->parent, vis, any);
    return best;
}

GDL_STATIC int CritterMoveTargetPos(struct crit_inst *critter, float *tgtpos)
{
    struct player *pp;
    float dx, dy, dz;

    if (critter->ntargets > 0) {
        pp = &players[critter->targets[0].pidx];
        tgtpos[0] = pp->objgrp.coll_pos[0];
        tgtpos[1] = pp->objgrp.coll_pos[1];
        tgtpos[2] = pp->objgrp.coll_pos[2];
        return 1;
    }
    while (critter->waypoint) {
        dx = critter->waypoint->objgrp.worldmat[3][0] - critter->objgrp.worldmat[3][0];
        dy = critter->waypoint->objgrp.worldmat[3][1] - critter->objgrp.worldmat[3][1];
        dz = critter->waypoint->objgrp.worldmat[3][2] - critter->objgrp.worldmat[3][2];
        if (!(dx * dx + dy * dy + dz * dz < 1.0)) {
            tgtpos[0] = critter->waypoint->objgrp.worldmat[3][0];
            tgtpos[1] = critter->waypoint->objgrp.worldmat[3][1];
            tgtpos[2] = critter->waypoint->objgrp.worldmat[3][2];
            return 1;
        }
        critter->waypoint = NextWaypoint(critter->waypoint);
    }
    tgtpos[0] = 0;
    tgtpos[1] = 0;
    tgtpos[2] = 0;
    return 0;
}

GDL_STATIC float MaxPlayerDist(struct crit_inst *critter)
{
    float maxdist = 0.0f;
    float d;
    int i;

    for (i = 0; i < critter->ntargets; i++) {
        d = critter->targets[i].dist;
        if (d > maxdist)
            maxdist = d;
    }
    if (maxdist <= 0.0f)
        return 1e21f;
    return maxdist;
}

GDL_STATIC void NodeLookAtPos(struct mbnode *node, float *pos, float *pyaw, float maxyaw,
                              float inityaw, float *ppitch, float maxpitch, float initpitch)
{
    float tmat[4][4];
    float dpos[4];
    float pyr[3];
    float bossyaw, bosspitch;
    float yaw, pitch;
    float dyaw, dpitch;
    float maxdyaw, maxdpitch;

    if (pos) {
        GetWorldMat(node, tmat, 0);
        GetYawPitch(tmat[2], &bossyaw, &bosspitch);
        dpos[0] = pos[0] - tmat[3][0];
        dpos[1] = pos[1] - tmat[3][1];
        dpos[2] = pos[2] - tmat[3][2];
        GetYawPitch(dpos, &yaw, &pitch);
        yaw = yaw - bossyaw + inityaw;
        pitch = pitch - bosspitch + initpitch;
    } else {
        yaw = 0.0f;
        pitch = 0;
    }
    dyaw = yaw - *pyaw;
    CRIT_WRAP(dyaw);
    dyaw = (maxdyaw = SPF * 1.570796327) < dyaw ? maxdyaw : dyaw;
    maxdyaw = -maxdyaw;
    if (dyaw < maxdyaw)
        dyaw = maxdyaw;
    yaw = *pyaw = dyaw + *pyaw;
    dpitch = pitch - *ppitch;
    CRIT_WRAP(dpitch);
    dpitch = (maxdpitch = SPF * 1.570796327) < dpitch ? maxdpitch : dpitch;
    maxdpitch = -maxdpitch;
    if (dpitch < maxdpitch)
        dpitch = maxdpitch;
    pitch = *ppitch = dpitch + *ppitch;
    ExtractPYR(node->mat, pyr);
    dyaw = yaw - pyr[1];
    CRIT_WRAP(dyaw);
    if (dyaw > maxyaw)
        dyaw = maxyaw;
    maxyaw = -maxyaw;
    if (dyaw < maxyaw)
        dyaw = maxyaw;
    pyr[1] += dyaw;
    dpitch = pitch - pyr[0];
    CRIT_WRAP(dpitch);
    if (dpitch > maxpitch)
        dpitch = maxpitch;
    maxpitch = -maxpitch;
    if (dpitch < maxpitch)
        dpitch = maxpitch;
    pyr[0] += dpitch;
    CreatePYRMatrix(node->mat, pyr);
}

GDL_STATIC void CritterLookAtPlayer(struct crit_inst *critter, struct crit_move *move)
{
    float attnpos[4];
    struct crit_type *crittype = critter->type;
    struct player *pp;
    float *pos;
    int noattn = 0;

    if (move) {
        if (move->type == 0x10 || move->type == 0)
            return;
        if (move->type == 0x11 || (move->flags & 1))
            noattn = 1;
    }
    if (critter->freezetime > 0)
        noattn = 1;
    if (critter->blindtime > 0) {
        critter->blindtime -= (short)vb_elapsed;
        pos = 0;
    } else if (noattn || critter->tgtpidx < 0) {
        pos = 0;
    } else {
        pp = &players[critter->tgtpidx];
        attnpos[0] = pp->objgrp.attn_pos[0];
        attnpos[1] = pp->objgrp.attn_pos[1];
        attnpos[2] = pp->objgrp.attn_pos[2];
        pos = attnpos;
    }
    if (critter->headnode)
        NodeLookAtPos(critter->headnode, pos, &critter->headyaw, crittype->maxheadyaw, 0,
                      &critter->headpitch, crittype->maxheadpitch, crittype->initheadpitch);
    if (critter->eyenode)
        NodeLookAtPos(critter->eyenode, pos, &critter->eyeyaw, crittype->maxeyeyaw, 0,
                      &critter->eyepitch, crittype->maxeyepitch, crittype->initeyepitch);
}

/* Whether the move's colnode, and its next move's, are still there. */
#define CRIT_NODE_GONE(m, list)                                                         \
    (((m)->flags & 0x10)                                                                \
     && ((m)->nodeidx < 0 || ((m)->nextidx >= 0 && (list)[(m)->nextidx].nodeidx < 0)))

GDL_STATIC void CritterLookForBlock(struct crit_inst *critter)
{
    struct crit_move *movelist = critter->type->moves;
    struct crit_move *m;
    int pidx;
    int i;

    for (i = 0; i < critter->type->nmoves; i++) {
        m = &movelist[i];
        if (m->type != 0x23 || (m->flags & 4))
            continue;
        if ((m->flags & 2) && critter->nkids != critter->activekids)
            continue;
        if (CRIT_NODE_GONE(m, movelist))
            continue;
        if (m->interval > 0.0 && (double)Time < (double)(critter->movetime[i] + m->interval))
            continue;
        pidx = CritterMoveGetTarget(critter, (struct crit_vis *)m->vis, 0);
        if (pidx >= 0 && PlayerAttacking(pidx, 1))
            critter->dmove = i;
    }
}

GDL_STATIC void CritterLookForAttack(struct crit_inst *critter)
{
    struct crit_move *movelist;
    struct crit_pattern *pat;
    struct crit_pattern *pats;
    struct crit_move *m;
    int dtgtpidx = -1;
    int bestpat = -1;
    int bestmove = -1;
    float besttime = 999999.0f;
    int pidx;
    int i;

    if (critter->pattern >= 0 && critter->patidx + 1 < 8
        && (critter->dmove = critter->type->patterns[critter->pattern]
                                 .moveidx[critter->patidx + 1]) >= 0) {
        critter->dpattern = critter->pattern;
        return;
    }
    pats = critter->type->patterns;
    for (i = 0; i < critter->type->npatterns; i++) {
        pat = &pats[i];
        if (i == critter->pattern)
            continue;
        if ((pat->flags & 2) && critter->nkids != critter->activekids)
            continue;
        if (pat->flags & 0x1000)
            continue;
        if ((double)Time < (double)(pat->interval + critter->patterntime[i]))
            continue;
        pidx = CritterMoveGetTarget(critter, &pat->vis, 0);
        if (pidx < 0)
            continue;
        if (critter->patterntime[i] < besttime) {
            bestpat = i;
            dtgtpidx = pidx;
            besttime = critter->patterntime[i];
        }
    }
    movelist = critter->type->moves;
    for (i = 0; i < critter->type->nmoves; i++) {
        m = &movelist[i];
        if (i == critter->move)
            continue;
        if (m->type < 0x7F || m->type >= 0xF0 || (m->flags & 4))
            continue;
        if ((m->flags & 2) && critter->nkids != critter->activekids)
            continue;
        if (CRIT_NODE_GONE(m, movelist))
            continue;
        if (critter->grabpidx >= 0 && m->type == 0x81) {
            bestmove = i;
            dtgtpidx = critter->grabpidx;
            goto domove;
        }
        if (m->interval > 0.0 && (double)Time < (double)(critter->movetime[i] + m->interval))
            continue;
        pidx = CritterMoveGetTarget(critter, (struct crit_vis *)m->vis, 0);
        if (pidx < 0)
            continue;
        if (!(critter->movetime[i] < besttime)) {
            if (bestpat >= 0)
                continue;
            if (bestmove >= 0 && CritterAnimInterrupt(&movelist[bestmove], m) <= 1)
                continue;
        }
        besttime = critter->movetime[i];
        bestmove = i;
        dtgtpidx = pidx;
        bestpat = -1;
    }
    if (bestpat >= 0) {
        critter->dpattern = bestpat;
        critter->dtgtpidx = dtgtpidx;
        critter->dmove = critter->type->patterns[bestpat].moveidx[0];
        return;
    }
domove:
    if (bestmove >= 0) {
        critter->dmove = bestmove;
        critter->dtgtpidx = dtgtpidx;
    }
}

GDL_STATIC void CritterLookForTranslate(struct crit_inst *critter)
{
    struct crit_move *movelist = critter->type->moves;
    struct crit_move *m;
    int nmoves = critter->type->nmoves;
    int bestmove = -1;
    float mindist = 1e21f;
    float d;
    int i;

    if (!(critter->type->flags & 0x10000))
        return;
    if (!CritterMoveTargetPos(critter, critter->tgtpos))
        return;
    for (i = 0; i < nmoves; i++) {
        m = &movelist[i];
        if (m->type < 0x30 || m->type > 0x39)
            continue;
        if (m->type == 0x38 && critter->tgtpidx < 0)
            continue;
        if (m->flags & 4)
            continue;
        if (critter->ntargets == 0 && critter->waypoint && m->speed > 0.0f) {
            bestmove = i;
            break;
        }
        if (m->interval > 0.0 && (double)Time < (double)(critter->movetime[i] + m->interval))
            continue;
        d =CritterCalcTarget(critter, (struct crit_vis *)m->vis, critter->tgtpos, 0);
        if (d < mindist) {
            mindist = d;
            bestmove = i;
        }
    }
    if (bestmove >= 0)
        critter->dmove = bestmove;
}

GDL_STATIC void CritterDoActions(struct crit_inst *critter, struct crit_move *move, int frame)
{
    struct crit_damage *dmg;
    unsigned int did;
    int r;

    if (critter->dmgdbgnode)
        DmgFxNodeUpdate(critter->dmgdbgnode, 0, 0, 0, 0, 0);
    if (move->actionframe >= 0) {
        r = CritterGetDoAction(critter, move, frame);
        did = critter->didaction;
        if (r & 1) {
            if (move->type != 0x85)
                critter->didaction |= 1;
            if (move->damageidx >= 0)
                CritterDoDamage(critter, move->damageidx, 1, !(did & 1));
        }
        if (r & 2) {
            if (move->type != 0x85)
                critter->didaction |= 2;
            if (move->damageidx2 >= 0)
                CritterDoDamage(critter, move->damageidx2, 2, !((did >> 1) & 1));
        }
    }
    if (move->damageidx >= 0) {
        dmg = &critter->type->header->damage[move->damageidx];
        if ((dmg->flags & 0x4000) && critter->maxfballtime > 0.0 && dmg->type != 1)
            return;
    }
    if (!(critter->didfx & 1) && move->movefx >= 0 && frame >= move->fxframe) {
        critter->didfx |= 1;
        CritterDoSfx(critter, move->movefx, 0, 1, -1);
    }
    if (!(critter->didfx & 2) && move->movefx2 >= 0 && frame >= move->fxframe2) {
        critter->didfx |= 2;
        CritterDoSfx(critter, move->movefx2, 0, 1, -1);
    }
}

GDL_STATIC void CritterDoTransition(struct crit_inst *critter, struct crit_move *move)
{
    struct crit_vis *vis = 0;
    struct mbnode *node;
    struct mbnode *root;
    int nidx;

    if (critter->move >= 0)
        vis = (struct crit_vis *)CRIT_MOVE(critter, critter->move)->vis;
    if (critter->tgtpidx < 0 || critter->didtrans) {
        if (critter->blindtime > 0)
            critter->tgtpidx = -1;
        else if (critter->dtgtpidx >= 0)
            critter->tgtpidx = critter->dtgtpidx;
        else
            critter->tgtpidx = CritterMoveGetTarget(critter, vis, 1);
        if (critter->didtrans) {
            critter->didaction = 0;
            critter->didfx = 0;
            if (critter->dmgdbgnode) {
                MBRemoveNode(critter->dmgdbgnode, 1);
                critter->dmgdbgnode = 0;
            }
            root = critter->root;
            nidx = move->nodeidx;
            if (nidx < 0 || !(node = critter->atree.firstanode[nidx].node))
                node = root;
            critter->movenode = node;
        }
    }
    critter->prevpos[0] = critter->nodemat[3][0];
    critter->prevpos[1] = critter->nodemat[3][1];
    critter->prevpos[2] = critter->nodemat[3][2];
    GetWorldMat(critter->movenode, critter->nodemat, 0);
}

GDL_STATIC int CritterTranslate(struct crit_inst *critter, struct crit_move *move)
{
    float trans;
    float xdir, zdir;
    float moverad;
    float dpos[4];
    float newpos[4];
    float tdist;
    float r;
    int res = 0;
    int hit;
    int phit;

    trans = level_data->ene_speed * move->speed * SPF;
    moverad = critter->type->moverad;
    if (!(moverad > 0.0f))
        return 0;
    if (move->type == 0x38) {
        dpos[0] = critter->tgtpos[0] - critter->objgrp.worldmat[3][0];
        dpos[1] = critter->tgtpos[1] - critter->objgrp.worldmat[3][1];
        dpos[2] = critter->tgtpos[2] - critter->objgrp.worldmat[3][2];
        GetVectorNormalXZ(dpos, &xdir, &zdir);
        dpos[0] = xdir * trans;
        dpos[2] = zdir * trans;
    } else {
        if (critter->type->flags & 0x40)
            GetVectorNormalXZ(critter->initmat[2], &xdir, &zdir);
        else
            GetVectorNormalXZ(critter->objgrp.worldmat[2], &xdir, &zdir);
        switch (move->type) {
        case 0x35:
            dpos[0] = -(xdir * trans);
            dpos[2] = -(zdir * trans);
            break;
        case 0x32:
            dpos[0] = -(zdir * trans);
            dpos[2] = xdir * trans;
            break;
        case 0x33:
            dpos[0] = zdir * trans;
            dpos[2] = -(xdir * trans);
            break;
        case 0x36:
            xdir *= trans;
            zdir *= trans;
            dpos[0] = xdir - zdir;
            dpos[2] = zdir + xdir;
            break;
        default:
            dpos[0] = xdir * trans;
            dpos[2] = zdir * trans;
            break;
        }
    }
    dpos[0] = SPF * critter->kbvel[0] + dpos[0];
    dpos[1] = SPF * critter->kbvel[1];
    dpos[2] = SPF * critter->kbvel[2] + dpos[2];
    newpos[0] = dpos[0] + critter->objgrp.worldmat[3][0];
    newpos[1] = dpos[1] + critter->objgrp.worldmat[3][1];
    newpos[2] = dpos[2] + critter->objgrp.worldmat[3][2];
    critter->kbvel[0] *= 0.8;
    critter->kbvel[1] *= 0.8;
    critter->kbvel[2] *= 0.8;
    if (fabs(critter->kbvel[0]) < 0.01)
        critter->kbvel[0] = 0;
    if (fabs(critter->kbvel[1]) < 0.01)
        critter->kbvel[1] = 0;
    if (fabs(critter->kbvel[2]) < 0.01)
        critter->kbvel[2] = 0;
    if (critter->kbvel[1] > 0.0f) {
        critter->kbvel[1] = critter->kbvel[1] - SPF * 100.0f;
        if (critter->kbvel[1] < 0.0f)
            critter->kbvel[1] = 0;
    }
    if (critter->type->desc->etype == 4) {
        dpos[0] = newpos[0] - critter->movecenter[0];
        dpos[1] = newpos[1] - critter->movecenter[1];
        dpos[2] = newpos[2] - critter->movecenter[2];
        if (critter->state != 1) {
            tdist = fqdist(dpos[0], dpos[2]);
            critter->moverad = tdist;
            if (critter->type->flags & 0x20) {
                if (dpos[0] > moverad)
                    dpos[0] = moverad;
                if (dpos[0] < -moverad)
                    dpos[0] = -moverad;
                if (dpos[2] > moverad)
                    dpos[2] = moverad;
                if (dpos[2] < -moverad)
                    dpos[2] = -moverad;
            } else if (tdist > moverad) {
                r = moverad / tdist;
                dpos[0] *= r;
                dpos[2] *= r;
            }
        }
        critter->objgrp.worldmat[3][0] = dpos[0] + critter->movecenter[0];
        critter->objgrp.worldmat[3][1] = dpos[1] + critter->movecenter[1];
        critter->objgrp.worldmat[3][2] = dpos[2] + critter->movecenter[2];
        return res;
    }
    dpos[0] = newpos[0] - critter->objgrp.worldmat[3][0];
    dpos[1] = newpos[1] - critter->objgrp.worldmat[3][1];
    dpos[2] = newpos[2] - critter->objgrp.worldmat[3][2];
    hit = CritterCollideWorld(critter, dpos, 0);
    hit += CritterCollideItems(critter, dpos, hit);
    phit = CritterCollidePlayers(critter, dpos, hit);
    hit += phit;
    CritterCollideCritters(critter, dpos, CritterCollideEnemies(critter, dpos, hit) + hit);
    critter->objgrp.worldmat[3][0] += dpos[0];
    critter->objgrp.worldmat[3][1] += dpos[1];
    critter->objgrp.worldmat[3][2] += dpos[2];
    if (phit)
        res = 1;
    return res;
}

/* Damage to a critter: armor and resistances, the player's experience and
 * level scaling, the hit colnode's share, then the health of the critter,
 * its parent and its children. Returns 1 when it killed one, -1 when the
 * critter isn't active. */
int CritterDamage(struct crit_inst *critter, float amt, int pidx, int type, float *hitpos,
                  float *damagedir, int audio)
{
    struct crit_move *move;
    struct crit_colnode_inst *cn;
    struct crit_inst *kid;
    char tbuf[32];
    int etype;
    int exp;
    int model;
    int idx;
    int nplayers;
    float tamt;
    float plvl;
    float dlvl;
    float kidamt;
    float n;

    if (!critter->type || critter->state < 2)
        return -1;
    move = CRIT_MOVE(critter, critter->move);
    if (move->type == 0x23) {
        amt *= 0.25;
        type &= ~0x130;
        if (move->fxframe >= 1000 && !(critter->didfx & 1) && move->movefx >= 0) {
            critter->didfx |= 1;
            CritterDoSfx(critter, move->movefx, 0, 1, -1);
        }
    }
    ModifyDamage(&amt, &type, critter->type->resist, critter->type->armor);
    etype = critter->type->desc->etype;
    if (Options.no_damage == 3 && pidx >= 0)
        amt = 10000.0f;
    if (etype != 4 && EnemyShrink < 1.0)
        amt += amt;
    critter->dmgtaken += amt;
    nplayers = lbl_00BEACB8;
    if (etype == 4 && (lbl_00BD4B20 < 1 || lbl_00BD4B20 > 4))
        amt *= crit_player_damage_mul[nplayers];
    if (pidx >= 0) {
        if (amt < 0.0f)
            tamt = 0;
        else if (amt > critter->health)
            tamt = critter->health;
        else
            tamt = amt;
        plvl = tamt / (critter->type->health * level_data->ene_health + 1.0);
        if (plvl > 1.0)
            plvl = 1.0f;
        exp = (int)(plvl * critter->type->base_exp);
        if (etype == 4)
            exp *= nplayers;
        CritterAwardExp(pidx, (float)exp);
        critter->playerDamage[pidx].f[2] += amt;
        critter->playerDamage[pidx].f[3] = Time;
        if (type & 0x800000)
            do_heal_players(tamt, &players[pidx], &critter->objgrp);
        if (etype != 4 && level_data->plevel > 0.0f) {
            n = 1.0f;
            dlvl = level_data->plevel;
            plvl = (float)players[pidx].lv;
            if (plvl < dlvl)
                n = 1.0 - (dlvl - plvl) * 0.02;
            if (n < 0.1)
                n = 0.1f;
            amt *= n;
        }
    }
    if (!(type & 0x100320) && critter->hitnodeidx >= 0) {
        cn = &critter->colnodes[critter->hitnodeidx];
        if (!(cn->damage < cn->maxdamage)) {
            amt = 0;
        } else {
            amt *= cn->colnode->damagemul;
            if (amt + cn->damage > cn->maxdamage) {
                amt = cn->maxdamage - cn->damage;
                if (cn->colnode->flags & 2) {
                    if (cn->colnode->destroyidx >= 0)
                        CritterDoDamageFX(critter, cn->colnode->destroyidx, 0, cn->worldmat[3]);
                    model = critter->type->desc->model;
                    sprintf(tbuf, lbl_0011C2C4, critter->type->desc->prefix, cn->colnode->node);
                    idx = MBOX_FindObject_Sub(tbuf, model, model, 1);
                    if (cn->mbnode) {
                        if (idx >= 0)
                            MBSetObject(cn->mbnode, idx);
                        CritterColnodeUpdateMoves(critter, cn->mbnode);
                        if ((cn->colnode->flags & 4) && cn->mbnode->child)
                            CritterRemoveColnodeSub(critter, cn->mbnode->child, 2);
                    }
                    if (cn->dmgdbgnode) {
                        MBRemoveNode(cn->dmgdbgnode, 1);
                        cn->dmgdbgnode = 0;
                    }
                }
            }
            cn->damage += amt;
        }
    }
    if (amt > 0.0) {
        critter->dmgtype |= type;
        if (damagedir) {
            critter->dmgdir[0] += damagedir[0];
            critter->dmgdir[1] += damagedir[1];
            critter->dmgdir[2] += damagedir[2];
        }
        critter->dmgtime = Time;
        if (!hitpos)
            hitpos = critter->objgrp.attn_pos;
        critter->health -= amt;
        if (critter->health <= 0.0) {
            CritterKill(critter);
            if (pidx >= 0)
                players[pidx].save.stats[players[pidx].alttype].enemies_killed++;
            return 1;
        }
        if (critter->parent) {
            critter->parent->health -= amt;
            if (critter->parent->health <= 0.0) {
                CritterKill(critter->parent);
                return 1;
            }
        }
        if (critter->nkids > 0) {
            n = 0.0f;
            for (kid = critter->child; kid; kid = kid->child)
                if (kid->state >= 2)
                    n += 1.0;
            if (n > 0.0) {
                kidamt = amt / n * 0.5;
                for (kid = critter->child; kid; kid = kid->child) {
                    if (kid->state >= 2) {
                        kid->health -= kidamt;
                        if (kid->health <= 0.0)
                            CritterKill(kid);
                    }
                }
            }
        }
        if (!(type & 0x1000000)) {
            if (!(type & 0xF)) {
                if (audio == 2 && critter->type->hit2fxidx >= 0)
                    CritterDoSfx(critter, critter->type->hit2fxidx, hitpos, 0, -1);
                else
                    CritterDoSfx(critter, critter->type->hit1fxidx, hitpos, 0, -1);
            } else {
                AddEnemyHitCol(hitpos, &critter->objgrp, type, 0, etype, critter->type->hht);
            }
            if (type & 0x100320)
                critter->flashwhite = 2;
            else if (critter->hitnodeidx >= 0)
                critter->colnodes[critter->hitnodeidx].flashwhite = 2;
        }
        if (critter->waypoint)
            critter->waypoint = 0;
    }
    return 0;
}

GDL_STATIC void CritterWorldDamage(struct crit_inst *critter, struct worldobj *wobj, float *epos,
                                   float *colpos)
{
    float kbdir[3];
    float amt = 0;
    int type = 0;
    int flags;
    int dmg;

    flags = WorldObjGetAllFlags(wobj);
    dmg = flags & 0xF0000;
    if (!dmg)
        return;
    if ((flags & 0x2000000) && !(flags & 0x8000000))
        return;
    kbdir[0] = epos[0] - colpos[0];
    kbdir[1] = 0;
    kbdir[2] = epos[2] - colpos[2];
    NormalVector2D(kbdir);
    switch (dmg) {
    case 0x10000:
        amt = 5.0f;
        break;
    case 0x20000:
        amt = 5.0f;
        type = 0x10;
        break;
    case 0x30000:
    case 0x40000:
    case 0x50000:
        amt = 15.0f;
        type = 0x20;
        break;
    }
    if (amt > 0.0)
        CritterDamage(critter, amt, -1, type, colpos, kbdir, 1);
}

int CritterCollideWorld(struct crit_inst *critter, float *dpos, int hit)
{
    struct worldcol floorcol;
    struct worldobj *wobj;
    struct worldobj *wall_colobj = 0;
    struct crit_colnode_inst *cn;
    float wall_collp[3];
    float tpos[3];
    float npos[3];
    float *ncpos = 0;
    float *cpos = critter->objgrp.coll_pos;
    float falldy = SPF * -16.0;
    float hht = critter->type->hht;
    float erad = critter->type->rad;
    float movedist, stepdy, pfloory, botdy, floory, d;
    int hitwall;
    int moveok;
    int i;

    if (critter->type->flags & 0x100) {
        for (i = 0; i < critter->type->ncolnodes; i++) {
            cn = &critter->colnodes[i];
            if (cn->mbnode && cn->damage < cn->maxdamage && (cn->colnode->flags & 8)) {
                ncpos = cn->worldmat[3];
                npos[0] = ncpos[0] + dpos[0];
                npos[1] = ncpos[1] + dpos[1];
                npos[2] = dpos[2] + ncpos[2];
                wall_colobj = EnemyWallCollide(ncpos, npos, wall_collp, cn->colnode->rad);
                if (wall_colobj)
                    break;
            }
        }
    } else {
        ncpos = cpos;
        npos[0] = cpos[0] + dpos[0];
        npos[1] = cpos[1] + dpos[1];
        npos[2] = cpos[2] + dpos[2];
        wall_colobj = EnemyWallCollide(cpos, npos, wall_collp, erad);
    }
    hitwall = 0;
    if (wall_colobj) {
        CritterWorldDamage(critter, wall_colobj, cpos, wall_collp);
        if (!(wall_colobj->flags & 0x38)
            && SlideAlongWall(ncpos, dpos, wall_collp, wall_col.mat[1], erad) < 0) {
            dpos[2] = 0;
            dpos[0] = 0;
            hitwall = 2;
        }
    }
    tpos[0] = dpos[0];
    tpos[1] = dpos[1];
    tpos[2] = dpos[2];
    movedist = NormalVector(tpos);
    d = movedist + erad;
    npos[0] = tpos[0] * d + cpos[0];
    npos[1] = tpos[1] * d + cpos[1];
    npos[2] = tpos[2] * d + cpos[2];
    stepdy = d + d;
    botdy = -hht - 3.0;
    wobj = FloorCollide(npos, &floorcol, 1.0f, hht, botdy, 0, 2);
    if (!wobj) {
        moveok = 0;
    } else {
        moveok = 1;
        CritterWorldDamage(critter, wobj, cpos, floorcol.mat[3]);
        pfloory = critter->objgrp.worldmat[3][1] - critter->type->y_offset;
        critter->floorpos[0] = floorcol.mat[3][0];
        critter->floorpos[1] = floorcol.mat[3][1];
        critter->floorpos[2] = floorcol.mat[3][2];
        floory = floorcol.mat[3][1];
        d = floory - pfloory;
        if (d < 0.0f)
            d = -d;
        if (d > stepdy)
            goto fallback;
        if (movedist > 0.0 && !(movedist * 0.1 >= d)) {
            npos[0] = cpos[0] + dpos[0];
            npos[1] = cpos[1] + dpos[1];
            npos[2] = dpos[2] + cpos[2];
            wobj = FloorCollide(npos, &floorcol, 1.0f, hht, botdy, 0, 2);
            if (!wobj)
                goto fallback;
            critter->floorpos[0] = floorcol.mat[3][0];
            critter->floorpos[1] = floorcol.mat[3][1];
            critter->floorpos[2] = floorcol.mat[3][2];
            floory = floorcol.mat[3][1];
        }
        goto adjust;
    fallback:
        moveok = 0;
        wobj = FloorCollide(cpos, &floorcol, 1.0f, hht, botdy, 0, 2);
        if (wobj) {
            critter->floorpos[0] = floorcol.mat[3][0];
            critter->floorpos[1] = floorcol.mat[3][1];
            critter->floorpos[2] = floorcol.mat[3][2];
            floory = floorcol.mat[3][1];
        } else {
            floory = pfloory;
        }
    adjust:
        d = floory - pfloory;
        if (d < falldy)
            d = falldy;
        dpos[1] = d + dpos[1];
    }
    if (!moveok) {
        dpos[2] = 0;
        dpos[0] = 0;
        hitwall |= 0x10;
    }
    critter->hitwall = hitwall;
    if (wobj) {
        if (wobj->nodeptr && (wobj->flags & 0x1000))
            MBNodeSetParent(critter->objgrp.node, wobj->nodeptr);
        else
            MBNodeSetParent(critter->objgrp.node, lbl_00BDB1B8);
        if (critter->shadow) {
            CopyMat3(floorcol.mat, critter->shadow->mat);
            critter->shadow->mat[3][0] = critter->objgrp.worldmat[3][0];
            critter->shadow->mat[3][1] = critter->objgrp.worldmat[3][1];
            critter->shadow->mat[3][2] = critter->objgrp.worldmat[3][2];
            critter->shadow->mat[3][1] = floorcol.mat[3][1] + 0.1;
        }
    }
    return hitwall;
}

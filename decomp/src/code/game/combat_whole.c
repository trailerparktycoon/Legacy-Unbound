/* code\game\combat.c, the whole file. Not a unit itself: each combat unit
 * (combat.c to combat_5.c, combat.4.c) includes it, cc.py drops the functions
 * outside the unit's range, and statics.txt exports the static StartMissile
 * (register arguments: dir in ecx, minfo in edx, fxflags in eax) from
 * combat_3.c for the asm EnemyStartMissile and for PlayerStartMissile in
 * combat_5.c. InitPlayerMissiles (combat.2.c), EnemyStartMissile
 * (combat_3b.c) are non-matching units. */
#include "shared/gdl_static.h"
#include <math.h>
#include <string.h>
#include "shared/player.h"
#include "shared/enemy.h"
#include "shared/item.h"
#include "shared/gauntworld.h"
#include "game/atree.h"

struct atreelist;
struct atreeheader;
struct TEXDEF;

struct MISSILEINFO {
    int dmgtype;                             /* 0x00; enum DMG_TYPE */
    float damage;                            /* 0x04 */
    float speed;                             /* 0x08 */
    float colrad;                            /* 0x0C */
    float hitrad;                            /* 0x10 */
    float pyrvel[3];                         /* 0x14 */
    float weight;                            /* 0x20 */
    int fxhit;                               /* 0x24 */
    int audio;                               /* 0x28 */
    int wallsnd;                             /* 0x2C */
}; /* 0x30 */

struct MISSILEDESC {
    char throwdesc[4];                       /* 0x00 */
    char throwlvl[11];                       /* 0x04 */
    unsigned int mbflags;                    /* 0x10 */
}; /* 0x14 */

struct MISSILETREEINFO {
    struct atreeheader *throwheader;         /* 0x00 */
    unsigned int throw_mbflags;              /* 0x04 */
}; /* 0x08 */

/* The PDB playermodelinfo and plyr_data, as far as this file reads them. */
struct playermodelinfo {
    /* game/player.h's fields: they keep the offsets right on 64-bit builds */
    int type;                                /* 0x00 */
    int color;                               /* 0x04 */
    int level;                               /* 0x08 */
    char *hidden;                            /* 0x0C */
    int model;                               /* 0x10 */
    int atree;                               /* 0x14 */
    int geosize;                             /* 0x18 */
    int animsize;                            /* 0x1C */
    int texsize;                             /* 0x20 */
    struct atreelist *animmem;               /* 0x24 */
    int anim2size;                           /* 0x28 */
    int atree2;                              /* 0x2C */
    struct atreelist *geoatreelist;          /* 0x30 anim2mem */
    int model2;                              /* 0x34 */
    int atree3;                              /* 0x38 */
    int geo2size;                            /* 0x3C */
    int anim3size;                           /* 0x40 */
    int tex2size;                            /* 0x44 */
    struct atreelist *sfxatreelist;          /* 0x48 anim3mem */
}; /* 0x4C */

struct plyr_data {
    char pad00[0x5C];
    float weapon_offset[3];                  /* 0x5C */
    char pad68[0xF0];
    float turboa_offset[3];                  /* 0x158 */
    char pad164[0x18];
    float streakfwdmul;                      /* 0x17C */
}; /* 0x180 */

#include "game/effect.h"

/* A magic item's info (type 1): the magic type it starts. */
struct magicinfo {
    int type;                                /* 0x00 */
    int subtype;                             /* 0x04 */
    char pad08[0x34];
    int magic;                               /* 0x3C */
};

/* The preferences (PDB PREFS); only multiplayer is read here. */
struct PREFS {
    int pad00[7];
    int multiplayer;                         /* 0x1C */
};

void sprintf(char *buf, const char *fmt, ...);
int toupper(int c);
void FatalErrorC(char *fmt, int code);
void AudioEndGame(void);
#define DBG ((void (*)())AudioEndGame)
char *EnemyTypeDesc(int type);
struct atreeheader *AtreeMatch(struct atreelist *list, char *desc, int warn);
int InitCustomEffect(struct atreelist *anim_list, char *fxdesc, int zmod, int alpha);
int MBOX_FindTexture(char *name, struct TEXDEF **tex);
float fqdist(float x, float y);
float PointLineColl(float *pt, float *linea, float *lineb, float *colpt);
float NormalVector(float *v);
float NormalVector2D(float *v);
float Random(float max);
void WorldVector(float *bodvec, float *uvec, float (*uvs)[4]);
int StartFXTree(struct atreeheader *atreehdr, float *pos, float maxlen, int flags, int mbflags);
int StartFXSub(int type, float *pos, float maxlen, int flags, int mbflags);
void DeleteEffect(int idx, int force);
void SfxSetPhysics(int idx, float *vel, float *pyrvel, float weight, float colrad);
void SfxSetHit(int idx, int fxhit, int hitaudio, int wallsnd);
void SfxSetDamage(int idx, float damage, int type, float radius, float delay, int owner);
void ScaleFX(int idx, float sx, float sy, float sz);
void SfxSetStreak(int idx, int texidx, unsigned int color, int alpha, float scale, float fwdmul);
void SfxSetLight(int fxidx, float rad, float *color);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);
struct worldobj *WeaponWallCollide(float *startp, float *endp, float *collp, float rad);
struct item *WeaponItemCollide(float *startp, float *endp, float *colp, float rad, int all, int pidx);
float DamageItem(struct item *item, float damage, int dmgtype, int player);
void AddWallHitCol(float *pos, int type);
void AddItemHitCol(float *pos, int type, int kill);
void AddExp(int player, int xp, int close);
void start_magic(int num, float *pos, float rangemod, int dmgtype, int type);
void NewHelp(int num, int pnum, float *pos);
void DeleteItem(struct item *item, int delchest);

extern float Time;
extern float EnemyShrink;
extern int BossActive;
extern struct PREFS GamePrefs;
extern struct effect Effects[64];
extern struct atreeheader *EffectHeaders[];

/* The file's .data (asm data units): tables and strings. */
extern struct MISSILEDESC lbl_00119BA8[16];
extern struct MISSILEINFO lbl_00119CE8[8];   /* the PDB's PlayerMissileInfo[8] */
extern char lbl_00119E68[5][8];
extern char lbl_00119E90[3][8];
extern struct MISSILEINFO EnemyMissileInfo[][3];
extern struct MISSILEINFO BallistaMissileInfo;
extern struct MISSILEINFO BossElecMissileInfo;
extern struct MISSILEINFO BossAcidMissileInfo;
extern unsigned int streak_color[4];
extern int lbl_0011B04C[];
extern float lbl_0011B08C[3];
extern float lbl_0011B0B8[3];
#define PlayerMissileDesc lbl_00119BA8
#define PlayerMissileInfo lbl_00119CE8
#define DmgTypeDesc lbl_00119E68
#define EnemyMissileDesc lbl_00119E90
#define streak_alpha lbl_0011B04C
#define pojo_offset lbl_0011B08C
#define missile_light_color lbl_0011B0B8

extern char lbl_0011AEF8[], lbl_0011AF04[], lbl_0011AF10[], lbl_0011AF1C[];
extern char lbl_0011AF3C[], lbl_0011AF4C[], lbl_0011AF58[], lbl_0011AF64[];
extern char lbl_0011AF70[], lbl_0011AF7C[], lbl_0011AF88[], lbl_0011AF90[];
extern char lbl_0011AF98[], lbl_0011AFA0[], lbl_0011AFB0[], lbl_0011AFC0[];
extern char lbl_0011AFD0[], lbl_0011AFE0[], lbl_0011AFEC[], lbl_0011AFF8[];
extern char lbl_0011B008[], lbl_0011B018[], lbl_0011B034[], lbl_0011B06C[];
extern char lbl_0011B098[];

/* The exp tables (another file's data; PDB names by the .data delta). */
extern int lbl_0011D0E8[], lbl_0011D170[], lbl_0011D1F8[], lbl_0011D280[];
#define exp_damaged_by_weapon lbl_0011D0E8
#define exp_killed_by_weapon lbl_0011D170
#define exp_damaged_by_attack lbl_0011D1F8
#define exp_killed_by_attack lbl_0011D280

/* Communal globals, unnamed in symbols.txt (their PDB names, by the
 * +0x70380 delta or by the neighbouring named globals). */
extern struct playermodelinfo lbl_00BCDA00[4];
extern struct plyr_data *lbl_00BB4EE0[4];
extern struct atreelist *lbl_00BD4920;
extern struct atreelist *lbl_00BD12C4;
extern struct atreelist *lbl_00BDAF80[];
extern int lbl_00BED088;
extern int lbl_00BEB0B0;
extern struct atreeheader *lbl_00BEB0B4, *lbl_00BEB0B8, *lbl_00BEB190;
extern struct atreeheader *lbl_00BEB1C0, *lbl_00BEB1C4, *lbl_00BEB1F4;
extern struct atreeheader *lbl_00BEB1F8, *lbl_00BEB1FC, *lbl_00BEB200;
extern struct atreeheader *lbl_00BEB234;
extern struct atreeheader *lbl_00BEB0C0[4][5];
extern int lbl_00BEB140[4][5];
extern struct MISSILETREEINFO lbl_00BEB120[4];
extern struct atreeheader *lbl_00BEB1A0[4][2];
extern struct atreeheader *lbl_00BEB220[5];
extern int lbl_00BEB1E0[5];
extern struct atreeheader *lbl_00BEAF60[][3];
#define PlayerModelData lbl_00BCDA00
#define PlayerData lbl_00BB4EE0
#define weapon_models lbl_00BD4920
#define powerup_models lbl_00BD12C4
#define enemy_anim lbl_00BDAF80
#define BossType lbl_00BED088
#define WeaponStreakTex lbl_00BEB0B0
#define PojoTree lbl_00BEB0B4
#define BossElecTree lbl_00BEB0B8
#define WeapHoldFxTree lbl_00BEB0C0
#define PlayerMissileTreeInfo lbl_00BEB120
#define WeapThrowFx lbl_00BEB140
#define BreatheFireTree lbl_00BEB190
#define FamiliarTree lbl_00BEB1A0
#define FireShieldTree lbl_00BEB1C0
#define WingsTree lbl_00BEB1C4
#define pmissile_sfxidx lbl_00BEB1E0
#define BreatheElecTree lbl_00BEB1F4
#define BallistaTree lbl_00BEB1F8
#define BreatheAcidTree lbl_00BEB1FC
#define BossAcidTree lbl_00BEB200
#define FamiliarSpit lbl_00BEB220
#define PhoenixTree lbl_00BEB234
#define EnemyMissileTree lbl_00BEAF60

void ResetPlayerMissiles(void)
{
    memset(PlayerMissileTreeInfo, 0, sizeof(PlayerMissileTreeInfo));
}

/* InitPlayerMissiles (0x2C960, non-matching): all but the prologue, where the
 * original keeps alttype in esi from the load and the throwlvl character
 * in al; cl loads alttype through eax and uses dl. */
void InitPlayerMissiles(struct player *pp)
{
    int err;
    struct atreelist *player_anim_geo;
    char tbuf[0x20];
    int i;
    int idx;
    int alt;
    struct atreelist *player_anim;

    idx = pp->index;
    player_anim = PlayerModelData[idx].sfxatreelist;
    player_anim_geo = PlayerModelData[idx].geoatreelist;
    alt = pp->alttype;
    err = 0;
    if (PlayerMissileDesc[alt].throwlvl[pp->lv / 10] == 0x30) {
        sprintf(tbuf, lbl_0011AEF8, PlayerMissileDesc[alt].throwdesc);
        PlayerMissileTreeInfo[idx].throwheader = AtreeMatch(player_anim_geo, tbuf, 0);
    } else {
        sprintf(tbuf, lbl_0011AF04, PlayerMissileDesc[alt].throwdesc,
                PlayerMissileDesc[alt].throwlvl[pp->lv / 10]);
        PlayerMissileTreeInfo[idx].throwheader = AtreeMatch(player_anim, tbuf, 0);
    }
    if (!PlayerMissileTreeInfo[idx].throwheader) {
        sprintf(tbuf, lbl_0011AF10, PlayerMissileDesc[alt].throwdesc);
        PlayerMissileTreeInfo[idx].throwheader = AtreeMatch(player_anim_geo, tbuf, 0);
        if (!PlayerMissileTreeInfo[idx].throwheader) {
            DBG(lbl_0011AF1C, tbuf);
            err = 1;
        }
    }
    PlayerMissileTreeInfo[idx].throw_mbflags = PlayerMissileDesc[alt].mbflags;
    for (i = 0; i < 5; i++) {
        if (DmgTypeDesc[i][0]) {
            sprintf(tbuf, lbl_0011AF3C, DmgTypeDesc[i]);
            tbuf[15] = 0;
            WeapHoldFxTree[idx][i] = AtreeMatch(player_anim, tbuf, 1);
            sprintf(tbuf, lbl_0011AF4C, DmgTypeDesc[i][0]);
            tbuf[15] = 0;
            WeapThrowFx[idx][i] = InitCustomEffect(player_anim, tbuf, 0, 0);
        } else {
            WeapHoldFxTree[idx][i] = 0;
            WeapThrowFx[idx][i] = -1;
        }
    }
    WeaponStreakTex = MBOX_FindTexture(lbl_0011AF58, 0);
    BallistaTree = AtreeMatch(weapon_models, lbl_0011AF64, 1);
    BossElecTree = AtreeMatch(weapon_models, lbl_0011AF70, 1);
    BossAcidTree = AtreeMatch(weapon_models, lbl_0011AF7C, 1);
    if (powerup_models) {
        PhoenixTree = AtreeMatch(powerup_models, lbl_0011AF88, 1);
        WingsTree = AtreeMatch(powerup_models, lbl_0011AF90, 1);
        PojoTree = AtreeMatch(powerup_models, lbl_0011AF98, 1);
        BreatheFireTree = AtreeMatch(powerup_models, lbl_0011AFA0, 1);
        BreatheElecTree = AtreeMatch(powerup_models, lbl_0011AFB0, 1);
        BreatheAcidTree = AtreeMatch(powerup_models, lbl_0011AFC0, 1);
    } else {
        PhoenixTree = 0;
        WingsTree = 0;
        PojoTree = 0;
        BreatheFireTree = 0;
        BreatheElecTree = 0;
        BreatheAcidTree = 0;
    }
    FireShieldTree = AtreeMatch(weapon_models, lbl_0011AFD0, 1);
    FamiliarTree[idx][0] = AtreeMatch(player_anim, lbl_0011AFE0, 1);
    FamiliarTree[idx][1] = AtreeMatch(player_anim, lbl_0011AFEC, 1);
    FamiliarSpit[idx] = AtreeMatch(player_anim, lbl_0011AFF8, 1);
    FamiliarSpit[4] = AtreeMatch(weapon_models, lbl_0011B008, 1);
    if (err)
        FatalErrorC(lbl_0011B018, 0x800000);
}

void InitEnemyMissiles(int type)
{
    char tbuf[0x20];
    char *s;
    int i;

    for (i = 0; i < 3; i++) {
        if (enemy_anim[type]) {
            sprintf(tbuf, lbl_0011B034, EnemyTypeDesc(type), EnemyMissileDesc[i]);
            for (s = tbuf; *s; s++)
                *s = toupper(*s);
            EnemyMissileTree[type][i] = AtreeMatch(enemy_anim[type], tbuf, 0);
        } else
            EnemyMissileTree[type][i] = 0;
    }
}

void CalcTargetDir(float *dvec, float speed, float invspeed, float weight, float deltay)
{
    float dist = fqdist(dvec[0], dvec[2]);
    float inv = dist > 0.001 ? 1.0 / dist : 1.0;
    dvec[0] *= inv;
    dvec[2] *= inv;
    dvec[1] = ((deltay + dvec[1]) * (inv * speed) + dist * invspeed * weight * 0.5) * invspeed;
}

GDL_STATIC int StartMissile(int idx, float *pos, float *dir, float speed, float damage, int type,
                        struct MISSILEINFO *minfo, struct atreeheader *mtree, int count, int fxflags)
{
    float vel[3];
    float maxlen;
    int wallsnd;
    float colrad;
    int fx;
    int big;
    unsigned int color;
    int alpha;
    int tex;

    maxlen = 3.0f;
    wallsnd = minfo->wallsnd;
    if (type & 0x480000) {
        maxlen = 2.0f;
        if (wallsnd == 5) {
            if (!count)
                wallsnd = (type & 0x400000) ? 7 : 6;
            else
                wallsnd = 0;
        }
    }
    vel[0] = speed * dir[0];
    vel[1] = speed * dir[1];
    vel[2] = speed * dir[2];
    if (vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2] < 0.001)
        FatalErrorC(lbl_0011B06C, 0x800000);
    if (idx > 0) {
        if (GamePrefs.multiplayer == 1)
            fxflags |= 0x200F;
        else if (GamePrefs.multiplayer == 2)
            fxflags |= 0xF;
        else
            fxflags |= 0x20E;
        if (type & 0x100000)
            fxflags &= ~4;
    } else
        fxflags |= 0x1107;
    if (minfo->pyrvel[0] == 0.0 && minfo->pyrvel[1] == 0.0 && minfo->pyrvel[2] == 0.0)
        fxflags |= 0x20000;
    fx = StartFXTree(mtree, pos, maxlen, fxflags | 0x1000000, 0x80000);
    colrad = minfo->colrad;
    big = type & 0x2000000;
    if (big)
        colrad *= 1.8;
    SfxSetPhysics(fx, vel, minfo->pyrvel, minfo->weight, colrad);
    SfxSetHit(fx, minfo->fxhit, minfo->audio, wallsnd);
    SfxSetDamage(fx, damage, minfo->dmgtype | type, minfo->hitrad, 0, idx);
    if (big)
        ScaleFX(fx, 1.8f, 1.8f, 1.8f);
    if (idx > 0) {
        tex = WeaponStreakTex;
        if ((type & 0x100000) && !big) {
            color = 0xFFFFFF;
            alpha = 0x40;
        } else {
            color = streak_color[players[idx - 1].plyr_color];
            alpha = streak_alpha[players[idx - 1].type];
            if (big) {
                alpha += 0x40;
                if ((unsigned int)alpha >= 0xFF)
                    alpha = 0xFF;
            }
        }
        SfxSetStreak(fx, tex, color, alpha, 0, PlayerData[idx - 1]->streakfwdmul);
    }
    return fx;
}

/* EnemyStartMissile (0x2D020, non-matching): all but one load in the
 * Random branch, where the original reads minfo->weight for CalcTargetDir
 * before the fmul by ene_macc and cl after it. The switch's y offset is its
 * own register-only local (yoff); reusing deltay costs an fxch. */
int EnemyStartMissile(struct enemy *ep, float *target, float *startpos, int mtype)
{
    float damage;
    float dir[3];
    float tdir[3];
    int fxflags;
    struct atreeheader *mtree;
    int dmgtype;
    float invspeed;
    float pos1[3];
    float speed;
    float pos2[3];
    float deltay;
    struct MISSILEINFO *minfo;
    int fx;
    float yoff;

    minfo = &EnemyMissileInfo[ep->type][mtype];
    fxflags = 0;
    mtree = EnemyMissileTree[ep->type][mtype];
    if (!mtree) {
        DBG(lbl_0011B098, ep->type, mtype);
        return 0;
    }
    speed = level_data->ene_mspeed * minfo->speed;
    invspeed = 1.0 / speed;
    dir[0] = target[0] - startpos[0];
    dir[1] = target[1] - startpos[1];
    dir[2] = target[2] - startpos[2];
    if (mtype == 2)
        NormalVector(dir);
    else {
        deltay = (mtype == 1) ? -5.5f : -3.5f;
        deltay += (Random(5.0f) - 2.5) * level_data->ene_macc;
        CalcTargetDir(dir, speed, invspeed, minfo->weight, deltay);
    }
    if (dir[1] < 0.0)
        dir[1] = 0;
    tdir[0] = dir[0];
    tdir[1] = dir[1];
    tdir[2] = dir[2];
    NormalVector2D(tdir);
    if (tdir[0] * ep->objgrp.worldmat[2][0] + tdir[2] * ep->objgrp.worldmat[2][2] < 0.707)
        return 0;
    dmgtype = ep->atts.damagetype;
    pos1[0] = startpos[0];
    pos1[1] = startpos[1];
    pos1[2] = startpos[2];
    yoff = (mtype == 2) ? 0.0f : 2.5f;
    switch (ep->type) {
    case 4:
        if (mtype == 0)
            yoff = 1.5f;
        break;
    case 13:
        if (mtype == 0)
            yoff = 1.0f;
        break;
    case 7:
    case 24:
        if (mtype == 2)
            yoff = 1.5f;
        break;
    case 14:
        if (mtype == 2)
            yoff = 1.0f;
        else if (mtype == 0)
            yoff = 1.5f;
        break;
    case 17:
        yoff = 2.0f;
        pos1[0] += 2.0f * dir[0];
        pos1[2] += 2.0f * dir[2];
        break;
    case 23:
        if (mtype == 0)
            yoff = 0.0f;
        else if (mtype == 1) {
            yoff = 0.0f;
            pos1[0] -= dir[0] * 2.5;
            pos1[2] -= dir[2] * 2.5;
        }
        break;
    case 27:
        fxflags = 0x8000000;
        dmgtype |= 0x100000;
        yoff = 0.0f;
        break;
    }
    pos1[1] = yoff + pos1[1];
    pos2[0] = dir[0] * 3.0 + pos1[0];
    pos2[1] = dir[1] * 3.0 + pos1[1];
    pos2[2] = dir[2] * 3.0 + pos1[2];
    if (WeaponWallCollide(pos1, pos2, 0, minfo->colrad))
        return 0;
    if (WeaponItemCollide(pos1, pos2, 0, minfo->colrad, 0, -1))
        return 0;
    damage = minfo->damage;
    if (EnemyShrink < 1.0)
        damage *= 0.5;
    if (mtype == 0)
        dmgtype |= 0x20000;
    else if (mtype == 2)
        dmgtype |= 0x40000;
    fx = StartMissile(0, pos2, dir, speed, damage, dmgtype, minfo, mtree, 0, fxflags);
    if (EnemyShrink < 1.0)
        ScaleFX(fx, EnemyShrink, EnemyShrink, EnemyShrink);
    if (mtype == 1)
        SfxSetLight(fx, 5.0f, missile_light_color);
    return 1;
}

/* LineCylinderCollide: the tests nest with one return 0 at the end. */
int LineCylinderCollide(float *ppos, float *startp, float *endp, float *resp,
                        float rad, float hheight, int towards)
{
    float colp[3];
    float dist;
    float dpos[3];
    float dpos2[3];
    float len;

    if (!(PointLineColl(ppos, startp, endp, colp) > rad + hheight)) {
        dpos[0] = colp[0] - ppos[0];
        dpos[1] = colp[1] - ppos[1];
        dpos[2] = colp[2] - ppos[2];
        if (!(fqdist(dpos[0], dpos[2]) > rad) && !((float)fabs(dpos[1]) > hheight)) {
            if (towards) {
                dpos[0] = ppos[0] - startp[0];
                dpos[1] = 0;
                dpos[2] = ppos[2] - startp[2];
                dist = NormalVector2D(dpos);
                if (dist <= rad) {
                    dpos2[0] = endp[0] - startp[0];
                    dpos2[1] = 0;
                    dpos2[2] = endp[2] - startp[2];
                    len = NormalVector2D(dpos2);
                    if (dist < 0.001) {
                        if (len < 0.001) {
                            if (resp) {
                                resp[0] = colp[0];
                                resp[1] = colp[1];
                                resp[2] = colp[2];
                            }
                            return 1;
                        }
                        return 0;
                    }
                    if (dpos2[2] * dpos[2] + dpos2[0] * dpos[0] < -0.01)
                        return 0;
                }
            }
            if (resp) {
                resp[0] = colp[0];
                resp[1] = colp[1];
                resp[2] = colp[2];
            }
            return 1;
        }
    }
    return 0;
}

struct player *MissileCollidePlayer(float *startp, float *endp, float *resp, float weaprad)
{
    float hheight;
    float rad;
    struct player *pp;
    int i;

    for (i = 0; i < 4; i++) {
        pp = &players[i];
        if (pp->state == 1) {
            hheight = weaprad + pp->hht;
            rad = weaprad + pp->rad;
            if (LineCylinderCollide(pp->objgrp.coll_pos, startp, endp, resp, rad, hheight, 0))
                return pp;
        }
    }
    return 0;
}

/* The height test sums sqspeedy and the enemy's half height before weaprad;
 * without the cast cl adds weaprad first. */
int MissileCollideEnemy(float *startp, float *endp, float *resp, float weaprad, int owner,
                        int check, int first)
{
    float hheight;
    float rad;
    float sqspeedxz;
    float sqspeedy;
    int i;
    struct enemy *ep;
    float dx, dy, dz;

    dx = endp[0] - startp[0];
    dy = endp[1] - startp[1];
    dz = endp[2] - startp[2];
    sqspeedxz = dx * dx + dz * dz;
    sqspeedy = dy * dy;
    for (i = first; i < 25; i++) {
        ep = &enemies[i];
        if (ep->state != 1 && ep->state != 6)
            continue;
        if (check && Time < ep->fxhittime[owner])
            continue;
        hheight = weaprad + ep->hht;
        rad = weaprad + ep->rad;
        dx = ep->objgrp.coll_pos[0] - endp[0];
        dz = ep->objgrp.coll_pos[2] - endp[2];
        if (dx * dx + dz * dz > rad * rad + sqspeedxz)
            continue;
        if (ep->objgrp.coll_pos[1] - endp[1] > (float)(sqspeedy + ep->hht) + weaprad)
            continue;
        if (LineCylinderCollide(ep->objgrp.coll_pos, startp, endp, resp, rad, hheight, 0))
            return i;
    }
    return -1;
}

int DamageColor(int dmgtype)
{
    switch (dmgtype & 0xF) {
    case 1:
        return 2;
    case 2:
        return 1;
    case 3:
        return 0;
    case 4:
        return 3;
    }
    return -1;
}

/* resist, amuletmul and vulnerable take the boss or normal factors; armor
 * is what an undefended hit loses before the type factors. */
void ModifyDamage(float *dmgp, int *typep, int armortype, float armor)
{
    float resist;
    float vulnerable;
    float amuletmul;
    float dmg;
    int type;

    type = *typep;
    dmg = *dmgp;
    if (armortype & 0x100000) {
        if (*dmgp > 1.0)
            *dmgp = -*dmgp * 0.1;
        else
            *dmgp = 0;
        return;
    }
    if ((armortype & 0x10000) || ((armortype & 0x1000) && (type & 0x200)) ||
        ((armortype & 0x2000) && (type & 0x800))) {
        *dmgp = 0;
        return;
    }
    if (BossType >= 0) {
        resist = 0.75f;
        amuletmul = 1.25f;
        vulnerable = 1.5f;
    } else {
        resist = 0.5f;
        amuletmul = 1.5f;
        vulnerable = 2.0f;
    }
    if (armortype & 0x40000)
        *typep = type & 0xFFFEFE8F;
    if ((armortype & 0x10) && (type & 0x200))
        dmg *= resist;
    if (!(type & 0xA00)) {
        if (dmg >= 0) {
            if (dmg <= armor)
                dmg = 0;
            else
                dmg -= armor;
        } else
            dmg = -dmg;
    }
    if (dmg > 0.0) {
        switch (type & 0xF) {
        case 1:
            if (armortype & 1)
                dmg *= resist;
            else if (armortype & 0x100)
                dmg = 0;
            else if ((armortype & 2) || (armortype & 0x200))
                dmg *= vulnerable;
            else
                dmg *= amuletmul;
            break;
        case 2:
            if (armortype & 2)
                dmg *= resist;
            else if (armortype & 0x200)
                dmg = 0;
            else if ((armortype & 1) || (armortype & 0x100))
                dmg *= vulnerable;
            else
                dmg *= amuletmul;
            break;
        case 3:
            if (armortype & 4)
                dmg *= resist;
            else if (armortype & 0x400)
                dmg = 0;
            else if ((armortype & 8) || (armortype & 0x800))
                dmg *= vulnerable;
            else
                dmg *= amuletmul;
            break;
        case 4:
            if (armortype & 8)
                dmg *= resist;
            else if (armortype & 0x800)
                dmg = 0;
            else if ((armortype & 4) || (armortype & 0x400))
                dmg *= vulnerable;
            else
                dmg *= amuletmul;
            break;
        }
    }
    *dmgp = dmg;
}

/* lvl doubles as the magic type, loaded before the position copies. */
void PlayerDamagedItem(struct player *pp, struct item *ip, int kill)
{
    float pos[3];
    float pos2[3];
    int lvl;
    struct magicinfo *info;

    info = (struct magicinfo *)ip->info;
    switch (info->type) {
    case 1:
        if (ip->activetime <= 0 && info->subtype == 4) {
            lvl = info->magic;
            pos[0] = ip->objgrp.attn_pos[0];
            pos[1] = ip->objgrp.attn_pos[1];
            pos[2] = ip->objgrp.attn_pos[2];
            pos2[0] = pp->objgrp.attn_pos[0];
            pos2[1] = pp->objgrp.attn_pos[1];
            pos2[2] = pp->objgrp.attn_pos[2];
            start_magic(pp->index, pos, 0.8f, lvl, 0);
            NewHelp(0xE, pp->index, pos2);
            DeleteItem(ip, 1);
        }
        break;
    case 3:
        if (kill) {
            pp->kill_enemies_only = 0;
            pp->save.stats[pp->alttype].generators_destroyed++;
        }
        lvl = *(short *)&ip->data;
        if (lvl == -2)
            lvl = 1;
        else if (lvl == -3)
            lvl = 2;
        else if (lvl < 0)
            lvl = 0;
        if (kill)
            AddExp(pp->index, exp_killed_by_weapon[lvl] * 5, 0);
        else
            AddExp(pp->index, exp_damaged_by_weapon[lvl] * 5, 0);
        break;
    }
}

void PlayerDamagedEnemy(struct player *pp, struct enemy *ep, int e_oldstate, int kill, int close)
{
    int lvl;

    if (ep->type == BossType && !BossActive)
        return;
    if (e_oldstate != 1 && e_oldstate != 6)
        return;
    if (kill > 0 && ep->birth_style == 0) {
        if (++pp->kill_enemies_only >= 10 && BossType < 0)
            NewHelp(0x16, pp->index, pp->objgrp.attn_pos);
    }
    lvl = ep->type;
    if (lvl == -2)
        lvl = 1;
    else if (lvl == -3)
        lvl = 2;
    else if (lvl < 0)
        lvl = 0;
    if (close) {
        if (kill)
            AddExp(pp->index, exp_killed_by_attack[lvl], 1);
        else
            AddExp(pp->index, exp_damaged_by_attack[lvl], 1);
    } else {
        if (kill)
            AddExp(pp->index, exp_killed_by_weapon[lvl], 0);
        else
            AddExp(pp->index, exp_damaged_by_weapon[lvl], 0);
    }
}

/* idx (pp->index before the loop) shares i's slot; i is set before the
 * angle tables so cl stores sintab[0] from the zeroed register. DamageItem's
 * result goes through speed, which is set again before it is read. */
int PlayerStartMissile(struct player *pp, float *dir, float attdist, float power, int dmgtype,
                       int offsetflag)
{
    float damage;
    int fxflags;
    struct atreeheader *mtree;
    float colp[3];
    int dmgidx;
    float pos0[3];
    float dir2[3];
    struct MISSILEINFO *minfo;
    int weapspecial;
    float pos1[3];
    float speed;
    int i;
    int fxmbflags;
    float pos2[3];
    float costab[5];
    float sintab[5];
    float scale;
    int ballista;
    struct item *ip;
    int kill;
    int fx;
    int child;
    int tfx;
    int flags;
    int idx;

    idx = pp->index;
    fxflags = 0;
    weapspecial = 0;
    fxmbflags = PlayerMissileTreeInfo[idx].throw_mbflags;
    dmgidx = dmgtype & 0xF;
    if (pp->atts.special & 0x8000) {
        minfo = &BossElecMissileInfo;
        weapspecial = 1;
    } else if (pp->atts.special & 0x4000) {
        minfo = &BossAcidMissileInfo;
        weapspecial = 1;
    } else if ((dmgtype & 0x100000) && !(dmgtype & 0x2000000)) {
        minfo = &BallistaMissileInfo;
        weapspecial = 1;
    } else
        minfo = &PlayerMissileInfo[pp->type];
    damage = power * pp->atts.missiledmg;
    if (pp->atts.special & 0x400)
        WorldVector(pojo_offset, pos0, pp->objgrp.worldmat);
    else if (offsetflag == 1)
        WorldVector(PlayerData[idx]->weapon_offset, pos0, pp->objgrp.worldmat);
    else if (offsetflag == 2)
        WorldVector(PlayerData[idx]->turboa_offset, pos0, pp->objgrp.worldmat);
    else {
        pos0[0] = 0;
        pos0[1] = 0;
        pos0[2] = 0;
    }
    pos0[0] += pp->objgrp.coll_pos[0];
    pos0[1] += pp->objgrp.coll_pos[1];
    pos0[2] += pp->objgrp.coll_pos[2];
    ballista = dmgtype & 0x100000;
    pos1[0] = pos0[0] - dir[0] * 3.0;
    pos1[1] = pos0[1] - dir[1] * 3.0;
    pos1[2] = pos0[2] - dir[2] * 3.0;
    pos2[0] = 2.0f * dir[0] + pos0[0];
    pos2[1] = 2.0f * dir[1] + pos0[1];
    pos2[2] = 2.0f * dir[2] + pos0[2];
    if (!ballista && WeaponWallCollide(pos1, pos2, colp, minfo->colrad)) {
        if (dmgtype & 0x200000) {
            pos2[0] = pos1[0];
            pos2[1] = pos1[1];
            pos2[2] = pos1[2];
        } else {
            AddWallHitCol(colp, dmgtype);
            return -1;
        }
    }
    ip = WeaponItemCollide(pos1, pos2, colp, minfo->colrad, 0, pp->index);
    if (ip) {
        if ((speed = DamageItem(ip, damage, dmgtype, pp->index)) >= 0.0) {
            kill = speed == 0.0;
            PlayerDamagedItem(pp, ip, kill);
            AddItemHitCol(colp, dmgtype, kill);
        } else
            AddWallHitCol(colp, dmgtype);
        if (!ballista)
            return -1;
    }
    speed = (pp->atts.missilespd < 1.0) ? 1.0
          : (pp->atts.missilespd > 100.0) ? 100.0 : pp->atts.missilespd;
    if (!ballista && attdist > 0.0) {
        dir[0] *= attdist;
        dir[1] *= attdist;
        dir[2] *= attdist;
        CalcTargetDir(dir, speed, 1.0 / speed, minfo->weight, -0.5f);
    }
    if (pp->atts.special & 0x8000) {
        mtree = BossElecTree;
        fxflags = 0x10000;
    } else if (pp->atts.special & 0x4000) {
        mtree = BossAcidTree;
        fxflags = 0x10000;
    } else if (pp->atts.special & 0x400) {
        mtree = FamiliarSpit[4];
        fxflags = 0x10000;
    } else if (ballista && !(dmgtype & 0x2000000))
        mtree = BallistaTree;
    else
        mtree = PlayerMissileTreeInfo[idx].throwheader;
    i = 0;
    costab[0] = 1.0f;
    costab[1] = 0.966f;
    costab[2] = 0.966f;
    costab[3] = 0.866f;
    costab[4] = 0.866f;
    sintab[0] = 0;
    sintab[1] = 0.259f;
    sintab[2] = -0.259f;
    sintab[3] = 0.5f;
    sintab[4] = -0.5f;
    for (; i < 5; i++) {
        if (i > 0 && !(dmgtype & 0x480000))
            break;
        if (i > 2 && !(dmgtype & 0x400000))
            break;
        dir2[0] = costab[i] * dir[0] + sintab[i] * dir[2];
        dir2[1] = dir[1];
        dir2[2] = costab[i] * dir[2] - sintab[i] * dir[0];
        if ((pp->type == 2 || pp->type == 6) && WeapThrowFx[pp->index][dmgidx] >= 0 && !weapspecial)
            mtree = EffectHeaders[0];
        fx = StartMissile(pp->index + 1, pos2, dir2, speed, damage, dmgtype, minfo, mtree, i, fxflags);
        if (fx >= 0) {
            if (!weapspecial && (tfx = WeapThrowFx[pp->index][dmgidx]) >= 0) {
                flags = 0x81880;
                if (dmgidx == 1)
                    flags = 0x881880;
                if ((pp->type == 2 || pp->type == 6) && dmgidx == 0)
                    flags |= 0x3000000;
                child = StartFXSub(tfx, 0, 0, 0, flags);
                if (child == fx) {
                    DeleteEffect(child, 1);
                    fx = -1;
                } else if (Effects[fx].endtime <= 0.0) {
                    DeleteEffect(fx, 1);
                    DeleteEffect(child, 1);
                    fx = -1;
                } else if (child >= 0) {
                    Effects[fx].childfx = child;
                    MBNodeSetParent(Effects[child].atree.root->node, Effects[fx].atree.root->node);
                }
            }
            if (fx >= 0) {
                scale = 1.0f;
                if (fxmbflags)
                    MBTreeSetFlags(Effects[fx].node->child, fxmbflags, 2);
                if (power > 1.0)
                    scale = power;
                if (pp->lv >= 99)
                    scale *= 1.2;
                if (scale != 1.0)
                    ScaleFX(fx, scale, scale, scale);
            }
        }
        pmissile_sfxidx[i] = fx;
    }
    return i;
}

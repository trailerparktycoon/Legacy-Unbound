/* The middle of code\game\psfx.c, PsfxDoParticle to PlayerDoWeapTrail
 * (0x73060-0x74270), the source for psfx.2.c and psfx_3.c to psfx_5.c: each
 * unit includes it and cc.py keeps only the functions in its range.
 * PsfxDoParticle (sfx in esi, pfxidx in eax), DoPlyrSfxSub (fxflags in ebx)
 * and CalcPlayerSfxVel (pp in ecx, vel in edx) are register-argument statics,
 * which take those conventions only with their callers in the translation
 * unit; statics.txt exports the three that land for their asm callers.
 * PlyrSfxDoDamageSub (psfx.4.c) is non-matching: instruction order only.
 * DoPlyrSfx and PlayerDoWeapTrail are parked (asm, docs/matching.md). */
#ifndef PSFX_MID_H
#define PSFX_MID_H
#include "shared/gdl_static.h"
#include "shared/player.h"
#include "game/psfx.h"
#include "game/atree.h"

struct polyinst;

/* struct plyr_damage, one damage entry of a class's data (PDB layout). */
struct plyr_damage {
    short type;                 /* 0x00 */
    short flags;                /* 0x02 */
    int dmgtype;                /* 0x04 */
    float hitrad;               /* 0x08 */
    float radius;               /* 0x0C */
    float minrad;               /* 0x10 */
    float delay;                /* 0x14 */
    float mintime;              /* 0x18 */
    float maxtime;              /* 0x1C */
    float angle;                /* 0x20 */
    float arc;                  /* 0x24 */
    float pitch;                /* 0x28 */
    float offset[3];            /* 0x2C */
    float amount;               /* 0x38 */
    float speed_min;            /* 0x3C */
    float speed_max;            /* 0x40 */
    float weight;               /* 0x44 */
    short fxidx;                /* 0x48 */
    short hitfxidx;             /* 0x4A */
    short loopfxidx;            /* 0x4C */
    short next;                 /* 0x4E */
    short startframe;           /* 0x50 */
    short endframe;             /* 0x52 */
    short helpidx;              /* 0x54 */
    short dummy;                /* 0x56 */
}; /* 0x58 */

/* struct effect, one running effect (PDB layout; only the fields used
 * here are named). */
#include "game/effect.h"

/* Only multiplayer of the preferences (PDB type PREFS) is read here. */
struct PREFS {
    int pad00[7];
    int multiplayer;            /* 0x1C */
}; /* 0x20 */

/* Communal globals, unnamed: PlayerData, WeaponStreakTex,
 * pmissile_sfxidx (their PDB names), and the file static
 * weaptrail_dalpha, still in asm data. */
#define PlayerData lbl_00BB4EE0
#define WeaponStreakTex lbl_00BEB0B0
#define pmissile_sfxidx lbl_00BEB1E0
#define weaptrail_dalpha lbl_001250AC
extern struct plyr_data *PlayerData[4];
extern int WeaponStreakTex;
extern int pmissile_sfxidx[];
extern int weaptrail_dalpha;

extern struct effect Effects[64];
extern struct player *partner_parent;
extern unsigned int streak_color[4];
extern float plight_color[8][3];
extern struct PREFS GamePrefs;
extern unsigned __int64 AuxLevels;
extern float ATime;
extern int vb_elapsed;
extern float unitmat[4][4];

extern char lbl_00125094[];         /* the psys failure message */

struct mbnode *MBNewPsysDefault(float (*mtx)[4], struct mbnode *parent,
                                int flags, int dynamic);
void MBPsysSetEAngle(struct mbnode *node, float a);
void MBPsysScalePParm(struct mbnode *node, int parm, float scale);
void MBPsysSetERate4(struct mbnode *node, float a, float b, float c, float d);
void MBPsysSetETime(struct mbnode *node, float e_life, float e_fade);
void MBPsysSetPTime(struct mbnode *node, float p_life, float p_fade);
void MBPsysSetPSpeed(struct mbnode *node, float p_speed);
void MBPsysSetPTex(struct mbnode *node, unsigned int mbidx);
void AudioEndGame(char *fmt, ...);
int StartFXSub(int type, float *pos, float maxlen, int flags, int mbflags);
void SfxSetMat(int fxidx, float (*mat)[4], float *pos);
void MulVecMat4(float *vec, float *res, float (*mat)[4]);
void MulBodyVecMat4(float *vec, float *res, float (*mat)[4]);
void WorldVector(float *bodvec, float *uvec, float (*uvs)[4]);
void SfxSetParent(int sfx, struct mbnode *node);
void SfxSetStreak(int idx, int texidx, unsigned int color, int alpha,
                  float scale, float fwdmul);
void MBTreeSetAmbientAdd(struct mbnode *node, int ambientadd, int subtree);
void MBTreeSetColor(struct mbnode *node, unsigned int color, int subtree);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
void SetSkinFX(struct skinfx *skinfx, int texidx, int nframes, float rate,
               int repeat);
void AudioPlaySound(int snd, int vol, float *pos, int distvol);
void ShakeCamera(int type, int delay, int time, float val, int pri);
void DoWorldEffects(void);
void PlaceEffectOnFloor(int idx, float (*mat)[4]);
void YawMat3(float angle, float (*uv)[4]);
void PitchMat3(float angle, float (*uv)[4]);
void YawVec3(float *src, float *dst, float yaw);
void PitchVec3(float *src, float *dst, float pitch);
void SfxSetHit(int idx, int fxhit, int hitaudio, int wallsnd);
void SfxSetMorph(int idx, int fxmorph, int fxmorph2, float morphtime);
void SfxSetLight(int fxidx, float rad, float *color);
void SfxSetPhysics(int idx, float *vel, float *pyrvel, float weight,
                   float colrad);
void DmgFxAdd(int idx);
float Random(float max);
void SetAmbientSpecial(float dtime, float value);
void NewHelp(int num, int pnum, float *pos);
int PlayerStartMissile(struct player *pp, float *dir, float attdist,
                       float power, int dmgtype, int offsetflag);
void MBRemovePolyInst(struct polyinst *poly);
void PlayerUsePowerup(struct player *pp, int type, int flags, float dvalue);
struct mbnode *MBRemoveNode(struct mbnode *node, int delchildren);
void GetWorldMat(struct mbnode *node, float (*mat)[4], float *offset);
struct mbnode *MBNewObject(int mbidx, float (*mat)[4], struct mbnode *parent,
                           unsigned int flags);
double fmod(double x, double y);

int DoPlyrSfx(struct player *pp, int fxidx, float *fxpos, int attatch,
              int pfxidx);
void PlyrSfxDoDamage(struct player *pp, int dmgidx, float pframe, float frame,
                     struct player *partner, float *loc);

int PlyrSfxDoDamageSub(struct player *pp, struct plyr_damage *damage,
                       int attatch, float *loc);

/* Starts slot sfx's particle system on its parent: effect pfxidx's node,
 * the partner's, the slot's node or the player's. */
static void PsfxDoParticle(struct player *pp, struct plyr_sfx *sfx,
                           int pfxidx)
{
    float rate;
    float time;
    float speed;
    float scale;
    struct mbnode *parent;
    struct mbnode *psys;
    int tex;
    int flags;
    int type;
    int snd;

    snd = sfx->sndidx;
    tex = sfx->sfxidx;
    rate = sfx->radius * 30.0;
    flags = sfx->flags;
    type = flags & 0xF000000;
    speed = sfx->alphamod * 0.01;
    time = sfx->maxlen;
    scale = sfx->scale;
    if ((flags & 0x40000) && pfxidx >= 0)
        parent = Effects[pfxidx].node;
    else if ((flags & 0x2000) && partner_parent)
        parent = partner_parent->objgrp.node;
    else if (snd == -1)
        parent = pp->objgrp.node;
    else
        parent = PSFX_SND_TO_NODE(snd);
    if (type != 0x2000000) {
        psys = MBNewPsysDefault(unitmat, parent, 0, 1);
        MBPsysSetEAngle(psys, 360.0f);
        if (scale != 1.0)
            MBPsysScalePParm(psys, 4, scale);
        MBPsysSetERate4(psys, rate, rate, rate, rate);
        MBPsysSetETime(psys, time, 0.034f);
        MBPsysSetPTime(psys, 0.5f, 0.5f);
    } else {
        psys = MBNewPsysDefault(unitmat, parent, 0, 1);
        if (psys) {
            MBPsysSetPTime(psys, 0.2f, 0);
            if (scale != 1.0)
                MBPsysScalePParm(psys, 4, scale);
            MBPsysSetERate4(psys, rate, rate, rate, rate);
            MBPsysSetETime(psys, time, 0.034f);
        }
    }
    if (!psys) {
        AudioEndGame(lbl_00125094);
        return;
    }
    psys->mat[3][0] = sfx->offset[0];
    psys->mat[3][1] = sfx->offset[1];
    psys->mat[3][2] = sfx->offset[2];
    MBPsysSetPSpeed(psys, speed);
    MBPsysSetPTex(psys, tex);
}

/* Starts slot sfx's effect at tpos and hangs it on the player, its
 * partner or effect pfxidx as fxflags ask; returns the effect. */
GDL_STATIC int DoPlyrSfxSub(struct player *pp, struct plyr_sfx *sfx, float *tpos,
                        int attatch, int fxflags, int pfxidx)
{
    int flags;
    int mbflags;
    int idx;
    struct mbnode *node;

    if (sfx->sfxidx >= 0) {
        flags = 0;
        mbflags = 0x800;
        if (fxflags & 4)
            mbflags = 0x80880;
        if (fxflags & 0x1000)
            mbflags |= 0x800000;
        if (fxflags & 0x4000) {
            mbflags &= ~0x800;
            mbflags |= 0x2000;
        }
        if (fxflags & 0x10)
            flags = 0x200000;
        if (fxflags & 0x8000)
            flags |= 0x10000;
        if (fxflags & 0x10000)
            flags |= 0x400000;
        idx = StartFXSub(sfx->sfxidx, tpos, sfx->maxlen, flags, mbflags);
        if (idx < 0)
            return idx;
        if (fxflags & 0x80) {
            SfxSetMat(idx, pp->objgrp.worldmat, pp->objgrp.node->mat[3]);
        } else if (fxflags & 0x40) {
            if ((fxflags & 0x2000) && partner_parent)
                pp = partner_parent;
            if (attatch)
                MulVecMat4(tpos, tpos, pp->objgrp.worldmat);
            SfxSetMat(idx, pp->objgrp.worldmat, tpos);
        } else if (attatch) {
            if ((fxflags & 0x2000) && partner_parent)
                pp = partner_parent;
            if ((fxflags & 0x40000) && pfxidx >= 0)
                node = Effects[pfxidx].node;
            else if (fxflags & 0x800)
                node = pp->objgrp.node->parent;
            else if (fxflags & 1)
                node = pp->objgrp.node;
            else
                node = pp->objgrp.node->child;
            SfxSetParent(idx, node);
        } else if ((fxflags & 0x40000) && pfxidx >= 0) {
            SfxSetParent(idx, Effects[pfxidx].node);
        }
        if (fxflags & 0x20000)
            SfxSetStreak(idx, WeaponStreakTex, streak_color[pp->plyr_color], 0x40,
                         2.0f, 1.0f);
        if (Effects[idx].atree.root->node)
            MBTreeSetAmbientAdd(Effects[idx].atree.root->node, 0x1FF, 1);
        if (sfx->color != -1)
            MBTreeSetColor(Effects[idx].atree.root->node, sfx->color, 1);
    } else
        idx = -1;
    return idx;
}

/* Runs player pp's effect slot fxidx and the slots chained after it;
 * returns the effect it started, -1 for none. */
int DoPlyrSfx(struct player *pp, int fxidx, float *fxpos, int attatch,
              int pfxidx)
{
    struct plyr_sfx *sfx;
    int flags;
    int ret;
    float rate;
    float tpos[3];
    float toffset[3];

    ret = -1;
    if (fxidx < 0)
        return -1;
    sfx = &PLYRDATA_SFX(PlayerData[pp->index])[fxidx];
    flags = sfx->flags;
    if (flags & 0x400) {
        MBTreeSetFlags(pp->objgrp.node, 1, 0);
        MBTreeSetFlags(pp->objgrp.node->child, 2, 2);
    }
    if (flags & 0x100) {
        rate = sfx->radius;
        SetSkinFX(&pp->skinfx, sfx->sfxidx, (int)sfx->maxlen, rate,
                  sfx->zmod);
    } else if (flags & 0xF000000) {
        PsfxDoParticle(pp, sfx, pfxidx);
    } else if (!(flags & 0x200)) {
        if (!attatch)
            WorldVector(sfx->offset, toffset, pp->objgrp.worldmat);
        else {
            toffset[0] = sfx->offset[0];
            toffset[1] = sfx->offset[1];
            toffset[2] = sfx->offset[2];
        }
        if (flags & 1) {
            tpos[0] = toffset[0];
            tpos[1] = toffset[1];
            tpos[2] = toffset[2];
            attatch = 1;
        } else if (fxpos) {
            tpos[0] = toffset[0] + fxpos[0];
            tpos[1] = toffset[1] + fxpos[1];
            tpos[2] = toffset[2] + fxpos[2];
        } else {
            tpos[0] = toffset[0];
            tpos[1] = toffset[1];
            tpos[2] = toffset[2];
        }
        ret = DoPlyrSfxSub(pp, sfx, tpos, attatch, flags, pfxidx);
    }
    if (sfx->sndidx >= 0 && !(flags & 0xF000000))
        AudioPlaySound(sfx->sndidx, 0xE0, pp->objgrp.worldmat[3], 1);
    if (flags & 2)
        ShakeCamera(0, 0, 0x5A, 0.1f, 100);
    if (flags & 0x20)
        DoWorldEffects();
    if (sfx->nextfxidx >= 0)
        DoPlyrSfx(pp, sfx->nextfxidx, fxpos, attatch, ret);
    return ret;
}

/* vel: speed along the player's facing, its rise from the floor slope
 * (kept between 0.5 and 0.707 on sloped floors). */
GDL_STATIC void CalcPlayerSfxVel(struct player *pp, float speed, float *vel)
{
    float dir[3];

    dir[1] = pp->floorslope;
    if (pp->floor_surf & 8) {
        if (dir[1] > 0.707)
            dir[1] = 0.707f;
        if (dir[1] > 0 && dir[1] < 0.5)
            dir[1] = 0.5f;
    }
    dir[0] = pp->objgrp.worldmat[2][0];
    dir[2] = pp->objgrp.worldmat[2][2];
    vel[0] = dir[0] * speed;
    vel[1] = dir[1] * speed;
    vel[2] = dir[2] * speed;
}

/* Starts damage entry damage's effect at its offset (plus loc) and gives
 * it the entry's damage, hit, morph, light and motion. */
int PlyrSfxDoDamageSub(struct player *pp, struct plyr_damage *damage,
                       int attatch, float *loc)
{
    float pos[3];
    float vel[3];
    int index;
    struct plyr_sfx *sfx;
    float pyrvel[3];
    int flags;
    float amount;

    index = pp->index;
    if (attatch) {
        pos[0] = damage->offset[0];
        pos[1] = damage->offset[1];
        pos[2] = damage->offset[2];
        if (loc) {
            MulBodyVecMat4(loc, loc, pp->objgrp.worldmat);
            pos[0] += loc[0];
            pos[1] += loc[1];
            pos[2] += loc[2];
        }
    } else if (loc) {
        WorldVector(damage->offset, pos, pp->objgrp.worldmat);
        pos[0] += loc[0];
        pos[1] += loc[1];
        pos[2] += loc[2];
    } else
        MulVecMat4(damage->offset, pos, pp->objgrp.worldmat);
    attatch = DoPlyrSfx(pp, damage->fxidx, pos, attatch, -1);
    if (attatch < 0)
        return attatch;
    sfx = &PLYRDATA_SFX(PlayerData[index])[damage->fxidx];
    flags = 0;
    switch (damage->type) {
    case 2:
        flags = 0xE;
        break;
    case 3:
        flags = 0x3A;
        break;
    case 4:
    case 6:
    case 7:
    case 9:
        flags = 0x2A;
        break;
    }
    flags |= 0x100;
    if (GamePrefs.multiplayer == 2)
        flags |= 1;
    else
        flags |= 0x200;
    if (damage->flags & 0x40)
        flags &= ~4;
    if (damage->dmgtype & 0x20000)
        flags |= 0x20000;
    Effects[attatch].flags |= flags;
    if ((sfx->flags & 0x10) && damage->hitfxidx < 0)
        PlaceEffectOnFloor(attatch, Effects[attatch].node->mat);
    if (damage->angle != 0)
        YawMat3(damage->angle, Effects[attatch].node->mat);
    if (damage->pitch != 0)
        PitchMat3(damage->pitch, Effects[attatch].node->mat);
    amount = damage->amount;
    if (amount < 0)
        amount = -(amount * pp->atts.fight);
    if (amount > 0) {
        Effects[attatch].damage = amount;
        Effects[attatch].mindp = damage->arc;
        Effects[attatch].damageradius = damage->radius;
        Effects[attatch].damagetype = damage->dmgtype;
        Effects[attatch].damagedelay = damage->delay;
        if (damage->mintime > 0.0)
            Effects[attatch].minendtime = ATime + damage->mintime;
        Effects[attatch].owner = index + 1;
        if (damage->hitfxidx >= 0) {
            struct plyr_sfx *hit = &PLYRDATA_SFX(PlayerData[index])[damage->hitfxidx];

            SfxSetHit(attatch, hit->sfxidx, hit->sndidx, hit->sndidx);
            if (hit->flags & 0x10)
                Effects[attatch].flags |= 0x200000;
        }
        if (damage->loopfxidx >= 0) {
            SfxSetMorph(attatch, PLYRDATA_SFX(PlayerData[index])[damage->loopfxidx].sfxidx,
                        0, damage->maxtime);
            if (damage->flags & 0x800)
                Effects[attatch].flags |= 0x8000;
        }
        if (damage->radius != 0)
            SfxSetLight(attatch, damage->radius * 2, plight_color[pp->type]);
        else if (damage->hitrad != 0)
            SfxSetLight(attatch, damage->hitrad * 2, plight_color[pp->type]);
        if (damage->speed_min > 0) {
            if (damage->flags & 4) {
                vel[0] = pp->objgrp.worldmat[2][0];
                vel[1] = pp->objgrp.worldmat[2][1];
                vel[2] = pp->objgrp.worldmat[2][2];
            } else
                CalcPlayerSfxVel(pp, (damage->speed_max - damage->speed_min) * 0.5f +
                                     damage->speed_min, vel);
            if (damage->type == 2) {
                if (damage->angle != 0)
                    YawVec3(vel, vel, damage->angle);
                if ((damage->flags & 8) && damage->pitch != 0)
                    PitchVec3(vel, vel, damage->pitch);
            }
            if (sfx->flags & 8) {
                pyrvel[0] = Random(1.5707964f);
                pyrvel[1] = 0;
                pyrvel[2] = Random(1.5707964f);
                SfxSetPhysics(attatch, vel, pyrvel, damage->weight, damage->hitrad);
            } else
                SfxSetPhysics(attatch, vel, 0, damage->weight, damage->hitrad);
        } else
            SfxSetPhysics(attatch, 0, 0, damage->weight, damage->hitrad);
        if ((AuxLevels & 0x10) && (AuxLevels & 1))
            DmgFxAdd(attatch);
    } else if (damage->hitfxidx >= 0) {
        struct plyr_sfx *hit = &PLYRDATA_SFX(PlayerData[index])[damage->hitfxidx];

        SfxSetHit(attatch, hit->sfxidx, hit->sndidx, hit->sndidx);
    }
    return attatch;
}

/* Runs player pp's damage entry dmgidx and the entries chained after it
 * for the step from frame pframe to frame. */
void PlyrSfxDoDamage(struct player *pp, int dmgidx, float pframe, float frame,
                     struct player *partner, float *loc)
{
    float startframe;
    float tdir[3];
    float frac;
    float angle;
    int i;
    float endframe;
    struct plyr_damage *damage;
    int dmgtype;
    int n;
    int type;

    if (dmgidx < 0)
        return;
    damage = &PLYRDATA_DAMAGE(PlayerData[pp->index])[dmgidx];
    startframe = damage->startframe;
    endframe = damage->endframe;
    if (frame >= startframe && (endframe < 0 || pframe < endframe)) {
        if (damage->flags & 0x2000) {
            SetAmbientSpecial(1.0f / 30, -0.8f);
            pp->ambientadd = 2.0f;
            if (partner)
                partner->ambientadd = 2.0f;
        } else if (damage->flags & 0x20) {
            SetAmbientSpecial(1.0f / 30, -0.6f);
            pp->ambientadd = 2.0f;
            if (partner)
                partner->ambientadd = 2.0f;
        } else if (damage->flags & 0x10) {
            SetAmbientSpecial(1.0f / 30, -0.4f);
            pp->ambientadd = 2.0f;
            if (partner)
                partner->ambientadd = 2.0f;
        }
    }
    if (endframe < 0)
        endframe = startframe;
    else
        endframe += 1;
    if (pframe < 1 && frame >= 1 && damage->helpidx >= 0)
        NewHelp(damage->helpidx, pp->index, pp->objgrp.attn_pos);
    if (damage->flags & 0x400) {
        if (frame >= startframe && frame < endframe) {
            if (pp->weapnode)
                MBTreeSetFlags(pp->weapnode, 2, 0);
        } else if (pp->weapnode)
            MBTreeClearFlags(pp->weapnode, 2, 0);
    }
    if (damage->flags & 0x80)
        endframe = startframe;
    if (frame >= startframe && pframe < endframe) {
        if (damage->amount != 0) {
            pp->power -= pp->powsub;
            pp->powsub = 0;
        }
        type = damage->type;
        partner_parent = partner;
        switch (type) {
        case 0:
        case 5:
            break;
        case 2:
            PlyrSfxDoDamageSub(pp, damage, 0, loc);
            break;
        case 3:
        case 4:
            PlyrSfxDoDamageSub(pp, damage, 1, loc);
            break;
        case 10:
            if (frame == pframe)
                break;
            n = 0;
            dmgtype = pp->atts.damagetype & ~0x480000;
            if (startframe == endframe) {
                if (damage->delay == 0.0) {
                    YawVec3(pp->objgrp.worldmat[2], tdir, damage->angle);
                    n = PlayerStartMissile(pp, tdir, -1.0f, 2.0f, dmgtype, 0);
                } else {
                    for (frac = 0; frac < 1.0; frac += 1.0 / damage->delay) {
                        YawVec3(pp->objgrp.worldmat[2], tdir, frac * damage->angle);
                        tdir[0] *= 0.3;
                        tdir[1] *= 1.5;
                        tdir[2] *= 0.3;
                        n += PlayerStartMissile(pp, tdir, 5.0f, 2.0f, dmgtype, 0);
                    }
                }
            } else {
                if (damage->delay > 0.0 &&
                    (int)fmod(frame - startframe, damage->delay))
                    break;
                angle = damage->angle;
                if (damage->flags & 0x300) {
                    if (endframe > startframe)
                        frac = (frame - startframe) / (endframe - startframe);
                    else
                        frac = 1.0f;
                    if (damage->flags & 0x200)
                        frac = 1.0 - frac;
                    angle *= frac;
                }
                YawVec3(pp->objgrp.worldmat[2], tdir, angle);
                tdir[1] = 1.0f;
                tdir[0] *= damage->offset[0];
                tdir[1] *= damage->offset[1];
                tdir[2] *= damage->offset[2];
                n = PlayerStartMissile(pp, tdir, -1.0f, 2.0f, dmgtype, 0);
                for (i = 0; i < n; i++) {
                    if (pmissile_sfxidx[i] >= 0) {
                        struct effect *fx = &Effects[pmissile_sfxidx[i]];

                        if (damage->weight > 0)
                            fx->weight *= damage->weight;
                        if ((damage->flags & 0x1000) && fx->streak) {
                            MBRemovePolyInst(fx->streak);
                            fx->streak = 0;
                        }
                    }
                }
                if (startframe + 1 < frame)
                    break;
            }
            if (n > 0 && (pp->atts.damagetype & 0x100000))
                PlayerUsePowerup(pp, 5, 0x100000, 1.0f);
            break;
        default:
            PlyrSfxDoDamageSub(pp, damage, 1, loc);
            break;
        }
    }
    if (damage->next >= 0)
        PlyrSfxDoDamage(pp, damage->next, pframe, frame, partner, loc);
}


/* Fades player pp's weapon trail copies and drops a new copy of the
 * weapon where it has moved since the newest one. */
void PlayerDoWeapTrail(struct player *pp)
{
    int mina;
    int maxa;
    int mini;
    int maxi;
    int repl;
    float wmat[4][4];
    int max;
    int i;
    int alpha;
    struct mbnode *node;
    int mbidx;

    max = pp->weap_trail_max;
    mina = 0;
    mini = 0;
    maxa = 0xFF;
    maxi = 0;
    if (!pp->objgrp.node || !vb_elapsed)
        return;
    if (max < 0 && !pp->weap_trail_flag)
        return;
    for (i = 0; i <= max; i++) {
        node = pp->weap_trail_node[i];
        if (node) {
            if (node->flags & 0x200)
                alpha = 0xFF - node->alpha;
            else
                alpha = 0;
            alpha += weaptrail_dalpha * vb_elapsed;
            if (alpha >= 0xFF) {
                alpha = 0xFF;
                pp->weap_trail_node[i] = MBRemoveNode(node, 1);
            }
            MBTreeSetAlpha(pp->weap_trail_node[i], alpha, 1);
        } else
            alpha = 0xFF;
        if (alpha > maxa) {
            maxa = alpha;
            mini = i;
        }
        if (alpha < mina) {
            mina = alpha;
            maxi = i;
        }
    }
    while (max >= 0 && !pp->weap_trail_node[max])
        max--;
    pp->weap_trail_max = max;
    if (!pp->weap_trail_flag)
        return;
    repl = mini;
    if (repl <= max && max < 7)
        repl = max + 1;
    GetWorldMat(pp->weapnode, wmat, 0);
    if (mini <= max && (node = pp->weap_trail_node[mini]) != 0) {
        if ((node->mat[3][2] - wmat[3][2]) * (node->mat[3][2] - wmat[3][2]) +
            (node->mat[3][1] - wmat[3][1]) * (node->mat[3][1] - wmat[3][1]) +
            (node->mat[3][0] - wmat[3][0]) * (node->mat[3][0] - wmat[3][0]) < 0.01)
            return;
    }
    mbidx = (pp->model << 16) | (pp->weapnode->index & 0xFFFF);
    if (pp->weap_trail_node[repl])
        MBRemoveNode(pp->weap_trail_node[repl], 1);
    pp->weap_trail_node[repl] = MBNewObject(mbidx, wmat, 0, 0x800);
    if (repl > pp->weap_trail_max)
        pp->weap_trail_max = repl;
}

#endif /* PSFX_MID_H */

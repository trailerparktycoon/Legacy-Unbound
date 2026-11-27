/* code\game\boss.c, a second run: BossDying to HealthMeterStart
 * (0x1C840-0x1CBA0), after the parked BossGenerateEnemy. The rest of the
 * file follows: HealthMeterUpdate and ProcessSpewItems are parked
 * (docs/matching.md) and land as the non-matching boss_2b.c and boss_3b.c;
 * StartSpewItem, SkorneSpewItems and BossSpewCoins match but the static
 * StartSpewItem takes register arguments, so it lands with its callers, and
 * ProcessSpewItems sits between them. */
#include "shared/gdl_static.h"
#include "shared/item.h"
#include "shared/gamedefs.h"
#include "game/critter.h"

#include "shared/player.h"

struct blitinst;
struct atreelist;

/* PDB ITEMSPEW. */
struct ITEMSPEW {
    struct item *item;               /* 0x00 */
    float vel[3];                    /* 0x04 */
};

/* boss1_items (PDB struct __unnamed[4]): Skorne's spew list. */
struct bossitem {
    char desc[0x10];
    int value;
    unsigned int prop;
    float time;
};

/* sounds_8.c references these by address; symbols_manual.txt has the names. */
#define attn_area lbl_00BD4AD0
#define attn_change_now lbl_00BD4884
/* Current world, the level item models and BossType: other lanes use the
 * lbl_ names. */
#define CurWorld lbl_00BD4C00
#define ItemModels lbl_00BD487C
#define BossType lbl_00BED088

extern int attn_area;
extern int attn_change_now;
extern int CurWorld;
extern struct atreelist *ItemModels;
extern int BossType;
extern float lbl_00BD4B94;           /* FloorPos default y */

/* boss.c data still defined by asm or the src/bss unit. */
extern int BossActive;
extern int BossIsDead;
extern int BossIsDying;
extern int BossCamMode;
extern int BossKeySfx;
extern struct crit_inst *BossCritInst;
extern int NumSpewItems;
extern struct ITEMSPEW SpewItems[32];
extern struct bossitem boss1_items[4];
extern int spew_tab[14][3];
extern int HealthMeterY;
extern int HealthMeterNum;
extern int HealthMeterX;
extern int HealthMeterNextX;
extern struct blitinst *HealthMeterFG[3][2];
extern struct blitinst *HealthMeterBG[3][2];
extern int HealthMeterXL[3];
extern int HealthMeterXR[3];
extern float HealthMeterMaxValue[3];
extern float HealthMeterValue[3];
extern int HealthMeterNPieces[3];
extern unsigned int vb_elapsed;
extern float SPF;
extern float unitmat[4][4];

/* Strings (.data, asm). The two empty strings sit after BossIsDying, in the
 * src/bss unit's six bytes. */
extern char lbl_00118BEC[];
extern char lbl_00118BF4[];
extern char lbl_00118C00[];
extern char lbl_00118C1C[];
extern char lbl_00118C20[];
extern char lbl_00118C30[];
extern char lbl_00118C34[];
extern char lbl_00118CF0[];
extern char lbl_00118CFC[];
extern char lbl_00118D08[];
#define EmptyStr1 ((char *)&BossIsDying + 4)
#define EmptyStr2 ((char *)&BossIsDying + 5)

void add_target(void *objgrp);
void StartGoodWizard(void);
int GetWorldOrder(int wld);
void PlayerGiveShard(int pidx, int wldidx);
int InitCustomEffect(struct atreelist *anim_list, char *fxdesc, int zmod, int alpha);
int StartFXSub(int type, float *pos, float maxlen, int flags, int mbflags);
void SfxSetMorph(int idx, int fxmorph, int fxmorph2, float morphtime);
void SfxSetDamage(int idx, float damage, int type, float radius, float delay, int owner);
void AudioBossKey(float *pos);
void AudioEndGame(char *fmt, ...);
int sprintf(char *buf, const char *fmt, ...);
struct blitinst *MBOX_NewBlit(char *name, int x, int y);
void MBBlitSetAlpha(struct blitinst *blit, unsigned int alpha);
void MBBlitSetHide(struct blitinst *blit, int hide);
void MBBlitSetSize(struct blitinst *blit, int width, int height);
void MBBlitSetCrop(struct blitinst *blit, float left, float right, float top, float bot);
void MBBlitSetColor(struct blitinst *blit, unsigned int color);
void CopyMat4(float (*src)[4], float (*dst)[4]);
struct item *AddItem(int type, int subtype, char *desc, float (*mat)[4]);
float FloorPos(float *pos, float defy, float rad, int nocol);
void UpdateObjWorldMat(struct OBJGRP *obj);
void YawVec3(float *src, float *dst, float yaw);
float Random(float max);
void SkorneSpewItems(float *pos, float *vel, float yawrange);

void BossDying(void)
{
    BossIsDying = 1;
}

void BossDeath(void)
{
    float tpos[3];
    int i, j;
    int fx, fx2;
    StartGoodWizard();
    BossIsDead = 1;
    for (i = 0; i < 4; i++)
        if (players[i].state == 1 || players[i].state == 8)
            PlayerGiveShard(i, GetWorldOrder(CurWorld));
    tpos[0] = BossCritInst->initpos[0];
    tpos[1] = BossCritInst->initpos[1];
    tpos[2] = BossCritInst->initpos[2];
    tpos[0] += BossCritInst->type->keydest[0];
    tpos[1] += BossCritInst->type->keydest[1];
    tpos[2] += BossCritInst->type->keydest[2];
    if (BossType < 0x2A) {
        fx = InitCustomEffect(ItemModels, lbl_00118BEC, 0, 0);
        fx2 = InitCustomEffect(ItemModels, lbl_00118BF4, 0, 0);
        BossKeySfx = StartFXSub(fx, tpos, 0.0f, 0x80000040, 0x880);
        SfxSetMorph(BossKeySfx, fx2, 0, 30.0f);
        AudioBossKey(tpos);
    }
    for (i = 0; i < 3; i++)
        for (j = 0; j < 2; j++) {
            if (HealthMeterBG[i][j])
                MBBlitSetHide(HealthMeterBG[i][j], 1);
            if (HealthMeterFG[i][j])
                MBBlitSetHide(HealthMeterFG[i][j], 1);
        }
}

void BossActivate(struct crit_inst *critter, int aud)
{
    BossActive = 1;
    if (!BossCamMode) {
        BossCamMode = 1;
        add_target((char *)critter + 0xC); /* &critter->objgrp */
    }
    if (aud) {
        attn_area = 1;
        attn_change_now = 1;
    }
}

void HealthMeterInit(void)
{
    HealthMeterNum = 0;
    HealthMeterX = 0;
    HealthMeterNextX = 0;
}

int HealthMeterStart(char *desc, int npieces, int width, int xl, int xr, int bg,
                     float maxhealth)
{
    char tbuf[32];
    int idx;
    int i;
    idx = HealthMeterNum;
    if (HealthMeterNum >= 3) {
        AudioEndGame(lbl_00118C00, HealthMeterNum);
        return -1;
    }
    HealthMeterNum++;
    if (bg) {
        HealthMeterX = HealthMeterNextX;
        HealthMeterNextX += width;
        for (i = 0; i < npieces; i++) {
            sprintf(tbuf, lbl_00118C20, desc, *desc ? lbl_00118C1C : EmptyStr1, i + 1);
            HealthMeterBG[idx][i] = MBOX_NewBlit(tbuf, HealthMeterX + i * 256, HealthMeterY);
            MBBlitSetAlpha(HealthMeterBG[idx][i], 0x70);
        }
    }
    for (i = 0; i < npieces; i++) {
        sprintf(tbuf, lbl_00118C34, desc, *desc ? lbl_00118C30 : EmptyStr2, i + 1);
        HealthMeterFG[idx][i] = MBOX_NewBlit(tbuf, HealthMeterX + i * 256, HealthMeterY);
        MBBlitSetAlpha(HealthMeterFG[idx][i], 0x70);
    }
    HealthMeterMaxValue[idx] = maxhealth;
    HealthMeterValue[idx] = maxhealth;
    HealthMeterNPieces[idx] = npieces;
    HealthMeterXL[idx] = xl;
    HealthMeterXR[idx] = xr;
    return idx;
}

void HealthMeterUpdate(int idx, float health)
{
    int widthl, bordl, widthr, bordr;
    float r;
    struct blitinst *blit;
    int i;
    if (health < 0.0f)
        health = 0.0f;
    if (HealthMeterValue[idx] > health) {
        HealthMeterValue[idx] -= vb_elapsed * 3;
        if (HealthMeterValue[idx] < health)
            HealthMeterValue[idx] = health;
    } else if (HealthMeterValue[idx] < health) {
        HealthMeterValue[idx] += vb_elapsed * 3;
        if (HealthMeterValue[idx] > health)
            HealthMeterValue[idx] = health;
    }
    bordl = HealthMeterXL[idx];
    bordr = HealthMeterXR[idx];
    if (HealthMeterNPieces[idx] == 2) {
        blit = HealthMeterFG[idx][0];
        if (!blit || !HealthMeterFG[idx][1])
            return;
        r = HealthMeterValue[idx] / HealthMeterMaxValue[idx] * 2;
        widthl = r >= 1.0 ? -1.0f : (256 - bordl) * r + bordl;
        r -= 1.0;
        widthr = r <= 0.0 ? 0.0f : r * (256 - bordr);
        MBBlitSetSize(blit, widthl, 0);
        if (widthl < 0)
            MBBlitSetCrop(HealthMeterFG[idx][0], -1.0f, 1.0f, -1.0f, -1.0f);
        else
            MBBlitSetCrop(HealthMeterFG[idx][0], -1.0f, widthl / 256.0, -1.0f, -1.0f);
        MBBlitSetSize(HealthMeterFG[idx][1], widthr, 0);
        MBBlitSetCrop(HealthMeterFG[idx][1], -1.0f, widthr / 256.0, -1.0f, -1.0f);
    } else {
        blit = HealthMeterFG[idx][0];
        if (!blit)
            return;
        r = HealthMeterValue[idx] / HealthMeterMaxValue[idx];
        widthl = r <= 0.0 ? 0.0f : r * (256 - bordr - bordl);
        MBBlitSetSize(blit, widthl, 0);
        MBBlitSetCrop(HealthMeterFG[idx][0], -1.0f, widthl / 256.0, -1.0f, -1.0f);
    }
    for (i = 0; i < HealthMeterNPieces[idx]; i++)
        if (HealthMeterBG[idx][i]) {
            if (BossCritInst->freezetime > 0)
                MBBlitSetColor(HealthMeterBG[idx][i], 0xFF8080FF);
            else
                MBBlitSetColor(HealthMeterBG[idx][i], 0xFFFFFFFF);
        }
}

/* The spew functions: boss_3.c and boss_4.c include this file for them (cc.py
 * drops the functions outside each unit's range). StartSpewItem takes register
 * arguments, so it builds as the original did only with its callers in the
 * translation unit; ProcessSpewItems is parked (docs/matching.md). */
GDL_STATIC int StartSpewItem(int type, int subtype, char *desc, int value, unsigned int prop,
                         float time, float *pos, float *vel)
{
    float mat[4][4];
    if (NumSpewItems >= 32)
        return -1;
    CopyMat4(unitmat, mat);
    mat[3][0] = pos[0];
    mat[3][1] = pos[1];
    mat[3][2] = pos[2];
    SpewItems[NumSpewItems].item = AddItem(type, subtype, desc, mat);
    if (!SpewItems[NumSpewItems].item)
        return -1;
    SpewItems[NumSpewItems].vel[0] = vel[0];
    SpewItems[NumSpewItems].vel[1] = vel[1];
    SpewItems[NumSpewItems].vel[2] = vel[2];
    if (type == 1) {
        SpewItems[NumSpewItems].item->data.raw[1] = value;
        SpewItems[NumSpewItems].item->data.raw[0] = prop;
        *(float *)&SpewItems[NumSpewItems].item->data.raw[2] = time;
        *(short *)&SpewItems[NumSpewItems].item->data.raw[4] = 0x78;
    }
    NumSpewItems++;
    return NumSpewItems - 1;
}

void ProcessSpewItems(void)
{
    float floory, dvel, y, d;
    int yi;
    struct item *item;
    struct ITEMSPEW *s;
    int i;
    for (i = 0; i < NumSpewItems; i++) {
        s = &SpewItems[i];
        item = s->item;
        if (!item)
            continue;
        if (item->active & 0x100) {
            s->item = 0;
            continue;
        }
        item->objgrp.worldmat[3][0] += SPF * s->vel[0];
        item->objgrp.worldmat[3][1] += SPF * s->vel[1];
        yi = *(int *)&item->objgrp.worldmat[3][1];
        item->objgrp.worldmat[3][2] += SPF * s->vel[2];
        dvel = SPF * 0.5;
        y = *(float *)&yi;
        d = 10.0f;
        if (s->vel[1] <= 0.0f) {
            floory = FloorPos(item->objgrp.worldmat[3], lbl_00BD4B94, 1.0f, 0) + 1.0;
            d = y - floory;
            if (d < 0.1) {
                s->vel[1] = -s->vel[1] * 0.4;
                if (s->vel[1] < 0.1)
                    s->vel[1] = 0.0f;
                item->objgrp.worldmat[3][1] = floory;
                dvel = SPF * 4.0;
            }
        }
        if (d >= 0.1)
            s->vel[1] -= SPF * 32.0f;
        if (s->vel[0] > dvel)
            s->vel[0] -= dvel * s->vel[0];
        else if (-dvel > s->vel[0])
            s->vel[0] -= dvel * s->vel[0];
        else
            s->vel[0] = 0.0f;
        if (s->vel[2] > dvel)
            s->vel[2] -= dvel * s->vel[2];
        else if (-dvel > s->vel[2])
            s->vel[2] -= dvel * s->vel[2];
        else
            s->vel[2] = 0.0f;
        UpdateObjWorldMat(&s->item->objgrp);
    }
}

void SkorneSpewItems(float *pos, float *vel, float yawrange)
{
    float yaw, dyaw;
    float tvel[3];
    int i;
    dyaw = (yawrange + yawrange) * 0.25f;
    yaw = dyaw * 0.5 - yawrange;
    for (i = 0; i < 4; i++) {
        YawVec3(vel, tvel, yaw);
        StartSpewItem(1, 9, boss1_items[i].desc, boss1_items[i].value, boss1_items[i].prop,
                      boss1_items[i].time, pos, tvel);
        yaw += dyaw;
    }
}

void BossSpewCoins(float *pos, float *vel, float yawrange)
{
    float yaw, dyaw;
    float tvel[3];
    int ncoins;
    int i;
    int fx;
    fx = StartFXSub(0, pos, 5.0f, 0x22, 0);
    SfxSetDamage(fx, 1000.0f, 0, 1000.0f, 0.0f, 0);
    if (BossType == 0x2A) {
        SkorneSpewItems(pos, vel, yawrange);
        return;
    }
    if (!NumActivePlayers)
        return;
    ncoins = spew_tab[CurWorld][0] * NumActivePlayers;
    if (ncoins) {
        dyaw = yawrange * 2 / ncoins;
        yaw = dyaw * 0.5 - yawrange;
        for (i = 0; i < ncoins; i++) {
            tvel[0] = (Random(0.1f) + 0.85) * vel[0];
            tvel[1] = (Random(0.1f) + 0.85) * vel[1];
            tvel[2] = (Random(0.1f) + 0.85) * vel[2];
            YawVec3(vel, tvel, yaw);
            StartSpewItem(1, 1, lbl_00118CF0, 500, 0, 0.0f, pos, tvel);
            yaw += dyaw;
        }
    }
    ncoins = spew_tab[CurWorld][1] * NumActivePlayers;
    if (ncoins) {
        dyaw = yawrange * 2 / ncoins;
        yaw = dyaw * 0.5 - yawrange;
        for (i = 0; i < ncoins; i++) {
            tvel[0] = (Random(0.1f) + 0.8) * vel[0];
            tvel[1] = (Random(0.1f) + 0.8) * vel[1];
            tvel[2] = (Random(0.1f) + 0.8) * vel[2];
            YawVec3(vel, tvel, yaw);
            StartSpewItem(1, 1, lbl_00118CFC, 1000, 0, 0.0f, pos, tvel);
            yaw += dyaw;
        }
    }
    ncoins = spew_tab[CurWorld][2] * NumActivePlayers;
    if (ncoins) {
        dyaw = yawrange * 2 / ncoins;
        yaw = dyaw * 0.5 - yawrange;
        for (i = 0; i < ncoins; i++) {
            tvel[0] = (Random(0.1f) + 0.75) * vel[0];
            tvel[1] = (Random(0.1f) + 0.75) * vel[1];
            tvel[2] = (Random(0.1f) + 0.75) * vel[2];
            YawVec3(tvel, tvel, yaw);
            StartSpewItem(1, 1, lbl_00118D08, 5000, 0, 0.0f, pos, tvel);
            yaw += dyaw;
        }
    }
}

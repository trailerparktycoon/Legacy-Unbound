/* code\game\tower.c, fifth unit: PlayerWaves to TowerAbort
 * (0x86C40-0x86F10). */
#include "shared/player.h"
#include "shared/item.h"
#include "shared/world.h"

extern char *player_sumner_desc;
extern int secret_char[9];
extern int WorldCrystal[14];
extern int tower_model;
extern int TowerStartPos;

/* Communal globals; the .bss past the file statics is reordered against
 * the PDB, so they keep their address names. */
extern int lbl_00BD4BC0;            /* current level */
extern int lbl_00BD4C00;            /* current world */
extern int lbl_00BD4AD8;            /* coins needed to unlock a secret class */
extern struct item *lbl_00BD4AE8;   /* the level's legend item */

/* The level's rune item: its info carries the rune index at 0x40. */
struct runeinfo {
    int type;
    int subtype;
    char pad08[0x38];
    short rune;
};
extern struct runeinfo **lbl_00BD48DC;

extern unsigned int TowerCounter;
extern struct mbnode *SumnerNode;
extern unsigned int SumnerAnimNow;
extern unsigned int SumnerHintTime;
extern unsigned int CrystalActiveTime;
extern unsigned int TowerNewPlayer;
extern struct mbnode *SumnerGhostNode;
extern float sumner_speech_time;
extern int sumner_speech_idx;
extern int sumner_speech_frame;
extern int sumner_cam_active;
extern int sumner_delay;
extern int sumner_pidx;
extern int sumner_plyr_fxidx;
extern int sumner_plyr_fxidx2;
extern int sumner_plyr_sidx;
extern int sumner_event_flag;
extern int sumner_event_timer;
extern struct mbnode *sumner_event_shownode;
extern struct item *sumner_event_showitem;

int PlayerHasRune(int pidx, int runeidx);
int PlayerHasShard(int pidx, int shardidx);
int PlayerHasLegendItem(int pidx, int wldidx);
int AnyPlayerHasAllCrystals(int idx);
void AudioMissedLegend(void);
void AudioMissedRune(void);
float GetPlayerAvgPos(float *avgpos, float *minp, float *maxp, int mode);
int ClosestStartPos(float *pos);

/* The waves player pp has finished in world wld, -1 for Sumner. */
int PlayerWaves(struct player *pp, int wld)
{
    if (pp->hidden == player_sumner_desc)
        return -1;
    return pp->save.waves[pp->alttype][wld];
}

/* Gives each live player the level's secret coin; with enough coins the
 * secret class unlocks for all of them. */
int PlayersGiveSecretCoin(void)
{
    int unlock;
    int sc;
    int i;

    sc = secret_char[lbl_00BD4BC0];
    unlock = 0;
    if (sc < 0)
        return 0;
    for (i = 0; i < 4; i++) {
        if (players[i].state == 1) {
            players[i].numcoins++;
            players[i].show_crystal_idx = sc + 0x200;
            players[i].show_crystal_time = 60.0f;
            if (players[i].numcoins >= lbl_00BD4AD8)
                unlock = 1;
        }
    }
    if (unlock) {
        for (i = 0; i < 4; i++) {
            if (players[i].state == 1)
                players[i].save.class_unlock |= 1 << (sc - 8);
        }
    }
    return unlock;
}

/* World wld's door is open: the shard and rune worlds by those, the last
 * always, the rest by their crystals. */
int WorldOpen(int wld)
{
    int open;

    open = 0;
    switch (wld) {
    case 5:
        if (PlayerHasShard(-1, 0x1FE))
            open = 1;
        break;
    case 6:
        if (PlayerHasShard(-1, 0x3FE) && PlayerHasRune(-1, 0xFFF))
            open = 1;
        break;
    case 8:
        if (PlayerHasShard(-1, 0x7FE))
            open = 1;
        break;
    case 13:
        open = 1;
        break;
    default:
        if (AnyPlayerHasAllCrystals(WorldCrystal[wld]))
            open = 1;
        break;
    }
    return open;
}

/* At a wave's end, says the level's legend item or rune was missed. */
void DoWaveEndAudio(void)
{
    if (lbl_00BD4C00 == 5 || lbl_00BD4C00 == 8)
        return;
    if (lbl_00BD4AE8 && lbl_00BD4AE8->info->type == 1
        && lbl_00BD4AE8->info->info.raw[0] == 13) {
        if (!PlayerHasLegendItem(-1, lbl_00BD4AE8->data.raw[1]))
            AudioMissedLegend();
    } else if (lbl_00BD48DC && (*lbl_00BD48DC)->type == 1
               && (*lbl_00BD48DC)->subtype == 10) {
        if (!PlayerHasRune(-1, (*lbl_00BD48DC)->rune))
            AudioMissedRune();
    }
}

void TowerSetStartPos(void)
{
    float avgpos[3];

    if (tower_model >= 0) {
        GetPlayerAvgPos(avgpos, 0, 0, 0);
        TowerStartPos = ClosestStartPos(avgpos);
    }
}

void TowerAbort(void)
{
    TowerStartPos = -1;
    TowerCounter = 0;
    SumnerNode = 0;
    SumnerAnimNow = 0;
    SumnerHintTime = 0;
    CrystalActiveTime = 0;
    TowerNewPlayer = 0;
    SumnerGhostNode = 0;
    sumner_speech_time = 0;
    sumner_speech_idx = 0;
    sumner_speech_frame = 0;
    sumner_cam_active = 0;
    sumner_delay = 0;
    sumner_pidx = -1;
    sumner_plyr_fxidx = -1;
    sumner_plyr_fxidx2 = -1;
    sumner_plyr_sidx = -1;
    sumner_event_flag = 0;
    sumner_event_timer = 0;
    sumner_event_shownode = 0;
    sumner_event_showitem = 0;
}

#if 0
/* Parked: SumnerSpeechEnd (0x86F10), a PDB file static, global here as the
 * asm SumnerDoSpeech calls it. All but two instructions match: the
 * original moves sumner_speech_idx into esi between the `cmp eax, 9` and
 * its `jge` in the window branch, ours before the compare
 * (docs/matching.md, Parked). */
struct atree;
struct atreelist;
struct worldobj;
struct mbnode;

extern struct atree lbl_00BAC420;       /* Sumner's ghost */
extern struct mbnode *MBObjectParentNode;
extern char tbuf_00137BBC[0x20];
extern char lbl_00129C40[];             /* the end-game rune's object */
extern char lbl_00129C4C[];             /* its effect */
extern char lbl_00129C54[];             /* its missing-object message */
extern char lbl_00129C68[];             /* the shard pedestal object */
extern char lbl_00129C74[];             /* the shard effect, by number */
extern char lbl_00129C7C[];             /* its missing-object message */
extern char lbl_00129C94[];             /* the window object */
extern char lbl_00129CA4[];             /* the window effect, by number */
extern char lbl_00129CAC[];             /* the window's glass object */
extern char lbl_00129CBC[];             /* its missing-object message */

void AtreeDelete(struct atree *atree);
struct mbnode *MBRemoveNode(struct mbnode *node, int delchildren);
void TriggerCameraEnd(void);
void EnablePlayerControls(void);
struct worldobj *FindWorldObject(char *desc);
void GetWorldMat(struct mbnode *node, float (*mat)[4], float *offset);
int InitCustomEffect(struct atreelist *anim_list, char *fxdesc, int zmod, int alpha);
int StartFXSub(int type, float *pos, float maxlen, int flags, int mbflags);
void SfxSetParent(int sfx, struct mbnode *node);
void RuneCamActivate(int arg);
void WindowCamActivate(int arg);
struct item *FindExit(int wave);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void AudioEndGame(char *fmt, ...);
void AudioTowerFX(int idx);
int sprintf(char *buf, const char *fmt, ...);

/* Ends Sumner's speech: drops the ghost, gives the camera and controls
 * back, then plays what the speech led to: the end-game rune (0x70), a
 * shard (100 on) or a window (0 to 8), and sets the event that follows.
 * A file static in the PDB; global as the asm SumnerDoSpeech calls it. */
void SumnerSpeechEnd(void)
{
    float tmat[4][4];
    struct worldobj *wobj;
    struct mbnode *node;
    struct item *exit;
    int fx;
    int idx;

    if (SumnerGhostNode) {
        AtreeDelete(&lbl_00BAC420);
        SumnerGhostNode = MBRemoveNode(SumnerGhostNode, 1);
    }
    TriggerCameraEnd();
    sumner_cam_active = 0;
    EnablePlayerControls();
    if (sumner_speech_idx == 0x70) {
        wobj = FindWorldObject(lbl_00129C40);
        if (wobj) {
            GetWorldMat(wobj->nodeptr, tmat, 0);
            fx = InitCustomEffect(0, lbl_00129C4C, 0, 0);
            if (fx >= 0)
                {
                fx = StartFXSub(fx, tmat[3], 0, 0x80000, 0x800);
                SfxSetParent(fx, MBObjectParentNode);
            }
            RuneCamActivate(1);
            node = FindExit(0x803)->objgrp.node;
            MBTreeSetAlpha(node, 0xFF, 1);
            sumner_event_flag = PlayerHasRune(-1, 0x1FFF) ? 0x1E : 0x20;
        } else {
            AudioEndGame(lbl_00129C54);
        }
    } else if (sumner_speech_idx >= 100) {
        idx = sumner_speech_idx - 100;
        if (idx <= 14 && (wobj = FindWorldObject(lbl_00129C68)) != 0) {
            if (idx < 13) {
                GetWorldMat(wobj->nodeptr, tmat, 0);
                sprintf(tbuf_00137BBC, lbl_00129C74, idx + 1);
                fx = InitCustomEffect(0, tbuf_00137BBC, 0, 0);
                if (fx >= 0)
                    {
                fx = StartFXSub(fx, tmat[3], 0, 0x80000, 0x800);
                SfxSetParent(fx, MBObjectParentNode);
            }
                RuneCamActivate(0);
                AudioTowerFX(0x15);
            }
            if (PlayerHasShard(-1, 0x3FE) && PlayerHasRune(-1, 0xFFF)) {
                if (idx < 13) {
                    sumner_event_flag = 0x14;
                } else if (!PlayerHasShard(-1, 0x7FE)) {
                    sumner_event_flag = 0x15;
                } else {
                    sumner_event_flag = 0;
                    return;
                }
            } else {
                sumner_event_flag = PlayerHasRune(-1, 0xFFF) ? 0x18 : 0x16;
            }
            node = FindExit(0x600)->objgrp.node;
            MBTreeSetAlpha(node, 0xFF, 1);
        } else if (idx < 13) {
            AudioEndGame(lbl_00129C7C);
        }
    } else if (sumner_speech_idx >= 0 && (idx = sumner_speech_idx) < 9) {
        wobj = FindWorldObject(lbl_00129C94);
        if (wobj) {
            GetWorldMat(wobj->nodeptr, tmat, 0);
            sprintf(tbuf_00137BBC, lbl_00129CA4, idx);
            fx = InitCustomEffect(0, tbuf_00137BBC, 0, 0);
            if (fx >= 0)
                {
                fx = StartFXSub(fx, tmat[3], 0, 0x80000, 0x800);
                SfxSetParent(fx, MBObjectParentNode);
            }
            WindowCamActivate(0);
            wobj = FindWorldObject(lbl_00129CAC);
            if (wobj)
                MBTreeSetFlags(wobj->nodeptr, 2, 0);
            if (PlayerHasShard(-1, 0x1FE)) {
                exit = FindExit(0x500);
            MBTreeSetAlpha(exit->objgrp.node, 0xFF, 1);
                sumner_event_flag = 10;
                AudioTowerFX(10);
            } else {
                sumner_event_flag = 14;
                AudioTowerFX(14);
            }
        } else {
            AudioEndGame(lbl_00129CBC);
        }
    }
}
#endif

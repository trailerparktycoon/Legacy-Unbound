/* code\game\tower.c, seventh unit: SumnerDoSpeech (0x872A0-0x87770), a
 * file static in the PDB; symbols_manual.txt names it and the parked
 * SumnerSpeechEnd globally under their C names. TowerCheckMessages and
 * EnterTower follow as drafts under #if 0; tower.5.c builds TowerCheckMessages
 * as a non-matching unit. */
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
extern int sumner_plyr_newlevel[4];
extern struct mbnode *SumnerGhostNode;
extern int cam_wait;
extern int vb_elapsed;
extern float SPF;
extern struct player players[4];
extern char *player_sumner_desc;
extern int game_mode;
extern int paused;
extern float Time;
extern float tower_haveall_mtime;
extern int sumner_event_timer;
extern struct mbnode *sumner_event_shownode;
extern struct item *sumner_event_showitem;
extern int LastFinishedWorld;
extern int LastFinishedLevel;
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
extern int lbl_00BD4CF0;                /* a cut scene is running */
extern int lbl_00BD4C00;                /* current world */
extern int lbl_00BAC3A8;                /* the ghost's animation */
extern int lbl_00134218;
extern int lbl_00134220;                /* camera move counters */
extern int lbl_00134224;
extern int lbl_00BCDEE4;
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
#define MAX_GARG_ITEMS lbl_00129B78
extern int MAX_GARG_ITEMS[3];
extern char lbl_00129DE0[];             /* "L1XPLIGHTRAY01" */
extern char lbl_00129DF0[];             /* have-all message lists */
extern char lbl_00129E00[];
#define gem_color gem_color_00129CD4
extern int gem_color[4];                /* SumnerDoSpeech's static gem_color */
extern char lbl_00129CE4[];             /* speech message lists */
extern char lbl_00129CF0[];
extern char lbl_00129CFC[];
extern char lbl_00129D0C[];
extern char lbl_00129D1C[];
extern char lbl_00129D28[];
extern char lbl_00129D34[];
extern char lbl_00129D40[];

void SumnerSpeechEnd(void);
void SumnerGhostStart(void);
float GetPlayerAvgPos(float *avgpos, float *minp, float *maxp, int mode);
struct LOOKOUT *FindClosestWaypoint(float *pos, float mindist, int any);
void CopyMat4(void *a, void *b);
void SumnerCamActivate(int idx, int wld);
char *GetScrollText(int sidx, int msg, int idx, int *font);
char *GetStringText(int msg, int idx, int *font);
char *GetStringListText(int list, int idx1, int idx2, int *font);
int CaptionTextSub(char *text, int font, float scale, int iframe, int y);
int CaptionText(int sidx, int msg, int msgidx, int iframe, int y);
void CaptionTextReset(void);
int AudioExp(int player, int type, int lv);
int StartLevelUpFX(float *pos, int color);
int StartGemFX(float *pos, int color);
void SfxSetParent(int sfx, struct mbnode *node);
int AudioSoundPlaying(int sidx);
int FindScrollMessageList(int sidx, char *desc);
int AudioRuneSpeech(int idx);
void AudioShardSpeech(int wld);
int sprintf(char *buf, const char *fmt, ...);
void SumnerAnimate(void);
void SumnerShardSpeechStart(int idx);
void SumnerLevelSpeechStart(void);
void DisablePlayerControls(void);
void AudioTowerFX(int idx);
void WindowCamActivate(int arg);
void RuneCamActivate(int arg);
struct item *FindExit(int wave);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
struct worldobj *FindWorldObject(char *desc);
void ActivateSpecialTrigger(int id, int now);
void ScrollMessageBox(int pmask, int msg, int idx, int sidx);
int AudioGargSpeech(int idx);
int AudioCrystalSpeech(int idx);
void SetPlayerStartPos(int idx);
void GetWorldMat(struct mbnode *node, float (*mat)[4], float *offset);
int InitCustomEffect(struct atreelist *anim_list, char *fxdesc, int zmod, int alpha);
int StartFXSub(int type, float *pos, float maxlen, int flags, int mbflags);
void AtreeKillPsys(struct atree *atree);
void AudioEndGame(char *fmt, ...);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void HideExits(void);
void TowerCheckMessages(int start);

/* Sumner's speech, a frame at a time: first the level-up captions of the
 * players who went up a level, then the rune (100 on) or shard (0 on)
 * speech; SumnerSpeechEnd runs when its time is up. */
void SumnerDoSpeech(void)
{
    int frame;
    int font;
    float avgpos[3];
    char tstring[256];
    struct LOOKOUT *wp;
    struct player *pp;
    char *fmt;
    char *s1;
    char *s2;
    char *s3;
    int newlevel;
    int lv10;
    int mode;
    int done;
    int list;
    int msg;
    int idx;
    int i;

    newlevel = 0;
    if (sumner_speech_time <= 0.0f || cam_wait || lbl_00BD4CF0)
        return;
    if (sumner_delay > 0) {
        sumner_delay -= vb_elapsed;
        return;
    }
    if (sumner_pidx >= 0) {
        if (sumner_plyr_newlevel[0] > 0)
            newlevel = 1;
        if (sumner_plyr_newlevel[1] > 0)
            newlevel = 1;
        if (sumner_plyr_newlevel[2] > 0)
            newlevel = 1;
        if (sumner_plyr_newlevel[3] > 0)
            newlevel = 1;
    }
    if (!sumner_cam_active) {
        SumnerGhostStart();
        GetPlayerAvgPos(avgpos, 0, 0, 0);
        wp = FindClosestWaypoint(avgpos, 100000.0f, 1);
        if (wp) {
            mode = 0;
            CopyMat4(wp, SumnerGhostNode);
            if (!newlevel) {
                if (sumner_speech_idx >= 100)
                    mode = 2;
                else if (sumner_speech_idx >= 0)
                    mode = 1;
            }
            SumnerCamActivate(mode, wp->param);
        }
        sumner_cam_active = 1;
    }
    pp = players;
    for (i = 0; i < 4; i++, pp++) {
        pp->timer.idle1 = 0;
        pp->timer.idle2 = 0;
    }
    sumner_speech_frame += vb_elapsed;
    frame = sumner_speech_frame - 120;
    if (frame < 0)
        return;
    if (sumner_pidx >= 0) {
        while (sumner_pidx < 4) {
            if (sumner_plyr_newlevel[sumner_pidx] > 0) {
                pp = &players[sumner_pidx];
                fmt = GetScrollText(-1, 0x18, 0, &font);
                s1 = GetStringText(0x16, pp->plyr_color, 0);
                s2 = GetStringText(0x17, pp->alttype, 0);
                lv10 = pp->lv / 10;
                if (pp->lv == 99)
                    s3 = GetStringText(0x15, 0, 0);
                else
                    s3 = GetStringListText(0, pp->alttype, lv10 >> 1, 0);
                sprintf(tstring, fmt, s1, s2, pp->lv, s3);
                done = CaptionTextSub(tstring, 6, 0.667f, frame >> 1, 0x138);
                if (sumner_plyr_sidx < 0)
                    sumner_plyr_sidx = AudioExp(sumner_pidx, pp->alttype, pp->lv);
                if (sumner_plyr_fxidx < 0 && frame >= 240) {
                    sumner_plyr_fxidx = StartLevelUpFX(0, pp->plyr_color);
                    SfxSetParent(sumner_plyr_fxidx, pp->objgrp.node);
                }
                if (sumner_plyr_fxidx2 < 0 && frame >= 270) {
                    sumner_plyr_fxidx2 = StartGemFX(0, gem_color[pp->plyr_color]);
                    SfxSetParent(sumner_plyr_fxidx2, pp->objgrp.node);
                }
                if (!done || frame < 360 || AudioSoundPlaying(sumner_plyr_sidx))
                    break;
                CaptionTextReset();
                sumner_pidx++;
                sumner_speech_frame = 120;
                sumner_plyr_fxidx = -1;
                sumner_plyr_fxidx2 = -1;
                sumner_plyr_sidx = -1;
                frame = 0;
            } else {
                sumner_pidx++;
            }
        }
        if (sumner_pidx == 4)
            sumner_pidx = -1;
        return;
    }
    msg = sumner_speech_idx;
    if (msg >= 100) {
        idx = msg - 100;
        if (idx < 13) {
            list = FindScrollMessageList(0, lbl_00129CE4);
            msg = 0;
            if (sumner_plyr_sidx < 1) {
                AudioRuneSpeech(0);
                sumner_plyr_sidx = 1;
            }
        } else {
            if (idx == 13)
                list = FindScrollMessageList(0, lbl_00129CF0);
            else if (idx == 25)
                list = FindScrollMessageList(0, lbl_00129CFC);
            else if (idx == 26)
                list = FindScrollMessageList(0, lbl_00129D0C);
            else if (idx == 36)
                list = FindScrollMessageList(0, lbl_00129D1C);
            else
                goto dec;
            msg = -1;
        }
        if (list < 0)
            goto dec;
        if (msg == -1 && sumner_plyr_sidx < 2) {
            AudioRuneSpeech(idx);
            sumner_plyr_sidx = 2;
        }
    } else if (msg >= 0) {
        idx = msg;
        if (msg < 9) {
            list = FindScrollMessageList(0, lbl_00129D28);
            if (sumner_plyr_sidx < 1) {
                AudioShardSpeech(msg);
                sumner_plyr_sidx = 1;
            }
        } else {
            if (idx == 15)
                list = FindScrollMessageList(0, lbl_00129D34);
            else if (idx == 16)
                list = FindScrollMessageList(0, lbl_00129D40);
            else
                goto dec;
            msg = -1;
        }
        if (list < 0)
            goto dec;
        if (msg == -1 && sumner_plyr_sidx < 2) {
            AudioShardSpeech(idx);
            sumner_plyr_sidx = 2;
        }
    } else {
        goto dec;
    }
    if (!CaptionText(0, list, msg, frame >> 1, 0x138))
        goto check;
dec:
    sumner_speech_time -= SPF;
check:
    if (sumner_speech_time <= 0.0f)
        SumnerSpeechEnd();
}

#if 0
/* Parked (docs/matching.md): TowerCheckMessages (0x87770) and EnterTower
 * (0x88480), drafts. */

/* The end-game rune speech (a static taking idx in eax, inlined in the
 * retail build). */
static __inline void SumnerRuneSpeechStart(int idx)
{
    SumnerGhostStart();
    if (idx <= 13) {
        sumner_speech_time = 3.0f;
        sumner_speech_idx = idx + 100;
        sumner_speech_frame = 0;
    } else {
        sumner_speech_idx = idx + 100;
        sumner_speech_time = 0.0f;
        SumnerSpeechEnd();
    }
    DisablePlayerControls();
    lbl_00BAC3A8 = 0;
    CaptionTextReset();
}

/* The tower's messages, each frame: Sumner's speech and the door events,
 * then (with start) the shard and rune speeches for what the players have
 * brought back, then the have-all messages for gargoyle items and
 * crystals. */
void TowerCheckMessages(int start)
{
    unsigned short old_runes;
    unsigned short old_shards;
    int num_garg_items[3];
    int num_crystals[8];
    struct worldobj *wobj;
    struct player *pp;
    unsigned short shards;
    unsigned short runes;
    int alpha;
    int list;
    int i;
    int j;

    if (lbl_00BD4C00 != 13)
        return;
    if (game_mode == 0x4010) {
        SumnerDoSpeech();
        SumnerAnimate();
    }
    if (cam_wait || lbl_00BD4CF0)
        return;
    switch (sumner_event_flag) {
    case 0:
        break;
    case 10:
        if (lbl_00134224 < 250) {
            AudioTowerFX(2);
            sumner_event_flag++;
            break;
        }
    case 11:
        if (lbl_00134220 <= 4 && lbl_00134224 <= 4) {
            WindowCamActivate(1);
            sumner_event_showitem = FindExit(0x500);
            MBTreeSetAlpha(sumner_event_showitem->objgrp.node, 0xFF, 1);
            wobj = FindWorldObject(lbl_00129DE0);
            if (wobj)
                MBTreeClearFlags(wobj->nodeptr, 2, 0);
            sumner_event_shownode = wobj->nodeptr;
            MBTreeSetAlpha(sumner_event_shownode, 0xFF, 1);
            sumner_event_timer = 180;
            sumner_event_flag = 0x74;
            AudioTowerFX(11);
        }
        break;
    case 14:
        if (lbl_00134224 < 250) {
            AudioTowerFX(2);
            sumner_event_flag++;
            break;
        }
    case 15:
    case 16:
        if (lbl_00134220 <= 4 && lbl_00134224 <= 4) {
            sumner_speech_time = 2.0f;
            sumner_speech_idx = sumner_event_flag;
            sumner_speech_frame = 0;
            sumner_event_flag = 0;
            CaptionTextReset();
        }
        break;
    case 21:
        sumner_event_showitem = FindExit(0x600);
        MBTreeSetAlpha(sumner_event_showitem->objgrp.node, 0xFF, 1);
        if (lbl_00134220 <= 4 && lbl_00134224 <= 4) {
            RuneCamActivate(0);
            sumner_event_shownode = 0;
            sumner_event_timer = 180;
            sumner_event_flag = 0x7E;
        }
        break;
    case 20:
    case 22:
    case 24:
        if (lbl_00134224 < 250) {
            AudioTowerFX(1);
            sumner_event_flag++;
        }
        break;
    case 30:
    case 32:
        if (lbl_00134224 < 220) {
            AudioTowerFX(1);
            sumner_event_flag++;
        }
        break;
    case 25:
    case 26:
    case 36:
        if (lbl_00134220 <= 4 && lbl_00134224 <= 4) {
            sumner_speech_time = 2.0f;
            sumner_speech_idx = sumner_event_flag + 100;
            sumner_speech_frame = 0;
            sumner_event_flag = 0;
            CaptionTextReset();
        }
        break;
    case 31:
        if (lbl_00134220 <= 4 && lbl_00134224 <= 4) {
            RuneCamActivate(2);
            ActivateSpecialTrigger(0xFF, 0);
            sumner_event_showitem = FindExit(0x803);
            MBTreeSetAlpha(sumner_event_showitem->objgrp.node, 0xFF, 1);
            sumner_event_shownode = 0;
            sumner_event_timer = 180;
            sumner_event_flag = 0x88;
        }
        break;
    case 23:
    case 33:
        sumner_event_flag = 0;
        break;
    default:
        if (sumner_event_flag < 0) {
            sumner_event_flag = 0;
            break;
        }
        sumner_event_timer -= vb_elapsed;
        if (sumner_event_timer <= 0) {
            sumner_event_flag -= 100;
            sumner_event_timer = 0;
        }
        alpha = sumner_event_timer * 255 / 180;
        MBTreeSetAlpha(sumner_event_shownode, alpha, 1);
        if (sumner_event_showitem)
            MBTreeSetAlpha(sumner_event_showitem->objgrp.node, alpha, 1);
        break;
    }
    if (lbl_00134218 || paused || lbl_00BCDEE4)
        return;
    SumnerLevelSpeechStart();
    if (start) {
        old_shards = 0;
        old_runes = 0;
        shards = 0;
        runes = 0;
        for (i = 0; i < 4; i++) {
            pp = &players[i];
            if (pp->state && pp->hidden != player_sumner_desc) {
                old_shards |= pp->save_backup.stuff[pp->alttype].shards;
                shards |= pp->shards;
                pp->save.stuff[pp->alttype].shards |= pp->shards;
                pp->save_backup.stuff[pp->alttype].shards |= pp->shards;
            }
        }
        shards &= shards ^ old_shards;
        for (i = 1; i < 9; i++) {
            if (shards & (1 << i)) {
                SumnerShardSpeechStart(i);
                break;
            }
        }
        for (i = 0; i < 4; i++) {
            pp = &players[i];
            if (pp->state && pp->hidden != player_sumner_desc) {
                old_runes |= pp->save_backup.stuff[pp->alttype].runes;
                runes |= pp->runes;
                pp->save.stuff[pp->alttype].runes |= pp->runes;
                pp->save_backup.stuff[pp->alttype].runes |= pp->runes;
            }
        }
        runes &= runes ^ old_runes;
        for (i = 0; i < 13; i++) {
            if (runes & (1 << i)) {
                SumnerRuneSpeechStart(i);
                break;
            }
        }
        if (i == 13) {
            if (LastFinishedWorld == 8 && LastFinishedLevel == 2
                && !(old_runes & 0x1000)) {
                SumnerRuneSpeechStart(13);
                LastFinishedWorld = -1;
                LastFinishedLevel = -1;
            }
            if ((old_runes & 0xFFF) == 0xFFF && (shards & 0x200))
                SumnerRuneSpeechStart(14);
        }
    }
    if (Time - tower_haveall_mtime < 3.0)
        return;
    {
        for (i = 0; i < 3; i++) {
            num_garg_items[i] = 0;
            for (j = 0; j < 4; j++) {
                pp = &players[j];
                if (pp->state && pp->hidden != player_sumner_desc) {
                    int n = pp->save.stuff[pp->alttype].garg_items[i];
                    if (num_garg_items[i] >= 0
                        && (n < 0 || n > num_garg_items[i]))
                        num_garg_items[i] = n;
                }
            }
            if (num_garg_items[i] == MAX_GARG_ITEMS[i]) {
                list = FindScrollMessageList(0, lbl_00129DF0);
                ScrollMessageBox(-1, list, i, AudioGargSpeech(i));
                for (j = 0; j < 4; j++) {
                    pp = &players[j];
                    if (pp->save.stuff[pp->alttype].garg_items[i] == MAX_GARG_ITEMS[i]) {
                        pp->save.stuff[pp->alttype].garg_items[i] = -1;
                        pp->save_backup.stuff[pp->alttype].garg_items[i] = -1;
                    }
                }
                tower_haveall_mtime = Time;
            }
        }
        for (i = 0; i < 8; i++) {
            if (!MAX_CRYSTALS[i])
                continue;
            num_crystals[i] = 0;
            for (j = 0; j < 4; j++) {
                pp = &players[j];
                if (pp->state && pp->hidden != player_sumner_desc) {
                    int n = pp->save.stuff[pp->alttype].crystals[i];
                    if (num_crystals[i] >= 0
                        && (n < 0 || n > num_crystals[i]))
                        num_crystals[i] = n;
                }
            }
            if (num_crystals[i] == MAX_CRYSTALS[i]) {
                list = FindScrollMessageList(0, lbl_00129E00);
                ScrollMessageBox(-1, list, i, AudioCrystalSpeech(i));
                for (j = 0; j < 4; j++) {
                    pp = &players[j];
                    if (pp->save.stuff[pp->alttype].crystals[i] == MAX_CRYSTALS[i]) {
                        pp->save.stuff[pp->alttype].crystals[i] = -1;
                        pp->save_backup.stuff[pp->alttype].crystals[i] = -1;
                    }
                }
                tower_haveall_mtime = Time;
            }
        }
    }
}
/* tower.c's PlayerNumGargItems, inlined into EnterTower. */
static __inline int Num_garg_items(int pidx, int idx)
{
    struct player *pl = &players[pidx];

    return pl->save.stuff[pl->alttype].garg_items[idx];
}

static __inline int Num_crystals(int pidx, int idx)
{
    struct player *pl = &players[pidx];

    return pl->save.stuff[pl->alttype].crystals[idx];
}

/* tower.c's GetWorldOrder, which cl inlines into EnterTower. */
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
    int wld;
    int wld2;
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
    for (i = 0; i < 3; i++)
        tower_garg_mtime[i] = 0;
    TowerStartPos = -1;
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 4; j++) {
            if (lbl_00136240)
                break;
            if (players[j].state) {
                if (players[j].hidden == player_sumner_desc)
                    break;
                wld2 = players[j].save.stuff[players[j].alttype].garg_items[i];
                if (wld2 < 0)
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
            if (players[j].state) {
                if (players[j].hidden == player_sumner_desc)
                    break;
                wld2 = players[j].save.stuff[players[j].alttype].crystals[i];
                if (wld2 < 0)
                    break;
            }
        }
        if (j < 4)
            ActivateSpecialTrigger(i, 1);
    }
    {
        unsigned short old_shards;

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
    }
    {
        unsigned short old_runes;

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
    }
    HideExits();
    TowerCheckMessages(1);
}
#endif

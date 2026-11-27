/* code\game\tower.c, TowerCheckMessages (0x87770-0x88480). Non-matching:
 * in the FindExit(0x600) case the original loads the item's node into edx
 * and pushes the arguments before it stores sumner_event_showitem; ours
 * stores first and pushes around the load (the same bytes, reordered). A
 * local for the item and an assignment inside the call compile the same.
 * Everything else matches, jump tables included. */
#include "shared/player.h"
#include "shared/objgrp.h"
#include "game/items.h"
#include "shared/item.h"
#include "shared/world.h"

extern float sumner_speech_time;
extern int sumner_speech_idx;
extern int sumner_speech_frame;
extern int sumner_event_flag;
extern int cam_wait;
extern int vb_elapsed;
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

/* Communal globals, by address. */
extern int lbl_00BD4CF0;                /* a cut scene is running */
extern int lbl_00BD4C00;                /* current world */
extern int lbl_00BAC3A8;                /* the ghost's animation */
extern int lbl_00134218;
extern int lbl_00134220;                /* camera move counters */
extern int lbl_00134224;
extern int lbl_00BCDEE4;
#define MAX_GARG_ITEMS lbl_00129B78
extern int MAX_GARG_ITEMS[3];
extern char lbl_00129DE0[];             /* "L1XPLIGHTRAY01" */
extern char lbl_00129DF0[];             /* have-all message lists */
extern char lbl_00129E00[];

void SumnerDoSpeech(void);
void SumnerSpeechEnd(void);
void SumnerGhostStart(void);
void CaptionTextReset(void);
int FindScrollMessageList(int sidx, char *desc);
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

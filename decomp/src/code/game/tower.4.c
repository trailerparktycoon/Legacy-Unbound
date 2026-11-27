/* code\game\tower.c, eighth unit: SumnerSpeechEnd (0x86F10-0x872A0), a
 * file static in the PDB; symbols_manual.txt names it globally so
 * SumnerDoSpeech reaches this copy. */
#include "shared/player.h"
#include "shared/objgrp.h"
#include "shared/item.h"
#include "shared/world.h"
#include "game/atree.h"

struct atreelist;

extern int sumner_speech_idx;
extern int sumner_cam_active;
extern int sumner_event_flag;
extern struct mbnode *SumnerGhostNode;
extern struct mbnode *MBObjectParentNode;
extern struct atree lbl_00BAC420;       /* Sumner's ghost */
extern char tbuf_00137BBC[0x20];
extern char lbl_00129C40[];             /* the end-game rune object and effect */
extern char lbl_00129C4C[];
extern char lbl_00129C54[];
extern char lbl_00129C68[];             /* the rune pedestal objects and effects */
extern char lbl_00129C74[];
extern char lbl_00129C7C[];
extern char lbl_00129C94[];             /* the shard pedestal objects and effects */
extern char lbl_00129CA4[];
extern char lbl_00129CAC[];
extern char lbl_00129CBC[];

void AtreeDelete(struct atree *atree);
struct mbnode *MBRemoveNode(struct mbnode *node, int flag);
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
int PlayerHasRune(int pidx, int runeidx);
int PlayerHasShard(int pidx, int shardidx);
void AudioTowerFX(int idx);
void AudioEndGame(char *fmt, ...);
int sprintf(char *buf, const char *fmt, ...);

/* The end of Sumner's speech: the ghost and camera go, the players get
 * their controls back and the event the speech led up to is picked. */
void SumnerSpeechEnd(void)
{
    float tmat[4][4];
    struct worldobj *wobj;
    struct item *item;
    int idx;
    int fx;

    if (SumnerGhostNode) {
        AtreeDelete(&lbl_00BAC420);
        SumnerGhostNode = MBRemoveNode(SumnerGhostNode, 1);
    }
    TriggerCameraEnd();
    sumner_cam_active = 0;
    EnablePlayerControls();
    if (sumner_speech_idx == 112) {
        wobj = FindWorldObject(lbl_00129C40);
        if (wobj) {
            GetWorldMat(wobj->nodeptr, tmat, 0);
            fx = InitCustomEffect(0, lbl_00129C4C, 0, 0);
            if (fx >= 0) {
                fx = StartFXSub(fx, tmat[3], 0, 0x80000, 0x800);
                SfxSetParent(fx, MBObjectParentNode);
            }
            RuneCamActivate(1);
            item = FindExit(0x803);
            MBTreeSetAlpha(item->objgrp.node, 0xFF, 1);
            sumner_event_flag = PlayerHasRune(-1, 0x1FFF) ? 30 : 32;
        } else {
            AudioEndGame(lbl_00129C54);
        }
    } else if (sumner_speech_idx >= 100) {
        idx = sumner_speech_idx - 100;
        if (idx <= 14 && (wobj = FindWorldObject(lbl_00129C68))) {
            if (idx < 13) {
                GetWorldMat(wobj->nodeptr, tmat, 0);
                sprintf(tbuf_00137BBC, lbl_00129C74, idx + 1);
                fx = InitCustomEffect(0, tbuf_00137BBC, 0, 0);
                if (fx >= 0) {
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
            item = FindExit(0x600);
            MBTreeSetAlpha(item->objgrp.node, 0xFF, 1);
        } else if (idx < 13) {
            AudioEndGame(lbl_00129C7C);
        }
    } else if (sumner_speech_idx >= 0 && /* the copy's place matches the original */
               sumner_speech_idx < (idx =sumner_speech_idx, 9)) {
        wobj = FindWorldObject(lbl_00129C94);
        if (wobj) {
            GetWorldMat(wobj->nodeptr, tmat, 0);
            sprintf(tbuf_00137BBC, lbl_00129CA4, idx);
            fx = InitCustomEffect(0, tbuf_00137BBC, 0, 0);
            if (fx >= 0) {
                fx = StartFXSub(fx, tmat[3], 0, 0x80000, 0x800);
                SfxSetParent(fx, MBObjectParentNode);
            }
            WindowCamActivate(0);
            wobj = FindWorldObject(lbl_00129CAC);
            if (wobj)
                MBTreeSetFlags(wobj->nodeptr, 2, 0);
            if (PlayerHasShard(-1, 0x1FE)) {
                item = FindExit(0x500);
                MBTreeSetAlpha(item->objgrp.node, 0xFF, 1);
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

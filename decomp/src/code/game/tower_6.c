/* code\game\tower.c, sixth unit: SumnerHintsDeActivate to GetWorldOrder
 * (0x858C0-0x85B10). The file statics SumnerGhostStart,
 * SumnerShardSpeechStart and SumnerLevelSpeechStart are global so the asm
 * callers reach them. */
#include "shared/player.h"
#include "shared/objgrp.h"
#include "game/atree.h"

struct atreelist;
struct atreeheader;

extern char *player_sumner_desc;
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
extern int WorldOrder[14];
extern unsigned int TowerCounter;
extern struct mbnode *SumnerNode;
extern int SumnerAnimNow;
extern float SumnerHintTime;
extern float CrystalActiveTime;
extern int TowerNewPlayer;
extern struct mbnode *SumnerGhostNode;
extern float tower_door_mtime[8];
extern float tower_garg_mtime[3];
extern float Time;
extern struct mbnode *MBObjectParentNode;
extern float unitmat[4][4];

/* Communal globals; the .bss past the file statics is reordered against
 * the PDB, so they keep their address names. */
extern struct atreelist *lbl_00BD4880;  /* world item models */
extern struct atree lbl_00BAC3C0;       /* Sumner */
extern int lbl_00BAC468;                /* Sumner's animation */
extern struct atree lbl_00BAC420;       /* Sumner's ghost */
extern int lbl_00BAC3A8;                /* the ghost's animation */
extern int lbl_00136240;                /* all exits open */
extern char lbl_00129C30[];             /* Sumner's model name */
extern char lbl_00129C38[];             /* the ghost's model name */
extern char lbl_00129E0C[];             /* door messages */
extern char lbl_00129E18[];
extern char lbl_00129E28[];

struct atreeheader *AtreeMatch(struct atreelist *list, char *desc, int warn);
struct anode *AtreeInit(struct atreeheader *atreeheader, struct atree *atree,
                        char *prefix, unsigned int flags);
int AnimateATree(struct atree *atree, int nextseq, int interrupt);
struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);
float (*FindLookoutParam(int param))[4];
void CopyMat4(float (*a)[4], float (*b)[4]);
void HintMenu(int pidx);
int ExpToLevel(int xp);
void DisablePlayerControls(void);
void CaptionTextReset(void);
int FindScrollMessageList(int sidx, char *desc);
void ScrollMessageBox(int pmask, int msg, int idx, int sidx);

void SumnerHintsDeActivate(int pidx)
{
    lbl_00BAC468 = 4;
    SumnerAnimNow = 1;
}

void SumnerGhostStart(void)
{
    struct atreeheader *hdr;

    if (!SumnerGhostNode) {
        hdr = AtreeMatch(lbl_00BD4880, lbl_00129C38, 0);
        if (hdr) {
            lbl_00BAC420.root = AtreeInit(hdr, &lbl_00BAC420, 0, 0xC00880);
            SumnerGhostNode = MBNewNode(MBObjectParentNode, unitmat, 1);
            MBNodeSetParent(lbl_00BAC420.root->node, SumnerGhostNode);
        }
    }
}

void SumnerShardSpeechStart(int wld)
{
    SumnerGhostStart();
    sumner_speech_time = 3.0f;
    sumner_speech_idx = wld;
    sumner_speech_frame = 0;
    DisablePlayerControls();
    lbl_00BAC3A8 = 0;
    CaptionTextReset();
}

/* Sumner speaks for each player who went up a tens level (or reached 99)
 * since the last save; the experience is saved either way. */
int SumnerLevelSpeechStart(void)
{
    int res;
    int i;
    struct player *pl;

    res = 0;
    if (sumner_pidx < 0)
        return 0;
    if (sumner_speech_time > 0.0)
        return 0;
    for (i = 0, pl = players; i < 4; i++, pl++) {
        sumner_plyr_newlevel[i] = 0;
        if (pl->state && pl->hidden != player_sumner_desc) {
            int old = ExpToLevel(pl->save_backup.atts[pl->alttype].exp);
            int lvl = ExpToLevel(pl->exp);
            if ((lvl >= 99 && old < 99) || old / 10 != lvl / 10) {
                sumner_plyr_newlevel[i] = lvl;
                res++;
            }
            pl->save_backup.atts[pl->alttype].exp = pl->exp;
            pl->save.atts[pl->alttype].exp = pl->exp;
        }
    }
    if (!res)
        return 0;
    SumnerGhostStart();
    sumner_speech_time = 0.5f;
    sumner_speech_frame = 0;
    DisablePlayerControls();
    lbl_00BAC3A8 = 0;
    CaptionTextReset();
    return res;
}

/* Sumner is talking. */
int SumnerActive(void)
{
    if (sumner_speech_time > 0.0f)
        return 1;
    return 0;
}

/* The place of world wld in the tower's order, 0 when it has none. */
int GetWorldOrder(int wld)
{
    unsigned int i;

    for (i = 0; i < 14; i++) {
        if (WorldOrder[i] == wld)
            return i;
    }
    return 0;
}

/* Parked (docs/matching.md): TowerInit (0x85B10), a few instructions out
 * of order. SumnerHintsActivate (0x85850) is in tower.2.c. */
#if 0
/* On the tower's first visit, a party whose classes are all new gets the
 * crystal help. */
void TowerInit(void)
{
    int i;
    int j;

    if (TowerCounter == 0) {
        TowerNewPlayer = 1;
        for (i = 0; i < 4; i++) {
            if (players[i].state) {
                for (j = 0; j < 16; j++) {
                    if (players[i].save.atts[j].exp > 0)
                        TowerNewPlayer = 0;
                }
            }
        }
        CrystalActiveTime = 0;
        if (!TowerNewPlayer)
            CrystalActiveTime = -1.0f;
    } else {
        TowerNewPlayer = 0;
        CrystalActiveTime = -1.0f;
    }
}
#endif

/* code\game\tower.c, first unit: SumnerInit to SumnerAnimate
 * (0x85700-0x85850). tower_6.c holds SumnerHintsDeActivate to
 * GetWorldOrder, tower_2.c to tower_5.c the door messages, item helpers
 * and wave bookkeeping; SumnerHintsActivate, TowerInit, the speech and
 * the tower's main loop are asm. */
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

void SumnerInit(void)
{
    float (*mat)[4];
    struct atreeheader *hdr = AtreeMatch(lbl_00BD4880, lbl_00129C30, 0);
    lbl_00BAC3C0.root = AtreeInit(hdr, &lbl_00BAC3C0, 0, 0x800);
    SumnerNode = MBNewNode(MBObjectParentNode, unitmat, 1);
    MBNodeSetParent(lbl_00BAC3C0.root->node, SumnerNode);
    mat = FindLookoutParam(0);
    if (mat)
        CopyMat4(mat, (float (*)[4])SumnerNode);
    lbl_00BAC468 = 0;
    SumnerAnimNow = 0;
    SumnerGhostNode = 0;
    sumner_cam_active = 0;
    sumner_pidx = 0;
    sumner_event_flag = 0;
    sumner_plyr_fxidx = -1;
    sumner_plyr_fxidx2 = -1;
    sumner_plyr_sidx = -1;
    sumner_delay = 60;
    sumner_speech_idx = -1;
}

void SumnerEnd(void)
{
    SumnerNode = 0;
    SumnerGhostNode = 0;
}

/* A file static in the original; global so the asm callers reach it. */
void SumnerAnimate(void)
{
    if (SumnerNode) {
        if (AnimateATree(&lbl_00BAC3C0, lbl_00BAC468, SumnerAnimNow ? 2 : 0)) {
            if (++lbl_00BAC468 > 2)
                lbl_00BAC468 = 0;
            SumnerAnimNow = 0;
        }
    }
    if (SumnerGhostNode)
        AnimateATree(&lbl_00BAC420, lbl_00BAC3A8, 0);
}

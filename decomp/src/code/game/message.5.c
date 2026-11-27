/* code\game\message.c, fifth part: the screen saver, ScreenSaverResetWeap
 * to ScreenSaver (0x59A10-0x5A2B0). Four weapon models fly past the
 * camera when no pad has changed for 36000 ticks. The PDB lists
 * ScreenSaverInitWeap, ScreenSaverEndWeap and ScreenSaverUpdate as
 * functions; the retail build has them inlined. */
#include "shared/mb_node.h"
#include "shared/objgrp.h"
#include "shared/playercontrol.h"
#include "game/atree.h"
#include "mb/mb_window.h"

struct atreelist;
struct atreeheader;

/* PDB struct __unnamed, the element of ssave_weap. */
typedef struct {
    float pos[4];                /* 0x00 */
    float dir[4];                /* 0x10 */
    float pitch;                 /* 0x20 */
    int onscreen;                /* 0x24 */
    int time;                    /* 0x28 */
    int delay;                   /* 0x2C */
    int endtime;                 /* 0x30 */
    float speed;                 /* 0x34 */
    float dpitch;                /* 0x38 */
    struct mbnode *node;         /* 0x3C */
    struct atree tree;           /* 0x40 */
} SSAVE_WEAP; /* 0x88 */

/* message.c file statics (asm .data and .bss for now). */
extern float ssave_max_z;
extern float ssave_min_z;
extern float ssave_dpitch;
extern float ssave_speed;
extern float ssave_rand;
extern float ssave_delay;
extern float ssave_endtime;
extern char *ssave_desc[4];
extern float ssave_initpos[4][3];
extern float ssave_initdir[4][3];
extern SSAVE_WEAP ssave_weap[4];

/* message.c globals. */
extern unsigned int saver_timer;
extern struct mbnode *saverroot;
extern int saver_levels[4];
extern int old_optmenu_active;

extern unsigned int vb_elapsed_ctl;
extern unsigned __int64 AuxLevels;
extern int optmenu_active;
extern int game_mode;
extern struct mbnode *MBNodeHead;
extern struct mbnode *MBPsysDeletedNodes;
extern window *lbl_00B891C4;                /* the current window */
extern struct atreelist *lbl_00BD12C4;      /* powerup models */

float Random(float max);
int RandInt(int max);
float NormalVector(float *v);
void CreateDirMatrix(float (*mat)[4], float *dir, float *camz);
void PitchMat3(float angle, float (*uv)[4]);
void MulMat3(float (*b)[4], float (*a)[4], float (*c)[4]);
void MulVec4Mat4(float *vin, float *vout, float (*M)[4]);
int MBWorldSphereClip(float *center_w, float radius);
struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
void MBNodeOrder(struct mbnode *first, struct mbnode *second);
void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);
struct mbnode *MBRemoveNode(struct mbnode *node, int delchildren);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
void MBEndFrame(void);
struct atreeheader *AtreeMatch(struct atreelist *list, char *desc, int warn);
struct anode *AtreeInit(struct atreeheader *atreeheader, struct atree *atree,
                        char *prefix, unsigned int flags);
void AtreeDelete(struct atree *atree);
int AnimateATree(struct atree *atree, int nextseq, int interrupt);
void DoTexMods(struct atreelist *list);
void DefunctThreads(unsigned int Flags);
void ClockOncePerFrame(void);
void PlayerControls(void);
void ClearAllPlayerControls(int n);
int LoadGauntWorldDone(int a, int b);
void AudioStopAll(void);
void AudioStreamStop(void);
void AudioSelect(int state);
void ShopMusicStart(void);

static void ScreenSaverResetWeap(int idx)
{
    ssave_weap[idx].pos[0] = ssave_initpos[idx][0];
    ssave_weap[idx].pos[1] = ssave_initpos[idx][1];
    ssave_weap[idx].pos[2] = ssave_initpos[idx][2];
    ssave_weap[idx].time = 0;
    ssave_weap[idx].delay = 1 - (int)((Random(1.0f) + 0.5) * ssave_delay * -60.0);
    ssave_weap[idx].endtime = (int)((Random(1.0f) + 0.5) * ssave_endtime * 60.0);
    AtreeDelete(&ssave_weap[idx].tree);
    ssave_weap[idx].node = MBRemoveNode(ssave_weap[idx].node, 1);
}

static void ScreenSaverCreateWeap(int idx)
{
    struct atreeheader *hdr;

    ssave_weap[idx].node = MBNewNode(saverroot, 0, 0);
    hdr = AtreeMatch(lbl_00BD12C4, ssave_desc[idx], 0);
    ssave_weap[idx].tree.root = AtreeInit(hdr, &ssave_weap[idx].tree, 0, 0);
    if (ssave_weap[idx].tree.root && ssave_weap[idx].tree.root->node)
        MBNodeSetParent(ssave_weap[idx].tree.root->node, ssave_weap[idx].node);
    ssave_weap[idx].pos[0] = ssave_initpos[idx][0];
    ssave_weap[idx].pos[1] = ssave_initpos[idx][1];
    ssave_weap[idx].pos[2] = ssave_initpos[idx][2];
    ssave_weap[idx].dir[0] = ssave_initdir[idx][0];
    ssave_weap[idx].dir[1] = ssave_initdir[idx][1];
    ssave_weap[idx].dir[2] = ssave_initdir[idx][2];
    ssave_weap[idx].pos[3] = 0;
    ssave_weap[idx].dir[3] = 0;
}

static void ScreenSaverStartWeap(int idx)
{
    if (!ssave_weap[idx].node)
        ScreenSaverCreateWeap(idx);
    ssave_weap[idx].pos[0] = ssave_initpos[idx][0];
    ssave_weap[idx].pos[1] = ssave_initpos[idx][1];
    ssave_weap[idx].pos[2] = ssave_initpos[idx][2];
    ssave_weap[idx].dir[0] = ssave_initdir[idx][0];
    ssave_weap[idx].dir[1] = ssave_initdir[idx][1];
    ssave_weap[idx].dir[2] = ssave_initdir[idx][2];
    NormalVector(ssave_weap[idx].dir);
    ssave_weap[idx].pitch = 0;
    ssave_weap[idx].onscreen = 0;
    ssave_weap[idx].speed = (Random(0.2f) + 0.9) * ssave_speed;
    ssave_weap[idx].dpitch = (Random(0.2f) + 0.9) * ssave_dpitch;
    ssave_weap[idx].delay = 0;
    MBTreeClearFlags(ssave_weap[idx].node, 2, 0);
}

static void ScreenSaverUpdateWeap(int idx)
{
    float tpos[4];
    float spf;
    float tmat[4][4];
    float speed;
    int clip;

    spf = (float)vb_elapsed_ctl * (1.0 / 30.0);
    speed = ssave_speed * spf;
    ssave_weap[idx].time += vb_elapsed_ctl;
    if (ssave_weap[idx].time < ssave_weap[idx].delay)
        return;
    if (ssave_weap[idx].delay > 0)
        ScreenSaverStartWeap(idx);
    ssave_weap[idx].pos[0] += speed * ssave_weap[idx].dir[0];
    ssave_weap[idx].pos[1] += speed * ssave_weap[idx].dir[1];
    ssave_weap[idx].pos[2] += speed * ssave_weap[idx].dir[2];
    ssave_weap[idx].pitch -= ssave_dpitch * spf;
    ssave_weap[idx].pitch = ssave_weap[idx].pitch > 3.141592654 ? ssave_weap[idx].pitch - 6.283185308
        : ssave_weap[idx].pitch <= -3.141592654 ? ssave_weap[idx].pitch + 6.283185308
        : ssave_weap[idx].pitch;
    CreateDirMatrix(tmat, ssave_weap[idx].dir, 0);
    PitchMat3(ssave_weap[idx].pitch, tmat);
    MulMat3(tmat, lbl_00B891C4->worldcammat, ssave_weap[idx].node->mat);
    MulVec4Mat4(ssave_weap[idx].pos, tpos, lbl_00B891C4->worldcammat);
    if (ssave_weap[idx].pos[2] > ssave_max_z)
        clip = 5;
    else if (ssave_weap[idx].pos[2] < ssave_min_z)
        clip = 6;
    else
        clip = MBWorldSphereClip(tpos, -1.0f);
    if (ssave_weap[idx].onscreen > 0) {
        switch (clip) {
        case 1:
            ssave_weap[idx].dir[0] = Random(0.5f) + 0.5;
            ssave_weap[idx].dir[1] += (Random(2.0f) - 1.0f) * ssave_rand;
            break;
        case 2:
            ssave_weap[idx].dir[0] = -(Random(0.5f) + 0.5);
            ssave_weap[idx].dir[1] += (Random(2.0f) - 1.0f) * ssave_rand;
            break;
        case 3:
            ssave_weap[idx].dir[1] = -(Random(0.5f) + 0.5);
            ssave_weap[idx].dir[0] += (Random(2.0f) - 1.0f) * ssave_rand;
            break;
        case 4:
            ssave_weap[idx].dir[1] = Random(0.5f) + 0.5;
            ssave_weap[idx].dir[0] += (Random(2.0f) - 1.0f) * ssave_rand;
            break;
        case 5:
            ssave_weap[idx].dir[2] = -(Random(0.5f) + 0.5);
            if (ssave_weap[idx].time > ssave_weap[idx].endtime) {
                ScreenSaverResetWeap(idx);
                return;
            }
            break;
        case 6:
            ssave_weap[idx].dir[2] = Random(0.5f) + 0.5;
            break;
        }
        if (clip) {
            NormalVector(ssave_weap[idx].dir);
            ssave_weap[idx].onscreen = -10;
        }
    } else if (ssave_weap[idx].onscreen < 0) {
        ssave_weap[idx].onscreen = vb_elapsed_ctl;
    } else if (!clip) {
        ssave_weap[idx].onscreen = 1;
    }
    ssave_weap[idx].node->mat[3][0] = tpos[0];
    ssave_weap[idx].node->mat[3][1] = tpos[1];
    ssave_weap[idx].node->mat[3][2] = tpos[2];
    AnimateATree(&ssave_weap[idx].tree, 0, 0);
}

static void ScreenSaverStart(void)
{
    struct mbnode *node;
    int i;

    AudioStopAll();
    AudioStreamStop();
    old_optmenu_active = optmenu_active;
    optmenu_active = 100;
    for (node = MBNodeHead; node; node = node->next) {
        if (node->type != 7 && node->type != 9 && node != MBPsysDeletedNodes)
            MBTreeSetFlags(node, 2, 0);
    }
    saverroot = MBNewNode(0, 0, 0);
    MBNodeOrder(MBNodeHead, saverroot);
    for (i = 0; i < 4; i++) {
        ScreenSaverCreateWeap(i);
        ScreenSaverResetWeap(i);
        ssave_weap[i].delay = RandInt(15) + i * 30 + 1;
    }
}

static void ScreenSaverEnd(void)
{
    struct mbnode *node;
    int i;

    for (i = 0; i < 4; i++) {
        AtreeDelete(&ssave_weap[i].tree);
        ssave_weap[i].node = MBRemoveNode(ssave_weap[i].node, 1);
    }
    MBRemoveNode(saverroot, 1);
    for (node = MBNodeHead; node; node = node->next)
        MBTreeClearFlags(node, 2, 0);
    ClearAllPlayerControls(-2);
    optmenu_active = old_optmenu_active;
    switch (game_mode) {
    case 0x400B:
        AudioSelect(1);
        break;
    case 0x4012:
        ShopMusicStart();
        break;
    }
}

void ScreenSaver(void)
{
    int done = 0;
    int i;

    if ((game_mode & 0x8000) || game_mode == 0x400E || game_mode == 0x4015
        || !LoadGauntWorldDone(0, 0)) {
        saver_timer = 0;
        return;
    }
    saver_timer += vb_elapsed_ctl;
    if (saver_levels[0] != PlayerControl[0].levels)
        saver_timer = 0;
    if (saver_levels[1] != PlayerControl[1].levels)
        saver_timer = 0;
    if (saver_levels[2] != PlayerControl[2].levels)
        saver_timer = 0;
    if (saver_levels[3] != PlayerControl[3].levels)
        saver_timer = 0;
    if (AuxLevels & 0x100000000)
        saver_timer = 36000;
    else if (saver_timer < 36000) {
        saver_levels[0] = PlayerControl[0].levels;
        saver_levels[1] = PlayerControl[1].levels;
        saver_levels[2] = PlayerControl[2].levels;
        saver_levels[3] = PlayerControl[3].levels;
        return;
    }
    {
        ScreenSaverStart();
        do {
            DefunctThreads(-1);
            ClockOncePerFrame();
            if (lbl_00BD12C4)
                DoTexMods(lbl_00BD12C4);
            for (i = 0; i < 4; i++)
                ScreenSaverUpdateWeap(i);
            PlayerControls();
            if (PlayerControl[0].levels != saver_levels[0])
                done = 1;
            if (PlayerControl[1].levels != saver_levels[1])
                done = 1;
            if (PlayerControl[2].levels != saver_levels[2])
                done = 1;
            if (PlayerControl[3].levels != saver_levels[3])
                done = 1;
            MBEndFrame();
        } while (!done);
        ScreenSaverEnd();
        saver_timer = 0;
    }
}

/* code\game\items.c, third part: 0x4C5F0-0x4CF90 (LinkTriggerToCam to
 * AddLocatorInstList). LinkTriggerToCam and AddTransmitter take register
 * arguments and only AddLocatorInstList calls them, so the run is one unit. */
#include <string.h>
#include "shared/item.h"
#include "shared/objgrp.h"
#include "shared/world.h"
#include "shared/gamedefs.h"
#include "game/newcam.h"
#include "game/items.h"

#define printf ((void (*)())AudioEndGame)

/* Communal globals, by address. The .bss past items.c's file statics is
 * reordered against the PDB as a whole, but this stretch keeps one delta:
 * each address plus 0x70360 is the PDB global of the name below (Lookouts,
 * Milestones, Transmitters and NumItems, which symbols.txt names, take the
 * same delta). PlayerStartPos and PlayerStartYaw take players' delta, 0x638E0. */
extern int lbl_00BD4AD4;
extern int lbl_00BD4994;
extern struct TRANSMITTER *lbl_00BD12BC;
extern struct TRANSMITTER *lbl_00BD4904;
extern int lbl_00BD1390;
extern int lbl_00BD13B0;
extern struct TRANSMITTER *lbl_00BD48A0[14];
extern int lbl_00BD4868;
extern float lbl_00BD12E0[14][3];
extern float lbl_00BD4940[14];
extern struct TRANSMITTER *lbl_00BD4AC0[3];
extern struct TRANSMITTER *lbl_00BD4AE0[2];
extern struct TRANSMITTER *lbl_00BD47C0[3][14];
extern int lbl_00BD138C;
extern int lbl_00BD4990;
extern float lbl_00BB4F50[3];
extern float lbl_00BCD844;
extern int lbl_00BD4C00;
#define NumMilestones lbl_00BD4AD4
#define NumTransmitters lbl_00BD4994
#define StartTransmitter lbl_00BD12BC
#define StartAttTransmitter lbl_00BD4904
#define StartTransmitterMaxId lbl_00BD1390
#define NumLookouts lbl_00BD13B0
#define StartTransmitterList lbl_00BD48A0
#define PlayerStartMaxId lbl_00BD4868
#define PlayerInitStartPos lbl_00BD12E0
#define PlayerInitStartYaw lbl_00BD4940
#define RuneCam lbl_00BD4AC0
#define WindowCam lbl_00BD4AE0
#define SumnerCam lbl_00BD47C0
#define cam_arrows_on lbl_00BD138C
#define milestone_arrows_on lbl_00BD4990
#define PlayerStartPos lbl_00BB4F50
#define PlayerStartYaw lbl_00BCD844
#define CurWorld lbl_00BD4C00

/* camera.c: counts the camera transmitters (no PDB name found yet). */
extern int lbl_00BEBFA8;

extern struct LOOKOUT Lookouts[20];
extern struct MILESTONE Milestones[128];
extern struct TRANSMITTER *CrystalCam;
extern int WorldOrder[14];

/* Strings. */
extern char lbl_0011E4B0[];              /* trigger already linked */
extern char lbl_0011E4DC[];              /* too many transmitters */
extern char lbl_0011E4F0[];              /* too many milestones */
extern char lbl_0011E504[];              /* too many lookouts */
extern char lbl_0011E514[];              /* unknown locator type */

/* Trigger items' data union fields. */
#define TRIGGER_ID(ip) (((char *)&(ip)->data)[6])                  /* 0xE2 */
#define TRIGGER_CAM(ip) (((short *)&(ip)->data)[9])                /* 0xEE */

void AudioEndGame(void);
void FatalErrorC(const char *str, unsigned int color);
float FixAngle(float a);
void CreateYPRMatrix(float (*mat)[4], const float *pyr);
void AddBoss(float (*mat)[4]);
void ShowCameras(int show);
int WorldOpen(int world);
struct mbnode *add_arrow(int color, int on, int flip, float *pyr, float *pos, float (*tmat)[4]);
void TriggerCameraActivate(struct worldobj *wobj, float *pos, float *pyr, int delay, int wait, int hold);
float FloorPos(float *pos, float defy, float rad, int nocol);
struct mbnode *MBOX_NewObject(char *name, float (*mat)[4], struct mbnode *parent, unsigned int flags);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);

extern char *arrow_coltab[4];

/* add_arrow (items.2.c) as the original's single file had it in view: cl
 * inlined three of AddLocatorInstList's five calls. */
static __inline struct mbnode *add_arrow_inl(int color, int on, int flip, float *pyr, float *pos, float (*tmat)[4])
{
    float ttmat[4][4];
    float tpyr[3];
    struct mbnode *node = 0;

    if (!tmat)
        tmat = ttmat;
    if (pyr) {
        if (flip) {
            tpyr[0] = pyr[0];
            tpyr[1] = pyr[1] + 3.141592654;
            tpyr[2] = pyr[2];
            tpyr[1] = FixAngle(tpyr[1]);
            tpyr[0] = -tpyr[0];
            tpyr[0] = FixAngle(tpyr[0]);
            CreateYPRMatrix(tmat, tpyr);
            pyr = tpyr;
        }
        CreateYPRMatrix(tmat, pyr);
        tmat[3][0] = pos[0];
        tmat[3][1] = pos[1];
        tmat[3][2] = pos[2];
    }
    if (!color)
        tmat[3][1] = FloorPos(tmat[3], tmat[3][1], 0.2f, 0) + 0.5;
    if (on) {
        node = MBOX_NewObject(arrow_coltab[color], tmat, 0, 0);
        MBTreeSetAlpha(node, 100, 0);
        if (on == 2)
            MBTreeSetFlags(node, on, 0);
    }
    return node;
}

static void LinkTriggerToCam(int tidx, int trigid)
{
    struct item *ip;
    int i;

    if (CurWorld == 13) {
        if (trigid > 200) {
            if (trigid == 201) {
                RuneCam[0] = &Transmitters[tidx];
                return;
            }
            if (trigid == 202) {
                WindowCam[0] = &Transmitters[tidx];
                return;
            }
            if (trigid == 203) {
                RuneCam[1] = &Transmitters[tidx];
                return;
            }
            if (trigid == 204) {
                WindowCam[1] = &Transmitters[tidx];
                return;
            }
            if (trigid == 205) {
                RuneCam[2] = &Transmitters[tidx];
                return;
            }
            if (trigid >= 240 && trigid < 254)
                SumnerCam[0][trigid - 240] = &Transmitters[tidx];
            if (trigid >= 220 && trigid < 234)
                SumnerCam[1][trigid - 220] = &Transmitters[tidx];
            return;
        }
        if (trigid == 198) {
            CrystalCam = &Transmitters[tidx];
            return;
        }
        if (trigid >= 170 && trigid < 184) {
            SumnerCam[2][trigid - 170] = &Transmitters[tidx];
            return;
        }
    }
    ip = Items;
    for (i = 0; i < NumItems; i++, ip++) {
        if (ip->active != -1 && ip->info->type == 5 && TRIGGER_ID(ip) == trigid) {
            if (TRIGGER_CAM(ip) >= 0)
                printf(lbl_0011E4B0, i, TRIGGER_CAM(ip), tidx);
            TRIGGER_CAM(ip) = tidx;
        }
    }
}

void RuneCamActivate(int arg)
{
    int hold[3];
    struct TRANSMITTER *cam;

    cam = RuneCam[arg];
    hold[0] = 300;
    hold[1] = 300;
    hold[2] = 300;
    while (!cam && arg > 0)
        cam = RuneCam[--arg];
    if (cam)
        TriggerCameraActivate(0, cam->pos, cam->pyr, 0, 0, hold[arg]);
}

void WindowCamActivate(int arg)
{
    int hold[2];
    struct TRANSMITTER *cam;

    cam = WindowCam[arg];
    hold[0] = 300;
    hold[1] = 300;
    if (!cam)
        cam = WindowCam[0];
    if (cam)
        TriggerCameraActivate(0, cam->pos, cam->pyr, 0, 0, hold[arg]);
}

void SumnerCamActivate(int idx, int wld)
{
    struct TRANSMITTER *cam;

    cam = SumnerCam[idx][wld];
    while (!cam && idx > 0)
        cam = SumnerCam[--idx][wld];
    if (cam)
        TriggerCameraActivate(0, cam->pos, cam->pyr, -1, 0, 0);
}

void CrystalCamActivate(void)
{
    TriggerCameraActivate(0, CrystalCam->pos, CrystalCam->pyr, 50, 0, 0);
}

static struct TRANSMITTER *AddTransmitter(struct locator *loc, int att)
{
    struct TRANSMITTER *t;

    if (++NumTransmitters > 256)
        FatalErrorC(lbl_0011E4DC, 0x800000);
    t = &Transmitters[NumTransmitters - 1];
    t->pos[0] = loc->pos[0];
    t->pos[1] = loc->pos[1];
    t->pos[2] = loc->pos[2];
    t->pyr[0] = loc->pyr[0];
    t->pyr[1] = loc->pyr[1];
    t->pyr[2] = loc->pyr[2];
    if (att == 1) {
        t->pyr[0] = -t->pyr[0];
        t->active = att;
    } else {
        t->pyr[1] += 3.141592654;
        t->pyr[1] = FixAngle(t->pyr[1]);
        t->active = 1;
    }
    t->attract = att;
    t->delay = loc->delay;
    return t;
}

void SetPlayerStartPos(int id)
{
    if (id > PlayerStartMaxId)
        id = 0;
    if (PlayerInitStartPos[id][1] <= -100000.0)
        id = 0;
    if (!WorldOpen(WorldOrder[id]))
        id = 0;
    PlayerStartYaw = PlayerInitStartYaw[id];
    PlayerStartPos[0] = PlayerInitStartPos[id][0];
    PlayerStartPos[1] = PlayerInitStartPos[id][1];
    PlayerStartPos[2] = PlayerInitStartPos[id][2];
    if (!StartTransmitterList[id])
        id = 0;
    StartTransmitter = StartTransmitterList[id];
}

int ClosestStartPos(float *pos)
{
    float mindist = -1.0f;
    float dx, dy, dz, dist;
    int best = 0;
    int i;

    for (i = 0; i < 14; i++) {
        if (PlayerInitStartPos[i][1] <= -100000.0)
            continue;
        if (WorldOpen(WorldOrder[i])) {
            dx = PlayerInitStartPos[i][0] - pos[0];
            dy = PlayerInitStartPos[i][1] - pos[1];
            dz = PlayerInitStartPos[i][2] - pos[2];
            dist = dx * dx + dy * dy + dz * dz;
            if (mindist < 0.0 || dist < mindist) {
                mindist = dist;
                best = i;
            }
        }
    }
    return best;
}

static __forceinline void AddLocatorInst(struct locator *loc)
{
    float tmat[4][4];
    struct TRANSMITTER *t;
    struct MILESTONE *mp;
    struct LOOKOUT *lp;
    int start;

    start = 0;
    switch (loc->type) {
    case 1:
        start = 1;
    case 2:
        t = AddTransmitter(loc, 0);
        lbl_00BEBFA8++;
        if (start) {
            if (CurWorld != 13)
                loc->next = 0;
            if (loc->next > StartTransmitterMaxId)
                StartTransmitterMaxId = loc->next;
            StartTransmitterList[loc->next] = t;
            t->attract = 3;
        }
        t->node = add_arrow_inl(1, 0, 0, loc->pyr, loc->pos, 0);
        break;
    case 3:
        start = 1;
    case 4:
        t = AddTransmitter(loc, 1);
        if (start)
            StartAttTransmitter = t;
        t->node = add_arrow_inl(1, 0, 1, loc->pyr, loc->pos, 0);
        break;
    case 9:
        t = AddTransmitter(loc, 2);
        LinkTriggerToCam(t - Transmitters, loc->next);
        t->node = add_arrow_inl(1, 0, 0, loc->pyr, loc->pos, 0);
        break;
    case 5:
        if (++NumMilestones > 128)
            FatalErrorC(lbl_0011E4F0, 0x800000);
        mp = &Milestones[NumMilestones - 1];
        mp->objgrp.node = add_arrow(0, 0, 1, loc->pyr, loc->pos, mp->objgrp.worldmat);
        mp->objgrp.attn_pos[0] = mp->objgrp.worldmat[3][0];
        mp->objgrp.attn_pos[1] = mp->objgrp.worldmat[3][1];
        mp->objgrp.attn_pos[2] = mp->objgrp.worldmat[3][2];
        mp->objgrp.coll_pos[0] = mp->objgrp.worldmat[3][0];
        mp->objgrp.coll_pos[1] = mp->objgrp.worldmat[3][1];
        mp->objgrp.coll_pos[2] = mp->objgrp.worldmat[3][2];
        mp->objgrp.flags = 1;
        break;
    case 6:
        if (game_mode == 0x400B)
            break;
        CreateYPRMatrix(tmat, loc->pyr);
        tmat[3][0] = loc->pos[0];
        tmat[3][1] = loc->pos[1];
        tmat[3][2] = loc->pos[2];
        AddBoss(tmat);
        break;
    case 7:
        if (CurWorld != 13)
            loc->next = 0;
        if (loc->next > PlayerStartMaxId)
            PlayerStartMaxId = loc->next;
        PlayerInitStartPos[loc->next][0] = loc->pos[0];
        PlayerInitStartPos[loc->next][1] = loc->pos[1];
        PlayerInitStartPos[loc->next][2] = loc->pos[2];
        PlayerInitStartYaw[loc->next] = loc->pyr[1];
        PlayerStartYaw = loc->pyr[1];
        break;
    case 8:
    case 10:
        if (NumLookouts >= 20) {
            printf(lbl_0011E504, 20);
            break;
        }
        NumLookouts++;
        lp = &Lookouts[NumLookouts - 1];
        lp->objgrp.node = add_arrow(2, 0, 1, loc->pyr, loc->pos, lp->objgrp.worldmat);
        lp->objgrp.attn_pos[0] = lp->objgrp.worldmat[3][0];
        lp->objgrp.attn_pos[1] = lp->objgrp.worldmat[3][1];
        lp->objgrp.attn_pos[2] = lp->objgrp.worldmat[3][2];
        lp->objgrp.coll_pos[0] = lp->objgrp.worldmat[3][0];
        lp->objgrp.coll_pos[1] = lp->objgrp.worldmat[3][1];
        lp->objgrp.coll_pos[2] = lp->objgrp.worldmat[3][2];
        lp->objgrp.flags = 1;
        lp->next = loc->next;
        lp->param = loc->delay;
        break;
    default:
        printf(lbl_0011E514, loc->type);
        break;
    }
}

void AddLocatorInstList(void)
{
    int i;
    int nloc = WorldInfo.nlocators;
    struct locator *locs = WorldInfo.locators;

    NumMilestones = 0;
    NumTransmitters = 0;
    StartTransmitter = 0;
    StartAttTransmitter = 0;
    StartTransmitterMaxId = 0;
    lbl_00BEBFA8 = 0;
    NumLookouts = 0;
    for (i = 0; i < 20; i++) {
        Lookouts[i].next = -1;
        Lookouts[i].param = -1;
    }
    PlayerStartMaxId = 0;
    for (i = 0; i < 14; i++) {
        StartTransmitterList[i] = 0;
        PlayerInitStartPos[i][1] = -100000.0f;
    }
    RuneCam[0] = 0;
    RuneCam[1] = 0;
    RuneCam[2] = 0;
    WindowCam[0] = 0;
    WindowCam[1] = 0;
    cam_arrows_on = 0;
    milestone_arrows_on = 0;

    for (i = 0; i < nloc; i++) {
        AddLocatorInst(&locs[i]);
    }
    ShowCameras(Options.showcam);
    SetPlayerStartPos(0);
}

/* code\game\recorder.c: demo recording and stage save/restore.
 * Covers 0x747D0-0x74C20 (CountNumDemos, SaveAllRecords, LoadAllRecords);
 * SaveStage follows in recorder.1b.c, recorder_2.c holds LoadStage. */
#include "shared/player.h"

/* the camera's globals (newcam.c) keep their lbl_ names; the PDB has
 * them at BossCamMode's delta as posbuf, lenbuf and the rest */
#define Cam lbl_00BEB5E0
#define posbuf lbl_00BEBF40
#define lenbuf lbl_00BEC040
#define posbuf_idx lbl_00BEC00C
#define transmitter1 lbl_00BEC010
#define transmitter2 lbl_00BEBFE0
#define current_transmitter lbl_00BEBFA4
#define yaw_dest lbl_00BEB5BC
#define dest_pitch lbl_00BEBF9C
#define SuperWpos lbl_00BEB5C0
#define SupervisorMode lbl_00BEBFEC
#define HorzOffset lbl_00BEBFCC
#define VertOffset lbl_00BEC028

struct CAMERA;

extern int NumDemos;
extern int CurDemoIdx;
extern char Cam[];
extern float posbuf[7][3];
extern float lenbuf[7];
extern int posbuf_idx;
extern int transmitter1;
extern int transmitter2;
extern int current_transmitter;
extern float yaw_dest;
extern float dest_pitch;
extern float SuperWpos[3];
extern int SupervisorMode;
extern float HorzOffset;
extern float VertOffset;

extern char cam_bak[];
extern float posbak[7][3];
extern float lenbak[7];
extern int posbak_idx;
extern int cam1;
extern int cam2;
extern int camc;
extern float yawbak;
extern float pitchbak;
extern float SuperWposbak[3];
extern int SupervisorModebak;
extern float HorzOffsetbak;
extern float VertOffsetbak;

extern float secret_pos[3];
extern int ExitState;

void CopyCam(struct CAMERA *c1, struct CAMERA *c2);
void get_player_pos(int num, int start_mode);
void UpdatePlayerWorldMat(struct player *pp, int offsets);
void init_game_cam(int skip_initview);
void GetRightPath(void);

void CountNumDemos(void)
{
    NumDemos = 0;
    CurDemoIdx = 0;
}

/* Keeps the camera state for LoadAllRecords. A static in the PDB; global
 * here while its caller SaveStage is asm. */
void SaveAllRecords(void)
{
    int i;

    CopyCam((struct CAMERA *)Cam, (struct CAMERA *)cam_bak);
    for (i = 0; i < 7; i++) {
        posbak[i][0] = posbuf[i][0];
        posbak[i][1] = posbuf[i][1];
        posbak[i][2] = posbuf[i][2];
        lenbak[i] = lenbuf[i];
    }
    posbak_idx = posbuf_idx;
    cam1 = transmitter1;
    cam2 = transmitter2;
    camc = current_transmitter;
    yawbak = yaw_dest;
    pitchbak = dest_pitch;
    SuperWposbak[0] = SuperWpos[0];
    SuperWposbak[1] = SuperWpos[1];
    SuperWposbak[2] = SuperWpos[2];
    SupervisorModebak = SupervisorMode;
    HorzOffsetbak = HorzOffset;
    VertOffsetbak = VertOffset;
}

/* Puts the players back at their start (the first one in play at the
 * secret position) and restores the camera SaveAllRecords kept. */
void LoadAllRecords(void)
{
    int first;
    int i;

    first = 1;
    for (i = 0; i < 4; i++) {
        if (players[i].state == 1) {
            if (first) {
                players[i].objgrp.worldmat[3][0] = secret_pos[0];
                players[i].objgrp.worldmat[3][1] = secret_pos[1];
                players[i].objgrp.worldmat[3][2] = secret_pos[2];
                first = 0;
            } else {
                get_player_pos(i, 2);
            }
        }
        UpdatePlayerWorldMat(&players[i], 1);
    }
    init_game_cam(1);
    ExitState = 0;
    GetRightPath();
    CopyCam((struct CAMERA *)cam_bak, (struct CAMERA *)Cam);
    for (i = 0; i < 7; i++) {
        posbuf[i][0] = posbak[i][0];
        posbuf[i][1] = posbak[i][1];
        posbuf[i][2] = posbak[i][2];
        lenbuf[i] = lenbak[i];
    }
    posbuf_idx = posbak_idx;
    transmitter1 = cam1;
    transmitter2 = cam2;
    current_transmitter = camc;
    yaw_dest = yawbak;
    dest_pitch = pitchbak;
    SuperWpos[0] = SuperWposbak[0];
    SuperWpos[1] = SuperWposbak[1];
    SuperWpos[2] = SuperWposbak[2];
    SupervisorMode = SupervisorModebak;
    HorzOffset = HorzOffsetbak;
    VertOffset = VertOffsetbak;
}

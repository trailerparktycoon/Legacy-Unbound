/* code\game\bosscam.c, fifth part: 0x1FA60-0x1FD8D (_BossCameraUpdate). The file
 * statics stay external (asm bss) while the rest of the file is asm. */
#include "game/newcam.h"
#include "game/camera.h"

extern int lbl_00BD4CF0;                     /* start of stage */
extern int cam_wait;
extern int lbl_0013420C;                     /* boss camera inited */
extern float lbl_00BEBFD0;
extern int lbl_00BEC05C;                     /* current camera */
extern struct newcam *BossCam;
extern void *BossCamData;
extern int game_mode;
extern int BossActive;
extern unsigned __int64 AuxLevels;
/* Camera 0's fields, which the original reaches by their own addresses:
 * through the slots, so other builds, where they aren't separate objects and
 * struct CAMERA is bigger, reach the same fields. */
extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];   /* the camera slots */
#define lbl_00BEB70C ((int *)lbl_00BEB5E0[0].attn)
#define lbl_00BEB644 ((int *)lbl_00BEB5E0[0].wpos)
#define lbl_00BEB684 (lbl_00BEB5E0[0].pyr)
extern float fvector[4];
extern char lbl_00118EB8[];

/* level_data->bosscam (0x6C on the Xbox) from the real struct, so 64-bit
 * builds read the bosscam pointer rather than mapdata. */
#include "shared/gauntworld.h"

void BossCameraStart(void);
void BossCamStartCalc(void);
void BossCamPlayerCalc(void);
void BossCamBossCalc(void);
void YawVec3(float *src, float *dst, float yaw);
void PitchVec3(float *src, float *dst, float pitch);
void DoShake(float *pos, float *attn);
void CamLookInDir(float *dir, float (*uvs)[4]);
void ExtractYPR(float (*mat)[4], float *pyr);
void xyprintfc(int color, int x, int y, const char *fmt, ...);

int BossCameraUpdate(void)
{
    double yawdeg, pitdeg, wrap;

    if (!lbl_00BD4CF0)
        cam_wait = 0;
    lbl_00BEBFD0 = 0;
    if (!lbl_0013420C)
        BossCameraStart();
    if (game_mode == 0x4013 || game_mode == 0x400D || game_mode == 0x4017) {
        if (!lbl_0013420C)
            lbl_0013420C = 1;
    } else {
        if (!BossCamData)
            return 0;
        if (!lbl_0013420C)
            BossCamStartCalc();
        else if (level_data->bosscam) {
            if (!BossActive)
                BossCamPlayerCalc();
            else
                BossCamBossCalc();
        }
    }
    BossCam->yaw = BossCam->yaw > 3.141592654 ? BossCam->yaw - 6.283185308 : BossCam->yaw <= -3.141592654 ? BossCam->yaw + 6.283185308 : BossCam->yaw;
    BossCam->pitch = BossCam->pitch > 3.141592654 ? BossCam->pitch - 6.283185308 : BossCam->pitch <= -3.141592654 ? BossCam->pitch + 6.283185308 : BossCam->pitch;
    YawVec3(fvector, BossCam->lookdir, -BossCam->yaw);
    PitchVec3(BossCam->lookdir, BossCam->lookdir, -BossCam->pitch);
    DoShake(BossCam->pos, BossCam->attn);
    BossCam->pos[0] = BossCam->attn[0] + (-BossCam->dist) * BossCam->lookdir[0];
    BossCam->pos[1] = BossCam->attn[1] + (-BossCam->dist) * BossCam->lookdir[1];
    BossCam->pos[2] = BossCam->attn[2] + (-BossCam->dist) * BossCam->lookdir[2];
    CamLookInDir(BossCam->lookdir, (float (*)[4])BossCam);
    lbl_00BEC05C = 0;
    lbl_00BEB70C[0] = ((int *)BossCam->attn)[0];
    lbl_00BEB70C[1] = ((int *)BossCam->attn)[1];
    lbl_00BEB70C[2] = ((int *)BossCam->attn)[2];
    lbl_00BEB644[0] = ((int *)BossCam->pos)[0];
    lbl_00BEB644[1] = ((int *)BossCam->pos)[1];
    lbl_00BEB644[2] = ((int *)BossCam->pos)[2];
    ExtractYPR((float (*)[4])BossCam, lbl_00BEB684);
    wrap = lbl_00BEB684[1] + 3.141592654;
    lbl_00BEB684[1] = wrap > 3.141592654 ? wrap - 6.283185308 : wrap <= -3.141592654 ? wrap + 6.283185308 : wrap;
    MBCameraUpdate(BossCam->pos, (float (*)[4])BossCam);
    lbl_0013420C = 1;
    if ((AuxLevels & 1) && (AuxLevels & 0x10)) {
        yawdeg = BossCam->yaw * 180.0;
        pitdeg = BossCam->pitch * 180.0;
        xyprintfc(0xffff00, 1, 0x20, lbl_00118EB8,
                  yawdeg / 3.141592654,
                  pitdeg / 3.141592654,
                  BossCam->dist, BossCam->viewdist,
                  BossCam->attn[0], BossCam->attn[1], BossCam->attn[2]);
    }
    return 1;
}

/* code\game\bosscam.c, second part: 0x1DCC0-0x1DE7E (BossCameraStart and
 * BossCamGetCurrent). The file statics stay external (asm bss) while the
 * rest of the file is asm. */
#include <math.h>
#include "game/newcam.h"
#include "shared/gauntworld.h"

/* PDB bosscam_data (the fields these two use). */
struct bosscam_data {
    float pad0;                              /* 0x00 */
    float angle;                             /* 0x04 */
    float cosang;                            /* 0x08 */
    float pad1[2];                           /* 0x0C */
    float dist;                              /* 0x14 */
    float maxdist;                           /* 0x18 */
    float pad2[2];                           /* 0x1C */
    float pos0[3];                           /* 0x24 */
    float pos1[3];                           /* 0x30 */
};

struct bosscam_win {
    char pad[0x94];
    float pos[3];                            /* 0x94 */
};

extern struct newcam *BossCam;
extern struct bosscam_data *BossCamData;
extern struct bosscam_win *lbl_00B891C4;
extern int lbl_0011ED30;
extern float lbl_00118D8C;

void GetYawPitch(float *dvec, float *yawp, float *pitp);

void BossCameraStart(void)
{
    BossCamData = level_data->bosscam;
    if (BossCamData) {
        BossCamData->cosang = (float)cos(BossCamData->angle);
        if (BossCamData->maxdist == 0)
            BossCamData->maxdist = BossCamData->dist;
        if (BossCamData->pos1[1] >= 999998.0) {
            BossCamData->pos1[0] = BossCamData->pos0[0];
            BossCamData->pos1[1] = BossCamData->pos0[1];
            BossCamData->pos1[2] = BossCamData->pos0[2];
        }
        BossCam->cur_max_dist = BossCamData->maxdist * 1.5;
        if (lbl_0011ED30)
            BossCam->cur_max_dist *= lbl_00118D8C;
    }
    BossCam->yaw_vel = 0;
    BossCam->dist_vel = 0;
    BossCam->pitch_vel = 0;
    BossCam->attn_vel_dir[0] = 0;
    BossCam->attn_vel_dir[1] = 0;
    BossCam->attn_vel_dir[2] = 0;
    BossCam->attn_vel_dir_vel[0] = 0;
    BossCam->attn_vel_dir_vel[1] = 0;
    BossCam->attn_vel_dir_vel[2] = 0;
    BossCam->attn_dist = 0;
    BossCam->attn_dist_vel = 0;
    BossCam->viewdist = 0;
}

void BossCamGetCurrent(void)
{
    float dv[3];

    dv[0] = BossCam->attn[0] - lbl_00B891C4->pos[0];
    dv[1] = BossCam->attn[1] - lbl_00B891C4->pos[1];
    dv[2] = BossCam->attn[2] - lbl_00B891C4->pos[2];
    BossCam->dist = (float)sqrt(dv[2] * dv[2] + dv[1] * dv[1] + dv[0] * dv[0]);
    GetYawPitch(dv, &BossCam->yaw, &BossCam->pitch);
}

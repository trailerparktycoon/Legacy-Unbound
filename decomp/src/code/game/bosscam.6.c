/* code\game\bosscam.c, sixth part: 0x1E420-0x1E54D (BossCamStartCalc). The
 * file statics stay external (asm bss) while the rest of the file is asm.
 * BossCamLimitAttn and BossCamLimit (0x1DE80-0x1E41F) are parked: they call
 * the register-argument static LimitCamVal2, which is still asm. */
#include <math.h>
#include "game/newcam.h"

extern struct newcam *BossCam;
extern struct crit_inst *BossCritInst;
extern struct TRANSMITTER *lbl_00BD12BC;
extern int lbl_00BD4CF0;                     /* start of stage */
extern char lbl_00118E70[];

void FatalErrorC(const char *str, unsigned int color);
float GetPlayerAvgPos(float *avgpos, float *minp, float *maxp, int mode);
void GetYawPitch(float *dvec, float *yawp, float *pitp);

void BossCamStartCalc(void)
{
    float avgpos[3];
    float dv[3];
    float yaw, pitch, dist;
    struct TRANSMITTER *tp;

    if (!BossCritInst)
        FatalErrorC(lbl_00118E70, 0x800000);
    tp = lbl_00BD12BC;
    lbl_00BD4CF0 = 1;
    GetPlayerAvgPos(avgpos, 0, 0, 1);
    dv[0] = avgpos[0] - tp->pos[0];
    dv[1] = avgpos[1] - tp->pos[1];
    dv[2] = avgpos[2] - tp->pos[2];
    dist = (float)sqrt(dv[2] * dv[2] + dv[1] * dv[1] + dv[0] * dv[0]);
    GetYawPitch(dv, &yaw, &pitch);
    BossCam->attn[0] = avgpos[0];
    BossCam->attn[1] = avgpos[1];
    BossCam->attn[2] = avgpos[2];
    BossCam->attn_ref[0] = avgpos[0];
    BossCam->attn_ref[1] = avgpos[1];
    BossCam->attn_ref[2] = avgpos[2];
    BossCam->yaw = yaw;
    BossCam->pitch = pitch;
    BossCam->dist = dist;
}

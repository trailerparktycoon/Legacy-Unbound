/* code\game\bosscam.c, first part: 0x1D690-0x1D6C6 (BossCameraInit).
 * The file statics stay external (asm bss) while the rest of the file is
 * asm. */
#include "game/newcam.h"

/* the boss camera instance (a struct newcam) and its pointer. */
extern struct newcam BossCamera;
extern struct newcam *BossCam;
extern int lbl_0013420C;
extern float lbl_00BEBFAC;
extern float lbl_00BEBFD0;

void BossCameraInit(void)
{
    lbl_0013420C = 0;
    BossCam = &BossCamera;
    CamReset(&BossCamera);
    lbl_00BEBFAC = 1.0f;
    lbl_00BEBFD0 = 1.0f;
}

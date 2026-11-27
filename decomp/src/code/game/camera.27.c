/* code\game\camera.c: calc_cam_pyr (0x23DD0-0x23E01), a register-argument
 * static (the camera number in eax, the position in ebx) that statics.txt
 * exports for the asm callers FirstPersonCamera, StandardCamera and
 * move_camera. A stand-in caller at the end calls it so that cl gives it that
 * convention; objfix drops it. In the original the callers are too big for cl
 * to inline it; here auto_inline(off) does that job. */
#include "game/camera.h"

extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];  /* Cam */

float get_pitch(float *a, float *b);
float get_yaw(float *a, float *b);

#pragma auto_inline(off)
static void calc_cam_pyr(int num, float *pos)
{
    struct CAMERA *cam = &lbl_00BEB5E0[num];

    cam->pyr[0] = get_pitch(cam->wpos, pos);
    cam->pyr[1] = get_yaw(cam->wpos, pos);
}
#pragma auto_inline(on)

/* stand-in for the asm callers, under the name of the asm do_camera, so that
 * objfix drops it (as in camera.6.c). */
#ifdef _MSC_VER
int do_camera(int num)
{
    calc_cam_pyr(num, lbl_00BEB5E0[num].attn);
    calc_cam_pyr(num + 1, lbl_00BEB5E0[num].attn);
    return 0;
}
#else
void do_camera(void);
#endif

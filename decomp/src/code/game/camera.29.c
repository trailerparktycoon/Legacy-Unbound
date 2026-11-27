/* code\game\camera.c, part 29: get_rotation_for_multiplayer (0x24CB0-0x24EDC),
 * a register-argument static (flag in eax, camera number in ecx). A stand-in
 * caller under the name of the asm do_camera (as in camera.28b.c; objfix drops
 * it) gives cl the convention; statics.txt exports it for the asm callers.
 * The matching camera-29 result. get_cam_wpos (0x247E0) is in camera.46.c. */

#include <math.h>
#include "shared/gdl_static.h"
#include "shared/world.h"
#include "game/camera.h"

float FixAngle(float a);

extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];  /* Cam */
extern int lbl_00BEBFA8;                 /* multiplayer-style camera flag */
extern int lbl_00BEBFB0;                 /* yaw_mode */
extern float lbl_00BEB5BC;               /* yaw_dest */
extern float lbl_00BEBF9C;               /* dest_pitch */
extern int cam_wait;
extern float yaw_off[4];
extern unsigned int vb_elapsed;
extern float lbl_00134294;               /* default_pitch */
#define lbl_00BAC244 (WorldInfo.wobjs) /* WorldInfo/Options field (64-bit builds share it) */
#define lbl_00BAC270 (WorldInfo.worldsize[0]) /* WorldInfo/Options field (64-bit builds share it) */
#define lbl_00BAC278 (WorldInfo.worldsize[2]) /* WorldInfo/Options field (64-bit builds share it) */
#define lbl_00BAC27C (WorldInfo.worldcenter[0]) /* WorldInfo/Options field (64-bit builds share it) */
#define lbl_00BAC284 (WorldInfo.worldcenter[2]) /* WorldInfo/Options field (64-bit builds share it) */

#define Cam lbl_00BEB5E0

#define PI 3.141592654

#ifdef _MSC_VER
#pragma auto_inline(off)
#endif
GDL_STATIC void get_rotation_for_multiplayer(int flag, int num)
{
    struct CAMERA *c = &Cam[num];
    float v1, v2, v3;
    float a, b, base, step, diff, dest;

    c->pyr[2] = 0;
    if (flag) {
        c->pyr_delta[0] = 0;
        c->pyr_delta[1] = 0;
        c->pyr_delta[2] = 0;
    }
    if (!lbl_00BAC244) {
        c->pyr[0] = 0.7f;
        c->pyr[1] = 0;
        c->pyr[2] = 0;
    } else {
        if (lbl_00BEBFA8) {
            step = vb_elapsed * 0.0020943951026666666;
            dest = lbl_00BEBF9C;
            diff = fabs(dest - lbl_00134294) * 0.02;
            if (diff < step)
                diff = step;
            if (dest > lbl_00134294) {
                lbl_00134294 += diff;
                if (dest <= lbl_00134294)
                    lbl_00134294 = dest;
            } else {
                lbl_00134294 -= diff;
                if (dest >= lbl_00134294)
                    lbl_00134294 = dest;
            }
        }
        c->pyr[0] = lbl_00134294;
        if (!lbl_00BEBFA8) {
            b = lbl_00BAC270;
            v1 = lbl_00BAC27C;
            v3 = lbl_00BAC278;
            v2 = lbl_00BAC284;
            switch (lbl_00BEBFB0) {
            case 1:
                a = v2 - c->attn[2];
                b = v3;
                break;
            case 2:
                a = v1 - c->attn[0];
                break;
            case 3:
                a = c->attn[2] - v2;
                b = v3;
                break;
            default:
                a = c->attn[0] - v1;
                break;
            }
            if (cam_wait)
                base = lbl_00BEB5BC;
            else
                base = yaw_off[lbl_00BEBFB0];
            c->pyr[1] = FixAngle(base + a / (b * 10.0));
        }
    }
    if (!lbl_00BEBFA8) {
        if (c->pyr_delta[0] + c->pyr[0] >= 1.5673056684955555)
            c->pyr[0] = 1.5673056684955555 - c->pyr_delta[0];
        c->pyr[0] = c->pyr_delta[0] + c->pyr[0];
        c->pyr[1] = c->pyr_delta[1] + c->pyr[1];
        c->pyr[2] = c->pyr_delta[2] + c->pyr[2];
    }
}
#ifdef _MSC_VER
#pragma auto_inline(on)
#endif

/* stand-in for the asm callers, under the name of the asm do_camera, so that
 * objfix drops it (as in camera.28b.c). */
#ifdef _MSC_VER
int do_camera(int num)
{
    get_rotation_for_multiplayer(num, num);
    return 0;
}
#else
void do_camera(void);
#endif

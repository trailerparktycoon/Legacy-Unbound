/* code\game\camera.c, part 7: att_rotate_camera (0x25F90-0x26214), which
 * turns the attract camera. It is a register-argument static (the camera
 * number in eax); statics.txt exports it for MoveCam_flyby_mode
 * (camera.7b.c), and a stand-in caller at the end, under the name of the asm
 * do_camera, gives cl the convention (objfix drops it). The snap to yaw_dest
 * is the last else of the rot_dir chain, which gives the original's block
 * order.
 *
 * att_receive_yaw lies outside the unit. On the Xbox the copy here only
 * gives cl its convention and objfix drops it (symbols_manual.txt names it
 * `_att_receive_yaw`); it is a placeholder, so other compilers call the real
 * one (camera.30.c) instead. */

#include "shared/gdl_int.h"
#include "shared/gdl_static.h"
#include "game/camera.h"

#define PI 3.141592654
#define PI2 6.283185308

extern unsigned int vb_elapsed;

extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];  /* Cam */

#define Cam lbl_00BEB5E0

#define WRAP(a) ((a) > PI ? (a) - PI2 : (a) <= -PI ? (a) + PI2 : (a))

extern float lbl_001342B4;                  /* att_unit_dy */
extern float lbl_001342CC[3];                /* yaw_stats */
extern float lbl_00BEB5BC;                   /* yaw_dest */
extern int lbl_00134284;                     /* rot_dir */

#define att_unit_dy lbl_001342B4
#define yaw_stats lbl_001342CC
#define yaw_dest lbl_00BEB5BC
#define rot_dir lbl_00134284

#pragma auto_inline(off)
#ifdef _MSC_VER
/* placeholders for the conventions only (outside the unit, dropped) */
float FixAngle(float a);

static void att_receive_yaw(int num)
{
    Cam[num].pyr[1] = FixAngle(Cam[num].pyr[0]);
}
#else
void att_receive_yaw(int num);
#endif

/* Turns the attract camera toward yaw_dest at att_unit_dy a tick. */
GDL_STATIC void att_rotate_camera(int num)
{
    struct CAMERA *cam = &Cam[num];
    float old_yaw, step, y;

    yaw_stats[2] = yaw_stats[1];
    yaw_stats[1] = yaw_stats[0];
    yaw_stats[0] = old_yaw = cam->pyr[1];
    att_receive_yaw(num);
    step = vb_elapsed * att_unit_dy;

    if (rot_dir > 0 && cam->pyr[1] != yaw_dest) {
        y = cam->pyr[1] + step;
        cam->pyr[1] = y;
        y = WRAP(y);
        cam->pyr[1] = y;
        if (old_yaw > y) {
            if (yaw_dest > old_yaw || yaw_dest <= y) {
                cam->pyr[1] = yaw_dest;
                rot_dir = 0;
            }
        } else if (y - yaw_dest < PI && y >= yaw_dest) {
            cam->pyr[1] = yaw_dest;
            rot_dir = 0;
        }
    } else if (rot_dir < 0 && cam->pyr[1] != yaw_dest) {
        y = cam->pyr[1] - step;
        cam->pyr[1] = y;
        y = WRAP(y);
        cam->pyr[1] = y;
        if (old_yaw < y) {
            if (yaw_dest < old_yaw || yaw_dest >= y) {
                cam->pyr[1] = yaw_dest;
                rot_dir = 0;
            }
        } else if (yaw_dest - y < PI && y <= yaw_dest) {
            cam->pyr[1] = yaw_dest;
            rot_dir = 0;
        }
    } else {
        cam->pyr[1] = yaw_dest;
        rot_dir = 0;
    }

    if ((cam->pyr[1] > 0 && yaw_stats[1] > 0 && yaw_stats[0] < 0) ||
        (cam->pyr[1] < 0 && yaw_stats[1] < 0 && yaw_stats[0] > 0)) {
        cam->pyr[1] = yaw_dest;
        rot_dir = 0;
    }
}
#pragma auto_inline(on)

/* stand-in for the asm caller, under the name of the asm do_camera, so that
 * objfix drops it. */
#ifdef _MSC_VER
int do_camera(int num)
{
    att_rotate_camera(num);
    return 0;
}
#endif

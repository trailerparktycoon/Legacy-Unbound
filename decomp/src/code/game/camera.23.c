/* code\game\camera.c, twenty-third part: turn_wsel_cam and MoveCam_worldsel
 * (0x26C40-0x26D6B), register-argument statics (the camera slot in eax) that
 * statics.txt exports for the asm callers. A stand-in caller at the end gives
 * cl the convention; objfix drops it. receive_yaw and rotate_camera are in
 * camera.23b.c. */

#include <math.h>
#include "shared/gdl_static.h"
#include "shared/gdl_int.h"
#include "shared/gamedefs.h"
#include "game/camera.h"
#include "game/newcam.h"

#define PI 3.141592654

extern unsigned int vb_elapsed;
extern int game_mode;
extern int cam_wait;
extern float yaw_off[4];
extern float lock_this_time;
extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];  /* Cam */
extern int lbl_00BD4994;                     /* NumTransmitters */
extern int lbl_00BD4CF0;
#define lbl_00BD4D2C (Options.players) /* Options field (64-bit builds share it) */
extern int lbl_00BEBFA4;                     /* current_transmitter */
extern int lbl_00BEBFA8;
extern int lbl_00BEBFB0;                     /* yaw_mode */
extern float lbl_00BEBFB4;                   /* the blend between the two transmitters */
extern float lbl_00BEBF9C;                   /* dest_pitch */
extern float lbl_00BEB5BC;                   /* yaw_dest */
extern int lbl_00BEB5CC;                     /* TargetOffScreen */
extern int lbl_00BEB5D0;
extern int lbl_00BEBFD4;
extern int lbl_00BEBFE0;                     /* the next nearest */
extern int lbl_00BEC010;                     /* the nearest transmitter */
extern int lbl_00BEBFEC;                     /* SupervisorMode */
extern float lbl_00BEBFF0;
extern int lbl_00BEC060;                     /* num_targets */
extern int lbl_00134284;                     /* rot_dir */
extern float lbl_00134294;                   /* default_pitch */
extern int lbl_001342B0;                     /* prev_transmitter */
extern float lbl_001342CC[3];                /* yaw_stats */
extern int lbl_001342EC;                     /* pitch_dir */
extern int lbl_00134358;                     /* lock_transmitter */

float FixAngle(float a);
float PointLineColl(float *pt, float *linea, float *lineb, float *colpt);
void calc_wsel_pos(void);

#define Cam lbl_00BEB5E0
#define NumTransmitters lbl_00BD4994
#define current_transmitter lbl_00BEBFA4
#define yaw_dest lbl_00BEB5BC
#define dest_pitch lbl_00BEBF9C
#define rot_dir lbl_00134284
#define default_pitch lbl_00134294
#define prev_transmitter lbl_001342B0
#define lock_transmitter lbl_00134358
#define yaw_stats lbl_001342CC

GDL_STATIC float turn_wsel_cam(struct CAMERA *c, float dest)
{
    float d, step, res, cur;
    int done = 0, sign;

    cur = c->pyr[1];
    d = dest - cur;
    if (d > PI)
        d -= 2 * PI;
    else if (d <= -PI)
        d += 2 * PI;

    step = vb_elapsed * (PI / 90.0);
    if (d >= 0.0) {
        if (d <= step)
            done = 1;
        sign = 1;
    } else {
        if (d >= -step)
            done = 1;
        sign = -1;
    }
    if (done)
        res = dest;
    else if (sign > 0)
        res = cur + step;
    else
        res = cur - step;
    if (res > PI)
        res -= 2 * PI;
    else if (res <= -PI)
        res += 2 * PI;
    return res;
}

#ifdef _MSC_VER
GDL_STATIC __declspec(noinline) void MoveCam_worldsel(int idx)
#else
void MoveCam_worldsel(int idx)
#endif
{
    struct CAMERA *c = &Cam[idx];

    if (idx == 0 && (game_mode == 0x400D || game_mode == 0x4013 ||
                     game_mode == 0x4017)) {
        c->pyr[1] = turn_wsel_cam(c, c->num1);
        calc_wsel_pos();
    }
}

/* stand-in for the asm caller, under the name of the asm do_camera, so that
 * objfix drops it. */
#ifdef _MSC_VER
int do_camera(int num)
{
    MoveCam_worldsel(num);
    return 0;
}
#endif

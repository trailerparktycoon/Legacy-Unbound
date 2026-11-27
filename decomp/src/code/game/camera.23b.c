/* code\game\camera.c, part 23b: receive_yaw and rotate_camera
 * (0x26D70-0x2767C), register-argument statics (the camera number in eax,
 * receive_yaw's blend on the stack) that statics.txt exports for the asm
 * callers; a non-matching unit (nonmatching.txt), built with /Os
 * (cflags.txt) to fit its range. The matching camera-23 drafts, moved here
 * from camera.23.c. A stand-in caller under the name of the asm ShakeCamera
 * gives cl rotate_camera's convention; objfix drops it. */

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


/* Neither matches. Built with the default flags, receive_yaw is 1216
 * against 1202 bytes: the locals take the PDB's names and slots (dist and the
 * swap temp f share one, the zero stores come in the asm's order), but cl puts
 * the transmitter count in ebp and spills it after the loop, where the
 * original keeps it in edi (n2 in ebp), so the frame is 4 bytes bigger and the
 * count == 0 return gets its own epilogue. Declaration order doesn't move it.
 * The tail matches once the FixAngle test is computed before the
 * reload_supertrans stores. rotate_camera is 1120 against 1100 bytes (with a
 * 1.0f / 3.0f literal in place of the union below, which also gives the
 * yaw_stats stores in the asm's order): only the decrement arm's snap
 * (yaw = yaw_dest; rot_dir = 0) differs. cl emits it twice, one copy with the
 * fstp scheduled after the load, where the original shares one copy and jumps
 * to it (goto and || spellings give the same code). Both look like register
 * and scheduling choices of the compiler version. */
GDL_STATIC int receive_yaw(int num, float t)
{
    struct CAMERA *cam = &Cam[num];
    struct TRANSMITTER *t1, *t2;
    int reload_supertrans = 0;
    float mindist1 = 100000.0f, mindist2 = 100000.0f;
    float yd1 = 0.0f, yd2 = 0.0f, pd1 = 0.0f, pd2 = 0.0f;
    float ptemp[3];
    float dx, dy, dz, len, ratio;
    int count = 0;
    int i;
    int n1 = lbl_00BEC010;
    int n2 = lbl_00BEBFE0;

    if (current_transmitter < 0) {
        t = 0.5f;
    } else if (num == 0 && lbl_00BEBFEC != 0 && cam->c_mode == 3 &&
               lbl_00BEBFF0 >= 0.625 && lbl_00BEBFD4 != n1 &&
               lbl_00BEBFD4 != n2 && lbl_00BEB5D0 != n1 && lbl_00BEB5D0 != n2) {
        reload_supertrans = 1;
        t = 0.5f;
    }

    if (NumTransmitters > 0) {
        for (i = 0; i < NumTransmitters; i++) {
            float dist;

            if (Transmitters[i].attract || !Transmitters[i].active)
                continue;
            dx = cam->attn_dest_no_offset[0] - Transmitters[i].pos[0];
            dy = cam->attn_dest_no_offset[1] - Transmitters[i].pos[1];
            dz = cam->attn_dest_no_offset[2] - Transmitters[i].pos[2];
            dist = sqrt(dx * dx + dy * dy + dz * dz) + fabs(dy);
            if (current_transmitter < 0) {
                if (dist < mindist1) {
                    mindist2 = mindist1;
                    yd2 = yd1;
                    pd2 = pd1;
                    mindist1 = dist;
                    yd1 = Transmitters[i].pyr[1];
                    pd1 = Transmitters[i].pyr[0];
                    n2 = n1;
                    n1 = i;
                    count++;
                } else if (dist < mindist2) {
                    mindist2 = dist;
                    yd2 = Transmitters[i].pyr[1];
                    pd2 = Transmitters[i].pyr[0];
                    n2 = i;
                    count++;
                }
            } else if (i == current_transmitter) {
                mindist2 = dist;
                yd2 = Transmitters[i].pyr[1];
                pd2 = Transmitters[i].pyr[0];
                n2 = i;
                count++;
            } else if (dist < mindist1) {
                mindist1 = dist;
                yd1 = Transmitters[i].pyr[1];
                pd1 = Transmitters[i].pyr[0];
                n1 = i;
                count++;
            }
        }
        lbl_00BEC010 = n1;
        lbl_00BEBFE0 = n2;
    }

    if (current_transmitter >= 0 && mindist1 > mindist2) {
        float f;
        int tn;

        f = mindist1; mindist1 = mindist2; mindist2 = f;
        f = yd1; yd1 = yd2; yd2 = f;
        f = pd1; pd1 = pd2; pd2 = f;
        tn = n1; n1 = n2; n2 = tn;
        lbl_00BEC010 = n1;
        lbl_00BEBFE0 = n2;
    }

    if (count == 1) {
        mindist2 = mindist1;
        yd2 = yd1;
        pd2 = pd1;
        n2 = n1;
        lbl_00BEBFE0 = n2;
    } else if (count == 0) {
        goto out;
    }

    t1 = &Transmitters[n1];
    t2 = &Transmitters[n2];
    if (mindist1 + mindist2 == 0.0 || count == 1)
        return 0;

    PointLineColl(cam->attn, t1->pos, t2->pos, ptemp);
    lock_transmitter -= vb_elapsed;
    dx = t1->pos[0] - t2->pos[0];
    dy = t1->pos[1] - t2->pos[1];
    dz = t1->pos[2] - t2->pos[2];
    len = sqrt(dx * dx + dy * dy + dz * dz);
    dx = t1->pos[0] - ptemp[0];
    dy = t1->pos[1] - ptemp[1];
    dz = t1->pos[2] - ptemp[2];
    ratio = sqrt(dx * dx + dy * dy + dz * dz) / len;
    lbl_00BEBFB4 = ratio;
    if (lock_transmitter < 0)
        lock_transmitter = 0;

    if (ratio <= t) {
        if (!(current_transmitter == lbl_00BEBFE0 &&
              prev_transmitter == lbl_00BEC010 && lock_transmitter > 0)) {
            lock_transmitter = 0x78;
            yaw_dest = yd1;
            dest_pitch = pd1;
            current_transmitter = lbl_00BEC010;
        }
    } else if (ratio > 1.0 - t) {
        if (!(lbl_00BEC010 == current_transmitter &&
              prev_transmitter == lbl_00BEBFE0 && lock_transmitter > 0)) {
            lock_transmitter = 0x78;
            yaw_dest = yd2;
            dest_pitch = pd2;
            current_transmitter = lbl_00BEBFE0;
        }
    }

    if (lbl_00BEC060 > 1 || lbl_00BD4D2C >= 2) {
        if (dest_pitch < lock_this_time)
            dest_pitch = lock_this_time;
    }
    lbl_001342EC = dest_pitch > default_pitch ? 1 : -1;
    {
        float yd = yaw_dest - cam->pyr[1];

        if (yd < -PI)
            rot_dir = 1;
        else if (yd < 0.0)
            rot_dir = -1;
        else if (yd < PI)
            rot_dir = 1;
        else
            rot_dir = -1;
    }
    {
        float a = fabs(PI - fabs(FixAngle(dest_pitch - default_pitch)));

        if (reload_supertrans) {
            lbl_00BEBFD4 = lbl_00BEC010;
            lbl_00BEB5D0 = lbl_00BEBFE0;
        }
        if (a < PI / 180.0)
            return -1;
    }
out:
    return 0;
}

GDL_STATIC void rotate_camera(int num)
{
    struct CAMERA *cam;
    float old_yaw, step, v, y;
    union { int i; float f; } third;    /* 1/3, built in a register: under
                                         * /Os cl would load a constant that
                                         * the asm has no copy of */

    if (lbl_00BEBFA8 == 0) {
        float old = yaw_dest;

        if (cam_wait == 0 || lbl_00BD4CF0 != 0)
            return;
        if (rot_dir > 0) {
            yaw_dest += vb_elapsed * (PI / 60.0);
            if (old < yaw_off[lbl_00BEBFB0] && yaw_dest >= yaw_off[lbl_00BEBFB0]) {
                yaw_dest = yaw_off[lbl_00BEBFB0];
                cam_wait = 0;
            }
        } else {
            yaw_dest -= vb_elapsed * (PI / 60.0);
            switch (lbl_00BEBFB0) {
            case 2:
                if (old > -PI && yaw_dest <= -PI) {
                    yaw_dest = yaw_off[2];
                    cam_wait = 0;
                }
                break;
            default:
                if (old > yaw_off[lbl_00BEBFB0] &&
                    yaw_dest <= yaw_off[lbl_00BEBFB0]) {
                    yaw_dest = yaw_off[lbl_00BEBFB0];
                    cam_wait = 0;
                }
                break;
            }
        }
        yaw_dest = FixAngle(yaw_dest);
        return;
    }

    cam = &Cam[num];
    old_yaw = cam->pyr[1];
    if (lbl_00BD4CF0 != 0 || lbl_00BEB5CC != 0)
        return;
    yaw_stats[2] = yaw_stats[1];
    yaw_stats[1] = yaw_stats[0];
    yaw_stats[0] = old_yaw;
    third.i = 0x3EAAAAAB;
    receive_yaw(num, third.f);
    v = fabs(yaw_dest - cam->pyr[1]);
    if (v > PI)
        v = 2 * PI - v;
    v *= 0.0125;
    if (v < PI / 720.0)
        v = PI / 720.0;
    step = vb_elapsed * v;

    if (rot_dir > 0 && cam->pyr[1] != yaw_dest) {
        y = cam->pyr[1] + step;
        cam->pyr[1] = y;
        if (y > PI)
            y -= 2 * PI;
        else if (y <= -PI)
            y += 2 * PI;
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
    } else if (rot_dir >= 0 || cam->pyr[1] == yaw_dest) {
        cam->pyr[1] = yaw_dest;
        rot_dir = 0;
    } else {
        y = cam->pyr[1] - step;
        cam->pyr[1] = y;
        if (y > PI)
            y -= 2 * PI;
        else if (y <= -PI)
            y += 2 * PI;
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
    }

    if ((cam->pyr[1] > 0 && yaw_stats[1] > 0 && yaw_stats[0] < 0) ||
        (cam->pyr[1] < 0 && yaw_stats[1] < 0 && yaw_stats[0] > 0)) {
        cam->pyr[1] = yaw_dest;
        rot_dir = 0;
    }
}

/* stand-in for the asm caller, under the name of the asm ShakeCamera, so
 * that objfix drops it. */
#ifdef _MSC_VER
int ShakeCamera(int num)
{
    rotate_camera(num);
    return 0;
}
#endif

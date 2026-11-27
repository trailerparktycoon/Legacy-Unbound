/* code\game\camera.c, part 14: StandardCamera (0x298A0-0x2A1DC), the usual
 * in-game camera, a register-argument static (the camera number in eax)
 * that statics.txt exports for the asm move_camera; a non-matching unit
 * (nonmatching.txt), written from the asm for the 64-bit builds.
 *
 * It calls the register-argument statics fix_radius (camera.26.c),
 * set_camera_mode and ProcCamera (camera.26.c), rotate_camera
 * (camera.23b.c), get_rotation_for_multiplayer (camera.29.c), adjust_radius
 * (camera.28b.c), cam_orient_to (camera.11.c) and avoid_vibration
 * (camera.22.c), all outside the unit. On the Xbox the copies here give cl
 * their conventions and objfix drops them (symbols_manual.txt names them
 * `_name`); rotate_camera's, adjust_radius's, cam_orient_to's and
 * set_camera_mode's are placeholders or copies that only shape the
 * conventions, and get_rotation_for_multiplayer, avoid_vibration (with
 * adjust_position) and ProcCamera are real copies; other compilers call the
 * real ones; adjust_radius's placeholder writes the camera so that cl
 * reloads cam->delta after the call, as the asm does. fix_radius is a real copy, which other compilers keep as this
 * unit's static. get_cam_wpos and calc_cam_speed
 * take their arguments on the stack, so plain prototypes do. A stand-in
 * caller under the name of the asm move_camera gives cl StandardCamera's
 * convention; objfix drops it.
 *
 * StandardCamera is 2336 against 2364 bytes, with the same logic and calls
 * in the same order. cl keeps the constant 1 in edi from the reset block
 * through the cam_wait checks, where the original pushes edi late and loads
 * 1 into eax or ecx where it's needed. The default and case 0 arms
 * cross-jump at the vel/avel zeroing rather than at the fix_radius call,
 * and the edge-of-screen player loop compares the pointer where the
 * original counts ebx down from 4. The rest is eax/ecx/edx choice. A
 * countdown loop over a player pointer spills the count, and the operand
 * order of the attn += delta adds makes no difference. */

#include <math.h>
#include "shared/gdl_static.h"
#include "shared/objgrp.h"
#include "shared/player.h"
#include "shared/playercontrol.h"
#include "shared/world.h"
#include "game/camera.h"

float SlowNormalVector(float *v);
void CopyCam(struct CAMERA *c1, struct CAMERA *c2);
void get_attn_pos(int num, float *pos);
void get_screen_pos(int num, float *x, float *y, float *point);
void del_msgs_at_start(void);
void calc_cam_speed(float a, float b);
void get_cam_wpos(int num);
float FixAngle(float a);
void CreateYPRMatrix(float (*mat)[4], const float *pyr);
void WorldVector(float *bodvec, float *uvec, float (*uvs)[4]);

extern unsigned int vb_elapsed;
extern int help;
extern int paused;
extern float yaw_off[4];
#define lbl_00BAC244 (WorldInfo.wobjs) /* WorldInfo/Options field (64-bit builds share it) */
#define lbl_00BAC270 (WorldInfo.worldsize[0]) /* WorldInfo/Options field (64-bit builds share it) */
#define lbl_00BAC278 (WorldInfo.worldsize[2]) /* WorldInfo/Options field (64-bit builds share it) */
#define lbl_00BAC27C (WorldInfo.worldcenter[0]) /* WorldInfo/Options field (64-bit builds share it) */
#define lbl_00BAC284 (WorldInfo.worldcenter[2]) /* WorldInfo/Options field (64-bit builds share it) */
extern float lbl_00BEB5C0[3];                /* SuperWpos */
extern float lbl_00BEBF40[7][3];             /* posbuf (camera.22.c) */
extern int lbl_00BEBFB0;                     /* yaw_mode */
extern float lbl_00134294;                   /* default_pitch */
extern int cam_wait;
extern int menu_on;
extern int PreCamOK;
extern int OnRotator;
extern int transmitter1;                     /* named so by pdbmap; BLIM */
extern int ULIM;
extern float lbl_00BB4F50[3];                /* PlayerStartPos */
extern int lbl_00BD4C18;                     /* EnemyShrink */
extern int lbl_00BD4CF0;                     /* can_join_flag */
extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];  /* Cam */
extern int lbl_00BEB5B0;                     /* last_posbuf_reset */
extern int lbl_00BEB5B8;                     /* RLIM */
extern float lbl_00BEB5BC;                   /* yaw_dest */
extern float lbl_00BEBF94;                   /* max_radius */
extern int lbl_00BEBF98;                     /* LockCamReq */
extern float lbl_00BEBF9C;                   /* dest_pitch */
extern int lbl_00BEBFA4;                     /* current_transmitter */
extern int lbl_00BEBFA8;                     /* found_transmitter */
extern int lbl_00BEBFD8;                     /* LLIM */
extern int lbl_00BEBFEC;                     /* SupervisorMode */
extern float lbl_00BEBFF0;                   /* ScreenUsageRatio */
extern int lbl_00BEC00C;                     /* posbuf_idx (camera.22.c) */
extern int lbl_00BEC024;                     /* the camera lock's timer */
extern int lbl_00BEC060;                     /* num_targets */
extern int lbl_00119AAC;                     /* LockCamEnable */
extern int lbl_00134284;                     /* rot_dir */
extern float lbl_001342BC;                   /* trans_speed */
extern float lbl_00134300;                   /* ts_old */
extern int lbl_00134304;                     /* radius_changed */
extern int lbl_00134328;                     /* zoom_dir */
extern float lbl_00134350;                   /* ld_max */
extern int lbl_00134354;                     /* need_camreset */

#define Cam lbl_00BEB5E0
#define CAM_BAK 5                            /* the slot that holds a backup */

#ifdef _MSC_VER
#pragma auto_inline(off)
/* placeholders for the conventions only (outside the unit, dropped) */
static void rotate_camera(int num)
{
    Cam[num].pyr[1] = Cam[num].pyr_delta[1];
}

/* a real copy (camera.29.c), for its convention */
static void get_rotation_for_multiplayer(int flag, int num)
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

static int adjust_radius(int num)
{
    Cam[num].delta[0] = Cam[num].radius;
    return Cam[num].radius != 0;
}

static void cam_orient_to(int num, float *target)
{
    Cam[num].pyr[0] = target[0];
}

/* real copies (camera.22.c), for avoid_vibration's convention (edx) */
static void adjust_position(float *pos)
{
    float x, y, z;
    float inv;
    float *p;
    int i;

    if (lbl_00BEC00C > 0) {
        x = y = z = 0.0f;
        p = lbl_00BEBF40[0];
        for (i = lbl_00BEC00C; i > 0; i--) {
            x += p[0];
            y += p[1];
            z += p[2];
            p += 3;
        }
        inv = 1.0 / lbl_00BEC00C;
        pos[0] = inv * x;
        pos[1] = inv * y;
        pos[2] = inv * z;
    }
}

static void avoid_vibration(float *pos)
{
    int i;

    if (lbl_00BEC00C == 6) {
        for (i = 0; i < 6; i++) {
            lbl_00BEBF40[i][0] = lbl_00BEBF40[i + 1][0];
            lbl_00BEBF40[i][1] = lbl_00BEBF40[i + 1][1];
            lbl_00BEBF40[i][2] = lbl_00BEBF40[i + 1][2];
        }
    }
    lbl_00BEBF40[lbl_00BEC00C][0] = pos[0];
    lbl_00BEBF40[lbl_00BEC00C][1] = pos[1];
    lbl_00BEBF40[lbl_00BEC00C][2] = pos[2];
    if (lbl_00BEC00C < 6)
        lbl_00BEC00C++;
    adjust_position(pos);
}

static int set_camera_mode(int num, int c, int a)
{
    struct CAMERA *cam = &Cam[num];
    int changed = 0;

    if (c != cam->c_mode) {
        cam->pc_mode = cam->c_mode;
        cam->c_mode = c;
        changed = 1;
    }
    if (a != cam->a_mode) {
        cam->pa_mode = cam->a_mode;
        cam->a_mode = a;
        changed |= 2;
    }
    return changed;
}

/* a real copy (camera.26.c), for its convention (ebx and the stack) */
static void ProcCamera(int num, int supervisor_on)
{
    struct CAMERA *cam = &Cam[num];
    float tempvec2[3];

    if (!cam->state)
        return;
    if (cam->a_mode == 0 && cam->c_mode != 4 && cam->c_mode != 5)
        CreateYPRMatrix(cam->mat, cam->pyr);
    if (!(paused | help)) {
        WorldVector(cam->vel, tempvec2, cam->mat);
        cam->wpos[0] += tempvec2[0];
        cam->wpos[1] += tempvec2[1];
        cam->wpos[2] += tempvec2[2];
        WorldVector(cam->avel, tempvec2, cam->mat);
        cam->attn[0] += tempvec2[0];
        cam->attn[1] += tempvec2[1];
        cam->attn[2] += tempvec2[2];
    }
    if (supervisor_on && num == 0 && cam->c_mode == 3) {
        cam->mat[3][0] = lbl_00BEB5C0[0];
        cam->mat[3][1] = lbl_00BEB5C0[1];
        cam->mat[3][2] = lbl_00BEB5C0[2];
    } else {
        cam->mat[3][0] = cam->wpos[0];
        cam->mat[3][1] = cam->wpos[1];
        cam->mat[3][2] = cam->wpos[2];
    }
}
#else
void rotate_camera(int num);
void get_rotation_for_multiplayer(int flag, int num);
int adjust_radius(int num);
void cam_orient_to(int num, float *target);
void avoid_vibration(float *pos);
int set_camera_mode(int num, int c, int a);
void ProcCamera(int num, int supervisor_on);
#endif

static void fix_radius(float *pos1, float *pos2, float rad)
{
    float tmpvec[3];

    tmpvec[0] = pos2[0] - pos1[0];
    tmpvec[1] = pos2[1] - pos1[1];
    tmpvec[2] = pos2[2] - pos1[2];
    SlowNormalVector(tmpvec);
    pos2[0] = tmpvec[0] * rad + pos1[0];
    pos2[1] = tmpvec[1] * rad + pos1[1];
    pos2[2] = tmpvec[2] * rad + pos1[2];
}

GDL_STATIC void StandardCamera(int num)
{
    struct CAMERA *cam = &Cam[num];
    float pos[3], wpos[3], apos[3], tmp[3];
    float a, b, c, ny;
    int cancel, i;

    if (lbl_00BEBF98) {
        lbl_00BEC024 -= vb_elapsed;
        cam->delta[0] = 0;
        cam->delta[1] = 0;
        cam->delta[2] = 0;
        cam->pyr_delta[0] = 0;
        cam->pyr_delta[1] = 0;
        cam->pyr_delta[2] = 0;
        cam_orient_to(num, cam->attn);
        return;
    }
    if (!lbl_00BEC060) {
        cam->delta[0] = 0;
        cam->delta[1] = 0;
        cam->delta[2] = 0;
        cam->pyr_delta[0] = 0;
        cam->pyr_delta[1] = 0;
        cam->pyr_delta[2] = 0;
        cam_orient_to(num, cam->attn);
        return;
    }

    /* Reset the camera after a while without a transition. */
    if (!PreCamOK && !lbl_00BD4CF0 && !lbl_00BD4C18 && num == 0 &&
        cam->trans_mode < 0 && !lbl_00BEBFEC) {
        lbl_00134354 += vb_elapsed;
        if (lbl_00134354 < 90)
            goto no_reset;
        cam->trans_mode = 1;
        lbl_00BEC00C = 0;
        lbl_00BEB5B0 = 4;
        lbl_00BEBFA4 = -1;
    }
    lbl_00134354 = 0;
no_reset:

    a = 0;
    b = 0;
    c = 0;
    if (lbl_00BEBFA8) {
        CopyCam(cam, &Cam[CAM_BAK]);
        c = (float)lbl_00134284;
        a = lbl_00BEBF9C;
        b = lbl_00BEB5BC;
    }
    rotate_camera(num);

    if (cam->trans_mode >= 0) {
        int flag = 2;

        switch (cam->trans_mode) {
        case 0:
            cam->attn[0] = cam->wpos[0];
            cam->attn[1] = cam->wpos[1];
            cam->attn[2] = cam->wpos[2];
            cam->radius = 1.0f;
            get_rotation_for_multiplayer(1, num);
            get_cam_wpos(num);
            cam->vel[0] = 0;
            cam->vel[1] = 0;
            cam->vel[2] = 0;
            cam->avel[0] = 0;
            cam->avel[1] = 0;
            cam->avel[2] = 0;
            fix_radius(cam->attn, cam->wpos, cam->radius);
            cam_orient_to(num, cam->attn);
            ProcCamera(num, 0);
            lbl_00134328 = 0;
            cam->trans_mode = -1;
            break;
        case 1:
            if (cam_wait <= 1) {
                wpos[0] = cam->wpos[0];
                wpos[1] = cam->wpos[1];
                wpos[2] = cam->wpos[2];
                apos[0] = cam->attn[0];
                apos[1] = cam->attn[1];
                apos[2] = cam->attn[2];
                get_rotation_for_multiplayer(1, num);
                get_attn_pos(num, cam->attn);
                cam->delta[0] = 0;
                cam->delta[1] = 0;
                cam->delta[2] = 0;
                if (!lbl_00BD4CF0)
                    get_cam_wpos(num);
                if (!adjust_radius(num))
                    return;
                if (lbl_00134304)
                    fix_radius(cam->attn, cam->wpos, cam->radius);
                cam->vel[0] = 0;
                cam->vel[1] = 0;
                cam->vel[2] = 0;
                cam->avel[0] = 0;
                cam->avel[1] = 0;
                cam->avel[2] = 0;

                /* Ease the look point and the camera a tenth of the way
                 * to where they should be; done when both are close. */
                tmp[0] = cam->attn[0] - apos[0];
                tmp[1] = cam->attn[1] - apos[1];
                tmp[2] = cam->attn[2] - apos[2];
                if (sqrt(tmp[2] * tmp[2] + tmp[1] * tmp[1] + tmp[0] * tmp[0]) < 0.3)
                    flag = 1;
                tmp[0] *= 0.1;
                tmp[1] *= 0.1;
                tmp[2] *= 0.1;
                cam->attn[0] = tmp[0] + apos[0];
                cam->attn[1] = tmp[1] + apos[1];
                cam->attn[2] = tmp[2] + apos[2];
                tmp[0] = cam->wpos[0] - wpos[0];
                tmp[1] = cam->wpos[1] - wpos[1];
                tmp[2] = cam->wpos[2] - wpos[2];
                if (sqrt(tmp[2] * tmp[2] + tmp[1] * tmp[1] + tmp[0] * tmp[0]) < 0.3)
                    flag--;
                tmp[0] *= 0.1;
                tmp[1] *= 0.1;
                tmp[2] *= 0.1;
                cam->wpos[0] = tmp[0] + wpos[0];
                cam->wpos[1] = tmp[1] + wpos[1];
                cam->wpos[2] = tmp[2] + wpos[2];
                cam_orient_to(num, cam->attn);
                if (flag == 0) {
                    cam->trans_mode = -1;
                    if (lbl_00BD4CF0) {
                        del_msgs_at_start();
                        lbl_00BD4CF0 = 0;
                        cam_wait = 0;
                        for (i = 0; i < 4; i++)
                            if (players[i].state == 1)
                                players[i].come_to_see = 4;
                    }
                }
            } else {
                cam_wait -= vb_elapsed;
                if (cam_wait <= 1)
                    cam_wait = 1;
                else if (cam_wait >= 45)
                    break;
                for (i = 0; i < 4; i++)
                    if (players[i].state == 1 &&
                        (PlayerControl[i].edges & 0x20000FF))
                        cam_wait = 1;
            }
            break;
        default:
            get_rotation_for_multiplayer(1, num);
            if (lbl_00BEC060 > 0) {
                get_attn_pos(num, cam->attn);
            } else {
                cam->attn[0] = lbl_00BB4F50[0];
                cam->attn[1] = lbl_00BB4F50[1];
                cam->attn[2] = lbl_00BB4F50[2];
                cam->attn_dest[0] = lbl_00BB4F50[0];
                cam->attn_dest[1] = lbl_00BB4F50[1];
                cam->attn_dest[2] = lbl_00BB4F50[2];
                cam->attn_dest_no_offset[0] = lbl_00BB4F50[0];
                cam->attn_dest_no_offset[1] = lbl_00BB4F50[1];
                cam->attn_dest_no_offset[2] = lbl_00BB4F50[2];
            }
            cam->delta[0] = 0;
            cam->delta[1] = 0;
            cam->delta[2] = 0;
            get_rotation_for_multiplayer(1, num);
            get_cam_wpos(num);
            cam->vel[0] = 0;
            cam->vel[1] = 0;
            cam->vel[2] = 0;
            cam->avel[0] = 0;
            cam->avel[1] = 0;
            cam->avel[2] = 0;
            fix_radius(cam->attn, cam->wpos, cam->radius);
            cam_orient_to(num, cam->attn);
            ProcCamera(num, 0);
            lbl_00134328 = 0;
            cam->trans_mode = -1;
            break;
        }
    }
    if (cam->trans_mode >= 0)
        return;

    /* Follow the look point at the camera's speed. */
    cancel = 0;
    get_attn_pos(num, pos);
    avoid_vibration(pos);
    cam->delta[0] = pos[0] - cam->attn[0];
    cam->delta[1] = pos[1] - cam->attn[1];
    cam->delta[2] = pos[2] - cam->attn[2];
    if (!adjust_radius(num))
        return;
    {
        float ld;

        lbl_00134300 = lbl_001342BC;
        ld = sqrt(cam->delta[0] * cam->delta[0] + cam->delta[1] * cam->delta[1] +
                  cam->delta[2] * cam->delta[2]);
        calc_cam_speed(16.0f, 24.5f);
        if (OnRotator < 0 && lbl_00BEBFF0 >= 1.0) {
            lbl_001342BC = vb_elapsed * lbl_00BEBFF0;
            lbl_00134350 = 10.0f;
        } else if (lbl_00134300 < lbl_001342BC) {
            if (lbl_001342BC - lbl_00134300 > 0.6)
                lbl_001342BC = lbl_00134300 + 0.6;
        } else {
            if (lbl_00134300 - lbl_001342BC > 0.6)
                lbl_001342BC = lbl_00134300 - 0.6;
        }
        if (ld >= lbl_001342BC) {
            if (ld > lbl_00134350)
                ld = lbl_00134350;
            ld = lbl_001342BC / ld;
            cam->delta[0] *= ld;
            cam->delta[1] *= ld;
            cam->delta[2] *= ld;
        }
    }
    cam->attn[0] += cam->delta[0];
    cam->attn[1] += cam->delta[1];
    cam->attn[2] += cam->delta[2];
    get_rotation_for_multiplayer(0, num);
    get_cam_wpos(num);
    cam->vel[0] = 0;
    cam->vel[1] = 0;
    cam->vel[2] = 0;
    cam->avel[0] = 0;
    cam->avel[1] = 0;
    cam->avel[2] = 0;
    if (lbl_00134304)
        fix_radius(cam->attn, cam->wpos, cam->radius);
    cam_orient_to(num, cam->attn);

    /* With a transmitter found and the camera at its limit, undo this
     * frame's move if it put a player near the edge of the screen. */
    if (!lbl_00119AAC || !lbl_00BEBFA8)
        return;
    if (!((cam->radius >= lbl_00BEBF94 && OnRotator < 0) ||
          (cam->radius >= 80.0 && OnRotator >= 0)))
        return;
    if (PreCamOK && lbl_00BEB5BC == b)
        return;
    {
        float nx;

        for (i = 0; i < 4; i++) {
            if (players[i].state != 1)
                continue;
            get_screen_pos(0, &nx, &ny, players[i].objgrp.attn_pos);
            if (lbl_00BEBFD8 + 30 > nx || lbl_00BEB5B8 - 30 < nx ||
                transmitter1 - 20 < ny || ULIM + 40 > ny)
                cancel = 1;
        }
    }
    if (cancel) {
        CopyCam(&Cam[CAM_BAK], cam);
        lbl_00BEBF9C = a;
        lbl_00BEB5BC = b;
        lbl_00134284 = (int)c;
    }
    set_camera_mode(CAM_BAK, 0, Cam[CAM_BAK].a_mode);
    Cam[CAM_BAK].state = 0;
}
#ifdef _MSC_VER
#pragma auto_inline(on)
#endif

#ifdef _MSC_VER
/* stand-in for the asm caller, under the name of the asm move_camera, so
 * that objfix drops it. */
void move_camera(int num)
{
    StandardCamera(num);
}
#endif

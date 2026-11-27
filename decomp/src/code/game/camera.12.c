/* code\game\camera.c, twelfth part: init_game_cam and
 * someone_will_be_off_screen (0x288B0-0x29414), matching, on struct CAMERA.
 * someone_will_be_off_screen is a static that
 * statics.txt exports for the asm do_camera.
 *
 * They call the register-argument statics set_camera_mode, ProcCamera,
 * fix_radius (camera.26.c), adjust_radius (camera.28b.c), get_cam_wpos and
 * get_rotation_for_multiplayer (camera.29.c), NextPlayer (camera.22.c),
 * receive_yaw (camera.23b.c) and cam_orient_to (camera.11.c). On the Xbox
 * the copies here give cl their conventions and objfix drops them
 * (symbols_manual.txt names them `_name`); other compilers call the real
 * ones. A stand-in caller under the name of the asm do_camera gives cl
 * someone_will_be_off_screen's convention; objfix drops it. */

#include <math.h>
#include "shared/gdl_static.h"
#include "shared/objgrp.h"
#include "shared/player.h"
#include "shared/gauntworld.h"
#include "shared/world.h"
#include "game/camera.h"
#include "game/newcam.h"

#define PI 3.141592654
#define PI2 6.283185308

void CreateYPRMatrix(float (*mat)[4], const float *pyr);
void WorldVector(float *bodvec, float *uvec, float (*uvs)[4]);
float SlowNormalVector(float *v);
void MBWindowProject(float *point, float (*mat)[4], float *body, short *screen);
void CopyCam(struct CAMERA *c1, struct CAMERA *c2);
void get_attn_pos(int num, float *pos);
void init_stage_info(void);
void calc_cam_speed(float a, float b);
void xyprintf(int x, int y, const char *fmt, ...);
void UpdatePlayerWorldMat(struct player *pp, int offsets);
void get_cam_wpos(int num);
float FixAngle(float a);

extern unsigned int vb_elapsed;
extern int NumEnemies;
extern int OnRotator;
extern int cam_wait;
extern int BossCamMode;
extern int game_mode;
extern int help;
extern int paused;
extern int PreCamOK;
extern int ULIM;
extern int transmitter1;
extern float MinEdge[3];
extern float yaw_off[4];
extern float lbl_00BB4F50[3];            /* PlayerStartPos */
extern struct TRANSMITTER *lbl_00BD12BC; /* StartTransmitter */
extern int lbl_00BD4CF0;                 /* can_join_flag */
extern int lbl_00BCDEE4;                 /* debug prints off */
#define lbl_00BAC258 ((float *)WorldInfo.worldmin) /* WorldInfo/Options field (64-bit builds share it) */
extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];  /* Cam */
extern int lbl_00BEB5B4;                 /* event_num */
extern int lbl_00BEBFA0;
extern int lbl_00BEBFA4;                 /* current_transmitter */
extern int lbl_00BEBFA8;                 /* found_transmitter */
extern int lbl_00BEBFB0;                 /* yaw_mode */
extern float lbl_00BEB5BC;               /* yaw_dest */
extern float lbl_00BEBF9C;               /* dest_pitch */
extern float lbl_00BEBFC0[3];            /* MaxEdge */
extern int lbl_00BEC00C;                 /* posbuf_idx */
extern int lbl_00BEB5B0;                 /* last_posbuf_reset */
extern int lbl_00BEC05C;                 /* cam_no */
extern int lbl_00BEC060;                 /* num_targets */
extern float lbl_00BEBF94;               /* max_radius */
extern float lbl_00BEBFF0;               /* ScreenUsageRatio */
extern int lbl_00BEBFD8;                 /* LLIM */
extern int lbl_00BEB5B8;                 /* RLIM */
extern int lbl_001342E8;
extern int lbl_00134354;                 /* need_camreset */
extern int lbl_00134304;                 /* radius_changed */
extern float lbl_00134294;               /* default_pitch */
extern float lbl_001342BC;               /* trans_speed */
extern float lbl_00134350;               /* ld_max */
#define lbl_00BAC244 (WorldInfo.wobjs) /* WorldInfo/Options field (64-bit builds share it) */
#define lbl_00BAC270 (WorldInfo.worldsize[0]) /* WorldInfo/Options field (64-bit builds share it) */
#define lbl_00BAC278 (WorldInfo.worldsize[2]) /* WorldInfo/Options field (64-bit builds share it) */
#define lbl_00BAC27C (WorldInfo.worldcenter[0]) /* WorldInfo/Options field (64-bit builds share it) */
#define lbl_00BAC284 (WorldInfo.worldcenter[2]) /* WorldInfo/Options field (64-bit builds share it) */
extern float lbl_00BEB5C0[3];            /* SuperWpos */

extern char lbl_00119AB0[];
extern char lbl_00119AC8[];
extern char lbl_00119AE0[];
extern char lbl_00119AF4[];
extern char lbl_00119B08[];

#define Cam lbl_00BEB5E0
#define StartTransmitter lbl_00BD12BC

#ifdef _MSC_VER
#pragma auto_inline(off)
/* placeholders for the conventions only (outside the unit, dropped) */
static int receive_yaw(int num, float t)
{
    return Cam[num].pyr[1] > t;
}

static struct OBJGRP *NextPlayer(int num)
{
    return (struct OBJGRP *)(Cam[num].pn + (char *)0);
}

/* a real copy (camera.29.c), for its convention. The PDB lists num before
 * flag; in that order cl loads the arguments as the original does, so this
 * unit calls it as (num, flag). camera.29.c keeps (flag, num). */
static void get_rotation_for_multiplayer(int num, int flag)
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
    return Cam[num].radius != 0;
}

static void cam_orient_to(int num, float *target)
{
    Cam[num].pyr[0] = target[0];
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
#pragma auto_inline(on)
#else
int receive_yaw(int num, float t);
struct OBJGRP *NextPlayer(int num);
void get_rotation_for_multiplayer(int flag, int num);
#define get_rotation_for_multiplayer(num, flag) \
    (get_rotation_for_multiplayer)(flag, num)
int adjust_radius(int num);
void cam_orient_to(int num, float *target);
void ProcCamera(int num, int supervisor_on);
void fix_radius(float *pos1, float *pos2, float rad);
#endif

/* set_camera_mode, inlined into init_game_cam as in the original */
static __inline void set_mode(struct CAMERA *cam, int c, int a)
{
    if (c != cam->c_mode) {
        cam->pc_mode = cam->c_mode;
        cam->c_mode = c;
    }
    if (a != cam->a_mode) {
        cam->pa_mode = cam->a_mode;
        cam->a_mode = a;
    }
}

void init_game_cam(int nocut)
{
    struct camera_data *lc = level_data->camera;
    struct CAMERA *c;
    struct player *p;
    float mat[4][4], mat3[4][4];
    float v[3], res[3], d[3];
    float dist, dx, dy, dz, yaw;
    double a;
    int i;

    lbl_00BEB5B4 = -1;
    lbl_00BEBFA0 = -1;
    OnRotator = -1;
    for (i = 4, p = players; i != 0; i--, p++) {
        if (p->state == 1)
            UpdatePlayerWorldMat(p, 1);
    }
    NumEnemies = lc->enemax;
    if (lc->limits == 0) {
        lc->min[0] = lbl_00BAC258[0] + 8.0f;
        lc->min[1] = lbl_00BAC258[1];
        lc->min[2] = lbl_00BAC258[2] + 8.0f;
        lc->max[0] = lbl_00BAC258[3] - 8.0f;
        lc->max[1] = lbl_00BAC258[4] + 4.0f;
        lc->max[2] = lbl_00BAC258[5] - 8.0f;
    }
    MinEdge[0] = lc->min[0];
    MinEdge[1] = lc->min[1];
    MinEdge[2] = lc->min[2];
    lbl_00BEBFC0[0] = lc->max[0];
    lbl_00BEBFC0[1] = lc->max[1];
    lbl_00BEBFC0[2] = lc->max[2];
    lbl_001342E8 = 2;

    /* camera 0: the game camera */
    c = &Cam[0];
    set_mode(c, 3, 2);
    c->trans_mode = 3;
    lbl_00BEC00C = 0;
    lbl_00BEB5B0 = 7;
    lbl_00BEBFA4 = -1;
    lbl_00134354 = 0;
    cam_wait = 0;
    c->vel[0] = 0;
    c->vel[1] = 0;
    c->vel[2] = 0;
    c->avel[0] = 0;
    c->avel[1] = 0;
    c->avel[2] = 0;
    BossCamMode = 0;
    if (lbl_00BEC060 == 0) {
        c->attn[0] = lbl_00BB4F50[0];
        c->attn[1] = lbl_00BB4F50[1];
        c->attn[2] = lbl_00BB4F50[2];
        c->attn_dest[0] = lbl_00BB4F50[0];
        c->attn_dest[1] = lbl_00BB4F50[1];
        c->attn_dest[2] = lbl_00BB4F50[2];
        c->attn_dest_no_offset[0] = lbl_00BB4F50[0];
        c->attn_dest_no_offset[1] = lbl_00BB4F50[1];
        c->attn_dest_no_offset[2] = lbl_00BB4F50[2];
    } else
        get_attn_pos(0, c->attn);
    lbl_00BEB5BC = yaw_off[lbl_00BEBFB0];
    if (lbl_00BEBFA8 != 0) {
        StartTransmitter->active = 0;
        receive_yaw(0, 0.5f);
        yaw = lbl_00BEBF9C;
        lbl_00134294 = yaw;
        c->pyr[0] = yaw;
        c->pyr[1] = lbl_00BEB5BC;
    }
    get_rotation_for_multiplayer(0, 1);
    get_cam_wpos(0);
    if (lbl_00134304 != 0) {
        dist = c->radius;
        d[0] = c->wpos[0] - c->attn[0];
        d[1] = c->wpos[1] - c->attn[1];
        d[2] = c->wpos[2] - c->attn[2];
        SlowNormalVector(d);
        c->wpos[0] = d[0] * dist + c->attn[0];
        c->wpos[1] = d[1] * dist + c->attn[1];
        c->wpos[2] = d[2] * dist + c->attn[2];
    }
    c->cam_dest[0] = c->wpos[0];
    c->cam_dest[1] = c->wpos[1];
    c->cam_dest[2] = c->wpos[2];
    c->attn_dest[0] = c->attn[0];
    c->attn_dest[1] = c->attn[1];
    c->attn_dest[2] = c->attn[2];
    cam_orient_to(0, c->attn);
    c->state = 1;

    /* camera 1: first person */
    c = &Cam[1];
    set_mode(c, 4, 0);
    c->trans_mode = 0;
    c->camobj = NextPlayer(0);
    c->state = 1;

    /* camera 2: the stage's opening shot from the start transmitter */
    c = &Cam[2];
    if (game_mode != 0x8006 && game_mode != 0x8003 && nocut == 0 &&
        StartTransmitter != 0) {
        c->wpos[0] = StartTransmitter->pos[0];
        c->wpos[1] = StartTransmitter->pos[1];
        c->wpos[2] = StartTransmitter->pos[2];
        c->pyr[0] = StartTransmitter->pyr[0];
        c->pyr[1] = StartTransmitter->pyr[1];
        c->pyr[2] = StartTransmitter->pyr[2];
        c->pyr[0] = -c->pyr[0];
        a = c->pyr[1] + PI;
        if (a > PI)
            a -= PI2;
        else if (a <= -PI)
            a += PI2;
        c->pyr[1] = a;
        CreateYPRMatrix(mat, c->pyr);
        dx = c->wpos[0] - lbl_00BB4F50[0];
        dy = c->wpos[1] - lbl_00BB4F50[1];
        dz = c->wpos[2] - lbl_00BB4F50[2];
        v[0] = 0;
        v[1] = 0;
        v[2] = c->radius = sqrt(dz * dz + dy * dy + dx * dx);
        WorldVector(v, res, mat);
        c->attn[0] = c->wpos[0] + res[0];
        c->attn[1] = c->wpos[1] + res[1];
        c->attn[2] = c->wpos[2] + res[2];
        a = c->pyr[1] + PI;
        if (a > PI)
            a -= PI2;
        else if (a <= -PI)
            a += PI2;
        c->pyr[1] = a;
        set_mode(c, 2, 1);
        c->trans_mode = 0;
        cam_orient_to(2, c->attn);
        cam_wait = 0x5B;
        lbl_00BD4CF0 = 1;
        init_stage_info();
        lbl_00BEC05C = 2;
        c->state = 1;
    } else {
        c->state = 0;
        lbl_00BEC05C = 0;
    }

    /* camera 3: overhead */
    c = &Cam[3];
    set_mode(c, 5, 2);
    c->trans_mode = 0;
    c->vel[0] = 0;
    c->vel[1] = 0;
    c->vel[2] = 0;
    c->avel[0] = 0;
    c->avel[1] = 0;
    c->avel[2] = 0;
    c->attn[0] = Cam[0].attn[0];
    c->attn[1] = Cam[0].attn[1];
    c->attn[2] = Cam[0].attn[2];
    c->radius = 80.0f;
    c->pyr[0] = 1.134464f;
    c->pyr[1] = 0;
    c->pyr[2] = 0;
    CreateYPRMatrix(mat3, c->pyr);
    v[0] = 0;
    v[1] = 0;
    v[2] = c->radius;
    WorldVector(v, res, mat3);
    c->wpos[0] = c->attn[0] + res[0];
    c->wpos[1] = c->attn[1] + res[1];
    c->wpos[2] = c->attn[2] + res[2];
    cam_orient_to(3, c->attn);
    c->state = 1;

    for (i = 0; i <= 3; i++) {
        ProcCamera(i, 0);
        Cam[i].limit_pos[0] = Cam[i].mat[3][0];
        Cam[i].limit_pos[1] = Cam[i].mat[3][1];
        Cam[i].limit_pos[2] = Cam[i].mat[3][2];
        Cam[i].limit_vel[0] = 0;
        Cam[i].limit_vel[1] = 0;
        Cam[i].limit_vel[2] = 0;
    }
}

/* Runs camera 0's next move on the spare slot 5 and says whether it would
 * put one of the first `last` + 1 players near the edge of the screen. */
GDL_STATIC int someone_will_be_off_screen(int last)
{
    struct CAMERA *c = &Cam[5];
    struct player *p;
    float pos[3];
    float dist, r, yaw;
    int i, ret = 0;

    CopyCam(&Cam[0], c);
    get_attn_pos(5, pos);
    lbl_00134304 = 0;
    adjust_radius(5);
    c->delta[0] = pos[0] - c->attn[0];
    c->delta[1] = pos[1] - c->attn[1];
    c->delta[2] = pos[2] - c->attn[2];
    dist = sqrt(c->delta[0] * c->delta[0] + c->delta[1] * c->delta[1] +
                c->delta[2] * c->delta[2]);
    calc_cam_speed(16.0f, 24.5f);
    if (OnRotator < 0 && lbl_00BEBFF0 >= 1.0) {
        lbl_001342BC = vb_elapsed * lbl_00BEBFF0;
        lbl_00134350 = 10.0f;
    }
    if (dist >= lbl_001342BC) {
        if (dist > lbl_00134350)
            dist = lbl_00134350;
        r = lbl_001342BC / dist;
        c->delta[0] *= r;
        c->delta[1] *= r;
        c->delta[2] *= r;
    }
    c->attn[0] += c->delta[0];
    c->attn[1] += c->delta[1];
    c->attn[2] += c->delta[2];
    yaw = lbl_00134294;
    get_rotation_for_multiplayer(5, 0);
    lbl_00134294 = yaw;
    get_cam_wpos(5);
    c->vel[0] = 0;
    c->vel[1] = 0;
    c->vel[2] = 0;
    c->avel[0] = 0;
    c->avel[1] = 0;
    c->avel[2] = 0;
    if (lbl_00134304)
        fix_radius(c->attn, c->wpos, c->radius);
    cam_orient_to(5, c->attn);
    ProcCamera(5, 0);
    if (!lbl_00BCDEE4) {
        xyprintf(0x28, 9, lbl_00119AB0, (int)c->wpos[0], (int)c->wpos[1],
                 (int)c->wpos[2]);
        xyprintf(0x28, 10, lbl_00119AC8, (int)c->attn[0], (int)c->attn[1],
                 (int)c->attn[2]);
    }
    for (i = 0, p = players; i <= last; i++, p++) {
        short scr[2];
        float x, y;

        if (p->state != 1)
            continue;
        MBWindowProject(p->objgrp.attn_pos, c->mat, 0, scr);
        x = scr[0];
        y = scr[1];
        if (x < lbl_00BEBFD8 + 30 || x > lbl_00BEB5B8 - 30 ||
            y > transmitter1 - 20 || y < ULIM + 40) {
            ret = 1;
            PreCamOK = 0;
            if (lbl_00BCDEE4)
                continue;
            xyprintf(10, i + 11, lbl_00119AE0, i);
        } else {
            if (lbl_00BCDEE4)
                continue;
            xyprintf(10, i + 11, lbl_00119AF4);
        }
        if (!lbl_00BCDEE4)
            xyprintf(0x28, i + 11, lbl_00119B08, (int)x, (int)y, ret);
    }
    if (c->c_mode != 0) {
        c->pc_mode = c->c_mode;
        c->c_mode = 0;
    }
    c->state = 0;
    if (c->radius < lbl_00BEBF94 || (c->radius < 80.0 && OnRotator != 0))
        ret = 0;
    return ret;
}

#ifdef _MSC_VER
/* stand-in for the asm caller, under the name of the asm do_camera, so
 * that objfix drops it. */
int do_camera(void)
{
    return someone_will_be_off_screen(lbl_00BEC060);
}
#endif

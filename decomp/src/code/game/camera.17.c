/* code\game\camera.c, move_camera, change_camera_mode, do_camera and
 * InitCamera (0x2A1E0-0x2BBFE): written from the asm for the 64-bit builds,
 * which need the title screen's camera set up. On the Xbox this unit keeps
 * InitCamera (0x2AE70-0x2BC00); camera.15.c includes this file for
 * move_camera and change_camera_mode (0x2A1E0-0x2AAF0) and camera.25.c for
 * do_camera (0x2AAF0-0x2AE70), so that change_camera_mode keeps the ecx
 * argument do_camera gives it. All three are non-matching units
 * (nonmatching.txt).
 *
 * InitCamera calls the register-argument statics set_camera_mode,
 * fix_radius, ProcCamera and att_receive_yaw. They are written here as
 * statics too; they lie outside the unit's range, so the Xbox build drops
 * these copies (symbols_manual.txt names them `_name`) and the calls link
 * to the asm. 64-bit builds, which compile the whole file, use them.
 * cam_orient_to (camera.11.c), att_dest_pyr (camera.6.c) and calc_wsel_pos
 * (camera.8.c) are statics of other units. The Xbox build gives them
 * placeholder statics below, so that InitCamera passes att_dest_pyr's
 * camera number in eax and keeps a 1 in edx across calc_wsel_pos, as the
 * asm does; 64-bit builds call the real ones.
 *
 * InitCamera differs from the asm only in scheduling: in the level camera
 * branch cl 9466 reloads Vis_V_Pix into edi for the compare and stores the
 * radius after wpos, and it clears ecx after the attcam store. */

#include <math.h>
#include <stdlib.h>
#include "shared/gdl_int.h"
#include "shared/objgrp.h"
#include "shared/gauntworld.h"
#include "shared/world.h"
#include "mb/mb_window.h"
#include "game/camera.h"
#include "game/newcam.h"
#include "game/items.h"

#define PI 3.141592654
#define PI2 6.283185308

int MBScreenHeight(void);
int MBScreenWidth(void);
void MBWindowSetHang(float hang);
void MBWindowSetRegion(float left, float right, float top, float bottom, float fudge);
void CopyMat4(float (*src)[4], float (*dst)[4]);
void CreateYPRMatrix(float (*mat)[4], const float *pyr);
void WorldVector(float *bodvec, float *uvec, float (*uvs)[4]);
float SlowNormalVector(float *v);
float FloorPos(float *pos, float defy, float rad, int nocol);
float PointLineColl(float *pt, float *linea, float *lineb, float *colpt);
int find_closest_milestone(float *pos);
float get_yaw(float *a, float *b);
void ChangeWindow(void);
#ifdef _MSC_VER
static void cam_orient_to(int num, float *to);   /* placeholder below */
static void att_dest_pyr(int num);               /* placeholder below */
static void calc_wsel_pos(void);                 /* placeholder below */
#else
void calc_wsel_pos(void);
void cam_orient_to(int num, float *to);
void att_dest_pyr(int num);
#endif

extern float unitmat[4][4];
extern int game_mode;
extern int help;
extern int paused;
extern unsigned int vb_elapsed;
extern struct MILESTONE Milestones[];
extern window *lbl_00B891C4;                 /* the current window */
extern float lbl_00BB4F50[3];                /* PlayerStartPos */
extern int lbl_00BD4994;                     /* NumTransmitters */
extern struct TRANSMITTER *lbl_00BD4904;     /* StartAttTransmitter */
extern float lbl_00BD4B94;                   /* FloorPos's default height */
extern int lbl_00BD4C18;
extern int lbl_00BD4CF0;
extern int lbl_00BEDBD0;                     /* flyby_walk (attract.h) */
extern unsigned int lbl_00BEDBDC;
extern int NumEnemies;
extern int OnRotator;
extern int cam_wait;
extern int AutoUnlockReset;

/* camera.c globals, by the labels the asm gives them (PDB names after) */
extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];  /* Cam */
extern struct TARGET lbl_00BEB260[NUM_TARGETS];  /* target */
extern int lbl_00BEC060;                     /* num_targets */
extern int lbl_00BEBFEC;                     /* SupervisorMode */
extern int lbl_00BEB5A8;                     /* SupervisorTimer */
extern float lbl_00BEC028;
extern float lbl_00BEBFCC;                   /* HorzOffset */
extern int lbl_00BEB5B4;                     /* event_num */
extern int lbl_00BEC05C;                     /* cam_no */
extern int BossCamMode;
extern int lbl_00BEBF98;                     /* LockCamReq */
extern float lbl_00BEC024;
extern int PreCamOK;
extern int lbl_00BEB5CC;                     /* TargetOffScreen */
extern int lbl_00BEC00C;
extern int lbl_00BEB5B0;
extern int lbl_00BEBFA4;                     /* current_transmitter */
extern int lbl_00BEBFB0;                     /* yaw_mode */
extern float lbl_00BEB5AC;                   /* min_radius */
extern float lbl_00BEBF94;                   /* max_radius */
extern float lbl_00BEBF9C;                   /* dest_pitch */
extern float lbl_00BEB5BC;                   /* yaw_dest */
extern float lbl_00BEBFAC;                   /* WindowScaleV */
extern float lbl_00BEBFD0;                   /* WindowScaleH */
extern int lbl_00BEBFD8;                     /* LLIM */
extern int lbl_00BEB5B8;                     /* RLIM */
extern int transmitter1;                     /* named so by pdbmap; a window limit */
extern int ULIM;
extern float lock_this_time;                 /* takes camera_data.minpitch */
extern int limit_counter;
extern float lbl_00BEB5C0[3];                /* SuperWpos */
extern int lbl_00BEC010;                     /* the nearest transmitter */
extern int lbl_00BEBFE0;                     /* the next nearest */
extern float yaw_off[4];

/* camera.c file statics (PDB names) */
extern float lbl_00134270;                   /* att_unit_dp */
extern float lbl_00134278;                   /* att_face_yaw */
extern float lbl_0013427C;                   /* shake_rad */
extern int lbl_00134280;                     /* WindowLeftLim */
extern int lbl_00134284;                     /* rot_dir */
extern float lbl_00134288;                   /* att_face_pitch_vel */
extern float lbl_0013428C;                   /* ady */
extern int lbl_00134290;                     /* lock_zoom_in */
extern float lbl_00134294;                   /* default_pitch */
extern int lbl_00134298;                     /* yaw_timer */
extern int lbl_0013429C;                     /* shaking */
extern float lbl_001342A0;                   /* att_move_yaw_vel */
extern float lbl_001342A4[3];                /* wsel_aoff */
extern int lbl_001342B0;                     /* prev_transmitter */
extern float lbl_001342B4;                   /* att_unit_dy */
extern float lbl_001342BC;                   /* trans_speed */
extern float lbl_001342C0[3];                /* wsel_coff */
extern float lbl_001342CC[3];                /* yaw_stats */
extern float lbl_001342D8;                   /* att_unit_dy_old */
extern int lbl_001342DC;                     /* WindowTopLim */
extern float lbl_001342E0;                   /* gravity */
extern int lbl_001342E4;                     /* shake_type */
extern int lbl_001342EC;                     /* pitch_dir */
extern float lbl_001342F0;                   /* att_move_pitch */
extern int lbl_001342F4;                     /* WindowFudge */
extern float lbl_001342F8;                   /* att_unit_dp_old */
extern int lbl_001342FC;                     /* disp_find_exit */
extern float lbl_00134300;                   /* ts_old */
extern int lbl_00134308;                     /* attract_cam_mode */
extern int lbl_0013430C;                     /* camedit_style */
extern float lbl_0013431C;                   /* att_face_yaw_vel */
extern int lbl_00134320;                     /* WindowRightLim */
extern float lbl_00134324;                   /* att_move_pitch_vel */
extern int lbl_00134340;                     /* WindowBottomLim */
extern int lbl_00134344;                     /* shake_priority */
extern int lbl_00134348;                     /* shake_count */
extern int lbl_00134354;                     /* need_camreset */
extern int lbl_00134358;                     /* lock_transmitter */
extern float lbl_00134360;                   /* att_move_yaw */
extern float lbl_00134368;                   /* adp */
extern int lbl_0013436C;                     /* attract_timer */
extern int lbl_00134370;                     /* shake_delay */
extern float lbl_00134374;                   /* att_face_pitch */

#define Cam lbl_00BEB5E0
#define NumTransmitters lbl_00BD4994
#define StartAttTransmitter lbl_00BD4904
#define PlayerStartPos lbl_00BB4F50
#define att_unit_dp lbl_00134270
#define att_unit_dp_old lbl_001342F8
#define att_unit_dy lbl_001342B4
#define att_unit_dy_old lbl_001342D8
#define default_pitch lbl_00134294
#define dest_pitch lbl_00BEBF9C
#define yaw_dest lbl_00BEB5BC
#define current_transmitter lbl_00BEBFA4
#define rot_dir lbl_00134284
#define attract_timer lbl_0013436C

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

static void ProcCamera(int num, int supervisor_on)
{
    struct CAMERA *cam = &Cam[num];
    float tempvec2[3];

    if (!cam->state)
        return;
    if (cam->a_mode == 0 && cam->c_mode != 4 && cam->c_mode != 5)
        CreateYPRMatrix(cam->mat, cam->pyr);
    if (!(help | paused)) {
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

#define DIST3(a, b) (float)sqrt(((a)[0] - (b)[0]) * ((a)[0] - (b)[0]) + \
                                ((a)[1] - (b)[1]) * ((a)[1] - (b)[1]) + \
                                ((a)[2] - (b)[2]) * ((a)[2] - (b)[2]))

/* Points the attract camera between the two nearest attract transmitters. */
static void att_receive_yaw(int num)
{
    struct CAMERA *c_ptr = &Cam[num];
    int old1 = lbl_00BEC010;
    int oldcur = current_transmitter;
    int t1 = lbl_00BEC010;
    int t2 = lbl_00BEBFE0;
    int found = 0;
    int i, chosen;
    float mindist1 = 100000.0f, mindist2 = 100000.0f;
    float yd1 = 0.0f, yd2 = 0.0f, pd1 = 0.0f, pd2 = 0.0f;
    float ptemp[3];
    float d, ratio, yd, inv;
    struct TRANSMITTER *tr1, *tr2;

    for (i = 0; i < NumTransmitters; i++) {
        if (Transmitters[i].attract != 1 || !Transmitters[i].active)
            continue;
        d = DIST3(c_ptr->wpos, Transmitters[i].pos);
        if (d < mindist1) {
            mindist2 = mindist1;
            mindist1 = d;
            yd2 = yd1;
            pd2 = pd1;
            yd1 = Transmitters[i].pyr[1];
            pd1 = Transmitters[i].pyr[0];
            t2 = t1;
            t1 = i;
            found++;
        } else if (d < mindist2) {
            mindist2 = d;
            yd2 = Transmitters[i].pyr[1];
            pd2 = Transmitters[i].pyr[0];
            t2 = i;
            found++;
        }
    }
    lbl_00BEC010 = t1;
    lbl_00BEBFE0 = t2;
    if (found == 1) {
        lbl_00BEBFE0 = t2 = t1;
        mindist2 = mindist1;
        yd2 = yd1;
        pd2 = pd1;
    } else if (found == 0) {
        goto done;
    }
    tr1 = &Transmitters[t1];
    tr2 = &Transmitters[t2];
    if (found == 1 || (mindist2 += mindist1) == 0.0) {
        lbl_00BEDBDC += vb_elapsed;
        return;
    }
    PointLineColl(c_ptr->wpos, tr1->pos, tr2->pos, ptemp);
    ratio = DIST3(tr1->pos, ptemp) / DIST3(tr1->pos, tr2->pos);
    lbl_001342E0 = mindist1 / mindist2;
    if (lbl_001342E0 >= 0.3)
        lbl_001342E0 = 1.0f;
    else if (lbl_001342E0 >= 0.2)
        lbl_001342E0 = 1.0 - (lbl_001342E0 - 0.3) * 8.0;
    if (ratio <= 0.5) {
        yaw_dest = yd1;
        dest_pitch = pd1;
        current_transmitter = chosen = lbl_00BEC010;
        lbl_001342EC = dest_pitch > default_pitch ? 1 : -1;
    } else if (ratio > 0.5) {
        dest_pitch = pd2;
        yaw_dest = yd2;
        current_transmitter = chosen = lbl_00BEBFE0;
        lbl_001342EC = dest_pitch > default_pitch ? 1 : -1;
    } else {
        chosen = current_transmitter;
    }
    yd = yaw_dest - c_ptr->pyr[1];
    if (yd < -PI)
        rot_dir = 1;
    else if (yd < 0.0)
        rot_dir = -1;
    else if (yd < PI)
        rot_dir = 1;
    else
        rot_dir = -1;
    if (oldcur == chosen)
        goto done;
    d = DIST3(c_ptr->wpos, Transmitters[chosen].pos) * 5.0f;
    if (d == 0.0) {
        att_unit_dy = 0.0f;
        att_unit_dy_old = 0.0f;
        att_unit_dp = 0.0f;
        att_unit_dp_old = 0.0f;
        goto done;
    }
    if (d < 1.0)
        d = 1.0f;
    if (yd > PI)
        yd = PI2 - yd;
    inv = 1.0f / d;
    att_unit_dy = (float)fabs(inv * yd);
    if (!(att_unit_dy < 0.010471975513333334))
        att_unit_dy = 0.010471975513333334;
    if (!(fabs(att_unit_dy - att_unit_dy_old) < 0.0008726646261111113)) {
        if (att_unit_dy > att_unit_dy_old)
            att_unit_dy = att_unit_dy_old + 0.0008726646261111113;
        else
            att_unit_dy = att_unit_dy_old - 0.0008726646261111113;
    }
    att_unit_dp = (float)fabs((dest_pitch - default_pitch) * inv);
    if (!(att_unit_dp < 0.006283185308))
        att_unit_dp = 0.006283185308;
    if (!(fabs(att_unit_dp - att_unit_dp_old) < 0.0005235987756666666)) {
        if (att_unit_dp > att_unit_dp_old)
            att_unit_dp = att_unit_dp_old + 0.0005235987756666666;
        else
            att_unit_dp = att_unit_dp_old - 0.0005235987756666666;
    }
    att_unit_dp_old = att_unit_dp;
    att_unit_dy_old = att_unit_dy;
done:
    if (old1 >= 0 && old1 == lbl_00BEBFE0)
        Transmitters[old1].active = 0;
}

/* camera.c's move_camera. The register-argument statics it calls live in
 * other units; on the Xbox the placeholders below only give cl their
 * conventions (cc.py drops them, symbols_manual.txt naming them `_name`),
 * and other compilers call the real ones. calc_cam_pyr is a real copy. */
float get_pitch(float *a, float *b);
float AddAngle(float a, float b);
void FirstPersonCamera(int num);
void get_attn_pos(int num, float *pos);

extern int lbl_00134304;                     /* fix the radius this frame */

#ifdef _MSC_VER
/* placeholders for the register conventions only (outside the units,
 * dropped): the camera number in eax, MoveCam_hstable's in ecx */
#pragma auto_inline(off)
static void cam_orient_to(int num, float *to)
{
    lbl_00BEB5E0[num].pyr[0] = to[0];
}

static struct OBJGRP *NextPlayer(int num)
{
    return lbl_00BEB5E0[num].camobj;
}

static void MoveCam_flyby_mode(int num)
{
    lbl_00BEB5E0[num].state = 0;
}

static void MoveCam_hstable(int num)
{
    struct CAMERA *c = &lbl_00BEB5E0[num];

    if (num == 0)
        fix_radius(c->attn, c->wpos, c->radius);
}

static void MoveCam_worldsel(int num)
{
    lbl_00BEB5E0[num].state = 0;
}

static int MoveCam_event(int num)
{
    return lbl_00BEB5E0[num].state;
}

static int MoveCam_startstage(int num)
{
    return lbl_00BEB5E0[num].state;
}

static void MoveCam_satellite(int num)
{
    lbl_00BEB5E0[num].state = 0;
}

static void MoveCam_walk(int num)
{
    lbl_00BEB5E0[num].state = 0;
}

static void StandardCamera(int num)
{
    lbl_00BEB5E0[num].state = 0;
}

static void att_dest_pyr(int num)
{
    lbl_00BEB5E0[num].state = 0;
}

/* InitCamera keeps a 1 in edx across the call, which calc_wsel_pos
 * leaves alone (eax and ecx only) */
static void calc_wsel_pos(void)
{
    lbl_00BEB5E0[0].wpos[1] = lbl_001342C0[1];
    lbl_00BEB5E0[0].attn[1] = lbl_001342A4[1];
}
#pragma auto_inline(on)
#else
struct OBJGRP *NextPlayer(int num);
void MoveCam_flyby_mode(int num);
void MoveCam_hstable(int num);
void MoveCam_worldsel(int num);
int MoveCam_event(int num);
int MoveCam_startstage(int num);
void MoveCam_satellite(int num);
void MoveCam_walk(int num);
void StandardCamera(int num);
#endif

static void calc_cam_pyr(int num, float *attn)
{
    struct CAMERA *cam = &Cam[num];

    cam->pyr[0] = get_pitch(cam->wpos, attn);
    cam->pyr[1] = get_yaw(cam->wpos, attn);
}

#define VB_ELAPSED_F ((float)vb_elapsed)
#define CAM_DIST(c) (float)sqrt(((c)->wpos[0] - (c)->attn[0]) * ((c)->wpos[0] - (c)->attn[0]) + \
                                ((c)->wpos[1] - (c)->attn[1]) * ((c)->wpos[1] - (c)->attn[1]) + \
                                ((c)->wpos[2] - (c)->attn[2]) * ((c)->wpos[2] - (c)->attn[2]))

static int is_world_mode(void)
{
    return game_mode == 0x8008 || game_mode == 0x400D || game_mode == 0x4013 || game_mode == 0x4017;
}

void move_camera(int num)
{
    struct CAMERA *cam = &Cam[num];
    int a = cam->a_mode;
    float pos[3], d[3], p[3];
    float dist, lim, f;

    if (cam->camobj && !cam->camobj->node)
        cam->camobj = 0;
    if (cam->attnobj && !cam->attnobj->node)
        cam->attnobj = 0;

    if (a != 0) {
        if (a <= 0 || a > 10)
            return;
        switch (cam->c_mode) {
        case 5:
        if (cam->trans_mode == 0) {
            if (cam->radius < 15.0) {
                f = (15.0 - cam->radius) * 0.08333333;
                if (f < 0.15)
                    f = 0.15f;
                cam->radius += f * VB_ELAPSED_F;
                if (cam->radius >= 15.0)
                    cam->radius = 15.0f;
                lbl_00134304 = 1;
            }
            if (cam->radius >= 15.0)
                cam->trans_mode = -1;
        }
        get_attn_pos(num, pos);
        d[0] = pos[0] - cam->attn[0];
        cam->delta[0] = d[0];
        d[1] = pos[1] - cam->attn[1];
        cam->delta[1] = d[1];
        d[2] = pos[2] - cam->attn[2];
        cam->delta[2] = d[2];
        dist = (float)sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        lim = vb_elapsed * 0.3;
        if (dist >= lim) {
            if (dist > 12.0) {
#ifdef _MSC_VER     /* an immediate store: the asm has no 12.0f constant */
                *(int *)&dist = 0x41400000;
#else
                dist = 12.0f;
#endif
            }
            f = lim / dist;
            cam->delta[0] = d[0] * f;
            d[1] *= f;
            cam->delta[1] = d[1];
            d[2] *= f;
            cam->delta[2] = d[2];
            cam->wpos[0] += cam->delta[0];
            cam->wpos[1] += d[1];
            cam->wpos[2] += d[2];
            cam->attn[0] += cam->delta[0];
            cam->attn[1] += d[1];
            cam->attn[2] += d[2];
        } else {
            cam->attn[0] = pos[0];
            cam->wpos[0] += d[0];
            cam->attn[1] = pos[1];
            cam->attn[2] = pos[2];
            cam->wpos[1] += d[1];
            cam->wpos[2] += d[2];
        }
        if (game_mode == 0x8008)
            MoveCam_flyby_mode(num);
        else if (game_mode == 0x4010)
            MoveCam_satellite(num);
        break;
    case 1:
    case 2:
    case 6:
        if (cam->trans_mode == 0)
            cam->trans_mode = -1;
        if (game_mode == 0x8008)
            MoveCam_flyby_mode(num);
        else if (game_mode == 0x8007)
            MoveCam_hstable(num);
        else if (game_mode == 0x400D || game_mode == 0x4013 || game_mode == 0x4017)
            MoveCam_worldsel(num);
        if (lbl_00BD4CF0) {
            if (lbl_00BEB5B4 >= 0) {
                if (!MoveCam_event(num))
                    return;
            } else if (!MoveCam_startstage(num))
                return;
        } else
            get_attn_pos(num, cam->attn);
        if (!is_world_mode() || cam->c_mode != 2) {
            lbl_00134304 = 1;
            cam->radius = dist = CAM_DIST(cam);
            fix_radius(cam->attn, cam->wpos, dist);
            calc_cam_pyr(num, cam->attn);
            cam->pyr[0] = -cam->pyr[0];
        }
        cam_orient_to(num, cam->attn);
        return;
    case 4:
        if (cam->trans_mode == 0)
            cam->trans_mode = -1;
        cam->camobj = NextPlayer(0);
        if (cam->camobj && cam->camobj->node) {
            cam->wpos[0] = cam->camobj->attn_pos[0];
            cam->wpos[1] = cam->camobj->attn_pos[1];
            cam->wpos[2] = cam->camobj->attn_pos[2];
        }
        if (a == 3 || a == 5 || a == 6 || a == 7 || a == 8 || a == 9) {
            if (cam->attnobj) {
                cam->attn[0] = cam->attnobj->attn_pos[0];
                cam->attn[1] = cam->attnobj->attn_pos[1];
                cam->attn[2] = cam->attnobj->attn_pos[2];
            }
        } else if (a == 2)
            get_attn_pos(num, cam->attn);
        calc_cam_pyr(num, cam->attn);
        cam->pyr[1] = AddAngle(cam->pyr[1], 3.1415927f);
        cam->radius = CAM_DIST(cam);
        cam_orient_to(num, cam->attn);
        return;
    case 3:
    case 7:
    case 8:
    case 9:
    case 10:
    case 11:
    case 12:
        StandardCamera(num);
        return;
    case 0:
        cam->state = 0;
        return;
    default:
        return;
    }
    } else {
    switch (cam->c_mode) {
    case 1:
    case 2:
    case 6:
        if (cam->trans_mode == 0) {
            calc_cam_pyr(num, cam->attn);
            cam->pyr[1] = AddAngle(cam->pyr[1], 3.1415927f);
            cam->trans_mode = -1;
        }
        if (game_mode == 0x8008 && lbl_00BEDBD0)
            MoveCam_walk(num);
        return;
    case 5:
        if (cam->trans_mode == 0)
            cam->trans_mode = -1;
        p[0] = cam->wpos[0];
        p[1] = cam->wpos[1];
        p[2] = cam->wpos[2];
        d[0] = cam->wpos[0] - p[0];
        d[1] = cam->wpos[1] - p[1];
        d[2] = cam->wpos[2] - p[2];
        cam->attn[0] += d[0];
        cam->attn[1] += d[1];
        cam->attn[2] += d[2];
        if (game_mode == 0x8008)
            MoveCam_flyby_mode(num);
        break;
    case 4:
        FirstPersonCamera(num);
        return;
    case 0:
        cam->state = 0;
        return;
    default:
        return;
    }
    }

    if (lbl_00134304)
        fix_radius(cam->attn, cam->wpos, cam->radius);
    calc_cam_pyr(num, cam->attn);
    cam->pyr[0] = -cam->pyr[0];
    cam_orient_to(num, cam->attn);
}

/* camera.c's do_camera and its register-argument static change_camera_mode
 * (num in ecx), written from the asm for the 64-bit builds. debug_camera_pos
 * is asm (symbols_manual.txt gives it its C name for the call). */
int PlayerOnMovingObject(void);
void MBWindowProject(float *point, float (*mat)[4], float *body, short *screen);
void debug_camera_pos(void);

extern int lbl_00BED088;                     /* the level's boss, or -1 */
extern int lbl_00119AD0[];                   /* camera mode for each boss */
extern int lbl_00119AAC;                     /* camera lock enabled */
extern int lbl_00134304;                     /* fix the radius this frame */

static void change_camera_mode(int num)
{
    struct CAMERA *cam = &Cam[num];

    switch (game_mode) {
    case 0x400C:
    case 0x4010:
    case 0x4014:
        if (num != 0 || lbl_00BD4CF0)
            return;
        if (lbl_00BED088 >= 0 && BossCamMode) {
            switch (lbl_00BED088) {
            case 0x22: case 0x23: case 0x24: case 0x25: case 0x26: case 0x27:
            case 0x2A: case 0x2B:
                if (lbl_00BEC060 < 2) {
                    if (set_camera_mode(0, 3, 2)) {
                        if (game_mode == 0x400C)
                            cam->trans_mode = 3;
                        else
                            cam->trans_mode = cam->pc_mode != 4;
                        lbl_00BEB5B0 = 8;
                        lbl_00BEC00C = 0;
                        cam_wait = 0;
                        current_transmitter = -1;
                    }
                    return;
                }
                break;
            }
            if (set_camera_mode(0, lbl_00119AD0[lbl_00BED088], 2))
                cam_wait = 0;
            return;
        }
        if (set_camera_mode(0, 3, 2)) {
            if (game_mode == 0x400C)
                cam->trans_mode = 3;
            else
                cam->trans_mode = cam->pc_mode != 4;
            lbl_00BEB5B0 = 5;
            lbl_00BEC00C = 0;
            cam_wait = 0;
            current_transmitter = -1;
        }
        return;
    case 0x400B: case 0x400D: case 0x4012: case 0x4013:
    case 0x4015: case 0x4016: case 0x4017:
    case 0x8003: case 0x8006: case 0x8007: case 0x800A:
        return;
    case 0x8008:
        if (num == 0) {
            if (cam->mode >= 0 && cam->mode <= 1) {
                vb_elapsed = 1;
                cam->mode++;
            }
            cam_wait = 0;
        } else if (num == 1) {
            set_camera_mode(1, 0, Cam[1].a_mode);
            Cam[1].state = 0;
            lbl_00BEC05C = 0;
        }
        return;
    default:
        if (num == 0) {
            if (set_camera_mode(0, 1, 0))
                cam_wait = 0;
        } else
            set_camera_mode(num, 1, 0);
        return;
    }
}

#define CLAMP2000(dst, val) \
    do { if ((val) < -2000.0) (dst) = -2000.0f; else if ((val) > 2000.0) (dst) = 2000.0f; } while (0)

void do_camera(void)
{
    struct TARGET *t;
    struct CAMERA *cam;
    short b[2], a[2];
    float x, y;
    int i;

    lbl_00119AAC = !PlayerOnMovingObject();
    for (i = NUM_TARGETS, t = lbl_00BEB260; i != 0; i--, t++) {
        if (abs(t->state) != 1)
            continue;
        MBWindowProject(t->obj->attn_pos, Cam[0].mat, 0, a);
        t->scrnHX = x = a[0];
        t->scrnHY = y = a[1];
        CLAMP2000(t->scrnHX, x);
        CLAMP2000(t->scrnHY, y);
        MBWindowProject(t->obj->worldmat[3], Cam[0].mat, 0, b);
        t->scrnFX = x = b[0];
        t->scrnFY = y = b[1];
        CLAMP2000(t->scrnFX, x);
        CLAMP2000(t->scrnFY, y);
    }

    lbl_00134304 = 0;
    if (!(paused | help) && lbl_00134298 > 0)
        lbl_00134298 -= vb_elapsed;

    for (i = 0, cam = Cam; i < NUM_CAMERAS; i++, cam++) {
        if (cam->state == 1) {
            if (!(paused | help)) {
                lbl_00134304 = 0;
                change_camera_mode(i);
                move_camera(i);
            }
            if (cam->c_mode)
                ProcCamera(i, lbl_00BEBFEC);
        }
    }

    for (i = NUM_TARGETS, t = lbl_00BEB260; i != 0; i--, t++) {
        if (abs(t->state) != 1)
            continue;
        MBWindowProject(t->obj->attn_pos, Cam[0].mat, 0, b);
        t->adj_scrnHX = x = b[0];
        t->adj_scrnHY = y = b[1];
        CLAMP2000(t->adj_scrnHX, x);
        CLAMP2000(t->adj_scrnHY, y);
        MBWindowProject(t->obj->worldmat[3], Cam[0].mat, 0, a);
        t->adj_scrnFX = x = a[0];
        t->adj_scrnFY = y = a[1];
        CLAMP2000(t->adj_scrnFX, x);
        CLAMP2000(t->adj_scrnFY, y);
    }

    debug_camera_pos();
    MBCameraUpdate(Cam[lbl_00BEC05C].mat[3], Cam[lbl_00BEC05C].mat);
}

void InitCamera(int lock)
{
    float svec[3];
    float delta[3];
    float XYxform[4][4];
    int Vis_H_Pix, vs, Vis_V_Pix;
    struct camera_data *cd;
    struct CAMERA *cam;
    struct TARGET *t;
    window *w;
    float f;
    int i;

    Vis_V_Pix = MBScreenHeight();
    Vis_H_Pix = MBScreenWidth();
    lbl_001342FC = 0;
    lbl_00BEBFEC = 0;
    lbl_00BEB5A8 = 0;
    lbl_00BEC028 = 0.0f;
    lbl_00BEBFCC = 0.0f;
    OnRotator = -1;
    lbl_00BEB5B4 = -1;
    lbl_00BEC05C = 0;
    BossCamMode = 0;
    lbl_00BEBF98 = 0;
    lbl_00BEC024 = 0.0f;
    PreCamOK = 1;
    lbl_00BEB5CC = 0;
    lbl_00134358 = 0;
    lbl_00134290 = 0;
    lbl_00BEC00C = 0;
    lbl_00BEB5B0 = 0;
    current_transmitter = -1;
    lbl_001342B0 = -1;
    lbl_00134354 = 0;
    lbl_00134300 = 0.0f;
    lbl_001342BC = 0.0f;
    lbl_0013430C = 0;
    lbl_00134298 = 600;
    lbl_00BEBFB0 = 0;
    rot_dir = 1;
    cam_wait = 0;
    lbl_00BEB5AC = 26.0f;
    lbl_00BEBF94 = 32.0f;
    default_pitch = 0.7f;
    dest_pitch = 0.7f;
    lbl_001342EC = 1;
    lbl_00BD4C18 = 0;
    lbl_00BD4CF0 = 0;
    limit_counter = 0;
    vs = 0;
    lbl_001342E4 = 0;
    lbl_0013429C = 0;
    lbl_00134370 = 0;
    lbl_00134348 = 0;
    lbl_0013427C = 0.0f;
    lbl_00134344 = 0;

    for (i = NUM_CAMERAS, cam = Cam; i != 0; i--, cam++) {
        cam->state = 0;
        CopyMat4(unitmat, cam->mat);
        cam->limit_pos[2] = cam->limit_pos[1] = cam->limit_pos[0] = 0.0f;
        cam->limit_vel[2] = cam->limit_vel[1] = cam->limit_vel[0] = 0.0f;
        cam->wpos[2] = cam->wpos[1] = cam->wpos[0] = 0.0f;
        cam->old_wpos[2] = cam->old_wpos[1] = cam->old_wpos[0] = 0.0f;
        cam->vel[2] = cam->vel[1] = cam->vel[0] = 0.0f;
        cam->avel[2] = cam->avel[1] = cam->avel[0] = 0.0f;
        cam->pyr[2] = cam->pyr[1] = cam->pyr[0] = 0.0f;
        cam->pyr_delta[2] = cam->pyr_delta[1] = cam->pyr_delta[0] = 0.0f;
        cam->offset[2] = cam->offset[1] = cam->offset[0] = 0.0f;
        cam->attn[2] = cam->attn[1] = cam->attn[0] = 0.0f;
        cam->old_attn[2] = cam->old_attn[1] = cam->old_attn[0] = 0.0f;
        cam->delta[2] = cam->delta[1] = cam->delta[0] = 0.0f;
        cam->attn_dest[2] = cam->attn_dest[1] = cam->attn_dest[0] = 0.0f;
        cam->attn_dest_no_offset[2] = cam->attn_dest_no_offset[1] =
            cam->attn_dest_no_offset[0] = 0.0f;
        cam->cam_dest[2] = cam->cam_dest[1] = cam->cam_dest[0] = 0.0f;
        cam->unvib = 0;
        cam->radius = 50.0f;
        cam->trans_mode = -1;
        cam->flags = 0;
        cam->mode = 0;
        cam->timer = 0;
        cam->num3 = 0.0f;
        cam->num2 = 0.0f;
        cam->num1 = 0.0f;
        cam->value = 0.0f;
        cam->pc_mode = -1;
        cam->c_mode = -1;
        cam->camobj = 0;
        cam->pa_mode = -1;
        cam->a_mode = -1;
        cam->attnobj = 0;
        cam->pn = cam->en = cam->gn = cam->mn = cam->ln = cam->cn = 0;
    }

    cam = &Cam[0];
    if (lock) {
        set_camera_mode(0, 2, 1);
        cam->wpos[0] = 0.0f;
        cam->wpos[1] = 0.0f;
        cam->wpos[2] = 0.0f;
        cam->attn[0] = 0.0f;
        cam->attn[1] = 0.0f;
        cam->attn[2] = -1.0f;
        cam->state = 1;
    } else if (game_mode == 0x400b) {
        set_camera_mode(0, 2, 1);
        cam->wpos[0] = 0.0f;
        cam->wpos[1] = 6.0f;
        cam->wpos[2] = 20.0f;
        cam->attn[0] = 0.0f;
        cam->attn[1] = 2.0f;
        cam->attn[2] = 0.0f;
        cam->state = 1;
    } else if (game_mode == 0x400d || game_mode == 0x4013 || game_mode == 0x4017) {
        set_camera_mode(0, 2, 1);
        cam->num1 = 3.1415927f;
        cam->pyr[1] = 3.1415927f;
        cam->num2 = 0.0f;
        lbl_001342C0[0] = -22.6f;
        lbl_001342C0[1] = 8.2f;
        lbl_001342C0[2] = -22.6f;
        lbl_001342A4[0] = 32.8f;
        lbl_001342A4[1] = 1.1f;
        lbl_001342A4[2] = 32.8f;
        calc_wsel_pos();
        cam->mode = 0;
        cam->timer = 0;
        cam->state = 1;
    } else if (game_mode == 0x8007) {
        set_camera_mode(0, 2, 1);
        cam->wpos[0] = -28.74f;
        cam->wpos[1] = 53.01f;
        cam->wpos[2] = 79.0f;
        cam->attn[0] = -26.96f;
        cam->attn[1] = 48.56f;
        cam->attn[2] = 64.65f;
        cam->state = 1;
    } else if (game_mode == 0x8008) {
        if (lbl_00BEDBD0) {
            set_camera_mode(0, 2, 0);
            cam->wpos[0] = PlayerStartPos[0];
            cam->wpos[1] = PlayerStartPos[1];
            cam->wpos[2] = PlayerStartPos[2];
            cam->wpos[1] = FloorPos(cam->wpos, lbl_00BD4B94, 0.1f, 0) + 4.5;
            cam->mode = find_closest_milestone(cam->wpos);
            cam->pyr[0] = 0.0f;
            cam->pyr[1] = cam->num1 =
                get_yaw(Milestones[cam->mode].objgrp.worldmat[3], cam->wpos);
            cam->pyr[2] = 0.0f;
            cam->radius = 15.0f;
            CreateYPRMatrix(XYxform, cam->pyr);
            svec[2] = cam->radius;
            svec[0] = 0.0f;
            svec[1] = 0.0f;
            WorldVector(svec, delta, XYxform);
            cam->attn[0] = cam->wpos[0] + delta[0];
            cam->attn[1] = cam->wpos[1] + delta[1];
            cam->attn[2] = cam->wpos[2] + delta[2];
            fix_radius(cam->wpos, cam->attn, cam->radius);
            cam_orient_to(0, cam->attn);
            cam->trans_mode = -1;
            cam->state = 1;
        } else {
            cd = level_data->camera;
            NumEnemies = cd->enemax;
            lbl_00134308 = cd->attcam;
            if (lbl_00134308 < 0 && !StartAttTransmitter)
                lbl_00134308 = cd->attcam = 0;
            switch (lbl_00134308) {
            case 0:
                set_camera_mode(0, 5, 1);
                cam->attn[0] = WorldInfo.worldcenter[0];
                cam->attn[2] = WorldInfo.worldcenter[2];
                cam->attn[1] = WorldInfo.worldmax[1];
                f = FloorPos(cam->attn, lbl_00BD4B94, 0.1f, 0);
                while (f == lbl_00BD4B94) {
                    if (f <= WorldInfo.worldmin[1])
                        break;
                    cam->attn[1] -= 10.0;
                    f = FloorPos(cam->attn, lbl_00BD4B94, 0.1f, 0);
                }
                if (f != lbl_00BD4B94)
                    cam->attn[1] = f + 5.0;
                else
                    cam->attn[1] = WorldInfo.worldcenter[1];
                if (cam->attn[1] < PlayerStartPos[1])
                    cam->attn[1] = PlayerStartPos[1];
                cam->radius = cd->att_data;
                cam->num1 = cam->radius * 0.666667;
                cam->pyr[0] = 0.9075712f;
                cam->pyr[1] = 0.0f;
                cam->pyr[2] = 0.0f;
                cam->num2 = WorldInfo.worldcenter[1] + 10.0;
                cam->num3 = cam->num2 + 1.0;
                CreateYPRMatrix(XYxform, cam->pyr);
                svec[2] = cam->radius;
                svec[0] = 0.0f;
                svec[1] = 0.0f;
                WorldVector(svec, delta, XYxform);
                cam->wpos[0] = cam->attn[0] + delta[0];
                cam->wpos[1] = cam->attn[1] + delta[1];
                cam->wpos[2] = cam->attn[2] + delta[2];
                fix_radius(cam->attn, cam->wpos, cam->radius);
                cam->state = 1;
                attract_timer = 1800;
                break;
            case 1:
                set_camera_mode(0, 2, 1);
                cam->wpos[1] = PlayerStartPos[1] + 25.0;
                cam->wpos[0] = WorldInfo.worldcenter[0];
                cam->wpos[2] = WorldInfo.worldcenter[2];
                cam->radius = 100.0f;
                cam->pyr[0] = cd->att_data;
                cam->pyr[1] = 0.0f;
                cam->pyr[2] = 0.0f;
                CreateYPRMatrix(XYxform, cam->pyr);
                svec[2] = cam->radius;
                svec[0] = 0.0f;
                svec[1] = 0.0f;
                WorldVector(svec, delta, XYxform);
                cam->attn[0] = cam->wpos[0] + delta[0];
                cam->attn[1] = cam->wpos[1] + delta[1];
                cam->attn[2] = cam->wpos[2] + delta[2];
                fix_radius(cam->wpos, cam->attn, cam->radius);
                cam->state = 1;
                attract_timer = 1500;
                break;
            default: {
                float XYxform[4][4];

                cam->wpos[0] = StartAttTransmitter->pos[0];
                cam->wpos[1] = StartAttTransmitter->pos[1];
                cam->wpos[2] = StartAttTransmitter->pos[2];
                cam->pyr[0] = StartAttTransmitter->pyr[0];
                cam->pyr[1] = StartAttTransmitter->pyr[1];
                cam->pyr[2] = StartAttTransmitter->pyr[2];
                CreateYPRMatrix(XYxform, cam->pyr);
                cam->radius = 20.0f;
                svec[0] = 0.0f;
                svec[1] = 0.0f;
                svec[2] = 20.0f;
                WorldVector(svec, delta, XYxform);
                cam->attn[0] = cam->wpos[0] + delta[0];
                cam->attn[1] = cam->wpos[1] + delta[1];
                cam->attn[2] = cam->wpos[2] + delta[2];
                set_camera_mode(0, 2, 1);
                cam->trans_mode = 0;
                cam_orient_to(0, cam->attn);
                cam->state = 1;
                lbl_001342A0 = 0.0f;
                lbl_00134324 = 0.0f;
                lbl_0013431C = 0.0f;
                lbl_00134288 = 0.0f;
                att_unit_dy_old = 0.0f;
                att_unit_dy = 0.0f;
                att_unit_dp_old = 0.0f;
                att_unit_dp = 0.0f;
                att_receive_yaw(0);
                att_dest_pyr(0);
                lbl_001342F0 = lbl_00134368;
                lbl_00134360 = lbl_0013428C;
                dest_pitch = cam->pyr[0];
                lbl_00134374 = cam->pyr[0];
                lbl_00134278 = cam->pyr[1];
                default_pitch = cam->pyr[0];
                break;
            }
            }
        }
    } else if (level_data) {
        cd = level_data->camera;
        set_camera_mode(0, 1, 0);
        cam->attn[0] = 0.0f;
        cam->attn[1] = 0.0f;
        cam->attn[2] = 0.0f;
        cam->radius = 35.0f;
        cam->wpos[0] = 0.0f;
        cam->wpos[1] = 0.0f;
        cam->wpos[2] = 0.0f;
        lbl_00BEBFB0 = cd->dir;
        dest_pitch = default_pitch = cd->dp;
        lbl_001342EC = cd->pitch_dir;
        lock_this_time = cd->minpitch;
        lbl_00BEB5AC = cd->minrad;
        lbl_00BEBF94 = cd->maxrad;
        AutoUnlockReset = 18000;
        NumEnemies = cd->enemax;
        cam->state = 1;
        if (Vis_V_Pix == 256)
            vs = 42;
        else
            vs = 64;
    }

    yaw_dest = yaw_off[lbl_00BEBFB0];
    for (i = 0; i < NUM_CAMERAS; i++) {
        Cam[i].mat[3][0] = Cam[i].wpos[0];
        Cam[i].mat[3][1] = Cam[i].wpos[1];
        Cam[i].mat[3][2] = Cam[i].wpos[2];
    }   /* unrolled in the asm */
    for (i = 0; i < 3; i++)
        lbl_001342CC[i] = 0.0f;
    lbl_00134280 = 0;
    lbl_00134320 = Vis_H_Pix;
    lbl_001342DC = Vis_V_Pix;
    lbl_00134340 = vs;
    lbl_00BEBFAC = 1.0f;
    lbl_00BEBFD0 = 1.0f;
    lbl_001342F4 = 0;
    ChangeWindow();
    MBWindowSetHang(1.0471976f);
    w = lbl_00B891C4;
    lbl_00BEBFD8 = (int)(w->hcenter - w->width * 0.5f);
    lbl_00BEB5B8 = (int)(w->hcenter + w->width * 0.5f);
    transmitter1 = (int)(w->vcenter + w->height * 0.5f);
    ULIM = (int)(w->vcenter - w->height * 0.5f);
    for (i = NUM_TARGETS, t = lbl_00BEB260; i != 0; i--, t++) {
        t->state = 0;
        t->obj = 0;
        t->pos[0] = 0.0f;
        t->pos[1] = 0.0f;
        t->pos[2] = 0.0f;
    }
    lbl_00BEC060 = 0;
    ProcCamera(0, 0);
    for (i = NUM_CAMERAS, cam = Cam; i != 0; i--, cam++) {
        cam->limit_pos[0] = cam->mat[3][0];
        cam->limit_pos[1] = cam->mat[3][1];
        cam->limit_pos[2] = cam->mat[3][2];
        cam->limit_vel[0] = 0.0f;
        cam->limit_vel[1] = 0.0f;
        cam->limit_vel[2] = 0.0f;
    }
}

/* code\game\camera.c, part 13: FirstPersonCamera (0x29420-0x298A0), a
 * register-argument static (the camera number in eax) that statics.txt
 * exports.
 *
 * It calls the register-argument statics NextPlayer (camera.22.c),
 * calc_cam_pyr, fix_radius and cam_orient_to (camera.11.c), which lie
 * outside the unit. On the Xbox the copies here give cl their conventions
 * and objfix drops them (symbols_manual.txt names them `_name`); NextPlayer's
 * (a copy, so cl sees it use ecx and edx) and cam_orient_to's only shape the
 * conventions, so other compilers call the real ones. calc_cam_pyr and fix_radius are real copies, which other compilers
 * keep as this unit's statics. A stand-in caller under the name of the asm
 * move_camera gives cl FirstPersonCamera's convention; objfix drops it. */

#include <math.h>
#include "shared/gdl_static.h"
#include "shared/objgrp.h"
#include "shared/player.h"
#include "game/camera.h"

#define PI 3.141592654

float AddAngle(float a, float b);
float SubAngle(float a, float b);
float get_pitch(float *a, float *b);
float get_yaw(float *a, float *b);
float FixAngle(float a);
float SlowNormalVector(float *v);
void CreateYPRMatrix(float (*mat)[4], const float *pyr);
void WorldVector(float *bodvec, float *uvec, float (*uvs)[4]);

extern unsigned int vb_elapsed;
extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];  /* Cam */
extern int lbl_00134304;                 /* keep the look point at dist */

#pragma auto_inline(off)
#ifdef _MSC_VER
/* placeholders for the conventions only (outside the unit, dropped) */
static struct OBJGRP *NextPlayer(int num)
{
    int p = lbl_00BEB5E0[num].pn;
    struct player *pl;
    int i = 4;

    do {
        pl = &players[p];
        if (pl->state == 1 || pl->state == 4) {
            lbl_00BEB5E0[num].pn = p;
            return &pl->objgrp;
        }
        if (++p >= 4)
            p = 0;
    } while (--i > 0);
    return 0;
}

static void cam_orient_to(int num, float *target)
{
    lbl_00BEB5E0[num].pyr[0] = target[0];
}
#else
struct OBJGRP *NextPlayer(int num);
void cam_orient_to(int num, float *target);
#endif

static void fix_radius(float *pos, float *look, float dist)
{
    float v[3];

    v[0] = look[0] - pos[0];
    v[1] = look[1] - pos[1];
    v[2] = look[2] - pos[2];
    SlowNormalVector(v);
    look[0] = v[0] * dist + pos[0];
    look[1] = v[1] * dist + pos[1];
    look[2] = v[2] * dist + pos[2];
}

static void calc_cam_pyr(int num, float *target)
{
    struct CAMERA *c = &lbl_00BEB5E0[num];

    c->pyr[0] = get_pitch(c->wpos, target);
    c->pyr[1] = get_yaw(c->wpos, target);
}

GDL_STATIC void FirstPersonCamera(int num)
{
    struct CAMERA *c = &lbl_00BEB5E0[num];
    int first = c->camobj ? 0 : -1;
    struct OBJGRP *obj;
    float yaw, step, len, diff, pitch, dz;
    float mat[4][4];
    float v[3], d[3];

    obj = c->camobj = NextPlayer(0);
    if (obj == 0 || obj->node == 0)
        return;
    if (first)
        c->trans_mode = 0;
    yaw = atan2(obj->worldmat[2][0], obj->worldmat[2][2]);

    switch (c->trans_mode) {
    case 0:
        c->pyr[0] = 0;
        c->pyr[1] = yaw;
        c->pyr[2] = 0;
        c->trans_mode = 1;
    case 1:
        c->attn[0] = obj->attn_pos[0];
        c->attn[1] = obj->attn_pos[1];
        c->attn[2] = dz = obj->attn_pos[2];
        d[0] = c->attn[0] - c->wpos[0];
        d[1] = c->attn[1] - c->wpos[1];
        dz -= c->wpos[2];
        v[0] = d[0];
        v[1] = d[1];
        len = dz * dz;
        len += d[1] * d[1];
        len = sqrt(len + d[0] * d[0]);
        v[2] = dz;
        if (len >= 1.0) {
            if (len >= 15.0)
                len = 15.0f;
            len = 1.0 / len;
            v[0] = d[0] * len;
            v[1] = d[1] * len;
            v[2] = dz * len;
            c->wpos[0] += v[0];
            c->wpos[1] += v[1];
            c->wpos[2] += v[2];
            v[0] = c->wpos[0] - c->attn[0];
            v[1] = c->wpos[1] - c->attn[1];
            v[2] = c->wpos[2] - c->attn[2];
            c->radius = sqrt(v[2] * v[2] + v[1] * v[1] + v[0] * v[0]);
            calc_cam_pyr(num, c->attn);
            cam_orient_to(num, c->attn);
        } else {
            c->pyr[1] = AddAngle(c->pyr[1], 3.141592654f);
            c->radius = 15.0f;
            lbl_00134304 = 1;
            c->trans_mode++;
        }
        break;
    case 2:
        pitch = c->pyr[0];
        if (pitch != 0.0) {
            step = vb_elapsed * 0.05;
            if (pitch < 0) {
                c->pyr[0] = AddAngle(c->pyr[0], step);
                if (c->pyr[0] >= 0.0)
                    c->pyr[0] = 0;
            } else {
                c->pyr[0] = SubAngle(c->pyr[0], step);
                if (c->pyr[0] <= 0.0)
                    c->pyr[0] = 0;
            }
        }
        diff = FixAngle(c->pyr[1] - yaw);
        if (diff != 0.0) {
            step = vb_elapsed * (2.0 * PI / 180.0);
            if (diff < 0) {
                c->pyr[1] = AddAngle(c->pyr[1], step);
                if (FixAngle(c->pyr[1] - yaw) >= 0.0)
                    c->pyr[1] = yaw;
            } else {
                c->pyr[1] = SubAngle(c->pyr[1], step);
                if (FixAngle(c->pyr[1] - yaw) <= 0.0)
                    c->pyr[1] = yaw;
            }
        }
        if (c->pyr[0] == 0.0 && c->pyr[1] == yaw)
            c->trans_mode = -1;
        break;
    default:
        c->pyr[1] = yaw;
        c->pyr[2] = 0;
        break;
    }

    if (c->trans_mode == 1)
        return;
    c->wpos[0] = c->camobj->attn_pos[0];
    c->wpos[1] = c->camobj->attn_pos[1];
    c->wpos[2] = c->camobj->attn_pos[2];
    CreateYPRMatrix(mat, c->pyr);
    d[0] = 0;
    d[1] = 0;
    d[2] = c->radius;
    WorldVector(d, v, mat);
    c->attn[0] = v[0] + c->wpos[0];
    c->attn[1] = v[1] + c->wpos[1];
    c->attn[2] = v[2] + c->wpos[2];
    if (lbl_00134304)
        fix_radius(c->wpos, c->attn, c->radius);
    cam_orient_to(num, c->attn);
}
#pragma auto_inline(on)

#ifdef _MSC_VER
void move_camera(int num)
{
    FirstPersonCamera(num);
}
#endif

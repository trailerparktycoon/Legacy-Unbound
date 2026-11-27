/* code\game\camera.c, part 7b: MoveCam_flyby_mode (0x26220-0x269CA), the
 * attract-mode flyby camera, a non-matching unit (nonmatching.txt). It is a
 * register-argument static (the camera number in eax); statics.txt exports
 * it, and a stand-in caller at the end, under the name of the asm do_camera,
 * gives cl the convention (objfix drops it).
 *
 * MoveCam_flyby_mode now differs from the original in two places only
 * (camera-31 retry): the original pushes esi and edi at entry, where cl
 * pushes them after the two early exits, and case 0 has one fxch more
 * before the radius subtraction. Both look like the compiler version.
 *
 * The matrix local is float[4][4], as the PDB's XYxform is: CreateYPRMatrix
 * writes all four rows, and a float[3][4] let it store 1.0f past the frame
 * (on aarch64 into move_camera's saved link register).
 *
 * fix_radius, att_rotate_camera and att_dest_pyr lie outside the unit. On
 * the Xbox the copies here only give cl their conventions and objfix drops
 * them (symbols_manual.txt names them `_name`); att_rotate_camera's and
 * att_dest_pyr's are placeholders, so other compilers call the real ones
 * (camera.7.c, camera.6.c) instead. */

#include <math.h>
#include "shared/gdl_int.h"
#include "shared/gdl_static.h"
#include "game/camera.h"
#include "game/newcam.h"

#define PI 3.141592654
#define PI2 6.283185308

void CreateYPRMatrix(float (*mat)[4], const float *pyr);
void WorldVector(float *bodvec, float *uvec, float (*uvs)[4]);
float SlowNormalVector(float *v);

extern unsigned int vb_elapsed;
extern float SPF;
extern unsigned int lbl_00BEDBDC;

extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];  /* Cam */
extern float lbl_00BEBF9C;                   /* dest_pitch */
extern int lbl_00BEC010;                     /* the nearest transmitter */
extern int lbl_00BEBFE0;                     /* the next nearest */

extern float lbl_00134270;                   /* att_unit_dp */
extern float lbl_0013428C;                   /* ady */
extern float lbl_00134294;                   /* default_pitch */
extern float lbl_001342A0;                   /* att_move_yaw_vel */
extern float lbl_001342E0;                   /* gravity */
extern float lbl_001342F0;                   /* att_move_pitch */
extern int lbl_00134304;
extern int lbl_00134308;                     /* attract_cam_mode */
extern float lbl_00134324;                   /* att_move_pitch_vel */
extern float lbl_00134360;                   /* att_move_yaw */
extern float lbl_00134368;                   /* adp */
extern int lbl_0013436C;                     /* attract_timer */

#define Cam lbl_00BEB5E0
#define att_unit_dp lbl_00134270
#define default_pitch lbl_00134294
#define dest_pitch lbl_00BEBF9C
#define attract_timer lbl_0013436C
#define att_move_pitch lbl_001342F0
#define att_move_pitch_vel lbl_00134324
#define att_move_yaw lbl_00134360
#define att_move_yaw_vel lbl_001342A0
#define adp lbl_00134368
#define ady lbl_0013428C
#define gravity lbl_001342E0

#define WRAP(a) ((a) > PI ? (a) - PI2 : (a) <= -PI ? (a) + PI2 : (a))
#define STEP 0.0008726646261111113
#define LIM 0.008726646261111111

#pragma auto_inline(off)
/* camera.c's fix_radius (0x22DF0): a copy for its convention, dropped on the
 * Xbox; other compilers keep it as this unit's own static. */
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

#ifdef _MSC_VER
/* placeholders for the conventions only (outside the unit, dropped). They
 * call out, as the real ones do, so that cl reloads vb_elapsed after them. */
static void att_rotate_camera(int num)
{
    SlowNormalVector(Cam[num].pyr);
}

static void att_dest_pyr(int num)
{
    SlowNormalVector(Cam[num].attn);
}
#else
void att_rotate_camera(int num);
void att_dest_pyr(int num);
#endif

/* Hovers the attract camera along the transmitters. */
GDL_STATIC void MoveCam_flyby_mode(int num)
{
    struct CAMERA *c = &Cam[num];
    float svec[3];
    float v[3];
    float pyr[3];
    float mat[4][4];                 /* XYxform: CreateYPRMatrix writes all 16 */
    float sp, step, d, r;
    int t1, t2, damp;

    if (num != 0)
        return;
    c->vel[0] = 0.0f;
    c->vel[1] = 0.0f;
    c->vel[2] = 0.0f;
    c->avel[0] = 0.0f;
    c->avel[1] = 0.0f;
    c->avel[2] = 0.0f;
    if (c->mode < 2)
        return;
    switch (lbl_00134308) {
    case 0:
        d = vb_elapsed * 0.2;
        lbl_00134304 = 1;
        r = c->radius;
        c->radius = r - (r - c->num1) * (double)vb_elapsed * 0.00833333;
        sp = -d;
        c->vel[0] = sp;
        if (c->wpos[1] < c->num2)
            c->vel[1] = d * 0.1;
        else if (c->wpos[1] > c->num3)
            c->vel[1] = sp * 0.1;
        break;
    case 1:
        c->pyr[1] += vb_elapsed * 0.0026179938783333335;
        c->pyr[1] = WRAP(c->pyr[1]);
        svec[0] = 0.0f;
        svec[1] = 0.0f;
        svec[2] = c->radius;
        CreateYPRMatrix(mat, c->pyr);
        WorldVector(svec, v, mat);
        c->attn[0] = v[0] + c->wpos[0];
        c->attn[1] = v[1] + c->wpos[1];
        c->attn[2] = v[2] + c->wpos[2];
        fix_radius(c->wpos, c->attn, c->radius);
        break;
    default:
        sp = vb_elapsed * 0.2;
        c->pyr[0] = -c->pyr[0];
        att_rotate_camera(0);
        c->pyr[0] = -c->pyr[0];
        att_dest_pyr(0);
        t1 = lbl_00BEC010;
        t2 = lbl_00BEBFE0;
        if (t1 != t2) {
            v[0] = Transmitters[t1].pos[0] - c->wpos[0];
            v[1] = Transmitters[t1].pos[1] - c->wpos[1];
            v[2] = Transmitters[t1].pos[2] - c->wpos[2];
            v[0] = gravity * v[0];
            v[1] = gravity * v[1];
            v[2] = gravity * v[2];
            svec[0] = Transmitters[t2].pos[0] - c->wpos[0];
            svec[1] = Transmitters[t2].pos[1] - c->wpos[1];
            svec[2] = Transmitters[t2].pos[2] - c->wpos[2];
            svec[0] *= 1.0 - gravity;
            svec[1] *= 1.0 - gravity;
            svec[2] *= 1.0 - gravity;
            v[0] += svec[0];
            v[1] += svec[1];
            v[2] += svec[2];
        } else {
            v[0] = 0.0f;
            v[1] = 0.0f;
            v[2] = 0.0f;
            lbl_00BEDBDC += vb_elapsed;
        }
        if ((float)sqrt(v[2] * v[2] + v[1] * v[1] + v[0] * v[0]) >= 4.0 ||
            t1 != t2) {
            damp = 0;
            if (att_move_pitch < adp) {
                if (att_move_pitch_vel < LIM)
                    att_move_pitch_vel += STEP;
                att_move_pitch += vb_elapsed * att_move_pitch_vel;
                if (att_move_pitch >= adp)
                    damp = 1;
            } else if (att_move_pitch > adp) {
                if (att_move_pitch_vel > -LIM)
                    att_move_pitch_vel -= STEP;
                att_move_pitch += vb_elapsed * att_move_pitch_vel;
                if (att_move_pitch <= adp)
                    damp = 1;
            } else {
                damp = 1;
            }
            if (damp) {
                if (att_move_pitch_vel > 0.0)
                    att_move_pitch_vel -= STEP;
                else if (att_move_pitch_vel < 0.0)
                    att_move_pitch_vel += STEP;
            }
            d = ady - att_move_yaw;
            d = WRAP(d);
            step = vb_elapsed * att_move_yaw_vel;
            damp = 0;
            if (d > 0.0f) {
                if (att_move_yaw_vel < LIM)
                    att_move_yaw_vel += STEP;
                if (step >= 0.0f && d <= step)
                    damp = 1;
            } else if (d < 0.0f) {
                if (att_move_yaw_vel > -LIM)
                    att_move_yaw_vel -= STEP;
                if (step <= 0.0f && d >= step)
                    damp = 1;
            } else {
                damp = 1;
            }
            if (damp) {
                if (att_move_yaw_vel > 0.0f)
                    att_move_yaw_vel -= STEP;
                else if (att_move_yaw_vel < 0.0f)
                    att_move_yaw_vel += STEP;
            }
            att_move_yaw = step + att_move_yaw;
            att_move_yaw = WRAP(att_move_yaw);
            pyr[0] = att_move_pitch;
            pyr[1] = att_move_yaw + PI > PI ? att_move_yaw + PI - PI2 :
                     att_move_yaw + PI <= -PI ? att_move_yaw + (PI + PI2) :
                     att_move_yaw + PI;
            pyr[2] = 0.0f;
            CreateYPRMatrix(mat, pyr);
            svec[0] = 0.0f;
            svec[1] = 0.0f;
            svec[2] = sp;
            WorldVector(svec, v, mat);
            c->wpos[0] += v[0];
            c->wpos[1] += v[1];
            c->wpos[2] += v[2];
        }
        c->pyr_delta[0] = 0.0f;
        c->pyr_delta[1] = 0.0f;
        c->pyr_delta[2] = 0.0f;
        step = vb_elapsed * att_unit_dp;
        if (dest_pitch - default_pitch > 0.0f) {
            default_pitch += step;
            if (dest_pitch <= default_pitch)
                default_pitch = dest_pitch;
        } else {
            default_pitch -= step;
            if (dest_pitch >= default_pitch)
                default_pitch = dest_pitch;
        }
        c->pyr[0] = default_pitch;
        CreateYPRMatrix(mat, c->pyr);
        svec[0] = 0.0f;
        svec[1] = 0.0f;
        svec[2] = c->radius;
        WorldVector(svec, v, mat);
        c->attn[0] = v[0] + c->wpos[0];
        c->attn[1] = v[1] + c->wpos[1];
        c->attn[2] = v[2] + c->wpos[2];
        fix_radius(c->wpos, c->attn, c->radius);
        return;
    }
    attract_timer -= vb_elapsed;
    if (attract_timer <= 0)
        lbl_00BEDBDC += vb_elapsed;
}
#pragma auto_inline(on)

/* stand-in for the asm caller, under the name of the asm do_camera, so that
 * objfix drops it. */
#ifdef _MSC_VER
int do_camera(int num)
{
    MoveCam_flyby_mode(num);
    return 0;
}
#endif

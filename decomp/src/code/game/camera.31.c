/* code\game\camera.c, part 31: MoveCam_hstable and cam_turn (0x269D0-0x26B3E).
 * MoveCam_hstable is a register-argument static (the camera number in ecx)
 * that statics.txt exports for the asm caller; a stand-in caller under the
 * name of the asm do_camera (as in camera.6.c; objfix drops it) gives cl the
 * convention. It calls the register-argument static fix_radius, which lies
 * outside the unit: the copy here gives cl its convention and objfix drops
 * it. MoveCam_flyby_mode before them is parked (draft under #if 0). */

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
/* copies for the call conventions only (outside the unit) */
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

#if 0
/* MoveCam_flyby_mode (0x26220-0x269CA) is parked: this draft is 1936 of
 * 1962 bytes. The logic follows the asm, but the layout differs: the original
 * keeps zero in ebp and vb_elapsed in edi (cl uses ecx and ebp), builds the
 * blend vector with a different temporary order. att_rotate_camera and
 * att_dest_pyr are the copies that give cl their eax convention. */
static void att_rotate_camera(int num)
{
    Cam[num].pyr[1] += 1.0f;
    Cam[num].pyr[0] += 2.0f;
}

static void att_dest_pyr(int num)
{
    Cam[num].pyr[2] += 3.0f;
}

/* Hovers the attract camera along the transmitters. */
static void MoveCam_flyby_mode(int num)
{
    struct CAMERA *c = &Cam[num];
    float svec[3];
    float v[3];
    float pyr[3];
    float mat[4][4];                 /* XYxform: CreateYPRMatrix writes all 16 */
    float sp, step, d, t;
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
        t = vb_elapsed * 0.2;
        lbl_00134304 = 1;
        c->radius -= (c->radius - c->num1) * vb_elapsed * 0.00833333;
        c->vel[0] = -t;
        if (c->wpos[1] < c->num2)
            c->vel[1] = t * 0.1;
        else if (c->wpos[1] > c->num3)
            c->vel[1] = -t * 0.1;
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
            float w[3];

            v[0] = gravity * (Transmitters[t1].pos[0] - c->wpos[0]);
            v[1] = gravity * (Transmitters[t1].pos[1] - c->wpos[1]);
            v[2] = gravity * (Transmitters[t1].pos[2] - c->wpos[2]);
            w[0] = (Transmitters[t2].pos[0] - c->wpos[0]) * (1.0 - gravity);
            w[1] = (Transmitters[t2].pos[1] - c->wpos[1]) * (1.0 - gravity);
            w[2] = (Transmitters[t2].pos[2] - c->wpos[2]) * (1.0 - gravity);
            v[0] += w[0];
            v[1] += w[1];
            v[2] += w[2];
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
                if (att_move_yaw_vel > 0.0)
                    att_move_yaw_vel -= STEP;
                else if (att_move_yaw_vel < 0.0)
                    att_move_yaw_vel += STEP;
            }
            att_move_yaw = step + att_move_yaw;
            att_move_yaw = WRAP(att_move_yaw);
            pyr[0] = att_move_pitch;
            pyr[1] = WRAP(att_move_yaw + PI);
            pyr[2] = 0.0f;
            svec[0] = 0.0f;
            svec[1] = 0.0f;
            svec[2] = sp;
            CreateYPRMatrix(mat, pyr);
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
        svec[0] = 0.0f;
        svec[1] = 0.0f;
        svec[2] = c->radius;
        CreateYPRMatrix(mat, c->pyr);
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

#endif

GDL_STATIC void MoveCam_hstable(int num)
{
    struct CAMERA *c = &Cam[num];
    float dx, dy, dz, r;

    if (num == 0) {
        dx = c->wpos[0] - c->attn[0];
        dy = c->wpos[1] - c->attn[1];
        dz = c->wpos[2] - c->attn[2];
        r = sqrt(dx * dx + dy * dy + dz * dz) + SPF * 2.0f;
        c->radius = r;
        fix_radius(c->attn, c->wpos, r);
    }
}
#pragma auto_inline(on)

/* Turns from toward to by at most one degree a tick. */
float cam_turn(float from, float to)
{
    float d, step, res;
    int done = 0, sign;

    d = to - from;
    if (d > PI)
        d -= PI2;
    else if (d <= -PI)
        d += PI2;
    if (fabs(d) <= 0.017453292522222223) {
        done = 1;
    } else {
        step = vb_elapsed * 0.017453292522222223;
        if (d >= 0.0f) {
            if (d <= step)
                done = 1;
            sign = 1;
        } else {
            if (d >= -step)
                done = 1;
            sign = -1;
        }
    }
    if (!done && sign > 0)
        res = from + step;
    else if (done)
        res = to;
    else
        res = from - step;
    if (res > PI)
        res -= PI2;
    else if (res <= -PI)
        res += PI2;
    return res;
}

/* stand-in for the asm callers, under the name of the asm do_camera, so that
 * objfix drops it (as in camera.6.c). */
#ifdef _MSC_VER
int do_camera(int num)
{
    MoveCam_hstable(num);
    return 0;
}
#else
void do_camera(void);
#endif

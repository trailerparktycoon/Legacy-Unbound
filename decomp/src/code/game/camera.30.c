/* code\game\camera.c, part 30: att_receive_yaw (0x25A50-0x25F86), a
 * register-argument static (the camera number in eax) that statics.txt
 * exports for the asm callers. A stand-in caller under the name of the asm
 * do_camera (as in camera.29.c; objfix drops it) gives cl the convention.
 * camera.17.c keeps its own copy for the 64-bit builds.
 *
 * Non-matching (nonmatching.txt), same logic. The loop writes the two
 * nearest-transmitter globals directly, as the original does: cl then keeps
 * them in esi/ebp across the loop, stores them back after it, and reloads the
 * second one after PointLineColl, like the original (which uses esi/ebx).
 * Only allocation is left: cl holds c_ptr in ebx (the original uses ebp),
 * caches yd1 on the x87 stack in the loop, bases the loop pointer at pos[2]
 * rather than pos, swaps the mindist1/mindist2 slots, and gives c_ptr its own
 * slot where the original shares it with yd and inv, so the frame is 0x34,
 * not 0x30. Declaration order doesn't change the layout. The distances are
 * written with difference temporaries (dist3), which gives the original's
 * x, y, z load order. old0 and old1 are the PDB's names. */

#include <math.h>
#include "shared/gdl_int.h"
#include "shared/gdl_static.h"
#include "game/camera.h"
#include "game/newcam.h"

#define PI 3.141592654
#define PI2 6.283185308

float PointLineColl(float *pt, float *linea, float *lineb, float *colpt);

extern unsigned int vb_elapsed;
extern int lbl_00BD4994;                     /* NumTransmitters */
extern unsigned int lbl_00BEDBDC;

extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];  /* Cam */
extern int lbl_00BEBFA4;                     /* current_transmitter */
extern float lbl_00BEBF9C;                   /* dest_pitch */
extern float lbl_00BEB5BC;                   /* yaw_dest */
extern int lbl_00BEC010;                     /* the nearest transmitter */
extern int lbl_00BEBFE0;                     /* the next nearest */

extern float lbl_00134270;                   /* att_unit_dp */
extern int lbl_00134284;                     /* rot_dir */
extern float lbl_00134294;                   /* default_pitch */
extern float lbl_001342B4;                   /* att_unit_dy */
extern float lbl_001342D8;                   /* att_unit_dy_old */
extern float lbl_001342E0;                   /* gravity */
extern int lbl_001342EC;                     /* pitch_dir */
extern float lbl_001342F8;                   /* att_unit_dp_old */

#define Cam lbl_00BEB5E0
#define NumTransmitters lbl_00BD4994
#define att_unit_dp lbl_00134270
#define att_unit_dp_old lbl_001342F8
#define att_unit_dy lbl_001342B4
#define att_unit_dy_old lbl_001342D8
#define default_pitch lbl_00134294
#define dest_pitch lbl_00BEBF9C
#define yaw_dest lbl_00BEB5BC
#define current_transmitter lbl_00BEBFA4
#define rot_dir lbl_00134284

static __inline float dist3(float *a, float *b)
{
    float dx = a[0] - b[0];
    float dy = a[1] - b[1];
    float dz = a[2] - b[2];

    return (float)sqrt(dx * dx + dy * dy + dz * dz);
}

#define DIST3(a, b) dist3(a, b)

#pragma auto_inline(off)
/* Points the attract camera between the two nearest attract transmitters. */
GDL_STATIC void att_receive_yaw(int num)
{
    float ptemp[3];
    int old1, old0;
    struct CAMERA *c_ptr;
    float yd2, yd1, pd2, pd1;
    float mindist2, mindist1;
    int i, found;
    float d, ratio, yd, inv;
    struct TRANSMITTER *tr1, *tr2;

    c_ptr = &Cam[num];
    old0 = current_transmitter;
    found = 0;
    mindist1 = 100000.0f;
    mindist2 = 100000.0f;
    yd1 = 0;
    yd2 = 0;
    pd1 = 0;
    pd2 = 0;
    old1 = lbl_00BEC010;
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
            lbl_00BEBFE0 = lbl_00BEC010;
            lbl_00BEC010 = i;
            found++;
        } else if (d < mindist2) {
            mindist2 = d;
            yd2 = Transmitters[i].pyr[1];
            pd2 = Transmitters[i].pyr[0];
            lbl_00BEBFE0 = i;
            found++;
        }
    }
    if (found == 1) {
        lbl_00BEBFE0 = lbl_00BEC010;
        mindist2 = mindist1;
        yd2 = yd1;
        pd2 = pd1;
    } else if (found == 0) {
        goto done;
    }
    tr1 = &Transmitters[lbl_00BEC010];
    tr2 = &Transmitters[lbl_00BEBFE0];
    if (found == 1 || (mindist2 += mindist1) == 0.0) {
        lbl_00BEDBDC += vb_elapsed;
        return;
    }
    PointLineColl(c_ptr->wpos, tr1->pos, tr2->pos, ptemp);
    d = DIST3(tr1->pos, tr2->pos);
    ratio = DIST3(tr1->pos, ptemp) / d;
    lbl_001342E0 = mindist1 / mindist2;
    if (lbl_001342E0 >= 0.3)
        lbl_001342E0 = 1.0f;
    else if (lbl_001342E0 >= 0.2)
        lbl_001342E0 = 1.0 - (lbl_001342E0 - 0.3) * 8.0;
    if (ratio <= 0.5) {
        yaw_dest = yd1;
        dest_pitch = pd1;
        current_transmitter = lbl_00BEC010;
        if (dest_pitch > default_pitch)
            lbl_001342EC = 1;
        else
            lbl_001342EC = -1;
    } else if (ratio > 0.5) {
        dest_pitch = pd2;
        yaw_dest = yd2;
        current_transmitter = lbl_00BEBFE0;
        if (dest_pitch > default_pitch)
            lbl_001342EC = 1;
        else
            lbl_001342EC = -1;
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
    if (old0 == current_transmitter)
        goto done;
    d = DIST3(c_ptr->wpos, Transmitters[current_transmitter].pos) * 5.0f;
    if (d != 0.0) {
        if (d < 1.0)
            d = 1.0f;
        if (yd > PI)
            yd = PI2 - yd;
        inv = 1.0f / d;
        att_unit_dy = (float)fabs(inv * yd);
        if (att_unit_dy >= 0.010471975513333334)
            att_unit_dy = 0.010471975513333334;
        if (fabs(att_unit_dy - att_unit_dy_old) >= 0.0008726646261111113) {
            if (att_unit_dy > att_unit_dy_old)
                att_unit_dy = att_unit_dy_old + 0.0008726646261111113;
            else
                att_unit_dy = att_unit_dy_old - 0.0008726646261111113;
        }
        att_unit_dp = (float)fabs((dest_pitch - default_pitch) * inv);
        if (att_unit_dp >= 0.006283185308)
            att_unit_dp = 0.006283185308;
        if (fabs(att_unit_dp - att_unit_dp_old) >= 0.0005235987756666666) {
            if (att_unit_dp > att_unit_dp_old)
                att_unit_dp = att_unit_dp_old + 0.0005235987756666666;
            else
                att_unit_dp = att_unit_dp_old - 0.0005235987756666666;
        }
        att_unit_dp_old = att_unit_dp;
        att_unit_dy_old = att_unit_dy;
    } else {
        att_unit_dy = 0.0f;
        att_unit_dy_old = 0.0f;
        att_unit_dp = 0.0f;
        att_unit_dp_old = 0.0f;
    }
done:
    if (old1 >= 0 && old1 == lbl_00BEBFE0)
        Transmitters[old1].active = 0;
}
#pragma auto_inline(on)

/* stand-in for the asm callers, under the name of the asm do_camera, so that
 * objfix drops it (as in camera.29.c). */
#ifdef _MSC_VER
int do_camera(int num)
{
    att_receive_yaw(num);
    att_receive_yaw(num + 1);
    return 0;
}
#else
void do_camera(void);
#endif

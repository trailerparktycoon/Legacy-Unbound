/* code\game\camera.c, twenty-sixth part: fix_radius, set_camera_mode and
 * ProcCamera (0x22DF0-0x22FBB), register-argument statics (fix_radius takes
 * pos1 in edi and pos2 in esi, set_camera_mode the camera number in ecx, the
 * mode in esi and the atn in edi, ProcCamera the camera number in ebx) that
 * statics.txt exports for the asm callers. A stand-in caller at the end,
 * under the name of the asm CopyCam, gives cl the convention; objfix drops it.
 * The matching camera-26 result. */

#include "shared/gdl_static.h"
#include "game/camera.h"

extern int help;
extern int paused;
extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];  /* Cam */
extern float lbl_00BEB5C0[3];                /* SuperWpos */

float SlowNormalVector(float *v);
void CreateYPRMatrix(float (*mat)[4], const float *pyr);
void WorldVector(float *bodvec, float *uvec, float (*uvs)[4]);

#ifdef _MSC_VER
#pragma auto_inline(off)
#endif
GDL_STATIC void fix_radius(float *pos1, float *pos2, float rad)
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

GDL_STATIC int set_camera_mode(int num, int c, int a)
{
    struct CAMERA *cam = &lbl_00BEB5E0[num];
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

GDL_STATIC void ProcCamera(int num, int supervisor_on)
{
    struct CAMERA *cam = &lbl_00BEB5E0[num];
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
#ifdef _MSC_VER
#pragma auto_inline(on)
#endif

#ifdef _MSC_VER
int CopyCam(int num, float *a, float *b)
{
    fix_radius(a, b, 1.0f);
    ProcCamera(num, 1);
    return set_camera_mode(num, 2, 1);
}
#endif

/* code\mb\mb_window.c */

#include "mb/mb_window.h"
#include "mb/mb_pbview.h"
#include "mb/mb_objects.h"

double sin(double);
double cos(double);
double tan(double);
double atan(double);
#pragma intrinsic(sin, cos, tan, atan)

void CopyMat4(float (*src)[4], float (*dst)[4]);
void WorldVector(float *bodvec, float *uvec, float (*uvs)[4]);
void MBCameraUpdate(float *pos, float (*uvs)[4]);

/* MboxWinPtr; pb_tree.c names it by address too. */
extern window *lbl_00B891C4;
extern window MboxWindow[4];
extern MBGLOBAL MboxGlobal;
extern float lbl_0014E320[4];
extern float unitmat[4][4];
extern int video_width;
extern int video_frame_height;

window *MBWindowInit(float hang, float vang);
void MBWindowSetAng(float hang, float vang);
void MBWindowProjection(float view_angle_horiz, float aspect);
void MBWindowViewport(float left, float right, float top, float bottom);
void BodyVector(float *uvec, float *bodvec, float (*uvs)[4]);
/* MBWindowProjection's aspect argument; unnamed .data float. */
extern float lbl_0012E1EC;

/* MBWindowSetAng is mb_window.1a.c. */
#if 0 /* parked, see docs/matching.md */
}
#endif
/* MBWindowInit is in mb_window.2.c (non-matching). */

/* MBWindowSetHang is mb_window.1b.c. */
void MBWindowProject(float *point, float (*mat)[4], float *body, short *screen)
{
    float tmp[3];
    float scrn[2];
    float bdy[3];
    window *w = lbl_00B891C4;
    float r;

    tmp[0] = point[0] - mat[3][0];
    tmp[1] = point[1] - mat[3][1];
    tmp[2] = point[2] - mat[3][2];
    BodyVector(tmp, bdy, mat);
    if (bdy[2] < 3.0)
        bdy[2] = 3.0f;
    r = 1.0 / bdy[2];
    scrn[0] = bdy[0] * w->wwidth * r + w->hcenter;
    scrn[1] = bdy[1] * w->wheight * r + w->vcenter;
    screen[0] = (short)(scrn[0] < -32767.0 ? -32767.0 :
                        scrn[0] > 32767.0 ? 32767.0 : scrn[0]);
    screen[1] = (short)(scrn[1] < -32767.0 ? -32767.0 :
                        scrn[1] > 32767.0 ? 32767.0 : scrn[1]);
    if (body) {
        body[0] = bdy[0];
        body[1] = bdy[1];
        body[2] = bdy[2];
    }
}

void MBWindowTo3D(short *screen, float (*mat)[4], float zdist, float *point)
{
    float tmp[3];
    float bvec[3];
    window *w = lbl_00B891C4;

    if (!mat)
        mat = w->worldcammat;
    bvec[0] = (screen[0] - w->hcenter) / w->wwidth * zdist;
    bvec[1] = (float)((screen[1] - w->vcenter) * zdist) / w->wheight;
    bvec[2] = zdist;
    WorldVector(bvec, tmp, mat);
    point[0] = tmp[0] + mat[3][0];
    point[1] = tmp[1] + mat[3][1];
    point[2] = tmp[2] + mat[3][2];
}

void MBInitWindows(void)
{
    int i;

    MboxGlobal.ZoomX = 0;
    MboxGlobal.ZoomY = 0;
    for (i = 0; i < 4; i++) {
        lbl_00B891C4 = &MboxWindow[i];
        lbl_00B891C4->widx = i;
        lbl_00B891C4->active = 0;
        MBWindowInit(0.785398185f, 0.589048624f);
        MBCameraUpdate(lbl_0014E320, unitmat);
    }
    lbl_00B891C4 = &MboxWindow[0];
    MboxWindow[0].active = 1;
}

/* MBWindowSetRegion is mb_window.3.c. */

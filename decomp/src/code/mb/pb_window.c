/* code\mb\pb_window.c: the current window's viewport, projection and
 * camera. */
#include "mb/pb_window.h"

void OptMathNormalizeXYZ(float *vOut, float *vIn);
void OptMathCameraTransMatrix3By4(float (*m)[4], float *p, float *zd, float *yd);
void sceVu0CameraMatrix(float (*m)[4], float *p, float *zd, float *yd);
void sceVu0InversMatrix(float (*m0)[4], float (*m1)[4]);

extern float CameraMatrix[4][4];

void MBWindowViewport(float left, float right, float top, float bottom)
{
    PBGLOBAL *g = pbg;

    g->cwin_p->left = left;
    g->cwin_p->right = right;
    g->cwin_p->top = top;
    g->cwin_p->bottom = bottom;
    g->cwin_p->proj_dirty = 1;
}

void MBWindowProjection(float view_angle_horiz, float aspect)
{
    PBGLOBAL *g = pbg;

    if (aspect <= 0.0f)
        aspect = 1.0f;
    g->cwin_p->aspect = aspect;
    g->cwin_p->view_angle_horiz = view_angle_horiz;
    g->cwin_p->proj_dirty = 1;
}

void MBWindowClip(float clip_width, float clip_height, float near_z, float far_z)
{
    PBGLOBAL *g = pbg;

    if (clip_width == 0.0)
        clip_width = 4095.0f;
    if (clip_height == 0.0)
        clip_height = 4095.0f;
    g->cwin_p->near_z = near_z;
    g->cwin_p->far_z = far_z;
    g->cwin_p->clip_width = clip_width;
    g->cwin_p->clip_height = clip_height;
    g->cwin_p->proj_dirty = 1;
}

void pbInitCamera(void)
{
    PBGLOBAL *g = pbg;

    g->cwin_p->cam_pos[0] = 0.0f;
    g->cwin_p->cam_pos[1] = 0.0f;
    g->cwin_p->cam_pos[2] = 0.0f;
    g->cwin_p->cam_pos[3] = 0.0f;
    g->cwin_p->cam_look[0] = 0.0f;
    g->cwin_p->cam_look[1] = 0.0f;
    g->cwin_p->cam_look[2] = -1.0f;
    g->cwin_p->cam_look[3] = 0.0f;
    g->cwin_p->cam_up[0] = 0.0f;
    g->cwin_p->cam_up[1] = 1.0f;
    g->cwin_p->cam_up[2] = 0.0f;
    g->cwin_p->cam_up[3] = 1.0f;
}

void pbCameraUpdate(float *pos, float *look)
{
    PBGLOBAL *g = pbg;

    g->cwin_p->cam_pos[0] = pos[0];
    g->cwin_p->cam_pos[1] = pos[1];
    g->cwin_p->cam_pos[2] = pos[2];
    g->cwin_p->cam_look[0] = look[0];
    g->cwin_p->cam_look[1] = look[1];
    g->cwin_p->cam_look[2] = look[2];
    g->cwin_p->cam_dirty = 1;
}

void pbCameraCalc(void)
{
    PBGLOBAL *g = pbg;

    OptMathNormalizeXYZ(g->cwin_p->cam_look, g->cwin_p->cam_look);
    sceVu0CameraMatrix(g->cwin_p->camera, g->cwin_p->cam_pos,
                       g->cwin_p->cam_look, g->cwin_p->cam_up);
    OptMathCameraTransMatrix3By4(CameraMatrix, g->cwin_p->cam_pos,
                                 g->cwin_p->cam_look, g->cwin_p->cam_up);
    sceVu0InversMatrix(g->cwin_p->icamera, g->cwin_p->camera);
    g->cwin_p->cam_dirty = 0;
}

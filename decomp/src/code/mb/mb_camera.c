/* code\mb\mb_camera.c */

#include "mb/mb_window.h"
#include "mb/mb_pbview.h"

void pbApplyMatrix(float *dst, float *v, float (*m)[4]);
void pbCameraUpdate(float *pos, float *look);
void pbProjCalc(void);
void pbCameraCalc(void);
void CopyMat3(float (*src)[4], float (*dst)[4]);

extern int pb_use_mb_camera;
extern int pb_fix_camera_hack;
extern float pb_use_cam_pos[4];
extern float pb_use_cam_uvs[4][4];

/* MBCameraUpdate is in mb_camera.2.c (non-matching). */

int MBWorldSphereClip(float *center_w, float radius)
{
    float center_v[4];
    PBGLOBAL *pbg_p = pbg;
    MBV_WINDOW *w;
    float d, v;

    pbApplyMatrix(center_v, center_w, ((MBV_WINDOW *)pbg_p->cwin_p)->camera);
    w = (MBV_WINDOW *)pbg_p->cwin_p;
    if (w->near_z - radius > center_v[2])
        return 6;
    if (radius + w->far_z < center_v[2])
        return 5;
    d = center_v[2] * w->hva_sin_x + radius;
    v = center_v[0] * w->hva_cos_x;
    if (v > d)
        return 2;
    if (v < -d)
        return 1;
    d = center_v[2] * w->hva_sin_y + radius;
    v = center_v[1] * w->hva_cos_y;
    if (v > d)
        return 3;
    if (v < -d)
        return 4;
    return 0;
}

int MBWorldSphereVisible(float *center_w, float radius)
{
    return MBWorldSphereClip(center_w, radius) == 0;
}

int MBWorldSphereVisible3(float *center_w3, float radius)
{
    float center_w[4];

    center_w[0] = center_w3[0];
    center_w[1] = center_w3[1];
    center_w[2] = center_w3[2];
    return MBWorldSphereClip(center_w, radius) == 0;
}

#define CWIN ((MBV_WINDOW *)pbg_p->cwin_p)
#define FRAME ((MBV_FRAME *)pbg_p->frame_p)

void MBWorldToScreen(float *screen, float *world)
{
    PBGLOBAL *pbg_p = pbg;
    float rw;
    float width, height;

    if (CWIN->proj_dirty || FRAME->dirty)
        pbProjCalc();
    if (CWIN->cam_dirty)
        pbCameraCalc();
    pbApplyMatrix(screen, world, CWIN->world_screen);
    rw = 1.0f / screen[3];
    width = (float)FRAME->width;
    height = (float)FRAME->height;
    screen[0] = screen[0] * rw + width * 0.5f - FRAME->center_x;
    screen[1] = screen[1] * rw + height * 0.5f - FRAME->center_y;
    screen[0] = FRAME->virtual_width / width * screen[0];
    screen[1] = FRAME->virtual_height / height * screen[1];
    screen[2] = screen[3];
    screen[3] = 1.0f;
}

/* MBScreenToWorld is in mb_camera.4.c. */

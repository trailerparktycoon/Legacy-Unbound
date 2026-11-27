/* code\mb\mb_camera.c */

#include "mb/mb_window.h"
#include "mb/mb_pbview.h"

void pbApplyMatrix(float *dst, float *v, float (*m)[4]);
void pbProjCalc(void);
void pbCameraCalc(void);

#define CWIN ((MBV_WINDOW *)pbg_p->cwin_p)
#define FRAME ((MBV_FRAME *)pbg_p->frame_p)

void MBScreenToWorld(float *world, float *screen)
{
    PBGLOBAL *pbg_p = pbg;
    float view[4];
    double x;
    float y;
    float a, b, c;

    if (CWIN->proj_dirty || FRAME->dirty)
        pbProjCalc();
    if (CWIN->cam_dirty)
        pbCameraCalc();
    view[2] = screen[2];
    y = ((float)FRAME->height / FRAME->virtual_height * screen[1] - FRAME->height * 0.5 + FRAME->center_y) * view[2];
    a = CWIN->viewport[1][1];
    b = CWIN->viewport[3][1];
    c = CWIN->projection[1][1];
    x = ((float)FRAME->width / FRAME->virtual_width * screen[0] - FRAME->width * 0.5 + FRAME->center_x) * view[2];
    x -= CWIN->viewport[3][0] * (double)view[2];
    view[0] = x / (CWIN->viewport[0][0] * CWIN->projection[0][0]);
    view[1] = (y - b * view[2]) / (a * c);
    pbApplyMatrix(world, view, CWIN->icamera);
}

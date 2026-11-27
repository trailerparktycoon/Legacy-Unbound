/* code\mb\mb_lights.c */
#include "mb/mb_pbview.h"
#include "mb/ml_lane.h"

extern char lbl_0012CB44[];          /* "Too many lights" */
extern const float lbl_00114DE0[3];  /* default direction {-0.3, -1.4, 1.0} */

float NormalVector(float *v);

#define ATTR(gp) ((MBV_ATTRIBUTE *)(gp)->attribute_p)

int MBAddLight(float *dir, float inten, float *color)
{
    PBGLOBAL *gp = pbg;
    int n = ATTR(gp)->ndlights;

    if (n >= 3) {
        Errorf(lbl_0012CB44);
        return -1;
    }
    ATTR(gp)->ndlights = n + 1;
    if (color) {
        ATTR(gp)->dlights[n].color[0] = inten * color[0];
        ATTR(gp)->dlights[n].color[1] = inten * color[1];
        ATTR(gp)->dlights[n].color[2] = inten * color[2];
    } else {
        ATTR(gp)->dlights[n].color[0] = inten;
        ATTR(gp)->dlights[n].color[1] = inten;
        ATTR(gp)->dlights[n].color[2] = inten;
    }
    if (dir) {
        ATTR(gp)->dlights[n].dir[0] = dir[0];
        ATTR(gp)->dlights[n].dir[1] = dir[1];
        ATTR(gp)->dlights[n].dir[2] = dir[2];
    } else {
        ATTR(gp)->dlights[n].dir[0] = lbl_00114DE0[0];
        ATTR(gp)->dlights[n].dir[1] = lbl_00114DE0[1];
        ATTR(gp)->dlights[n].dir[2] = lbl_00114DE0[2];
    }
    NormalVector(ATTR(gp)->dlights[n].dir);
    return n;
}

void MBInitLights(void)
{
    MBV_ATTR_P->ndlights = 0;
}

void MBSetBGColor(int r, int g, int b)
{
    PBGLOBAL *gp = pbg;

    ((MBV_FRAME *)gp->frame_p)->clear_color = (((r << 8) | g) << 8) | b;
    ((MBV_FRAME *)gp->frame_p)->dirty = 1;
}

void MBSetAmbient(float inten, float *color)
{
    PBGLOBAL *gp = pbg;

    if (color) {
        ((MBV_ATTRIBUTE *)gp->attribute_p)->amb.color[0] = inten * color[0];
        ((MBV_ATTRIBUTE *)gp->attribute_p)->amb.color[1] = inten * color[1];
        ((MBV_ATTRIBUTE *)gp->attribute_p)->amb.color[2] = inten * color[2];
    } else {
        ((MBV_ATTRIBUTE *)gp->attribute_p)->amb.color[0] = inten;
        ((MBV_ATTRIBUTE *)gp->attribute_p)->amb.color[1] = inten;
        ((MBV_ATTRIBUTE *)gp->attribute_p)->amb.color[2] = inten;
    }
}

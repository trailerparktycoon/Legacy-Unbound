/* code\mb\mb_window.c, first function: MBWindowSetAng (not matching yet; see
 * the Parked notes in docs/matching.md). Same calls and arithmetic as the
 * original; the x87 scheduling and some store orders differ. */
#include "mb/mb_window.h"
#include "mb/mb_pbview.h"
#include "mb/mb_objects.h"

double sin(double);
double cos(double);
#pragma intrinsic(sin, cos)

/* MboxWinPtr; pb_tree.c names it by address too. */
extern window *lbl_00B891C4;
extern MBGLOBAL MboxGlobal;

void MBWindowSetAng(float hang, float vang)
{
    window *w = lbl_00B891C4;
    float viewang;
    float vc;
    float c;
    float hw, hh;

    MboxGlobal.ZoomX = 0;
    MboxGlobal.ZoomY = 0;
    viewang = hang * 0.5;
    c = cos(viewang);
    w->hviewang = hang;
    w->vviewang = vang;
    w->vp_zscale = w->invunitscale;
    w->zscale = 1.0f;
    w->vp_zoffset = 0.0f;
    w->hvam = sin(viewang) / c;
    w->rhvam = 1.0 / w->hvam;
    w->hcos = c;
    viewang = vang * 0.5;
    c = cos(viewang);
    w->vvam = sin(viewang) / c;
    viewang = w->rvvam = 1.0 / w->vvam;
    w->vcos = c;
    hw = w->width * 0.5;
    w->hcenter = w->sleft + hw;
    hh = w->height * 0.5;
    vc = w->vcenter = w->sbot + hh;
    w->wwidth = w->rhvam * hw;
    w->wheight = viewang * hh;
    w->xscale = cos(hang * 0.5f) / sin(hang * 0.5f);
    w->yscale = cos(vang * 0.5f) / sin(vang * 0.5f);
    w->vp_xscale = hw;
    w->vp_xoffset = hw;
    w->vp_yscale = hh;
    w->vp_yoffset = vc;
}

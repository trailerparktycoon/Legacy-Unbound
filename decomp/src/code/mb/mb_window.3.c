/* code\mb\mb_window.c, MBWindowSetRegion (0x9E0C0-0x9E390; the six nop
 * bytes after it carry the stray name running_standalone). A non-matching
 * unit (nonmatching.txt), from the parked draft that was in mb_window.c
 * (docs/matching.md). The pbg local hoists the load above the prologue as
 * the original does; what's left is the order of the last vp_* stores. */
#include "mb/mb_window.h"
#include "mb/mb_pbview.h"
#include "mb/mb_objects.h"

/* MboxWinPtr; pb_tree.c names it by address too. */
extern window *lbl_00B891C4;

void MBWindowSetAng(float hang, float vang);
void MBWindowViewport(float left, float right, float top, float bottom);

void MBWindowSetRegion(float left, float right, float top, float bottom, float fudge)
{
    float vp_left, vp_right, vp_top, vp_bottom;
    window *w = lbl_00B891C4;
    PBGLOBAL *g = pbg;
    MBV_FRAME *frame;

    if (left == -1.0)
        left = 0.0f;
    if (right == -1.0)
        right = (float)((MBV_FRAME *)g->frame_p)->width;
    else if (right < 0.0f)
        right = ((MBV_FRAME *)g->frame_p)->width + right;
    if (top == -1.0)
        top = (float)((MBV_FRAME *)g->frame_p)->height;
    else if (top < 0.0f)
        top = ((MBV_FRAME *)g->frame_p)->height + top;
    if (bottom == -1.0)
        bottom = 0.0f;
    vp_left = left;
    vp_bottom = bottom;
    vp_right = right;
    vp_top = top;
    if (left < 0.0f)
        vp_left = 0.0f;
    if (right < 0.0f)
        vp_right = 0.0f;
    if (top < 0.0f)
        vp_top = 0.0f;
    if (bottom < 0.0f)
        vp_bottom = 0.0f;
    frame = (MBV_FRAME *)g->frame_p;
    if (vp_left > frame->width)
        vp_left = frame->width;
    if (vp_right > frame->width)
        vp_right = frame->width;
    if (vp_top > frame->height)
        vp_top = frame->height;
    if (vp_bottom > frame->height)
        vp_bottom = frame->height;
    if (vp_left < vp_right)
        vp_right = frame->width - vp_right;
    else
        vp_left = frame->width - vp_left;
    if (vp_top < vp_bottom)
        vp_bottom = frame->height - vp_bottom;
    else
        vp_top = frame->height - vp_top;
    MBWindowViewport(vp_left, vp_right, vp_top, vp_bottom);
    w->left = left - fudge;
    w->right = right + fudge;
    w->top = top + fudge * 2.0f;
    w->bot = bottom - fudge * 2.0f;
    w->sleft = left;
    w->sright = right;
    w->stop = top;
    w->sbot = bottom;
    w->width = right - left;
    w->height = top - bottom;
    MBWindowSetAng(w->hviewang, w->vviewang);
    w->vp_xscale = w->width / 2.0;
    w->vp_zscale = w->invunitscale;
    w->vp_zoffset = 0.0f;
    w->vp_yscale = w->height / 2.0;
    w->vp_xoffset = (left + right) * 0.5;
    w->vp_yoffset = (top + bottom) * 0.5;
}

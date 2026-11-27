/* code\mb\mb_window.c, MBWindowInit. Not matching (nonmatching.txt): the
 * fallback to video_width and video_frame_height loads into ecx/edx where
 * the original uses eax/ecx, and the argument pushes after it follow; the
 * rest is the same. Tried assignment orders, `!(width && height)`, a goto,
 * a frame pointer local, `#pragma optimize("a")` and ("y"). */
#include "mb/mb_window.h"
#include "mb/mb_pbview.h"
#include "mb/mb_objects.h"

void CopyMat4(float (*src)[4], float (*dst)[4]);
void MBWindowSetAng(float hang, float vang);

/* MboxWinPtr; pb_tree.c names it by address too. */
extern window *lbl_00B891C4;
extern float unitmat[4][4];
extern int video_width;
extern int video_frame_height;

window *MBWindowInit(float hang, float vang)
{
    int width = MBV_FRAME_P->width;
    int height = MBV_FRAME_P->height;
    window *w = lbl_00B891C4;
    float fw, fh;

    if (width == 0 || height == 0) {
        width = video_width;
        height = video_frame_height;
    }
    w->width = fw = (float)width;
    w->height = fh = (float)height;
    w->vp_zoffset = 0.0f;
    w->left = 0.0f;
    w->sleft = 0.0f;
    w->bot = 0.0f;
    w->sbot = 0.0f;
    w->vp_xoffset = fw * 0.5;
    w->vp_yoffset = 0.5 * fh;
    w->right = fw;
    w->sright = fw;
    w->top = fh;
    w->stop = fh;
    MBWindowSetAng(hang, vang);
    w->frontclip = 1.0f;
    w->backclip = 16776960.0f;
    w->zmod = 0;
    w->zmodfactor = 32.0f;
    w->invunitscale = 1.0f;
    w->lightmultiplier = 1.0f;
    w->lodbias = -0.5f;
    CopyMat4(unitmat, w->cammat);
    return w;
}

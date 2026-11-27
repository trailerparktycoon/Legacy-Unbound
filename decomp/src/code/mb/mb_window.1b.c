/* code\mb\mb_window.c, continued: MBWindowSetHang (not matching yet; see the
 * Parked notes in docs/matching.md). Same calls and arithmetic as the
 * original. The frame local hoists the pbg->frame_p load above the branch as
 * the original does; the register picks for pbg and the frame, a redundant
 * fxch pair the original emits and its fstp/fld of hang (we get one fst)
 * still differ. */
#include "mb/mb_window.h"
#include "mb/mb_pbview.h"

double tan(double);
double atan(double);
#pragma intrinsic(tan, atan)

/* MboxWinPtr; pb_tree.c names it by address too. */
extern window *lbl_00B891C4;
/* MBWindowProjection's aspect argument; unnamed .data float. */
extern float lbl_0012E1EC;

void MBWindowSetAng(float hang, float vang);
void MBWindowProjection(float view_angle_horiz, float aspect);

void MBWindowSetHang(float hangle)
{
    float hang;
    MBV_FRAME *frame = MBV_FRAME_P;

    if (hangle > 0.0f) {
        MBWindowSetAng(hangle, 2.0 * atan(tan(hangle * 0.5) *
            (lbl_00B891C4->height / frame->height * 0.75)));
    } else {
        hang = -hangle;
        MBWindowSetAng(hang, 2.0 * atan(tan(hang * 0.5) *
            ((float)frame->height / frame->width)));
    }
    /* MSVC folds hangle * 180.0 * (1 / pi) into one constant without the
     * cast; the original keeps both multiplies. */
    MBWindowProjection((float)(hangle * 180.0) * 0.31830988614222805, lbl_0012E1EC);
}

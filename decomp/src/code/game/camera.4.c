/* code\game\camera.c, fourth part: DecVert (0x23F60-0x23FF5). TransVert,
 * get_cam_dist, adjust_radius and cam_collide_to_all_targets after it are
 * register-argument statics and wait for a unit with their callers. */

#include <math.h>

extern float lbl_00BEC028;              /* vertical camera speed */

float DecVert(float val)
{
    if (lbl_00BEC028 > 0.0) {
        lbl_00BEC028 -= val;
        if (lbl_00BEC028 <= 0.0)
            lbl_00BEC028 = 0.0f;
    } else if (lbl_00BEC028 < 0.0) {
        lbl_00BEC028 += val;
        if (lbl_00BEC028 >= 0.0)
            lbl_00BEC028 = 0.0f;
    }
    if (fabs(lbl_00BEC028) < val)
        lbl_00BEC028 = 0.0f;
    return lbl_00BEC028;
}

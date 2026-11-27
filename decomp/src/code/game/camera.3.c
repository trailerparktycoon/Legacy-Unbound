/* code\game\camera.c, third part: _get_pitch, _get_yaw (0x23CB0-0x23DCC).
 * get_attn_pos before it, and calc_cam_pyr and TransHorz after it (static,
 * register arguments), are parked; see the commit message. */

#include <math.h>

float FixAngle(float a);

#define PI 3.141592654

float get_pitch(float *a, float *b)
{
    float d[3];
    float len;
    float pitch;

    d[0] = a[0] - b[0];
    d[1] = a[1] - b[1];
    d[2] = a[2] - b[2];
    len = (float)sqrt(d[2] * d[2] + d[0] * d[0]);
    if (len <= 0.001)
        len = 0.001f;
    pitch = (float)atan2(fabs(d[1]), len);
    if (d[1] >= 0.0)
        pitch = -pitch;
    return FixAngle(pitch);
}

float get_yaw(float *a, float *b)
{
    float dx = a[0] - b[0];
    float dz = a[2] - b[2];
    float d = (float)fabs(dz);
    float yaw;

    if (d <= 0.001)
        d = 0.001f;
    yaw = (float)atan2(fabs(dx), d);
    if (dz >= 0.0) {
        if (dx >= 0.0) {
        } else
            yaw = -yaw;
    } else if (dx >= 0.0)
        yaw = (float)(PI - yaw);
    else
        yaw = (float)(yaw + PI);
    return FixAngle(yaw);
}

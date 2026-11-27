/* code\game\camera.c, part 28: TransVert (0x24000-0x2407C), a register-
 * argument static (the offset in ecx). A stand-in caller under the name of the
 * asm do_camera (as in camera.27.c; objfix drops it) gives cl the convention;
 * statics.txt exports it for the asm callers. */

#include <math.h>

#define PI 3.141592654
#define PI2 6.283185308

extern int lbl_00BEBFEC;                 /* supervisor moving */
extern float lbl_00BEC028;               /* vertical camera speed */

#pragma auto_inline(off)
static void TransVert(float *off, float yaw)
{
    if (!(lbl_00BEC028 > 0.0))
        yaw += PI;
    if (yaw > PI)
        yaw -= PI2;
    else if (yaw <= -PI)
        yaw += PI2;
    off[0] += fabs(lbl_00BEC028) * sin(yaw);
    off[2] += fabs(lbl_00BEC028) * cos(yaw);
    lbl_00BEBFEC = 1;
}

#pragma auto_inline(on)

/* stand-in for the asm callers, under the name of the asm do_camera. */
#ifdef _MSC_VER
int do_camera(int num)
{
    float off[3];

    TransVert(off, 1.0f);
    return 0;
}
#else
void do_camera(void);
#endif

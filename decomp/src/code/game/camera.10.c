/* code\game\camera.c, tenth part: _get_screen_pos, _get_screen_text_pos. */

#include <math.h>

void MBWindowProject(float *point, float (*mat)[4], float *body, short *screen);
void MBWorldToScreen(float *screen, float *world);

struct OBJGRP;

struct cam {
    char pad00[0xF4];
    struct OBJGRP *camobj;           /* 0xF4 */
    char padF8[0x118 - 0xF8];
    struct OBJGRP *attnobj;          /* 0x118 */
    char pad11C[0x18C - 0x11C];
};

#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ > 4
/* 64-bit builds: the same layout as game/camera.h's struct CAMERA. */
#include "game/camera.h"
typedef char cam_layout_check[sizeof(struct cam) == sizeof(struct CAMERA) ? 1 : -1];
#endif

extern struct cam lbl_00BEB5E0[];        /* camera slots */

void get_screen_pos(int num, float *x, float *y, float *point)
{
    short scr[2];

    MBWindowProject(point, (float (*)[4])((char *)&lbl_00BEB5E0[num] + 4), 0, scr);
    *x = (float)scr[0];
    *y = (float)scr[1];
}

void get_screen_text_pos(int num, int *x, int *y, float *attnpos)
{
    float s[4];

    MBWorldToScreen(s, attnpos);
    *x = (int)s[0];
    *y = (int)s[1];
}

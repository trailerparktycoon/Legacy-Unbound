/* code\game\camera.c, eighth part: calc_wsel_pos (0x26B40-0x26C34), the
 * only one of camera-08's functions that can link on its own. Parked:
 * MoveCam_flyby_mode and MoveCam_hstable call the register-argument statics
 * att_rotate_camera, att_dest_pyr and fix_radius (they wait for the unit
 * holding their callers); cam_turn's tail layout (cur+step arm, shared
 * return-dest block, cur-step arm) was not reproduced by any if/else, goto
 * or ternary spelling. turn_wsel_cam and MoveCam_worldsel match (draft
 * below under #if 0, with a caller of MoveCam_worldsel in the unit and
 * __declspec(noinline) to keep its eax argument) but are register-argument
 * statics called from asm outside the unit, and a C static is not exported
 * to the link. */

#include <math.h>

#define PI 3.141592654

extern unsigned int vb_elapsed;
extern int game_mode;

/* camera slot fields used here (0x18C bytes each) */
struct OBJGRP;

struct cam {
    char pad00[0x64];
    float pos[3];                    /* 0x64 */
    char pad70[0xA8 - 0x70];
    float yaw;                       /* 0xA8 */
    char padAC[0xC4 - 0xAC];
    float dist;                      /* 0xC4 */
    char padC8[0xE0 - 0xC8];
    float dest_yaw;                  /* 0xE0 */
    float spare_e4;                  /* 0xE4 */
    char padE8[0xF4 - 0xE8];
    struct OBJGRP *camobj;           /* 0xF4 */
    char padF8[0x118 - 0xF8];
    struct OBJGRP *attnobj;          /* 0x118 */
    char pad11C[0x12C - 0x11C];
    float look[3];                   /* 0x12C */
    char pad138[0x18C - 0x138];
};

#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ > 4
/* 64-bit builds: the same layout as game/camera.h's struct CAMERA. */
#include "game/camera.h"
typedef char cam_layout_check[sizeof(struct cam) == sizeof(struct CAMERA) ? 1 : -1];
#endif

extern struct cam lbl_00BEB5E0[];        /* camera slots */

/* world select positions, camera.c file statics */
/* Each is one 3-float vector (camera.17.c and bosscam.5.c index them), so
 * the y and z words are elements, not lbl_ names of their own. */
extern float lbl_001342A4[3];   /* look */
extern float lbl_001342C0[3];   /* eye */
#define lbl_001342A8 (lbl_001342A4[1])
#define lbl_001342AC (lbl_001342A4[2])
#define lbl_001342C4 (lbl_001342C0[1])
#define lbl_001342C8 (lbl_001342C0[2])

/* Camera 0's fields, which the original reaches by their own addresses:
 * through the slots, so other builds, where they aren't separate objects and
 * struct cam is bigger, reach the same fields. */
#define lbl_00BEB644 (lbl_00BEB5E0[0].pos)    /* eye */
#define lbl_00BEB70C (lbl_00BEB5E0[0].look)   /* look */
#define lbl_00BEB648 (lbl_00BEB644[1])
#define lbl_00BEB64C (lbl_00BEB644[2])
#define lbl_00BEB710 (lbl_00BEB70C[1])
#define lbl_00BEB714 (lbl_00BEB70C[2])
#define lbl_00BEB688 (lbl_00BEB5E0[0].yaw)
#define lbl_00BEB6A4 (lbl_00BEB5E0[0].dist)
#define lbl_00BEB6C4 (lbl_00BEB5E0[0].spare_e4)

void calc_wsel_pos(void)
{
    float a = lbl_00BEB688;
    float s = sin(a);
    float co = cos(a);
    float dx, dy, dz, ds, dc;

    lbl_00BEB648 = lbl_001342C4;
    lbl_00BEB710 = lbl_001342A8;
    lbl_00BEB644[0] = lbl_001342C0[0] * s;
    lbl_00BEB64C = lbl_001342C8 * co;
    lbl_00BEB70C[0] = lbl_001342A4[0] * s;
    lbl_00BEB714 = lbl_001342AC * co;
    dx = lbl_00BEB644[0] - lbl_00BEB70C[0];
    dy = lbl_001342C4 - lbl_001342A8;
    dz = lbl_00BEB64C - lbl_00BEB714;
    lbl_00BEB6A4 = sqrt(dx * dx + dy * dy + dz * dz);
    ds = s * lbl_00BEB6C4;
    dc = lbl_00BEB6C4 * co;
    lbl_00BEB644[0] += ds;
    lbl_00BEB64C += dc;
    lbl_00BEB70C[0] += ds;
    lbl_00BEB714 += dc;
}

#if 0
static float turn_wsel_cam(struct cam *c, float dest)
{
    float d, step, res, cur;
    int done = 0, sign;

    cur = c->yaw;
    d = dest - cur;
    if (d > PI)
        d -= 2 * PI;
    else if (d <= -PI)
        d += 2 * PI;

    step = vb_elapsed * (PI / 90.0);
    if (d >= 0.0) {
        if (d <= step)
            done = 1;
        sign = 1;
    } else {
        if (d >= -step)
            done = 1;
        sign = -1;
    }
    if (done)
        res = dest;
    else if (sign > 0)
        res = cur + step;
    else
        res = cur - step;
    if (res > PI)
        res -= 2 * PI;
    else if (res <= -PI)
        res += 2 * PI;
    return res;
}

static __declspec(noinline) void MoveCam_worldsel(int idx)
{
    struct cam *c = &lbl_00BEB5E0[idx];

    if (idx == 0 && (game_mode == 0x400D || game_mode == 0x4013 ||
                     game_mode == 0x4017)) {
        c->yaw = turn_wsel_cam(c, c->dest_yaw);
        calc_wsel_pos();
    }
}

void CameraNewPos(int i)
{
    MoveCam_worldsel(i);
}
#endif

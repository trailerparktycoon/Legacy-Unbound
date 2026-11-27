/* code\game\camera.c, twenty-second part, third unit: MoveCam_startstage and
 * MoveCam_event (0x25390-0x257DF), register-argument statics (the camera
 * number in eax) that statics.txt exports for the asm move_camera. A
 * non-matching unit (nonmatching.txt): MoveCam_startstage matches (its
 * spilled locals are the PDB's dt[3] and cp), and MoveCam_event has the
 * original's instructions but for the prologue, where the original
 * decrements the event before the pushes and builds the slot address with
 * lea; cl adds it first. Tried if and switch forms, case order, declaration
 * order, the slot pointer after the test and direct indexing.
 *
 * MoveCam_startstage calls set_camera_mode, another register-argument
 * static, which lies outside the unit: its draft here is dropped by objfix
 * (symbols_manual.txt names it `_set_camera_mode`) and the call links to the
 * asm copy. A stand-in caller at the end gives cl the convention; objfix
 * drops it too. */

#include <math.h>
#include "shared/gdl_static.h"
#include "shared/gdl_int.h"
#include "shared/player.h"
#include "shared/playercontrol.h"
#include "shared/gauntworld.h"
#include "game/camera.h"

extern unsigned __int64 AuxLevels;
extern unsigned __int64 AuxEdges;
extern unsigned int vb_elapsed;
extern int cam_wait;
extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];  /* Cam */
extern int lbl_00BEB5B4;                     /* event_num */
extern int lbl_00BEBFA0;
extern int lbl_00BD4CF0;
extern int lbl_00BEC05C;                     /* cam_no */
extern int lbl_00134314;                     /* stage info state */
extern struct blitinst *lbl_0013435C;        /* stage info box */

struct blitinst;
struct blitinst *MBRemoveBlit(struct blitinst *blit);
void write_stage_info(int n);

#ifdef _MSC_VER
#pragma auto_inline(off)
#endif
static int set_camera_mode(int num, int c, int a)
{
    struct CAMERA *cam = &lbl_00BEB5E0[num];
    int changed = 0;

    if (c != cam->c_mode) {
        cam->pc_mode = cam->c_mode;
        cam->c_mode = c;
        changed = 1;
    }
    if (a != cam->a_mode) {
        cam->pa_mode = cam->a_mode;
        cam->a_mode = a;
        changed |= 2;
    }
    return changed;
}
#ifdef _MSC_VER
#pragma auto_inline(on)
#endif

GDL_STATIC int MoveCam_startstage(int num)
{
    float dt[3];
    float dist, t;
    struct camera_data *cp = level_data->camera;
    struct CAMERA *cam = &lbl_00BEB5E0[num];
    int n = 2;
    int old;
    int i;
    int atn;

    if (num != 2)
        return -1;
    old = cam_wait;
    if (cam_wait > 2) {
        cam_wait -= vb_elapsed;
        if (cam_wait < 2)
            cam_wait = 2;
        if (cam_wait < 45) {
            for (i = 0; i < 4; i++)
                if (players[i].state == 1 && (PlayerControl[i].edges & 0x20000FF))
                    cam_wait = 2;
        }
    }
    lbl_00134314 = cam_wait;
    write_stage_info(cam_wait);
    if (old > 1 && cam_wait == 1) {
        for (i = 0; i < 4; i++)
            if (players[i].state == 1)
                players[i].come_to_see = 4;
    }
    if (cam_wait != 1)
        return -1;

    dt[0] = lbl_00BEB5E0[0].wpos[0] - cam->wpos[0];
    dt[1] = lbl_00BEB5E0[0].wpos[1] - cam->wpos[1];
    dt[2] = lbl_00BEB5E0[0].wpos[2] - cam->wpos[2];
    dist = sqrt(dt[0] * dt[0] + dt[1] * dt[1] + dt[2] * dt[2]);
    if (dist >= 0.3) {
        if (dist > 200.0f)
            dist = 200.0f;
        t = (double)vb_elapsed / dist;
        if (t > 1.0)
            t = 1.0f;
        dt[0] *= t;
        dt[1] *= t;
        dt[2] *= t;
    } else {
        n--;
    }
    cam->wpos[0] += dt[0];
    cam->wpos[1] += dt[1];
    cam->wpos[2] += dt[2];

    dt[0] = lbl_00BEB5E0[0].attn[0] - cam->attn[0];
    dt[1] = lbl_00BEB5E0[0].attn[1] - cam->attn[1];
    dt[2] = lbl_00BEB5E0[0].attn[2] - cam->attn[2];
    dist = sqrt(dt[0] * dt[0] + dt[1] * dt[1] + dt[2] * dt[2]);
    if (dist >= 0.3) {
        if (dist > 20.0)
            dist = 20.0f;
        t = (double)vb_elapsed / dist;
        if (t > 1.0)
            t = 1.0f;
        dt[0] *= t;
        dt[1] *= t;
        dt[2] *= t;
    } else {
        n--;
    }
    cam->attn[0] += dt[0];
    cam->attn[1] += dt[1];
    cam->attn[2] += dt[2];

    if (n > 0)
        return -1;
    if (lbl_0013435C) {
        MBRemoveBlit(lbl_0013435C);
        lbl_0013435C = 0;
    }
    lbl_00BEB5B4 = cp->start_event;
    if (lbl_00BEB5B4 >= 0) {
        lbl_00BEBFA0 = 0;
        lbl_00BD4CF0 = 2;
        set_camera_mode(2, 2, 2);
        lbl_00BEC05C = 0;
        return -1;
    }
    atn = cam->a_mode;
    lbl_00BD4CF0 = 0;
    cam_wait = 0;
    lbl_00BEC05C = 0;
    set_camera_mode(2, 0, atn);
    cam->state = 0;
    if (AuxLevels & 4)
        AuxEdges |= 4;
    return 0;
}

/* a camera mode or attention change, keeping the old value after it */
static __inline void SetCamVal(int *v, int x)
{
    if (x != v[0]) {
        v[1] = v[0];
        v[0] = x;
    }
}

GDL_STATIC int MoveCam_event(int num)
{
    int done;
    int i;
    int atn;
    struct CAMERA *cam = &lbl_00BEB5E0[num];

    switch (lbl_00BEB5B4) {
    default:
        done = 1;
        break;
    case 1:
        done = 1;
        for (i = 0; i < 4; i++)
            if (players[i].state == 1 && players[i].pmotion != 1)
                done = 0;
        break;
    }
    if (done) {
        atn = cam->a_mode;
        lbl_00BEB5B4 = -1;
        lbl_00BEBFA0 = -1;
        lbl_00BD4CF0 = 0;
        cam_wait = 0;
        lbl_00BEC05C = 0;
        SetCamVal(&cam->c_mode, 0);
        SetCamVal(&cam->a_mode, atn);
        cam->state = 0;
        if (AuxLevels & 4)
            AuxEdges |= 4;
    }
    return done == 0;
}

#ifdef _MSC_VER
int do_camera(int num)
{
    MoveCam_startstage(num);
    return MoveCam_event(num);
}
#endif

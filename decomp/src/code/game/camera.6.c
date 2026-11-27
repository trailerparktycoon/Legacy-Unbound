/* code\game\camera.c, sixth part: MoveCam_satellite and att_dest_pyr
 * (0x257E0-0x25A4B), register-argument statics (the camera number in eax)
 * that statics.txt exports for the asm move_camera. A stand-in caller
 * at the end calls them so that cl gives them that convention; objfix drops
 * it. MoveCam_startstage and MoveCam_event before them are parked
 * (MoveCam_event's draft below under #if 0). */
#include "shared/gdl_static.h"
#include "shared/player.h"
#include "game/newcam.h"

#define PI 3.141592654
#define RAD2DEG(a) ((float)((a) * 180.0) / PI)

float get_pitch(float *a, float *b);
float get_yaw(float *a, float *b);
float FixAngle(float a);
void CreateYPRMatrix(float (*m)[4], float *pyr);
void WorldVector(float *bodvec, float *uvec, float (*uvs)[4]);
void xyprintf(int x, int y, const char *fmt, ...);

extern unsigned __int64 AuxLevels;
extern unsigned __int64 AuxEdges;
extern int cam_wait;

/* camera slot fields used here (0x18C bytes each) */
struct OBJGRP;

struct cam {
    int active;                      /* 0x00 */
    char pad04[0x64 - 0x04];
    float pos[3];                    /* 0x64 */
    char pad70[0x84 - 0x70];
    float vel[3];                    /* 0x84 */
    char pad90[0x94 - 0x90];
    float lookvel[3];                /* 0x94 */
    char padA0[0xA4 - 0xA0];
    float pyr[3];                    /* 0xA4: pitch, yaw, roll */
    char padB0[0xC4 - 0xB0];
    float dist;                      /* 0xC4 */
    char padC8[0xEC - 0xC8];
    int mode;                        /* 0xEC */
    int oldmode;                     /* 0xF0 */
    struct OBJGRP *camobj;           /* 0xF4 */
    int atn;                         /* 0xF8 */
    int oldatn;                      /* 0xFC */
    char pad100[0x118 - 0x100];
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

/* camera.c file data, still defined by asm */
extern struct cam lbl_00BEB5E0[];        /* camera slots */
extern int lbl_00BEB5B4;                 /* pending event */
extern int lbl_00BEBFA0;
extern int lbl_00BD4CF0;
extern int lbl_00BEC05C;
extern int lbl_00BD4C18;
extern int lbl_00BEBFA8;
extern int lbl_00BEBFE0;                 /* current target */
extern int lbl_00BEC010;                 /* last target */
extern float lbl_00134368;               /* attention pitch */
extern float lbl_0013428C;               /* attention yaw */
extern int lbl_00BCDEE4;
extern char lbl_00119A50[];

#if 0
/* MoveCam_event draft: every byte but the prologue, where the original
 * decrements the event before the pushes and builds the slot address with
 * lea; cl adds it first. Tried if and switch forms, case order, declaration
 * order, the slot pointer after the test and direct indexing. */
/* a camera mode or attention change, keeping the old value after it */
static __inline void SetCamVal(int *v, int x)
{
    if (x != v[0]) {
        v[1] = v[0];
        v[0] = x;
    }
}

static int MoveCam_event(int num)
{
    int done;
    int i;
    int atn;
    struct cam *cam = &lbl_00BEB5E0[num];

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
        atn = cam->atn;
        lbl_00BEB5B4 = -1;
        lbl_00BEBFA0 = -1;
        lbl_00BD4CF0 = 0;
        cam_wait = 0;
        lbl_00BEC05C = 0;
        SetCamVal(&cam->mode, 0);
        SetCamVal(&cam->atn, atn);
        cam->active = 0;
        if (AuxLevels & 4)
            AuxEdges |= 4;
    }
    return done == 0;
}
#endif

GDL_STATIC void MoveCam_satellite(int num)
{
    struct cam *cam = &lbl_00BEB5E0[num];
    float svec[3];
    float delta[3];
    float XYxform[4][4];

    if (lbl_00BD4CF0 == 0 && lbl_00BD4C18 == 0 && lbl_00BEBFA8 != 0 && num == 3) {
        cam->pyr[1] += 0.1 * PI / 180.0;
        cam->pyr[1] = cam->pyr[1] > PI ? cam->pyr[1] - 2.0 * PI
                    : cam->pyr[1] <= -PI ? cam->pyr[1] + 2.0 * PI : cam->pyr[1];
        cam->dist *= 1.0204081632653061;
        if (cam->dist < 4.0)
            cam->dist = 4.0f;
        else if (cam->dist > 80.0)
            cam->dist = 80.0f;
        cam->vel[0] = 0.0f;
        cam->vel[1] = 0.0f;
        cam->vel[2] = 0.0f;
        cam->lookvel[0] = 0.0f;
        cam->lookvel[1] = 0.0f;
        cam->lookvel[2] = 0.0f;
        cam->look[0] = lbl_00BEB5E0[0].look[0];
        cam->look[1] = lbl_00BEB5E0[0].look[1];
        cam->look[2] = lbl_00BEB5E0[0].look[2];
        CreateYPRMatrix(XYxform, cam->pyr);
        svec[0] = 0.0f;
        svec[1] = 0.0f;
        svec[2] = cam->dist;
        WorldVector(svec, delta, XYxform);
        lbl_00BEC05C = 0;
        cam->pos[0] = delta[0] + cam->look[0];
        cam->pos[1] = delta[1] + cam->look[1];
        cam->pos[2] = delta[2] + cam->look[2];
    }
}

GDL_STATIC void att_dest_pyr(int num)
{
    struct cam *cam = &lbl_00BEB5E0[num];
    float ang;

    if (lbl_00BEC010 == lbl_00BEBFE0)
        return;
    lbl_00134368 = get_pitch(cam->pos, Transmitters[lbl_00BEBFE0].pos);
    lbl_0013428C = get_yaw(cam->pos, Transmitters[lbl_00BEBFE0].pos);
    ang = RAD2DEG(FixAngle(2.0 * PI - lbl_0013428C));
    if (ang < 0.0f)
        ang += 360.0;
    if (ang > 359.95)
        ang = 0.0f;
    if (!lbl_00BCDEE4)
        xyprintf(2, 3, lbl_00119A50, (int)RAD2DEG(lbl_00134368), ang);
}

/* stand-in for the asm caller move_camera, so that cl gives the statics
 * their eax argument; under the name of the asm do_camera, so that objfix
 * drops it. 64-bit builds keep only the real one (camera.16.c). */
#ifdef _MSC_VER
int do_camera(int num)
{
    MoveCam_satellite(num);
    att_dest_pyr(num);
    return 0;
}
#else
void do_camera(void);
#endif

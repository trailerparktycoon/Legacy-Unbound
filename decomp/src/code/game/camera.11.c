/* code\game\camera.c, eleventh part: CameraSupervisor, cam_orient_to and
 * MoveCam_walk (0x27E40-0x288B0), register-argument statics.
 *
 * cl gives a static its register arguments, and knows which registers and
 * globals it leaves alone, only with its body in the translation unit, so
 * the statics these call (fix_radius, DecHorz, TransHorz, TransVert,
 * DiffRate) are drafted here too; they lie outside the unit's range and
 * objfix drops them, so the calls link to the asm copies. init_game_cam
 * stands in for the asm callers of cam_orient_to and MoveCam_walk (it is
 * dropped too). */

#include "shared/gdl_static.h"
#include <math.h>
#include "game/enemy.h"
#include "camera.4.c"                  /* DecVert */

int MBScreenHeight(void);
int MBScreenWidth(void);
void MBWindowProject(float *point, float (*mat)[4], float *body, short *screen);
float SlowNormalVector(float *v);
void DoShake(float *a, float *b);
void CamLookInDir(float *dir, float (*mat)[4]);
float FloorPos(float *pos, float defy, float rad, int nocol);
float fqdist(float x, float z);
float get_yaw(float *a, float *b);
float cam_turn(float from, float to);
void CreateYPRMatrix(float (*mat)[4], const float *pyr);
void WorldVector(float *bodvec, float *uvec, float (*uvs)[4]);
int find_next_milestone(int current, float range);

/* camera slot (0x18C bytes) */
struct OBJGRP;

struct cam {
    int active;                      /* 0x000 */
    float mat[4][4];                 /* 0x004 */
    char pad044[0x64 - 0x44];
    float pos[3];                    /* 0x064 */
    char pad070[0xA4 - 0x70];
    float pyr[3];                    /* 0x0A4: pitch, yaw, roll */
    char pad0B0[0xC4 - 0xB0];
    float dist;                      /* 0x0C4 */
    char pad0C8[0xD0 - 0xC8];
    int milestone;                   /* 0x0D0 */
    char pad0D4[0xE0 - 0xD4];
    float walkyaw;                   /* 0x0E0 */
    char pad0E4[0xEC - 0xE4];
    int mode;                        /* 0x0EC */
    char pad0F0[0xF4 - 0xF0];
    struct OBJGRP *camobj;           /* 0x0F4 */
    char pad0F8[0x118 - 0xF8];
    struct OBJGRP *attnobj;          /* 0x118 */
    char pad11C[0x12C - 0x11C];
    float look[3];                   /* 0x12C */
    char pad138[0x160 - 0x138];
    float looky;                     /* 0x160 */
    char pad164[0x18C - 0x164];
};

#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ > 4
/* 64-bit builds: the same layout as game/camera.h's struct CAMERA. */
#include "game/camera.h"
typedef char cam_layout_check[sizeof(struct cam) == sizeof(struct CAMERA) ? 1 : -1];
#endif

/* camera target (0x38 bytes) */
struct target {
    int type;
    char *obj;
    int w[4];
    float x0, y0, x1, y1;
    float x2, y2, x3, y3;
};

struct levelcam {
    char pad00[0x30];
    float dist;                      /* 0x30 */
};

struct leveldata {
    char pad00[0x60];
    struct levelcam *cam;            /* 0x60 */
};

extern struct leveldata *level_data;
extern unsigned int vb_elapsed;

extern struct cam lbl_00BEB5E0[];        /* camera slots */
extern struct target lbl_00BEB260[15];
extern int lbl_00BEC05C;                 /* current camera */
extern int lbl_00BEC060;                 /* target count */
extern int lbl_00BEBFEC;                 /* supervisor moving */
extern int lbl_00BEB5A8;                 /* supervisor time */
extern float lbl_00BEBF94;
extern float lbl_00BEBFCC;               /* horizontal camera speed */
extern float lbl_00BEC028;               /* vertical camera speed */
extern int lbl_00BED088;
extern int lbl_00BEBF98;
extern int PreCamOK;
extern float lbl_00BEBFF0;
extern float lbl_00BEB5C0[3];            /* supervisor position */
extern int lbl_00BEC010;
extern int lbl_00BEBFE0;
extern int lbl_00BEBFD4;
extern int lbl_00BEB5D0;

#define PI 3.141592654
#define PI2 6.283185308

static void fix_radius(float *pos, float *look, float dist)
{
    float v[3];

    v[0] = look[0] - pos[0];
    v[1] = look[1] - pos[1];
    v[2] = look[2] - pos[2];
    SlowNormalVector(v);
    look[0] = v[0] * dist + pos[0];
    look[1] = v[1] * dist + pos[1];
    look[2] = v[2] * dist + pos[2];
}

static float DecHorz(float val)
{
    if (lbl_00BEBFCC > 0.0) {
        lbl_00BEBFCC -= val;
        if (lbl_00BEBFCC <= 0.0)
            lbl_00BEBFCC = 0.0f;
    } else if (lbl_00BEBFCC < 0.0) {
        lbl_00BEBFCC += val;
        if (lbl_00BEBFCC >= 0.0)
            lbl_00BEBFCC = 0.0f;
    }
    if (fabs(lbl_00BEBFCC) < val)
        lbl_00BEBFCC = 0.0f;
    return lbl_00BEBFCC;
}

static void TransHorz(float *off, float yaw)
{
    if (lbl_00BEBFCC > 0.0)
        yaw -= PI / 2;
    else
        yaw += PI / 2;
    if (yaw > PI)
        yaw -= PI2;
    else if (yaw <= -PI)
        yaw += PI2;
    off[0] += fabs(lbl_00BEBFCC) * sin(yaw);
    off[2] += fabs(lbl_00BEBFCC) * cos(yaw);
    lbl_00BEBFEC = 1;
}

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

static float DiffRate(float *pos, int num)
{
    int hh;
    float save[3];
    float cy;
    struct target *t;
    float minx = 1000.0f, maxx = -1000.0f, maxy = -1000.0f, miny = 1000.0f;
    float x, y, d, rx, ry, cx;
    int h, w, i;

    h = MBScreenHeight();
    w = MBScreenWidth();
    save[0] = lbl_00BEB5E0[num].mat[3][0];
    save[1] = lbl_00BEB5E0[num].mat[3][1];
    save[2] = lbl_00BEB5E0[num].mat[3][2];
    lbl_00BEB5E0[num].mat[3][0] = pos[0];
    lbl_00BEB5E0[num].mat[3][1] = pos[1];
    lbl_00BEB5E0[num].mat[3][2] = pos[2];
    for (i = 15, t = lbl_00BEB260; i != 0; i--, t++) {
        if (t->type) {
            short a[2], b[2];

            MBWindowProject((float *)(t->obj + 0x40), lbl_00BEB5E0[num].mat, 0, a);
            x = a[0];
            y = a[1];
            if (x < minx) minx = x;
            if (x > maxx) maxx = x;
            if (y < miny) miny = y;
            if (y > maxy) maxy = y;
            MBWindowProject((float *)(t->obj + 0x30), lbl_00BEB5E0[num].mat, 0, b);
            x = b[0];
            y = b[1];
            if (x < minx) minx = x;
            if (x > maxx) maxx = x;
            if (y < miny) miny = y;
            if (y > maxy) maxy = y;
        }
    }
    cx = w / 2;
    hh = (h - 64) / 2;
    cy = h - hh;
    d = fabs(minx - cx);
    if (d < fabs(maxx - cx))
        d = fabs(maxx - cx);
    rx = d / cx;
    d = fabs(miny - cy);
    if (d < fabs(maxy - cy))
        d = fabs(maxy - cy);
    ry = d / hh;
    if (rx < ry)
        rx = ry;
    lbl_00BEB5E0[num].mat[3][0] = save[0];
    lbl_00BEB5E0[num].mat[3][1] = save[1];
    lbl_00BEB5E0[num].mat[3][2] = save[2];
    return rx;
}

static void CameraSupervisor(int num)
{
    struct cam *c = &lbl_00BEB5E0[num];
    struct levelcam *lc;
    struct target *t;
    int old = lbl_00BEBFEC;
    float minx = 1000.0f, maxx = -1000.0f, maxy = -1000.0f, miny = 1000.0f;
    float dx = 0, dy = 0;
    float off[3], look[3];
    float z, zmin, zmax;
    int h, w, n, i, j;

    h = MBScreenHeight();
    w = MBScreenWidth();
    if (level_data == 0)
        return;
    lc = level_data->cam;
    if (num != 0 || lbl_00BEC05C != 0 || c->mode != 3 || lbl_00BED088 >= 0 ||
        lbl_00BED088 == 0x22)
        return;

    off[0] = 0;
    off[1] = 0;
    off[2] = 0;
    if (lbl_00BEBFCC == 0.0 && lbl_00BEC028 == 0.0) {
        lbl_00BEBFEC = 0;
        lbl_00BEB5A8 = 0;
        lbl_00BEBF94 = lc->dist;
    } else {
        lbl_00BEBFEC = 1;
        lbl_00BEB5A8 += vb_elapsed;
    }

    n = lbl_00BEC060;
    if (n > 0) {
        /* the original steps t by ten per group of five (targets 0-4,
         * 10-14 and 20-24); both target loops do */
        for (i = 0, t = lbl_00BEB260; i < 3; i++, t += 5) {
            for (j = 0; j < 5; j++, t++) {
                if (t->type) {
                    if (minx > t->x2) minx = t->x2;
                    if (maxx < t->x2) maxx = t->x2;
                    if (maxy < t->y2) maxy = t->y2;
                    if (miny > t->y3) miny = t->y3;
                }
            }
        }
        if (n == 1)
            miny = maxy;
        dx = (maxx + minx) * 0.5;
        dx -= w / 2;
        dy = (miny + maxy) * 0.5;
        dy -= h - (h - 64) / 2;
    }

    if (n >= 1 && !(c->dist <= lc->dist) &&
        (lbl_00BEBF98 != 0 || PreCamOK == 0 || lbl_00BEBFEC != 0) &&
        !(lbl_00BEBFF0 < 0.6)) {
        if (fabs(dx) >= 16.0 && lbl_00BEBFCC == 0.0 ||
            fabs(dx) >= 6.0 && lbl_00BEBFCC != 0.0) {
            if (dx >= 0.0)
                lbl_00BEBFCC += 0.02;
            else
                lbl_00BEBFCC -= 0.02;
        } else if (fabs(dx) < 4.0)
            DecHorz(0.01f);
        if (fabs(dy) >= 16.0 && lbl_00BEC028 == 0.0 ||
            fabs(dy) >= 6.0 && lbl_00BEC028 != 0.0) {
            if (dy >= 0.0)
                lbl_00BEC028 -= 0.02;
            else
                lbl_00BEC028 += 0.02;
        } else if (fabs(dy) < 4.0)
            DecVert(0.01f);
    } else {
        if (dx >= 6.0)
            DecHorz(0.02f);
        if (dy >= 6.0)
            DecVert(0.02f);
    }

    if (lbl_00BEBFCC != 0.0)
        TransHorz(off, c->pyr[1]);
    if (lbl_00BEC028 != 0.0)
        TransVert(off, c->pyr[1]);
    if (lbl_00BEBFCC == 0.0 && lbl_00BEC028 == 0.0) {
        lbl_00BEBFEC = 0;
        lbl_00BEB5A8 = 0;
    } else {
        zmin = 10000000.0f;
        zmax = -10000000.0f;
        for (i = 0, t = lbl_00BEB260; i < 3; i++, t += 5) {
            for (j = 0; j < 5; j++, t++) {
                if (t->type > 0) {
                    z = *(float *)(t->obj + 0x44);
                    if (z < zmin) zmin = z;
                    if (z > zmax) zmax = z;
                }
            }
        }
        lbl_00BEB5C0[0] = off[0] + c->pos[0];
        lbl_00BEB5C0[1] = off[1] + c->pos[1];
        lbl_00BEB5C0[2] = off[2] + c->pos[2];
        look[0] = off[0] + c->look[0];
        look[2] = off[2] + c->look[2];
        c->looky = c->look[1] = look[1] = (zmax + zmin) * 0.5;
        fix_radius(look, lbl_00BEB5C0, c->dist);
        if (lbl_00BEBFEC) {
            if (DiffRate(c->pos, 0) < DiffRate(lbl_00BEB5C0, 0)) {
                lbl_00BEBFEC = 0;
                lbl_00BEB5A8 = 0;
                lbl_00BEBFCC = 0.0f;
                lbl_00BEC028 = 0.0f;
                lbl_00BEB5C0[0] = c->pos[0];
                lbl_00BEB5C0[1] = c->pos[1];
                lbl_00BEB5C0[2] = c->pos[2];
            } else {
                c->pos[0] = lbl_00BEB5C0[0];
                c->pos[1] = lbl_00BEB5C0[1];
                c->pos[2] = lbl_00BEB5C0[2];
                c->look[0] = off[0] + c->look[0];
                c->look[1] = off[1] + c->look[1];
                c->look[2] = off[2] + c->look[2];
            }
        }
    }

    if (old == 0 && lbl_00BEBFEC == 1) {
        lbl_00BEBFD4 = lbl_00BEC010;
        lbl_00BEB5D0 = lbl_00BEBFE0;
    }
}

GDL_STATIC void cam_orient_to(int num, float *target)
{
    struct cam *c = &lbl_00BEB5E0[num];
    float tgt[3], pos[3], dir[3];

    pos[0] = c->pos[0];
    pos[1] = c->pos[1];
    pos[2] = c->pos[2];
    tgt[0] = target[0];
    tgt[1] = target[1];
    tgt[2] = target[2];
    CameraSupervisor(num);
    DoShake(pos, tgt);
    dir[0] = tgt[0] - pos[0];
    dir[1] = tgt[1] - pos[1];
    dir[2] = tgt[2] - pos[2];
    CamLookInDir(dir, c->mat);
}

GDL_STATIC void MoveCam_walk(int num)
{
    struct cam *c = &lbl_00BEB5E0[num];
    float mat[4][4];
    float v[3], res[3], d[3];
    double speed;

    if (num != 0)
        return;
    d[0] = sin(c->walkyaw);
    d[2] = cos(c->walkyaw);
    speed = vb_elapsed * 0.1;
    d[0] *= speed;
    d[1] = 0.0 * speed;
    d[2] *= speed;
    c->pos[0] += d[0];
    c->pos[1] += d[1];
    c->pos[2] += d[2];
    c->pos[1] = FloorPos(c->pos, c->pos[1] - 4.5, 0.1f, 0) + 4.5;
    d[0] = Milestones[c->milestone].objgrp.worldmat[3][0] - c->pos[0];
    d[2] = Milestones[c->milestone].objgrp.worldmat[3][2] - c->pos[2];
    if (fqdist(d[0], d[2]) <= 1.5)
        c->milestone = find_next_milestone(c->milestone, 0.17453292f);
    c->walkyaw = get_yaw(Milestones[c->milestone].objgrp.worldmat[3], c->pos);
    c->pyr[1] = cam_turn(c->pyr[1], c->walkyaw);
    CreateYPRMatrix(mat, c->pyr);
    v[0] = 0;
    v[1] = 0;
    v[2] = c->dist;
    WorldVector(v, res, mat);
    c->look[0] = res[0] + c->pos[0];
    c->look[1] = res[1] + c->pos[1];
    c->look[2] = res[2] + c->pos[2];
    fix_radius(c->pos, c->look, c->dist);
    cam_orient_to(0, c->look);
}

/* stands in for the asm callers (init_game_cam, StandardCamera,
 * move_camera, ...); outside the unit, so objfix drops it. 64-bit builds
 * declare the real one (the port's stub until it is C). */
#ifdef _MSC_VER
void init_game_cam(void)
{
    cam_orient_to(0, lbl_00BEB5C0);
    cam_orient_to(1, lbl_00BEB5E0[1].look);
    MoveCam_walk(lbl_00BEC05C);
}
#else
void init_game_cam(int skip_initview);
#endif

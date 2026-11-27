/* code\game\camera.c, 0x24080-0x247D6: get_cam_dist, adjust_radius and
 * cam_collide_to_all_targets, register-argument statics (the camera number in
 * eax). camera.28c.c (get_cam_dist) and camera.28b.c (adjust_radius,
 * cam_collide_to_all_targets) both include this file, so cl sees the whole
 * run with its conventions; objfix drops the copies outside each unit and
 * statics.txt exports what the asm callers call. A stand-in caller at the end
 * gives cl the convention; objfix drops it too. Local names in get_cam_dist
 * are the PDB's. */

#include <math.h>
#include "shared/gdl_static.h"
#include "shared/objgrp.h"
#include "shared/gauntworld.h"
#include "game/camera.h"
#include "game/worldcol.h"

#define PI 3.141592654
#define PI2 6.283185308

extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];  /* Cam */
extern struct TARGET lbl_00BEB260[NUM_TARGETS];  /* target */
extern int lbl_00BEC060;                 /* target count */
extern int lbl_00BEBFEC;                 /* supervisor moving */
extern float lbl_00BEBF94;               /* max radius */
extern float lbl_00BEB5AC;               /* min radius */
extern float lbl_00BEC028;               /* vertical camera speed */
extern float lbl_00BEBFF0;
extern int lbl_00BED088;
extern int lbl_00BD4C00;                 /* CurWorld */
extern int lbl_00BEB5CC;                 /* TargetOffScreen */
extern int lbl_00BEBFD8;                 /* LLIM */
extern int lbl_00BEB5B8;                 /* RLIM */
extern int transmitter1;
extern int ULIM;
extern int OnRotator;
extern int PreCamOK;
extern int lbl_00134328;                 /* radius state: -1, 0, 1 */
extern int lbl_001342B8;
extern int lbl_00134304;

#ifdef _MSC_VER
#pragma auto_inline(off)
#endif
GDL_STATIC float get_cam_dist(int num)
{
    struct CAMERA *c = &lbl_00BEB5E0[num];
    struct TARGET *t;
    float boss_off, zo1, zo2;
    float dist;
    float minx, maxx, miny, maxy;
    float dx, dy, ZoomIn, ZoomOut;
    float hx, hy, fy;
    int i, s;
    int w, h;
    int rot, offs;

    boss_off = lbl_00BED088 >= 0 ? 0.3 : 0.0;
    rot = OnRotator;
    zo1 = boss_off + 0.55;
    if (rot >= 0)
        zo1 += 0.3;
    zo2 = boss_off + 0.6;
    if (rot >= 0)
        zo2 += 0.3;

    if (lbl_00BD4C00 < 0 || lbl_00BEC060 == 0)
        goto none;
    if (lbl_00BEC060 == 1) {
        lbl_00BEBFF0 = 0.55f;
        return lbl_00BEB5AC;
    }

    maxy = -10000000.0f;
    miny = 10000000.0f;
    minx = 10000000.0f;
    maxx = -10000000.0f;
    dist = c->radius;
    for (i = 0, t = lbl_00BEB260; i < NUM_TARGETS; i++, t++) {
        if (t->state > 0) {
            hx = t->scrnHX;
            hy = t->scrnHY;
            fy = t->scrnFY;
            if (hx < minx) minx = hx;
            if (hx > maxx) maxx = hx;
            if (fy < miny) miny = fy;
            if (hy > maxy) maxy = hy;
        }
    }
    w = lbl_00BEB5B8 - lbl_00BEBFD8 - 60;
    h = transmitter1 - ULIM - 60;
    dx = (maxx - minx) / w;
    dy = (maxy - miny) / h;
    if (dy > dx)
        dx = dy;

    if (dx < 0.4)
        ZoomIn = 0.93f;
    else if (dx >= boss_off + 0.5)
        ZoomIn = 0.98f;
    else
        ZoomIn = 0.93 + (boss_off + 0.5 - dx) * 0.1999999999999997;

    offs = lbl_00BEB5CC;
    if (dx > 0.8) {
        if (offs)
            ZoomOut = 3.0;
        else
            ZoomOut = 1.07;
    } else if (dx <= boss_off + 0.6)
        ZoomOut = 1.02f;
    else
        ZoomOut = 1.07 - (dx - (boss_off + 0.6)) * 0.25000000000000017;

    lbl_00BEBFF0 = dx;
    s = lbl_00134328;
    if (offs && s >= 0)
        lbl_001342B8 = 0;
    if (lbl_001342B8 && s < 0) {
        lbl_00134328 = 0;
    } else if (s != 0) {
        if ((s < 0 && dx >= boss_off + 0.55) || (s > 0 && dx <= zo1))
            lbl_00134328 = 0;
        else if (s > 0)
            dist = ZoomOut * c->radius;
        else
            dist = ZoomIn * c->radius;
    } else {
        if (dx < boss_off + 0.5 && lbl_001342B8 == 0) {
            dist = ZoomIn * c->radius;
            lbl_00134328 = -1;
        }
        if (dx > zo2 ||
            (!PreCamOK &&
             (rot < 0 ? c->radius < lbl_00BEBF94 : c->radius < 80.0))) {
            lbl_00134328 = 1;
            dist = ZoomOut * c->radius;
        }
    }
    if (dist < lbl_00BEB5AC)
        return lbl_00BEB5AC;
    if (rot < 0) {
        if (dist > lbl_00BEBF94 && !offs)
            dist -= (dist - lbl_00BEBF94) * 0.1;
    } else {
        if (dist > 80.0)
            dist = c->radius + (80.0 - c->radius) * 0.05;
    }
    return dist;
none:
    return 0.0f;
}

GDL_STATIC int adjust_radius(int num)
{
    struct CAMERA *c = &lbl_00BEB5E0[num];
    struct camera_data *lc;
    float d, diff, step;

    d = get_cam_dist(num);
    lc = level_data->camera;
    if (d == 0.0)
        return 0;
    if (d < c->radius && lbl_00134328 > 0) {
        lbl_00134328 = 0;
        d = c->radius;
    }
    if (d > c->radius && lbl_00134328 < 0) {
        lbl_00134328 = 0;
        d = c->radius;
    }
    if (OnRotator < 0 && d > c->radius && c->radius > lbl_00BEBF94)
        d = c->radius;
    diff = fabs(d - c->radius);
    if (diff < 0.2f) {
        c->radius = d;
    } else {
        step = (diff - 0.2f + 1.0) * 0.2;
        if (step > 2.0f && lbl_00BEB5CC == 0)
            step = 2.0f;
        if (d > c->radius)
            c->radius = d = step + c->radius;
        else if (d < c->radius) {
            if (lbl_001342B8 != 0 && lc->special_radius == 0)
                return -1;
            c->radius -= step;
        } else
            return -1;
    }
    lbl_00134304 = 1;
    return -1;
}

GDL_STATIC int cam_collide_to_all_targets(int num)
{
    struct CAMERA *c = &lbl_00BEB5E0[num];
    struct TARGET *t;
    int i, hit = 0;

    for (i = 0, t = lbl_00BEB260; i < NUM_TARGETS; i++, t++) {
        if (t->state > 0) {
            if (CameraCollide(c->wpos, t->obj->attn_pos)) {
                hit = 1;
                break;
            }
        }
    }
    return hit;
}
#ifdef _MSC_VER
#pragma auto_inline(on)
#endif

/* stand-in for the asm callers, under the name of the asm do_camera, so that
 * objfix drops it (as in camera.27.c). */
#ifdef _MSC_VER
int do_camera(int num)
{
    adjust_radius(num);
    return cam_collide_to_all_targets(num) + (int)get_cam_dist(num);
}
#else
void do_camera(void);
#endif

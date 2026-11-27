/* code\game\camera.c, eighteenth part: screen_limitation (0x2BC00-0x2C6F4),
 * the last camera.c function. It checks where player i's attention point
 * lands on screen after a move by trans, clamps or drops trans when the
 * move would push the player off screen, asks for a camera lock when the
 * other targets crowd the edges, and returns which case applied (0: the
 * player is dying, 1: on screen, 2: vertical, 3: horizontal, 4: both,
 * 6: the move was tried on the camera, 5: off screen).
 *
 * A non-matching unit (nonmatching.txt), written from the asm for the
 * 64-bit builds. The original inlines LockCamera(60, 1) in cases 1, 4 and
 * the last one of case 5 (LOCK_INLINE below) and calls it elsewhere. What
 * still differs looks like the compiler version: a 4-byte larger frame,
 * which int temp slots and registers hold converted values, where case 5
 * keeps (float)Vis_V_Pix, a redundant fxch pair before the sqrt compare,
 * and the order of some loads and stores. */

#include <math.h>
#include "shared/objgrp.h"
#include "shared/player.h"
#include "mb/mb_window.h"
#include "game/camera.h"
#include "game/glue.h"

int MBScreenHeight(void);
int MBScreenWidth(void);
void MBWindowProject(float *point, float (*mat)[4], float *body, short *screen);
void LockCamera(int time, int zoom);
int someone_will_be_off_screen(int last);

extern int OnRotator;
extern int ULIM;
extern int transmitter1;                     /* named so by pdbmap; a window limit */
extern window *lbl_00B891C4;                 /* the current window */
extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];  /* Cam */
extern struct TARGET lbl_00BEB260[NUM_TARGETS];  /* target */
extern int lbl_00BEC060;                     /* num_targets */
extern int lbl_00BEBFD8;                     /* LLIM */
extern int lbl_00BEB5B8;                     /* RLIM */
extern int lbl_00BEB5CC;                     /* TargetOffScreen */
extern int lbl_00BEBF98;                     /* LockCamReq */
extern int lbl_00BEC01C;
extern int lbl_00BEC024;                     /* the camera lock's timer */
extern int lbl_00119AAC;                     /* camera lock enabled */
extern float lbl_00BEBF94;                   /* max_radius */
extern float lbl_00BEBFF0;                   /* ScreenUsageRatio */
extern int lbl_00BED088;                     /* BossType */

#define Cam lbl_00BEB5E0
#define target lbl_00BEB260
#define num_targets lbl_00BEC060
#define LLIM lbl_00BEBFD8
#define RLIM lbl_00BEB5B8
#define TargetOffScreen lbl_00BEB5CC
#define max_radius lbl_00BEBF94
#define ScreenUsageRatio lbl_00BEBFF0
#define BossType lbl_00BED088

/* LockCamera(60, 1), as the original inlines it */
#define LOCK_INLINE()                                                    \
    do {                                                                 \
        if (lbl_00119AAC != 0) {                                         \
            lbl_00BEBF98 = 1;                                            \
            lbl_00BEC01C = 1;                                            \
            if (lbl_00BEC024 < 60)                                       \
                lbl_00BEC024 = 60;                                       \
            if (ScreenUsageRatio < 0.9)                                  \
                lbl_00BEC024 = 0;                                        \
        }                                                                \
    } while (0)

/* drop trans unless it moves along a screen axis and stays on screen */
#define DROP_TRANS()                                                     \
    do {                                                                 \
        if (!((int)nx == (int)cx && ny > ULIM + 40 &&                    \
              ny < transmitter1 - 20) &&                                 \
            !((int)ny == (int)cy && nx > LLIM + 30 && nx < RLIM - 30)) { \
            trans[2] = 0;                                                \
            trans[1] = 0;                                                \
            trans[0] = 0;                                                \
        }                                                                \
    } while (0)

int screen_limitation(int i, float *trans)
{
    struct player *p = &players[i];
    struct TARGET *t;
    int Vis_H_Pix, Vis_V_Pix;
    int n;
    short scr[2];
    float cx, cy, nx, ny;
    float tpos[3];

    Vis_V_Pix = MBScreenHeight();
    Vis_H_Pix = MBScreenWidth();
    if (p->pmotion == 0x1D)
        return 0;

    cx = p->scrnHX;
    cy = p->scrnHY;
    tpos[0] = trans[0] + p->objgrp.attn_pos[0];
    tpos[1] = trans[1] + p->objgrp.attn_pos[1];
    tpos[2] = trans[2] + p->objgrp.attn_pos[2];
    MBWindowProject(tpos, Cam[0].mat, 0, scr);
    nx = scr[0];
    ny = scr[1];

    /* a tall target (the player seen close up) may not walk off the
     * bottom of the screen */
    for (n = 0, t = target; n < NUM_TARGETS; n++, t++) {
        if (t->obj == &p->objgrp)
            break;
    }
    if (n < NUM_TARGETS &&
        t->adj_scrnHY - t->adj_scrnFY >= (transmitter1 - ULIM - 60) * 0.6) {
        float tpos2[3];

        tpos2[0] = p->objgrp.worldmat[3][0] + trans[0];
        tpos2[1] = p->objgrp.worldmat[3][1] + trans[1];
        tpos2[2] = p->objgrp.worldmat[3][2] + trans[2];
        MBWindowProject(tpos2, Cam[0].mat, 0, scr);
        if (t->adj_scrnHY - t->adj_scrnFY <= ny - scr[1]) {
            trans[0] = 0;
            trans[1] = 0;
            trans[2] = 0;
        }
    }

    /* 1: the new position is on screen */
    if (nx > LLIM + 30 && nx < RLIM - 30 && ny > ULIM + 40 &&
        ny < transmitter1 - 20) {
        if (num_targets > 1 &&
            (cx <= LLIM + 30 || cx >= RLIM - 30 || cy <= ULIM + 40 ||
             cy >= transmitter1 - 20)) {
            if (Cam[0].radius >= 80.0 || OnRotator < 0)
                LOCK_INLINE();
        }
        return 1;
    }

    /* 2: off screen vertically, but it moves back toward the middle */
    if (cx > LLIM + 30 && cx < RLIM - 30 && nx > LLIM + 30 &&
        nx < RLIM - 30 &&
        fabs(cy - lbl_00B891C4->vcenter) > fabs(ny - lbl_00B891C4->vcenter)) {
        if (num_targets > 1 &&
            (cy <= ULIM + 40 || cy >= transmitter1 - 20)) {
            if (Cam[0].radius >= 80.0 || OnRotator < 0)
                LockCamera(60, 1);
        }
        return 2;
    }

    /* 3: off screen horizontally, but it moves back toward the middle */
    if (cy > ULIM + 40 && cy < transmitter1 - 20 && ny > ULIM + 40 &&
        ny < transmitter1 - 20 &&
        fabs(cx - lbl_00B891C4->hcenter) > fabs(nx - lbl_00B891C4->hcenter)) {
        if (num_targets > 1 && (cx <= LLIM + 30 || cx >= RLIM - 30)) {
            if (Cam[0].radius >= 80.0 || OnRotator < 0)
                LockCamera(60, 1);
        }
        return 3;
    }

    /* 4: off screen both ways, but it moves back toward the middle */
    if (fabs(cy - lbl_00B891C4->vcenter) > fabs(ny - lbl_00B891C4->vcenter) &&
        fabs(cx - lbl_00B891C4->hcenter) > fabs(nx - lbl_00B891C4->hcenter)) {
        if (num_targets > 1 &&
            (cx <= LLIM + 30 || cx >= RLIM - 30 || cy <= ULIM + 40 ||
             cy >= transmitter1 - 20)) {
            if (Cam[0].radius >= 80.0 || OnRotator < 0)
                LOCK_INLINE();
        }
        return 4;
    }

    /* 6: try the move on the camera */
    if (!(nx <= LLIM + 30 || nx >= RLIM - 30 || ny <= ULIM + 40 ||
          ny >= transmitter1 - 20)) {
        tpos[0] = p->objgrp.worldmat[3][0];
        tpos[1] = p->objgrp.worldmat[3][1];
        tpos[2] = p->objgrp.worldmat[3][2];
        p->objgrp.worldmat[3][0] += trans[0];
        p->objgrp.worldmat[3][1] += trans[1];
        p->objgrp.worldmat[3][2] += trans[2];
        UpdateObjAttnOffset(&p->objgrp, p->attn_offset);
        if (someone_will_be_off_screen(i))
            LockCamera(60, 1);
        p->objgrp.worldmat[3][0] = tpos[0];
        p->objgrp.worldmat[3][1] = tpos[1];
        p->objgrp.worldmat[3][2] = tpos[2];
        UpdateObjAttnOffset(&p->objgrp, p->attn_offset);
        return 6;
    }

    /* 5: off screen; drop a move that takes it further away */
    {
        float oldlen2D, newlen2D;
        float oldpos[3];
        float newpos[3];

        Vis_H_Pix /= 2;
        Vis_V_Pix -= 0x40;
        oldlen2D = (cy - Vis_V_Pix) * (cy - Vis_V_Pix) +
                   (cx - Vis_H_Pix) * (cx - Vis_H_Pix);
        newlen2D = (ny - Vis_V_Pix) * (ny - Vis_V_Pix) +
                   (nx - Vis_H_Pix) * (nx - Vis_H_Pix);
        oldpos[0] = p->attn_offset[0] + p->objgrp.worldmat[3][0];
        oldpos[1] = p->attn_offset[1] + p->objgrp.worldmat[3][1];
        oldpos[2] = p->attn_offset[2] + p->objgrp.worldmat[3][2];
        oldpos[0] -= Cam[0].attn[0];
        oldpos[1] -= Cam[0].attn[1];
        oldpos[2] -= Cam[0].attn[2];
        newpos[0] = oldpos[0] + trans[0];
        newpos[1] = oldpos[1] + trans[1];
        newpos[2] = oldpos[2] + trans[2];

        if (BossType < 0) {
            if (sqrt(newpos[2] * newpos[2] + newpos[1] * newpos[1] +
                     newpos[0] * newpos[0]) >
                sqrt(oldpos[2] * oldpos[2] + oldpos[1] * oldpos[1] +
                     oldpos[0] * oldpos[0]))
                DROP_TRANS();
        } else if (newlen2D > oldlen2D) {
            float dx = Cam[0].attn[0] - p->objgrp.attn_pos[0];
            float dz = Cam[0].attn[2] - p->objgrp.attn_pos[2];
            float oldlen = dz * dz + dx * dx;

            dx -= trans[0];
            dz -= trans[2];
            if (dz * dz + dx * dx > oldlen)
                DROP_TRANS();
        }
    }

    if (cx <= LLIM + 30 || cx >= RLIM - 30 || cy <= ULIM + 40 ||
        cy >= transmitter1 - 20)
        TargetOffScreen = 1;
    else if (BossType >= 0)
        someone_will_be_off_screen(i);
    if (BossType < 0)
        someone_will_be_off_screen(i);

    if (OnRotator < 0) {
        if (!(Cam[0].radius >= max_radius))
            return 5;
    } else if (!(Cam[0].radius >= 80.0))
        return 5;
    if (!(ScreenUsageRatio >= 0.85))
        return 5;
    if (BossType >= 0) {
        if (num_targets > 1) {
            if (TargetOffScreen == 0) {
                LockCamera(60, 1);
            } else {
                lbl_00BEBF98 = 0;
                lbl_00BEC01C = 0;
                lbl_00BEC024 = 0;
            }
        }
    } else if (num_targets > 1)
        LOCK_INLINE();
    return 5;
}

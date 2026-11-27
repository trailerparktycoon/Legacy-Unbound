/* code\game\camera.c, part 32: recalc_lookat and _add_target (0x279D0-0x27B29).
 * recalc_lookat is a register-argument static (the camera number in ecx and
 * the reset flag in edi) that statics.txt exports for the asm callers; its
 * caller _add_target is in this unit. */

#include <math.h>
#include "shared/gdl_int.h"
#include "shared/gdl_static.h"
#include "game/camera.h"

void get_attn_pos(int num, float *pos);
void init_targets(void);

extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];  /* Cam */
extern struct TARGET lbl_00BEB260[NUM_TARGETS];  /* target */
extern int lbl_00BEC060;                         /* num_targets */
extern int lbl_00BEC00C;                         /* posbuf_idx */
extern int lbl_00BEB5B0;                         /* camera new position */
extern int lbl_00BEBFA4;                         /* current_transmitter */

#define Cam lbl_00BEB5E0
#define target lbl_00BEB260
#define num_targets lbl_00BEC060
#define posbuf_idx lbl_00BEC00C
#define current_transmitter lbl_00BEBFA4

#pragma auto_inline(off)
/* Re-aims camera num at its attention point; reset also restarts the
 * position buffer and recomputes the radius. */
GDL_STATIC void recalc_lookat(int num, int reset)
{
    struct CAMERA *c = &Cam[num];
    float pos[3];
    float dx, dy, dz;

    if (c->a_mode == 0 || c->a_mode == 1 || c->a_mode == 4)
        return;
    get_attn_pos(num, pos);
    if (reset) {
        c->attn[0] = pos[0];
        c->attn[1] = pos[1];
        c->attn[2] = pos[2];
        c->delta[0] = 0.0f;
        c->delta[1] = 0.0f;
        c->delta[2] = 0.0f;
        posbuf_idx = 0;
        lbl_00BEB5B0 = 2;
        current_transmitter = -1;
    }
    dx = c->wpos[0] - pos[0];
    dy = c->wpos[1] - pos[1];
    dz = c->wpos[2] - pos[2];
    if (reset)
        c->radius = sqrt(dx * dx + dy * dy + dz * dz);
}

void add_target(struct OBJGRP *obj)
{
    int i, n;
    struct TARGET *t;

    n = num_targets;
    if (n >= NUM_TARGETS)
        return;
    if (n == 0) {
        init_targets();
        n = num_targets;
    }
    for (i = 0, t = target; i < NUM_TARGETS; i++, t++) {
        if (obj == t->obj)
            return;
    }
    for (i = 0, t = target; i < NUM_TARGETS; i++, t++) {
        if (t->state == 0) {
            t->state = 1;
            t->obj = obj;
            n++;
            num_targets = n;
            posbuf_idx = 0;
            lbl_00BEB5B0 = 3;
            recalc_lookat(0, n == 1);
            return;
        }
    }
}

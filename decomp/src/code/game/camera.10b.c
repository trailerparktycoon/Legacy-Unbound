/* code\game\camera.c, tenth part b: _del_target. */
#include "game/camera.h"

#include "game/camera.h"

void get_attn_pos(int num, float *pos);

extern struct TARGET lbl_00BEB260[NUM_TARGETS];  /* target */
extern int lbl_00BEC060;                         /* num_targets */
#define lbl_00BEB6D8 (lbl_00BEB5E0[0].a_mode)    /* Cam[0].a_mode (0xBEB6D8) */
extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];  /* Cam */

void del_target(struct OBJGRP *obj)
{
    int i;
    struct TARGET *t;
    float pos[3];

    if (lbl_00BEC060 == 0)
        return;
    for (i = 0, t = lbl_00BEB260; i < NUM_TARGETS; i++, t++) {
        if (t->state != 0 && obj == t->obj) {
            t->state = 0;
            t->obj = 0;
            t->pos[0] = 0;
            t->pos[1] = 0;
            t->pos[2] = 0;
            lbl_00BEC060--;
            if (lbl_00BEB6D8 != 0 && lbl_00BEB6D8 != 1 && lbl_00BEB6D8 != 4)
                get_attn_pos(0, pos);
            return;
        }
    }
}

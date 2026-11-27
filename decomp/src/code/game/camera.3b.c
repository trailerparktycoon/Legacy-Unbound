/* code\game\camera.c, fourth part: _init_targets (0x23E10-0x23E3B).
 * DecHorz after it is parked (draft below under #if 0), and TransHorz after
 * that (register argument); see the commit message. */

#include <math.h>
#include "game/camera.h"

/* camera.c file statics, still used by the asm */
extern float lbl_00BEBFCC;           /* HorzOffset */
extern int lbl_00BEC060;

extern struct TARGET lbl_00BEB260[NUM_TARGETS];  /* target */

void init_targets(void)
{
    struct TARGET *t = lbl_00BEB260;
    int i;

    for (i = NUM_TARGETS; i != 0; i--, t++) {
        t->state = 0;
        t->obj = 0;
        t->pos[0] = 0;
        t->pos[1] = 0;
        t->pos[2] = 0;
    }
    lbl_00BEC060 = 0;
}

#if 0 /* parked: every byte but the final `return HorzOffset = 0`: the original
       * loads the float zero constant and `fst`s it to HorzOffset, cl stores
       * an immediate 0 first and then loads the constant. Tried 0.0f, 0.0,
       * (float)0.0 and a float local. */
float DecHorz(float amt)
{
    if (lbl_00BEBFCC > 0.0) {
        lbl_00BEBFCC -= amt;
        if (lbl_00BEBFCC <= 0.0)
            lbl_00BEBFCC = 0;
    } else if (lbl_00BEBFCC < 0.0) {
        lbl_00BEBFCC += amt;
        if (lbl_00BEBFCC >= 0.0)
            lbl_00BEBFCC = 0;
    }
    if (fabs(lbl_00BEBFCC) < amt)
        return lbl_00BEBFCC = 0.0f;
    return lbl_00BEBFCC;
}
#endif

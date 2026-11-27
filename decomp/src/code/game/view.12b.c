/* code\game\view.c, mod_objpos (0x89F40-0x8A274): the object browser's pad
 * handling. A PDB static, global here: objfix would drop a static nothing in
 * the unit calls, and ObjectMenu (view.12c.c) and AnimMenu (view.14.c) call
 * it from outside. MenuModFP is the PDB static of the fourth unit, repeated
 * here so cl passes its register arguments; objfix drops this copy. */

#include "game/view.h"

extern int lbl_0012BBC8;
extern float lbl_0012BC20; /* deltamul */
extern unsigned int lbl_00BEAD80[4];
extern unsigned int view_edges[4];

static float MenuModFP(int dir, int idx, float val, float step, float min, float max)
{
    int up, down;

    if (inputdelay)
        return val;
    if (lbl_0012BBC8 && (view_levels[idx] & 0x100000))
        step *= 5.0f;
    switch (dir) {
    case 1:
        up = 0x30;
        down = 0xc0;
        break;
    case 2:
        up = 0x8000000;
        down = 0x2000000;
        break;
    case 3:
        up = 0x4000000;
        down = 0x1000000;
        break;
    case 4:
        up = 0x400000;
        down = 0x800000;
        break;
    default:
        up = 3;
        down = 0xc;
        break;
    }
    if (up & view_levels[idx]) {
        val += step;
        inputdelay = nextdelay;
        if (val > max)
            val = min;
    }
    if (down & view_levels[idx]) {
        val -= step;
        inputdelay = nextdelay;
        if (val < min)
            val = max;
    }
    return val;
}

/* Moves the object by the pad, scaled by the held-button speed. */
void mod_objpos(void)
{
    float r, step2, step;

    if (lbl_00BEAD80[1])
        lbl_0012BC20 += 0.05;
    else
        lbl_0012BC20 = 1.0f;
    if (view_edges[1] & 0x40000) {
        objpyr[0] = 0;
        objpyr[1] = 0;
        objpyr[2] = 0;
        objpos[0] = objstartpos[0];
        objpos[1] = objstartpos[1];
        objpos[2] = objstartpos[2];
        return;
    }
    step = lbl_0012BC20 * 0.017453292522222223;
    if (step > 0.17453292522222225)
        step = 0.17453292522222225f;
    r = MenuModFP(1, 1, objpyr[0], -step, -6.2831855f, 6.2831855f);
    if (r > 3.141592654)
        r -= 6.283185308;
    else if (r <= -3.141592654)
        r += 6.283185308;
    objpyr[0] = r;
    r = MenuModFP(0, 1, objpyr[1], step, -6.2831855f, 6.2831855f);
    if (r > 3.141592654)
        r -= 6.283185308;
    else if (r <= -3.141592654)
        r += 6.283185308;
    objpyr[1] = r;
    step = lbl_0012BC20 * -0.1;
    objpos[0] = MenuModFP(3, 1, objpos[0], step, -10000.0f, 10000.0f);
    step = lbl_0012BC20 * 0.1;
    step2 = lbl_0012BC20 * 0.1;
    objpos[1] = MenuModFP(4, 1, objpos[1], step, -10000.0f, 10000.0f);
    objpos[2] = MenuModFP(2, 1, objpos[2], step2, -10000.0f, 10000.0f);
}

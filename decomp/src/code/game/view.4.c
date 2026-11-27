/* code\game\view.c, fourth unit: MenuModD and MenuModFP (0x898F0-0x89AA0),
 * the debug viewer's value modifiers. Both are static in the PDB and take
 * register arguments; they are global here as asm calls them. */

#include "shared/gdl_static.h"
#include "game/view.h"

extern int lbl_0012BBC8;

GDL_STATIC int MenuModD(int val, int idx, int step, int min, int dir, int max)
{
    int up, down;

    if (inputdelay)
        return val;
    if (lbl_0012BBC8 && (view_levels[idx] & 0x100000))
        step *= 5;
    switch (dir) {
    case 1:
        down = 0x30;
        up = 0xc0;
        break;
    case 2:
        down = 0x8000000;
        up = 0x2000000;
        break;
    case 3:
        down = 0x4000000;
        up = 0x1000000;
        break;
    case 4:
        down = 0x400000;
        up = 0x800000;
        break;
    default:
        down = 3;
        up = 0xc;
        break;
    }
    if (up & view_levels[idx]) {
        val += step;
        inputdelay = nextdelay;
        if (val >= max)
            val = min;
    }
    if (down & view_levels[idx]) {
        val -= step;
        inputdelay = nextdelay;
        if (val < min)
            val = max - 1;
    }
    return val;
}

GDL_STATIC float MenuModFP(int dir, int idx, float val, float step, float min, float max)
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

/* Stands in for the asm callers: cl only passes the register arguments
 * to statics it sees called. objfix drops this copy, as MainMenu lies
 * outside the unit. 64-bit builds keep only the real one (view.6.c). */
#ifdef _MSC_VER
void MainMenu(int a, float f)
{
    MenuModD(a, a, a, a, a, a);
    MenuModFP(a, a, f, f, f, f);
}
#else
int MainMenu(void);
#endif

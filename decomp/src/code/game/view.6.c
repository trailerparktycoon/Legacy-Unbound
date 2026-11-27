/* code\gameiew.c, sixth unit: _MainMenu (0x89C20-0x89E21), the debug
 * viewer's main menu; DispObjMenu, mod_objpos and ObjectMenu after it are
 * in view.12.c, view.12b.c and view.12c.c. MenuModD and MenuModFP are the PDB
 * statics of the fourth unit, repeated here so cl passes their register
 * arguments; objfix drops these copies. */

#include <string.h>
#include "shared/mb_model.h"
#include "game/view.h"

int printf(const char *fmt, ...);
void MBSetBGColor(int r, int g, int b);
char *MBOX_GetTextureName(int packed);

extern int lbl_0012BBC8;
extern int objanimidx;
void DisplayMenu(void);
extern char lbl_0012BBDC[];
extern char lbl_0012BBF0[];
extern char lbl_0012BC04[];
extern char lbl_0012BCC8[];
extern char lbl_0012BC18[];
extern float lbl_0012BC20;
extern unsigned int lbl_00BEAD80[4];
extern unsigned int lbl_00BEAF50[4];
extern unsigned int lbl_00BEAEC0[4];
extern unsigned int view_edges[4];
extern unsigned int view_rep_edges[4];

static int MenuModD(int val, int idx, int step, int min, int dir, int max)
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

/* The viewer's per-frame entry: reads the controller, then either shows the
 * top menu or runs the active sub-menu until it asks to leave. */
int MainMenu(void)
{
    int sel, r;

    text_clear();
    if (inputdelay > 0) {
        inputdelay--;
        nextdelay = 2;
    } else {
        inputdelay = 0;
        nextdelay = 8;
    }
    view_levels[0] = lbl_00BEAD80[0];
    view_edges[0] = lbl_00BEAF50[0];
    view_rep_edges[0] = lbl_00BEAEC0[0];
    view_levels[1] = lbl_00BEAD80[1];
    view_edges[1] = lbl_00BEAF50[1];
    view_rep_edges[1] = lbl_00BEAEC0[1];
    view_levels[2] = lbl_00BEAD80[2];
    view_edges[2] = lbl_00BEAF50[2];
    view_rep_edges[2] = lbl_00BEAEC0[2];
    view_levels[3] = lbl_00BEAD80[3];
    view_edges[3] = lbl_00BEAF50[3];
    view_rep_edges[3] = lbl_00BEAEC0[3];
    if (MenuActive < 0) {
        MBSetBGColor(0, 0, 0);
        sel = MenuSelect;
        MenuSelect = MenuModD(MenuSelect, 0, 1, 0, 0, 5);
        if (MenuSelect != sel)
            printf(lbl_0012BBDC, lbl_0012BB8C[MenuSelect].desc);
        DisplayMenu();
        if (!inputdelay && (view_edges[0] & 0x2000000)) {
            MenuActive = MenuSelect;
            printf(lbl_0012BBF0, lbl_0012BB8C[MenuSelect].desc);
            return 0;
        }
        return 0;
    }
    r = lbl_0012BB8C[MenuActive].func();
    if (r == 1) {
        MenuActive = -1;
        printf(lbl_0012BC04);
    } else if (r == 2) {
        return 2;
    }
    MenuPrev = MenuActive;
    if (view_edges[0] & 0x100000) {
        bgcolor++;
        if ((unsigned int)bgcolor >= 9)
            bgcolor = 0;
    }
    return 0;
}

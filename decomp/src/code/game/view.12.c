/* code\game\view.c, DispObjMenu (0x89E30-0x89F34): the object browser's
 * list. Non-matching (config/xbox/nonmatching.txt): the logic, registers
 * and stack slots are the target's and the code fits the range exactly, but
 * cl here sets up the 0x18 list offset (shl) before the row counter (mov
 * esi, 3) and adds the offset to objdefs the other way round, where the
 * target does the reverse. A PDB static; global here, as cl would otherwise
 * pass its argument in a register and ObjectMenu (view.12c.c) calls it. */

#include <string.h>
#include "shared/mb_model.h"
#include "game/view.h"

extern int objanimidx;
extern char lbl_0012BC18[];

/* Lists the model's objects, a window of 38 around the pick, and the
 * pick's animation count. */
void DispObjMenu(MODELHEADER *mh)
{
    int min, max, i, len;

    if (mh->objdef_cnt < 0x26) {
        min = 0;
        max = mh->objdef_cnt;
    } else {
        max = whichobject[whichmodel] + 0x13;
        if (max < 0x26)
            max = 0x26;
        if (max >= mh->objdef_cnt)
            max = mh->objdef_cnt;
        min = max - 0x26;
    }
    for (i = min; i < max; i++) {
        if (i == whichobject[whichmodel]) {
            xyechofc(0xFFFF00, 1, 3 + i - min, mh->objdefs[i].name);
            len = strlen(mh->objdefs[i].name);
            if (mh->objdefs[i].nframes > 0)
                xyechofc(0xFFFF00, len + 3, 3 + i - min, lbl_0012BC18, objanimidx);
        } else {
            xyechofc(0xFFFFFF, 1, 3 + i - min, mh->objdefs[i].name);
        }
    }
}

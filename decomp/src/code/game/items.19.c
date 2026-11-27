/* code\game\items.c, tail: 0x56300-0x56376 (do_items). */
#include "game/items.h"

struct atreelist;

extern int help;
extern int paused;
extern struct atreelist *lbl_00BD4880;   /* world item models */
extern struct atreelist *lbl_00BD487C;   /* level item models */
extern struct atreelist *lbl_00BD4920;   /* weapon models */
extern struct atreelist *lbl_00BD12C4;   /* powerup models */

void ProcessItems(void);
void DoTexMods(struct atreelist *list);
void DoPlayerTexMods(int pnum);
void DoSpecialTexmods(void);

void do_items(void)
{
    int i;

    if (paused | help)
        return;
    ProcessItems();
    if (lbl_00BD4880)
        DoTexMods(lbl_00BD4880);
    if (lbl_00BD487C)
        DoTexMods(lbl_00BD487C);
    if (lbl_00BD4920)
        DoTexMods(lbl_00BD4920);
    if (lbl_00BD12C4)
        DoTexMods(lbl_00BD12C4);
    for (i = 0; i < 4; i++)
        DoPlayerTexMods(i);
    DoSpecialTexmods();
}

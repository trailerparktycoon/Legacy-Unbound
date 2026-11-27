/* code\game\critter.c, 0x3A7F0-0x3A840 (_ProcessCritterList). CritterGolemAI
 * and _ProcessCritter (0x3A1D0-0x3A7F0) are critter.37.c. */

#include "game/critter.h"

extern short lbl_00BEAB40;           /* frame counter */
extern int lbl_00BEAB60;             /* critters in use */

extern void CritterInitPlayerData(void);
extern int ProcessCritter(struct crit_inst *crit);

int ProcessCritterList(void)
{
    int total = 0;
    int i;

    lbl_00BEAB40++;
    CritterInitPlayerData();
    for (i = 0; i < lbl_00BEAB60; i++) {
        if (CritterInsts[i].type)
            total += ProcessCritter(&CritterInsts[i]);
    }
    return total;
}

/* code\game\critter.c, 0x31B90-0x31BD0 (CritterLoadFile). CritterLoadDone
 * (0x31AC0) is parked: cl folds the original's address-of-field locals
 * (esi = &d->loaded, edi = d, ebx = 0) away and numbers the registers
 * differently in every variant tried; it also calls GetCritterDesc, which
 * takes register arguments. */
#include "game/critter.h"
#include "game/glue.h"

extern void CritterInitHeader(struct crit_header *h, void *data);

extern int lbl_00BEAD38;                    /* loaded header count */
extern struct crit_header lbl_00BDFBA0[];
extern void *lbl_00BEACC0[];

int CritterLoadFile(const char *dir, const char *name)
{
    int idx = lbl_00BEAD38++;
    void *data = AllocFile(dir, name);

    lbl_00BEACC0[idx] = data;
    CritterInitHeader(&lbl_00BDFBA0[idx], data);
    return idx;
}

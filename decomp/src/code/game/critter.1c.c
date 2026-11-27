/* code\game\critter.c, third part: 0x31930-0x31950 (_CritterTypeLoaded).
 * GetCritterDesc, CritterLoadFinish and CritterAllocType (0x31650-0x31930)
 * are parked: they take register arguments and are called from later in
 * the file. */
#include "game/critter.h"

extern struct crit_type *lbl_00BEABE0[];     /* by etype * 6 + subtype */

struct crit_type *CritterTypeLoaded(int type, int sub)
{
    return lbl_00BEABE0[type * 6 + sub];
}

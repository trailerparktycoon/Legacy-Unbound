/* code\game\critter.c, second part: 0x31AA0-0x31AC0 (CritterBGLoadFile).
 * CritterLoadAllTypes and CritterLoadStartNext (0x31950-0x31AA0) are parked:
 * they call the register-argument CritterAllocType and CritterLoadFinish.
 * CritterBGLoadFile is global: world.c's folded BGLoadWorldFile resolves to it. */
#include "mb/mb_model.h"

void CritterBGLoadFile(struct fileinfo *f)
{
    if (f->done != 2)
        f->destbuf += f->destbufsize;
}

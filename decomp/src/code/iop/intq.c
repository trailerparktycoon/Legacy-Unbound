/* code\iop\intq.c: voice key-on/off and SPU interrupt bookkeeping.
 * spuSetKON is not in the retail image. spuIntEnable, spuIntAdd,
 * spuIntRemoveOne and spuIntRemoveMany are all 6 bytes in the PDB and
 * /OPT:ICF folded them into the one copy at 0xB0940. */
#include "iop/iop.h"
#include "iop/intq.h"

extern struct alarm_param_s ap; /* file statics in the original */
extern int sIntEnable;

void spuSetKOFF(int core, int voice_mask)
{
    ap.koff[core] |= voice_mask;
    sceSdSetSwitch(core | SD_S_KOFF, voice_mask);
}

int spuIntEnable(int core, int yes)
{
    return sIntEnable;
}

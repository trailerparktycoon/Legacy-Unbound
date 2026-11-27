/* Uninitialised data of code/iop/intq.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

#include "iop/intq.h"

int sIntEnable = 0;
struct alarm_param_s ap = {0}; /* PDB type (iop/intq.h) */
int sNumActiveEndFuncs = 0;
int bIRQ = 0;

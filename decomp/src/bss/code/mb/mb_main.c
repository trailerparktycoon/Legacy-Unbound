/* Uninitialised data of code/mb/mb_main.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

#include "mb/mb_objects.h"

unsigned int lbl_00147FE8[0x2] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned int lbl_00147FF0[0x80] = {0}; /* a global; type not in the PDB, size from the next symbol */
MBGLOBAL MboxGlobal = {0}; /* a global; type from mb/mb_objects.h (the C that uses it), size from the next symbol */
unsigned int lbl_00148208 = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int lbl_0014820C = 0; /* a global; type not in the PDB, size from the next symbol */
int lbl_00148210 = 0;
float k2PI_00148214 = 0;
unsigned int lbl_00148218 = 0;

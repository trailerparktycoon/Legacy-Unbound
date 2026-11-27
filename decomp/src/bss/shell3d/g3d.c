/* Uninitialised data of shell3d/g3d.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

#include "shell3d/g3d_c.h"

float k2PI_001592D0 = 0;
struct g3ddx8hal_c g_3dhal = {0}; /* a global; g3ddx8hal (shell3d/g3d.h, laid out from the PDB) as C (shell3d/g3d_c.h), size from the next symbol */

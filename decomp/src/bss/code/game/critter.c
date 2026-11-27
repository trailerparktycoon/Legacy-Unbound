/* Uninitialised data of code/game/critter.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

struct crit_desc *lbl_00134A78 = 0;
struct fileinfo *lbl_00134A7C = 0;
int lbl_00134A80 = 0;
int lbl_00134A84 = 0;
struct crit_inst *lbl_00134A88 = 0;
unsigned int MaxCritInsts = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int lbl_00134A90 = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int lbl_00134A94 = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int lbl_00134A98 = 0; /* a global; type not in the PDB, size from the next symbol */

/* Uninitialised data of code/game/gamedefs.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

unsigned int recording_now = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int lbl_00135448 = 0; /* a global; type not in the PDB, size from the next symbol */
int doprint_0013544C = 0;

/* Uninitialised data of code/mb/ml_timer.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

struct blitinst **extern_timerblits = 0;
int extern_num = 0;
unsigned int TimerTexidx = 0; /* a global; type not in the PDB, size from the next symbol */

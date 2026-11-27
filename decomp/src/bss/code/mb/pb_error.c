/* Uninitialised data of code/mb/pb_error.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

int mb_initialized = 0;
int pbErrorDie_h = 0;

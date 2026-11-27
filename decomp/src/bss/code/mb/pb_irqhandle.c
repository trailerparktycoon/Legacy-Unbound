/* Uninitialised data of code/mb/pb_irqhandle.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

unsigned short pb_last_geom_seq = 0;

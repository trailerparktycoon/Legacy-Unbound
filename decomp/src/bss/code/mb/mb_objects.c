/* Uninitialised data of code/mb/mb_objects.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

int dbg_sync_sort_objects = 0;

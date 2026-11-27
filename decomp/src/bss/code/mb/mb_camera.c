/* Uninitialised data of code/mb/mb_camera.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

unsigned int pb_use_mb_camera = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int pb_fix_camera_hack = 0; /* a global; type not in the PDB, size from the next symbol */

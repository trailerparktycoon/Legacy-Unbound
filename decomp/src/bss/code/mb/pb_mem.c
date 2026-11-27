/* Uninitialised data of code/mb/pb_mem.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

unsigned int pb_mem_tracking_enabled = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int sp_mem_idx = 0; /* a global; type not in the PDB, size from the next symbol */

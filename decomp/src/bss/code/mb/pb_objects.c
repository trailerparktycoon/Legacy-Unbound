/* Uninitialised data of code/mb/pb_objects.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

unsigned int pb_use_dma_scheduler_obj_safe = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int bdb[0x3] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned int pb_barrels_keepa = 0; /* a global; type not in the PDB, size from the next symbol */

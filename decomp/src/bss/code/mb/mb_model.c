/* Uninitialised data of code/mb/mb_model.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

unsigned int bad_model_geom = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int bad_model_subobjs[0x2] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned int bad_model_end = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int bad_model_tex = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int bad_model_tex_end = 0; /* a global; type not in the PDB, size from the next symbol */

/* Uninitialised data of code/game/psfx.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

int plyr_data_type[0x4] = {0};
struct player *partner_parent = 0; /* PDB type */
char tbuf_00136AAC[0x20] = {0};
void *plyr_data_mem[0x10] = {0}; /* not in the PDB; void *[16] where C uses it */

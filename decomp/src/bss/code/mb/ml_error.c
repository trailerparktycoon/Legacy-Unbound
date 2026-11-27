/* Uninitialised data of code/mb/ml_error.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

unsigned char next_error = 0;
__declspec(align(1)) unsigned char lbl_0014D781[0x807] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned char num_errors = 0;
unsigned char errorlist[0x240] = {0}; /* char[0x40][0x9] */
char empty_line[0x40] = {0};
unsigned char first_error = 0;
int errors_inited = 0;
unsigned int break_wait_count[0x2] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned int strLogfile[0x40] = {0}; /* a global; type not in the PDB, size from the next symbol */

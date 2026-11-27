/* Uninitialised data of code/mb/pb_utils.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

unsigned int sStartTime = 0;
unsigned int sCPUTime = 0;
unsigned int sHBlnks = 0;
unsigned int pbReachedMainLoop = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int pbPulseStartTime = 0; /* pbPulseTime's static StartTime */
unsigned int sRandomSeed = 0; /* a global; type not in the PDB, size from the next symbol */

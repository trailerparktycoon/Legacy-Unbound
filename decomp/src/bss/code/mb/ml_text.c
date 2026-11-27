/* Uninitialised data of code/mb/ml_text.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

int text_y = 0;
int text_color = 0;
int screen_dirty = 0;
unsigned int DoDebug = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int XYPrintfUseMBFonts = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int XYPrintBlackBG = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int XYPrintPriority = 0; /* a global; type not in the PDB, size from the next symbol */

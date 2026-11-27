/* Uninitialised data of code/game/player.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

int lbl_001369F0[0x5] = {0};
struct blitinst *lbl_00136A04 = 0;
int lbl_00136A08 = 0;
char lbl_00136A0C[0x20] = {0};
struct blitinst *lbl_00136A2C[4] = {0};
struct blitinst *lbl_00136A3C[4] = {0};
unsigned int lbl_00136A4C = 0; /* a global; type not in the PDB, size from the next symbol */
int alpha_00136A50 = 0;
unsigned int PlayerWindowsHidden = 0; /* a global; type not in the PDB, size from the next symbol */
int ExtraPowerupCount = 0;
int lbl_00136A5C = 0;
int lbl_00136A60 = 0;
int lbl_00136A64 = 0;
int randpottype = 0;

/* Uninitialised data of code/game/boss.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

int HealthMeterNextX = 0;
struct blitinst *HealthMeterFG[0x3][0x2] = {0}; /* PDB type */
struct blitinst *HealthMeterBG[0x3][0x2] = {0}; /* PDB type */
int HealthMeterNum = 0;
int HealthMeterXL[0x3] = {0};
float HealthMeterMaxValue[0x3] = {0};
int HealthMeterX = 0;
int HealthMeterXR[0x3] = {0};
float HealthMeterValue[0x3] = {0};
int HealthMeterNPieces[0x3] = {0};
unsigned int BossActive = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int BossIsDead = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned char BossIsDying[0x6] = {0}; /* a global; type not in the PDB, size from the next symbol */

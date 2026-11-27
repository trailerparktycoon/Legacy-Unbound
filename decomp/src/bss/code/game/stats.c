/* Uninitialised data of code/game/stats.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

unsigned char StartSessionFlag = 0;
unsigned char StartGameFlag[0x4] = {0};

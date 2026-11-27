/* Uninitialised data of code/game/lights.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

float AmbientSpecialValue = 0;
float AmbientSpecialTime = 0;
float AmbientSpecialCurValue = 0;

/* Uninitialised data of code/game/menu.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

unsigned int lbl_0013629C = 0;
int lbl_001362A0 = 0;
int lbl_001362A4 = 0;
int lbl_001362A8 = 0;
int lbl_001362AC = 0;
int lbl_001362B0 = 0;
float lbl_001362B4 = 0;
int menu_opt_open = 0;
int menu_opt_kill = 0;
int menu_opt_adjust = 0;
int menu_opt_reload = 0;
int menu_opt_crystals = 0;
int menu_opt_garg_items = 0;

/* Uninitialised data of code/game/shop.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

int scroll_flag[0x4] = {0};
unsigned int pile_val[0xc] = {0}; /* int[0x3][0x4] */
unsigned int pile_maxy[0xc] = {0}; /* int[0x3][0x4] */
int buyvoice = 0;
int curfreeze[0x4] = {0};
int shop_did_setup = 0;
unsigned int pile_cury[0xc] = {0}; /* int[0x3][0x4] */
int last_available[0x4] = {0};
int shop_from_menu = 0;
int top_y[0x4] = {0};
int cursor_y[0x4] = {0};
unsigned int pile_type[0xc] = {0}; /* int[0x3][0x4] */
int shop_minprice = 0;
float timer_00137460 = 0;

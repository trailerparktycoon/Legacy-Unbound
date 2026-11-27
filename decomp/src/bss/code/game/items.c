/* Uninitialised data of code/game/items.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

float item_wobj_snd[0x96] = {0};
float item_wobj_starty[0x96] = {0};
int default_gen_count = 0;
float item_wobj_endy[0x96] = {0};
float item_wobj_y[0x96] = {0};
float item_wobj_inity[0x96] = {0};
char tbuf_00136210[0x20] = {0};
struct TRANSMITTER *CrystalCam = 0; /* not in the PDB; a pointer where C uses it */

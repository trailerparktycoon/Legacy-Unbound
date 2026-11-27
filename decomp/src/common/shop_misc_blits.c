/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

struct blitinst;

struct blitinst *lbl_00BACA60[4][6] = {0}; /* shop_misc_blits (shop_all.h) */
unsigned char lbl_00BACAC0[0x4] = {0};
__declspec(align(32)) unsigned char lbl_00BACAE0[0x400] = {0};

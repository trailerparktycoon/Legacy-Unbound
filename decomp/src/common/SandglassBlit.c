/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

struct blitinst *lbl_00BD4CC0[0x4] = {0}; /* a pointer array where C uses it */

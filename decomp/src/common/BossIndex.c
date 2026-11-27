/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

unsigned char BossIndex[0x4] = {0};
unsigned char lbl_00BED088[0x4] = {0};

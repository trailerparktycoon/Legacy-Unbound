/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

unsigned char lbl_00BEDB40[0x80] = {0};
unsigned char lbl_00BEDBC0[0x4] = {0};
unsigned char lbl_00BEDBC4[0x4] = {0};
char *lbl_00BEDBC8 = 0; /* a pointer where C uses it */
unsigned char lbl_00BEDBCC[0x4] = {0};
unsigned char lbl_00BEDBD0[0x4] = {0};
unsigned char lbl_00BEDBD4[0x4] = {0};
unsigned char lbl_00BEDBD8[0x4] = {0};
unsigned char lbl_00BEDBDC[0x4] = {0};

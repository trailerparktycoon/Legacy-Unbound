/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

unsigned char lbl_00BD4AD0[0x4] = {0};
unsigned char lbl_00BD4AD4[0x4] = {0};
unsigned char lbl_00BD4AD8[0x4] = {0};
unsigned int lbl_00BD4ADC = 0; /* a global; type not in the PDB, size from the next symbol */
struct TRANSMITTER *lbl_00BD4AE0[2] = {0}; /* C's type (as src/ declares it) */
struct item *lbl_00BD4AE8 = 0; /* C's type (as src/ declares it) */
unsigned char lbl_00BD4AEC[0x4] = {0};
unsigned char GargoyleState[0x4] = {0};

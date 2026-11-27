/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

struct coltri;
__declspec(align(1)) unsigned char lbl_00BAC0E4[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC0E8[0x4] = {0};
__declspec(align(4)) struct coltri *col_tri = 0; /* C's type (as src/ declares it) */
unsigned int lbl_00BAC0F0[0x4] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned int lbl_00BAC100[0xd] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned int lbl_00BAC134[0x4] = {0}; /* a global; type not in the PDB, size from the next symbol */
struct worldobj *lbl_00BAC144 = 0; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char lbl_00BAC148[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC14C[0x1] = {0};
__declspec(align(1)) unsigned char lbl_00BAC14D[0x3] = {0}; /* a global; type not in the PDB, size from the next symbol */
__declspec(align(1)) unsigned char lbl_00BAC150[0x4] = {0};

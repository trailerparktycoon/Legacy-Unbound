/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

struct atreelist;
struct mbnode;

unsigned char lbl_00BDA6F8[0x4] = {0};
unsigned char enemy_delete_ok[0x4] = {0};
unsigned char lbl_00BDA700[0x4] = {0};
unsigned int lbl_00BDA704[0x7] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned char enemy_floor_col[0x48] = {0};
unsigned int lbl_00BDA768[0x6] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned char lbl_00BDA780[0x400] = {0};
unsigned char lbl_00BDAB80[0x400] = {0};
struct atreelist *lbl_00BDAF80[45] = {0}; /* C's type (game/enemy_2.h) */
unsigned int lbl_00BDB034[0x3] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned char lbl_00BDB040[0xB4] = {0};
unsigned int lbl_00BDB0F4[0x3] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned char lbl_00BDB100[0xB4] = {0};
unsigned char lbl_00BDB1B4[0x4] = {0};
struct mbnode *lbl_00BDB1B8 = 0; /* C's type (game/enemy_2.h) */
unsigned char lbl_00BDB1BC[0x4] = {0};
unsigned char lbl_00BDB1C0[0x4] = {0};
unsigned int lbl_00BDB1C4[0x7] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned char lbl_00BDB1E0[0xB4] = {0};

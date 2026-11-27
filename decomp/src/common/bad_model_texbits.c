/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

__declspec(align(1)) unsigned char bad_model_texbits[0xA] = {0};
__declspec(align(1)) unsigned char lbl_00BA697A[0x2] = {0}; /* a global; type not in the PDB, size from the next symbol */
__declspec(align(1)) unsigned char lbl_00BA697C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BA6980[0x2A0] = {0};
__declspec(align(1)) unsigned char lbl_00BA6C20[0x1F8] = {0};
unsigned int lbl_00BA6E18[0x2] = {0}; /* a global; type not in the PDB, size from the next symbol */
__declspec(align(1)) unsigned char lbl_00BA6E20[0x10] = {0};
unsigned int lbl_00BA6E30[0x4] = {0}; /* a global; type not in the PDB, size from the next symbol */
__declspec(align(1)) unsigned char bad_model_romtexs[0x40] = {0};
__declspec(align(1)) unsigned char lbl_00BA6E80[0x4] = {0};

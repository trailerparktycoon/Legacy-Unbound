/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char got_it[0xC] = {0};
__declspec(align(1)) unsigned char lbl_00BCD46C[0x8] = {0};
__declspec(align(1)) unsigned char lbl_00BCD474[0x30] = {0};
__declspec(align(1)) unsigned char lbl_00BCD4A4[0x20] = {0};
__declspec(align(1)) unsigned char lbl_00BCD4C4[0x84] = {0};
__declspec(align(1)) unsigned char lbl_00BCD548[0x8] = {0};
__declspec(align(1)) unsigned char lbl_00BCD550[0x34] = {0};
__declspec(align(1)) unsigned char lbl_00BCD584[0x17C] = {0};

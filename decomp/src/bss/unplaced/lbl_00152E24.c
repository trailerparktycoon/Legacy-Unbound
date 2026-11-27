/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char lbl_00152E24[0x1] = {0};
__declspec(align(1)) unsigned char lbl_00152E25[0x2730] = {0};
__declspec(align(1)) unsigned char lbl_00155555[0x3D7B] = {0};

/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char NumSpewItems[0x14] = {0};
__declspec(align(1)) unsigned char SpewItems[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BED0A4[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BED0A8[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BED0AC[0x1F4] = {0};

/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char lbl_00BED984[0x10] = {0};
__declspec(align(1)) unsigned char lbl_00BED994[0xC] = {0};
__declspec(align(1)) unsigned char audioTrackData[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BED9A4[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BED9A8[0x8] = {0};
__declspec(align(1)) unsigned char lbl_00BED9B0[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BED9B4[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BED9B8[0xD8] = {0};

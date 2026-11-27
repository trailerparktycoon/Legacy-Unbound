/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char lbl_00BED378[0x8] = {0};
__declspec(align(1)) unsigned char tempTrackData[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BED384[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BED388[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BED38C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BED390[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BED394[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BED398[0xC] = {0};
__declspec(align(1)) unsigned char lbl_00BED3A4[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BED3A8[0x5D8] = {0};

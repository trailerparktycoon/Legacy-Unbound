/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char lbl_00159790[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00159794[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00159798[0x4] = {0};
__declspec(align(1)) unsigned char lbl_0015979C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_001597A0[0x8] = {0};
__declspec(align(1)) unsigned char lbl_001597A8[0x40] = {0};
__declspec(align(1)) unsigned char lbl_001597E8[0xC0] = {0};
__declspec(align(1)) unsigned char lbl_001598A8[0x8] = {0};

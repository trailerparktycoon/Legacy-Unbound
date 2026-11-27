/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char lbl_00BDFB44[0x1C] = {0};
__declspec(align(1)) unsigned char AudioArgs[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BDFB64[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BDFB68[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BDFB6C[0x14] = {0};

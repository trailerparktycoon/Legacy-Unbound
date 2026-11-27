/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char lbl_00BEC904[0x1C] = {0};
__declspec(align(1)) unsigned char ScrollText[0x18] = {0};
__declspec(align(1)) unsigned char lbl_00BEC938[0x8] = {0};
__declspec(align(1)) unsigned char lbl_00BEC940[0x68] = {0};
__declspec(align(1)) unsigned char lbl_00BEC9A8[0x18] = {0};

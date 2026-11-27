/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char InvDynGridSize[0x2] = {0};
__declspec(align(1)) unsigned char lbl_00BDF2A2[0x2] = {0};
__declspec(align(1)) unsigned char MaxEnemyRad[0x4] = {0};
__declspec(align(1)) unsigned char DynGridMinX[0x4] = {0};
__declspec(align(1)) unsigned char DynGridSize[0x4] = {0};
__declspec(align(1)) unsigned char DynGridMinZ[0x4] = {0};
__declspec(align(1)) unsigned char MaxItemRad[0x4] = {0};

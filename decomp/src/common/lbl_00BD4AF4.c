/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char lbl_00BD4AF4[0xC] = {0};
__declspec(align(1)) unsigned char EnemyType[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4B04[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4B08[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4B0C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4B10[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4B14[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4B18[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4B1C[0x4] = {0};

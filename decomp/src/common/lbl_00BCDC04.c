/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char lbl_00BCDC04[0x1C] = {0};
__declspec(align(1)) unsigned char GamePrefs[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCDC24[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCDC28[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCDC2C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCDC30[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCDC34[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCDC38[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCDC3C[0x4] = {0};

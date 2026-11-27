/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char audQueMod[0x8] = {0};
__declspec(align(1)) unsigned char DcsLoadData[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BEDAA4[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BEDAA8[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BEDAAC[0xC] = {0};
__declspec(align(1)) unsigned char lbl_00BEDAB8[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BEDABC[0x74] = {0};
__declspec(align(1)) unsigned char lbl_00BEDB30[0x10] = {0};

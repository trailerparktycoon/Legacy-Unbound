/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char aabCardState[0x4] = {0};
__declspec(align(1)) unsigned char aabCardType[0x4] = {0};
__declspec(align(1)) unsigned char aabCardFree[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCDEF4[0xC] = {0};
__declspec(align(1)) unsigned char all_dirs[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCDF04[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCDF08[0x1] = {0};
__declspec(align(1)) unsigned char lbl_00BCDF09[0x1] = {0};
__declspec(align(1)) unsigned char lbl_00BCDF0A[0x1] = {0};
__declspec(align(1)) unsigned char lbl_00BCDF0B[0x1] = {0};
__declspec(align(1)) unsigned char lbl_00BCDF0C[0x1] = {0};
__declspec(align(1)) unsigned char lbl_00BCDF0D[0x1] = {0};
__declspec(align(1)) unsigned char lbl_00BCDF0E[0x1] = {0};
__declspec(align(1)) unsigned char lbl_00BCDF0F[0x15] = {0};
__declspec(align(1)) unsigned char lbl_00BCDF24[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCDF28[0x2] = {0};
__declspec(align(1)) unsigned char lbl_00BCDF2A[0x2A] = {0};
__declspec(align(1)) unsigned char lbl_00BCDF54[0x2C] = {0};
__declspec(align(1)) unsigned char lbl_00BCDF80[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCDF84[0x4] = {0};
__declspec(align(1)) struct atreelist *lbl_00BCDF88 = 0; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char lbl_00BCDF8C[0x4] = {0};
__declspec(align(1)) unsigned char GlobalInten[0x4] = {0};
__declspec(align(1)) unsigned char DLodBias[0x4] = {0};
__declspec(align(1)) unsigned char LodBias[0x4] = {0};
__declspec(align(1)) unsigned char Ambient[0x4] = {0};
__declspec(align(1)) unsigned char CurLodBias[0x20] = {0};

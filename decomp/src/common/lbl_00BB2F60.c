/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char lbl_00BB2F60[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BB2F64[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BB2F68[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BB2F6C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BB2F70[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BB2F74[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BB2F78[0x8] = {0};
__declspec(align(1)) unsigned char lbl_00BB2F80[0x10] = {0};
__declspec(align(1)) unsigned char lbl_00BB2F90[0x10] = {0};
__declspec(align(1)) unsigned char lbl_00BB2FA0[0x520] = {0};
__declspec(align(1)) unsigned char lbl_00BB34C0[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BB34C4[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BB34C8[0x18] = {0};
__declspec(align(1)) unsigned char lbl_00BB34E0[0x4] = {0};
__declspec(align(1)) unsigned char NumDemos[0xC] = {0};
__declspec(align(1)) unsigned char secret_pos[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BB34F4[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BB34F8[0x4] = {0};
__declspec(align(1)) unsigned char numitembak[0x4] = {0};
__declspec(align(1)) unsigned char secret_leader[0x4] = {0};
__declspec(align(1)) unsigned char recorded_wave[0x4] = {0};
__declspec(align(1)) unsigned char CurDemoIdx[0x18] = {0};
__declspec(align(1)) unsigned char itemstatus[0x800] = {0};

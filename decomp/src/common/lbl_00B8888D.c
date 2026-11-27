/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char lbl_00B8888D[0x13] = {0};
__declspec(align(1)) unsigned char pb_global_frame[0x4C] = {0};
__declspec(align(1)) unsigned char pb_global_error[0x14] = {0};
__declspec(align(1)) unsigned char dispenv[0x10] = {0};
__declspec(align(1)) unsigned char lbl_00B88910[0x10] = {0};
__declspec(align(1)) unsigned char lbl_00B88920[0x1] = {0};
__declspec(align(1)) unsigned char lbl_00B88921[0x1] = {0};
__declspec(align(1)) unsigned char lbl_00B88922[0x6] = {0};
__declspec(align(1)) unsigned char pb_global_diag[0x18] = {0};
__declspec(align(1)) unsigned char pb_global_blit[0x20] = {0};

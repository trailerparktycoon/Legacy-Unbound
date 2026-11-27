/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char lbl_00138314[0x5A8] = {0};
__declspec(align(1)) unsigned char lbl_001388BC[0x14] = {0};
__declspec(align(4)) void *fixed_tl = 0; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char fixed_bl[0x4] = {0};
__declspec(align(1)) unsigned char fixed_mem[0x1084] = {0};
__declspec(align(1)) unsigned char lbl_0013995C[0xC] = {0};
__declspec(align(4)) void *fixed_td = 0; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char fixed_bd[0x4] = {0};
__declspec(align(1)) unsigned char fixed_built[0x8] = {0};

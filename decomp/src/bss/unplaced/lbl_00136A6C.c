/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

struct worldobj;
__declspec(align(4)) struct worldobj *lbl_00136A6C = 0; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char lbl_00136A70[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00136A74[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00136A78[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00136A7C[0xC] = {0};
__declspec(align(1)) unsigned char lbl_00136A88[0x10] = {0};

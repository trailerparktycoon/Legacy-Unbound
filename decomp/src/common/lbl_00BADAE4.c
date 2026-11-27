/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

struct blitinst;
__declspec(align(1)) unsigned char lbl_00BADAE4[0x1C] = {0};
__declspec(align(4)) struct blitinst *shop_bg[4][5] = {0}; /* C's type (as src/ declares it) */

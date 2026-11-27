/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char numwobjbak[0x20] = {0};
__declspec(align(1)) unsigned char wobjptrg[0xA0] = {0};
__declspec(align(1)) unsigned char wobjtrg[0xA0] = {0};

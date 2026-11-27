/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

struct mbnode;
__declspec(align(1)) struct mbnode *MBLastObjParentNode = 0; /* C's type (as src/ declares it) */
__declspec(align(4)) struct mbnode *MBFirstParentNode = 0; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char lbl_00B8A11C[0x4] = {0};

/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char dist_object_count[0x4] = {0};
__declspec(align(1)) struct mbnode *MBPreSortParentNode = 0; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char psys_object_count[0x8] = {0};

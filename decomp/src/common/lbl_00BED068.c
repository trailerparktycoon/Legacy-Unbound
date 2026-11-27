/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char lbl_00BED068[0x8] = {0};
__declspec(align(1)) unsigned char BossStartPos[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BED074[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BED078[0x4] = {0};
__declspec(align(1)) unsigned char BossKeySfx[0x4] = {0};
__declspec(align(1)) void *BossCritInst = 0; /* C's type (as src/ declares it) */

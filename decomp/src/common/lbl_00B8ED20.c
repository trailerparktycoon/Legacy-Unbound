/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

#include "game/enemy_2.h"

__declspec(align(1)) unsigned char sort_object_count[0x4] = {0};
__declspec(align(1)) struct mbnode *MBDistObjParentNode = 0; /* C's type (as src/ declares it) */
__declspec(align(1)) struct mbnode *MBObjectParentNode = 0; /* C's type (game/enemy_2.h) */
__declspec(align(1)) struct mbnode *MBSortObjParentNode = 0; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char cam_yaw_cos[0x10] = {0};

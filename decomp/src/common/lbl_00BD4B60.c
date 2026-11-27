/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

#include "shared/gauntworld.h"

__declspec(align(1)) struct enemy_data *EnemyData[8] = {0}; /* C's type (shared/gauntworld.h) */

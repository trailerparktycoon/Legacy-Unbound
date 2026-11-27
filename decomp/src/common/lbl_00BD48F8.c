/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

#include "shared/item.h"

__declspec(align(1)) struct item *Items = 0; /* C's type (shared/item.h) */

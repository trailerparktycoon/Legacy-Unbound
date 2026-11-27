/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

#include "game/dyngrid.h"

DYNGRID DynGrid[DYNGRID_N][DYNGRID_N] = {0}; /* type from game/dyngrid.h (dyngrid.c's) */

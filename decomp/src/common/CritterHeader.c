/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

#include "game/critter.h"

struct crit_header lbl_00BDFBA0[4] = {0}; /* CritterHeader, C's type (game/critter.h) */
unsigned char lbl_00BDFCE0[0x4] = {0};

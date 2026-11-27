/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

#include "game/items.h"

struct LOOKOUT Lookouts[0x14] = {0}; /* C's type (game/items.h) */

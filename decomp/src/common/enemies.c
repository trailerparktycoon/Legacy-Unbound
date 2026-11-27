/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

#include "shared/enemy.h"

struct enemy enemies[0x19] = {0}; /* C's type (shared/enemy.h), 25 slots */

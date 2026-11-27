/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). Sixteen struct crit_inst
 * (0xAE0 bytes each on the Xbox), typed so 64-bit builds size it for their
 * wider instances. */
#include "game/critter.h"

struct crit_inst CritterInsts[16] = {0};

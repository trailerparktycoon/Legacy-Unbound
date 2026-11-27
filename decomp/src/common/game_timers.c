/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

#include "mb/ml_timer.h"

TIMERFYB game_timers[0x4A] = {0}; /* PDB TIMERFYB (mb/ml_timer.h), one per enum game_timers_enum entry (game/timing.c) */

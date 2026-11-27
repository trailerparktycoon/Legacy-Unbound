/* code\game\critter.c: _CritterCollideEnemies and _CritterCollideCritters
 * (0x37200-0x37500), from critter_37_whole.c. Not matching: both are the
 * original's but for instruction scheduling at the start (cl here loads
 * the critter's coll_pos before dpos and places the type and init stores
 * elsewhere in CritterCollideEnemies, and stores lbl_00134A88 one push
 * later in CritterCollideCritters). */
#include "critter_37_whole.c"

/* code\game\critter.c: CritterCalcTarget (0x35560-0x35750), from
 * critter_37_whole.c. Not matching: x87 scheduling only. The original
 * computes dy and dpos[2] before storing either (cl stores dy first), and
 * keeps the no-vis dot product on the FPU stack into the 0.5 test, with
 * the vis path reloading it and jumping past; cl stores it and joins both
 * paths at one reload. Tried the dpos[1] store last and the if/else
 * inverted. */
#include "critter_37_whole.c"

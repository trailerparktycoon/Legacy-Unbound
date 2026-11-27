/* code\game\critter.c: CritterAnimInterrupt, CritterMoveDone and
 * CritterAnimate (0x33400-0x338D0), from critter_37_whole.c. Not matching:
 * cl here passes CritterAnimInterrupt's curmove in edx (the original moves
 * it from ecx to esi), keeps the patterns' move index test on a word
 * compare and subtracts 2 where the original adds -2 in CritterMoveDone,
 * and caches 0 in ebp in CritterAnimate, which moves moveidx, dmoveptr and
 * done to other registers and slots. */
#include "critter_37_whole.c"

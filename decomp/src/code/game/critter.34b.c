/* code\game\critter.c: CritterMoveNodeCol, _CritterLineCollide and
 * _CritterInitPlayerData (0x35240-0x35500), from critter_34_whole.c. Not
 * matching: in CritterMoveNodeCol cl here swaps the operands of the first
 * nodenpos add, in _CritterLineCollide it loads the instance's type before
 * storing the next index, and in _CritterInitPlayerData it keeps the zero
 * in eax, not ecx. */
#include "critter_34_whole.c"

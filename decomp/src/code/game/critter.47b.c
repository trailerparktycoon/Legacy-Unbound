/* code\game\critter.c: CritterGetTargetPlayers (0x35800-0x35970), from
 * critter_37_whole.c; statics.txt exports its static for the asm callers.
 * CritterInsertTarget before it is parked: the original skips its shift
 * loop with a jmp when the first loop runs out, cl falls into the test. */
#include "critter_37_whole.c"

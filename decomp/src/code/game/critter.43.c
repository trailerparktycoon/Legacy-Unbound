/* code\game\critter.c: CritterGetNextMove (0x33E10-0x33FA0), from
 * critter_37_whole.c; statics.txt exports it for the asm callers. Non-matching:
 * cl adds moves to the move offset once where the original keeps the offset
 * and indexes off moves at each use. */
#include "critter_37_whole.c"

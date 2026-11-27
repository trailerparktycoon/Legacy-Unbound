/* code\game\critter.c: CritterAddHealthMeter and CritterInitGeo
 * (0x32570-0x32950), from critter_3_whole.c; statics.txt exports its
 * statics for the asm callers. Not matching: cl here swaps esi and edi in
 * CritterAddHealthMeter (or, written so the critter is in esi, stores the
 * -1 first), and ebx and edi in CritterInitGeo. */
#include "critter_3_whole.c"

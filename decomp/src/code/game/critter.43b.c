/* code\game\critter.c: CritterRotate (0x33FA0-0x341E0), from
 * critter_37_whole.c; statics.txt exports it for the asm callers.
 * Non-matching: the original spills yaw (the clamped angle) to a stack slot
 * across the clamp; cl keeps it on the FPU stack. */
#include "critter_37_whole.c"

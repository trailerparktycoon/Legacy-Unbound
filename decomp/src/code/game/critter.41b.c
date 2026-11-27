/* code\game\critter.c: CritterDoTexmodNode (0x32D50-0x32DC0), from
 * critter_37_whole.c. Not matching: the original passes sfx->rate to
 * SetSkinFX through the x87 (fld, fstp to the pushed slot) ahead of the
 * frame count; cl here moves it through edx after. */
#include "critter_37_whole.c"

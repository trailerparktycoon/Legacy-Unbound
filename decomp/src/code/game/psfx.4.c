/* code\game\psfx.c: PlyrSfxDoDamageSub (0x73660-0x73B00), from
 * psfx_mid.h. Non-matching: where sfx is computed, the original loads
 * damage->fxidx into ecx and scales it before reading PlayerData; ours
 * reads PlayerData first. Instruction order and register choice only. */
#include "psfx_mid.h"

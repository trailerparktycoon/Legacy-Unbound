/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

struct blitinst;
__declspec(align(1)) unsigned char stage_playtime[0x4] = {0};
__declspec(align(1)) unsigned char AutoUnlockTimer[0x4] = {0};
__declspec(align(1)) unsigned char someone_wants_to_exit[0x4] = {0};
__declspec(align(1)) unsigned char lost_timer2[0x4] = {0};
__declspec(align(1)) unsigned char gore_level[0x4] = {0};
__declspec(align(1)) unsigned char OldEnemyShrink[0x4] = {0};
__declspec(align(4)) struct blitinst *TransitionBlit = 0; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char EnemyShrink[0x4] = {0};
__declspec(align(1)) unsigned char can_join_timer[0x4] = {0};

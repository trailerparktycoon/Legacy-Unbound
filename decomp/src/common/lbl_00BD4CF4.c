/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

struct blitinst;
__declspec(align(1)) unsigned char lbl_00BD4CF4[0x4] = {0};
__declspec(align(4)) struct blitinst *ThermoBlit[2] = {0}; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char ActivePlayerMask[0x4] = {0};
__declspec(align(1)) unsigned char WaveTimerMax[0x4] = {0};
__declspec(align(1)) unsigned char game_wave[0x4] = {0};
__declspec(align(1)) unsigned char active_players[0x4] = {0};
__declspec(align(1)) unsigned char can_join_flag[0x4] = {0};
__declspec(align(1)) unsigned char bongs[0x4] = {0};
__declspec(align(1)) unsigned char timer2[0x4] = {0};

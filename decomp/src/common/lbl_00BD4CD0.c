/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char AutoUnlockReset[0x4] = {0};
__declspec(align(1)) unsigned char did_action[0x4] = {0};
__declspec(align(1)) unsigned char codes_enabled[0x4] = {0};
__declspec(align(1)) unsigned char show_path_count[0x4] = {0};
__declspec(align(1)) unsigned char ExitState[0x4] = {0};
__declspec(align(1)) unsigned char lost_timer1[0x4] = {0};
__declspec(align(1)) unsigned char white_tex[0x4] = {0};
__declspec(align(1)) unsigned char WaveComplete[0x4] = {0};

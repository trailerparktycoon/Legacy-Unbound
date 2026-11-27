/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char WorldHasGates[0x4] = {0};
__declspec(align(1)) unsigned char PrevGameLevel[0x4] = {0};
__declspec(align(1)) unsigned char low_res[0x4] = {0};
__declspec(align(1)) unsigned char skip_wave[0x4] = {0};
__declspec(align(1)) unsigned char show_path_flag[0x4] = {0};

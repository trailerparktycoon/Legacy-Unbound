/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char Options[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4D24[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4D28[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4D2C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4D30[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4D34[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4D38[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4D3C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4D40[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4D44[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4D48[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4D4C[0x4] = {0};
__declspec(align(1)) unsigned char NumActivePlayers[0x4] = {0};
__declspec(align(1)) unsigned char NumLivePlayers[0x4] = {0};
__declspec(align(1)) unsigned char NumInGamePlayers[0x4] = {0};
__declspec(align(1)) unsigned char help[0x4] = {0};
__declspec(align(1)) unsigned char game_mode[0x4] = {0};

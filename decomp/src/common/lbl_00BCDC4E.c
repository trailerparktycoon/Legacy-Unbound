/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char lbl_00BCDC4E[0x2] = {0};
__declspec(align(1)) unsigned char saver_levels[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCDC54[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCDC58[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCDC5C[0x4] = {0};
__declspec(align(1)) unsigned char old_optmenu_active[0x20] = {0};
__declspec(align(1)) unsigned char panel_blits[0x40] = {0};
__declspec(align(1)) unsigned char lbl_00BCDCC0[0xA0] = {0};
__declspec(align(1)) unsigned char lbl_00BCDD60[0x40] = {0};
__declspec(align(1)) unsigned char lbl_00BCDDA0[0x54] = {0};
__declspec(align(1)) unsigned char lbl_00BCDDF4[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCDDF8[0x20] = {0};
__declspec(align(1)) unsigned char lbl_00BCDE18[0x8] = {0};
__declspec(align(1)) unsigned char lbl_00BCDE20[0x2C] = {0};
__declspec(align(1)) unsigned char lbl_00BCDE4C[0x28] = {0};
__declspec(align(1)) unsigned char lbl_00BCDE74[0x14] = {0};
__declspec(align(1)) unsigned char lbl_00BCDE88[0x24] = {0};
__declspec(align(1)) unsigned char lbl_00BCDEAC[0x34] = {0};
__declspec(align(1)) unsigned char menu_on[0x4] = {0};

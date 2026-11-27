/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

struct blitinst;
__declspec(align(1)) unsigned char panel_fx[0x4] = {0};
__declspec(align(1)) unsigned char lbl_001362D4[0x4] = {0};
__declspec(align(1)) unsigned char lbl_001362D8[0x4] = {0};
__declspec(align(1)) unsigned char lbl_001362DC[0x4] = {0};
__declspec(align(1)) unsigned char fscroll_base[0x4] = {0};
__declspec(align(1)) unsigned char lbl_001362E4[0x4] = {0};
__declspec(align(1)) unsigned char lbl_001362E8[0x4] = {0};
__declspec(align(1)) unsigned char fscroll_vb[0x4] = {0};
__declspec(align(1)) unsigned char fscrollmask_base[0x4] = {0};
__declspec(align(1)) unsigned char panel_fx_timer[0x4] = {0};
__declspec(align(1)) unsigned char lbl_001362F8[0x4] = {0};
__declspec(align(1)) unsigned char lbl_001362FC[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00136300[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00136304[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00136308[0x8] = {0};
__declspec(align(1)) unsigned char ssave_weap[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00136314[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00136318[0x4] = {0};
__declspec(align(1)) unsigned char lbl_0013631C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00136320[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00136324[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00136328[0x4] = {0};
__declspec(align(1)) unsigned char lbl_0013632C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00136330[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00136334[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00136338[0x4] = {0};
__declspec(align(1)) unsigned char lbl_0013633C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00136340[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00136344[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00136348[0x4] = {0};
__declspec(align(1)) unsigned char lbl_0013634C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00136350[0x1E0] = {0};
__declspec(align(1)) unsigned char messagebox_state[0x4] = {0};
__declspec(align(4)) struct blitinst *scroll_zmask = 0; /* C's type (as src/ declares it) */
__declspec(align(4)) struct blitinst *fire_zmask[2] = {0}; /* C's type (as src/ declares it) */
__declspec(align(4)) struct blitinst *fire_image[2] = {0}; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char full_screen_inventory_up[0x4] = {0};
__declspec(align(1)) unsigned char saver_timer[0x4] = {0};

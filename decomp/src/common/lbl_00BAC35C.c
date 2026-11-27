/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

struct blitinst;
__declspec(align(1)) unsigned char help_flag[0x4] = {0};
__declspec(align(1)) unsigned char help_time[0x4] = {0};
__declspec(align(1)) unsigned char help_player[0x4] = {0};
__declspec(align(1)) unsigned char help_y[0x8] = {0};
__declspec(align(4)) struct blitinst *help_border[4] = {0}; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char help_num[0x4] = {0};
__declspec(align(1)) unsigned char num_helps[0x4] = {0};
__declspec(align(1)) unsigned char help_lang[0x4] = {0};
__declspec(align(1)) unsigned char help_interval[0x4] = {0};
__declspec(align(1)) unsigned char help_lv[0x4] = {0};
__declspec(align(1)) unsigned char help_color[0x4] = {0};
__declspec(align(1)) unsigned char help_font[0x4] = {0};
__declspec(align(1)) unsigned char help_testflag[0x4] = {0};
__declspec(align(1)) unsigned char help_x[0x4] = {0};
__declspec(align(1)) unsigned char help_interval_idx[0x4] = {0};

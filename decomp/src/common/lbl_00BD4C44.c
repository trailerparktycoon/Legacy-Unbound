/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char node_mem_size[0x4] = {0};
__declspec(align(1)) unsigned char frame_main[0x8] = {0};
__declspec(align(1)) unsigned char soft_reset[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4C54[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4C58[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4C5C[0x4] = {0};
__declspec(align(1)) unsigned char cam_wait[0x20] = {0};
__declspec(align(1)) unsigned char restore_pos[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4C84[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4C88[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4C8C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4C90[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4C94[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4C98[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4C9C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4CA0[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4CA4[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4CA8[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BD4CAC[0x4] = {0};
__declspec(align(1)) unsigned char auto_exit_timer[0x4] = {0};
__declspec(align(1)) unsigned char max_health[0x4] = {0};
__declspec(align(1)) unsigned char WaveTimer[0x4] = {0};
__declspec(align(1)) unsigned char auto_exit_flag[0x4] = {0};

/* Uninitialised data of code/mb/pb_frame.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

unsigned __int64 double_buf[0x80] = {0}; /* struct PBFRAMEBUF[0x2] */
unsigned int lbl_0014EA40 = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int pb_swapping = 0;
unsigned int pb_swap_ok = 0;
unsigned int sdb[0x1] = {0}; /* struct PBDBSWAPLST */
unsigned int video_mode = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int screen_adjust_dw = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int screen_adjust_dh = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int screen_adjust_dx = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int screen_adjust_dy = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int last_mode_0014EA64 = 0;
